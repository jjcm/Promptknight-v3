#include "NightMotorArt.h"
#include "NightCabin.h"
#include "NightSeatPan.h"

namespace NightMotorArt
{
namespace Coachwork
{
using Reef::V;
using Reef::C;
using Reef::FPaint;
using Reef::FReefMesh;
using V2=FVector2D;
using FRun=TArray<V,TInlineAllocator<48>>;
using FPoly=TArray<V2,TInlineAllocator<24>>;
using FBrush=TFunctionRef<void(const FPoly&,const FPaint&,double)>;
constexpr double Tau=UE_DOUBLE_TWO_PI;

// Metal, rubber, timber and lamps are the same on every car.
const FPaint Brass(0xf2b04a,.33f,.5f,.12f),Gilt(0xffd079,.25f,.46f,.14f),Steel(0xc1d5de,.3f,.4f);
const FPaint Iron(0x3b3654,.48f,.5f),Rubber(0x302d43,.86f),Under(0x241f38,.8f);
const FPaint Teak(0xc98a52,.62f),Plank(0xb97a46,.64f);
const FPaint Lens(0xffd98a,.16f,0.f,1.9f),Glare(0xfff2cf,.14f,0.f,3.4f);
const FPaint Ruby(0xff4436,.2f,0.f,1.7f),Amber(0xffa02e,.2f,0.f,1.3f);

static FPaint Mix(const FPaint& A,const FPaint& B,double T)
{
    const float U=float(FMath::Clamp(T,0.,1.));
    return FPaint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}

// The same coat, lighter or darker. Its glow is left alone.
static FPaint Tone(const FPaint& Coat,double Scale)
{
    FPaint Out=Coat;
    const float S=float(Scale);
    Out.Color.R=FMath::Min(Coat.Color.R*S,1.f);
    Out.Color.G=FMath::Min(Coat.Color.G*S,1.f);
    Out.Color.B=FMath::Min(Coat.Color.B*S,1.f);
    return Out;
}

// Where a mesh stood before a part was added, so the part can be mirrored.
struct FMark{int Point,Index;};
static FMark Here(const FReefMesh& M){return {M.P.Num(),M.I.Num()};}

// Turns everything since the mark over to the other flank.
static void Flip(FReefMesh& M,FMark From)
{
    for(int K=From.Point;K<M.P.Num();++K){M.P[K].Y*=-1.;M.N[K].Y*=-1.;}
    for(int J=From.Index;J+2<M.I.Num();J+=3)Swap(M.I[J+1],M.I[J+2]);
}

// Adds the mirror image of everything since the mark.
static void Reflect(FReefMesh& M,FMark From)
{
    const int Points=M.P.Num(),Ends=M.I.Num(),Shift=Points-From.Point;
    for(int K=From.Point;K<Points;++K)
    {
        const V At=M.P[K],Normal=M.N[K];
        const C Hue=M.Colors[K];
        const V2 Coat=M.UV[K];
        M.P.Add(V(At.X,-At.Y,At.Z));
        M.N.Add(V(Normal.X,-Normal.Y,Normal.Z));
        M.Colors.Add(Hue);
        M.UV.Add(Coat);
    }
    for(int J=From.Index;J+2<Ends;J+=3)M.Tri(M.I[J]+Shift,M.I[J+2]+Shift,M.I[J+1]+Shift);
}

// Adds a finished part somewhere else, turned and scaled.
static void Fit(FReefMesh& M,const FReefMesh& Part,const FQuat& Q,V At,V Size)
{
    const int Base=M.P.Num();
    for(int K=0;K<Part.P.Num();++K)
    {
        M.P.Add(At+Q.RotateVector(Part.P[K]*Size));
        M.N.Add(Q.RotateVector((Part.N[K]/Size).GetSafeNormal()));
    }
    M.Colors.Append(Part.Colors);
    M.UV.Append(Part.UV);
    for(int Id:Part.I)M.I.Add(Id+Base);
}

// A smooth curve through a few points.
static FRun Flow(const FRun& Knots,int Steps)
{
    const int Count=Knots.Num();
    const auto At=[&](int J){return Knots[FMath::Clamp(J,0,Count-1)];};
    FRun Out;
    for(int J=0;J+1<Count;++J)
    {
        const V From=At(J),To=At(J+1),Leave=(To-At(J-1))*.5,Reach=(At(J+2)-From)*.5;
        for(int K=0;K<Steps;++K)Out.Add(FMath::CubicInterp(From,Leave,To,Reach,double(K)/Steps));
    }
    Out.Add(Knots.Last());
    return Out;
}

// Straight runs joined by rounded elbows, the way tube is bent. An even elbow
// turns by as much at every step, where the plain one bunches up in the middle.
static FRun Bent(const FRun& Knots,double Radius,int Steps,bool Even=false)
{
    FRun Out;
    Out.Add(Knots[0]);
    for(int J=1;J+1<Knots.Num();++J)
    {
        const V At=Knots[J],Back=Knots[J-1]-At,Ahead=Knots[J+1]-At;
        const double Reach=FMath::Min3(Radius,Back.Size()*.49,Ahead.Size()*.49);
        const V From=At+Back.GetSafeNormal()*Reach,To=At+Ahead.GetSafeNormal()*Reach;
        const double Turn=Even?UE_DOUBLE_PI-acos(Back.GetSafeNormal()|Ahead.GetSafeNormal()):0.;
        for(int K=0;K<=Steps;++K)
        {
            const double Done=sin(Turn*K/Steps),Left=sin(Turn-Turn*K/Steps);
            const double T=Even?Done/(Done+Left):double(K)/Steps;
            Out.Add(From*((1.-T)*(1.-T))+At*(2.*T*(1.-T))+To*(T*T));
        }
    }
    Out.Add(Knots.Last());
    return Out;
}

// A round bar through a run of points. Each ring halves the angle of its bend
// and carries the last ring's heading on, so the bar never twists. Shut says
// which ends get a cap, 1 for the first and 2 for the last.
static void Bar(FReefMesh& M,const FRun& Run,double Radius,const FPaint& Dye,int Sides=7,bool Loop=false,double Taper=1.,int Shut=3)
{
    const int Count=Run.Num(),First=M.P.Num();
    const auto Heading=[&](int J)
    {
        const V Back=(Loop || J>0)?(Run[J]-Run[(J+Count-1)%Count]).GetSafeNormal():V::ZeroVector;
        const V Ahead=(Loop || J+1<Count)?(Run[(J+1)%Count]-Run[J]).GetSafeNormal():V::ZeroVector;
        return (Back+Ahead).GetSafeNormal();
    };
    const V Seed=FMath::Abs(Heading(0).Z)>.9?V(1,0,0):V(0,0,1);
    V Across=(Seed^Heading(0)).GetSafeNormal();
    for(int J=0;J<Count;++J)
    {
        const V Along=Heading(J);
        Across=(Across-Along*(Across|Along)).GetSafeNormal();
        const V Side=Across^Along;
        const double Wide=Radius*FMath::Lerp(1.,Taper,double(J)/FMath::Max(1,Count-1));
        for(int K=0;K<Sides;++K)
        {
            const double A=Tau*K/Sides;
            const V Out=Across*cos(A)+Side*sin(A);
            M.Vertex(Run[J]+Out*Wide,Out,Dye);
        }
    }
    // A loop closes on its own first ring.
    for(int J=0;J<(Loop?Count:Count-1);++J)
        for(int K=0;K<Sides;++K)
        {
            const int Near=First+J*Sides,Far=First+((J+1)%Count)*Sides,Next=(K+1)%Sides;
            M.Tri(Near+K,Far+Next,Far+K);
            M.Tri(Near+K,Near+Next,Far+Next);
        }
    for(int End=0;End<2;++End)
    {
        if(Loop || !(Shut&(1<<End)))continue;
        const int From=First+(End?(Count-1)*Sides:0),Cap=M.P.Num();
        const V Facing=End?Heading(Count-1):-Heading(0);
        for(int K=0;K<Sides;++K)
        {
            const V At=M.P[From+K];
            M.Vertex(At,Facing,Dye);
            if(K<2)continue;
            if(End)M.Tri(Cap,Cap+K-1,Cap+K);
            else M.Tri(Cap,Cap+K,Cap+K-1);
        }
    }
}

// A bar that runs from one part into another. An end that is swallowed needs no
// cap, so both are left open unless Shut asks for one.
static void Strut(FReefMesh& M,const FRun& Run,double Radius,const FPaint& Dye,int Sides,double Taper=1.,int Shut=0)
{
    Bar(M,Run,Radius,Dye,Sides,false,Taper,Shut);
}

// A coil spring round its damper. The wire winds in to the rod at both ends, so the
// spring is seated on it and neither end shows.
static void Coil(FReefMesh& M,V From,V To,double Radius,double Turns,double Wire,const FPaint& Dye,int Steps)
{
    const V Axis=(To-From).GetSafeNormal(),X0=(V(0,1,0)^Axis).GetSafeNormal(),Y0=Axis^X0;
    FRun Run;
    for(int J=0;J<=Steps;++J)
    {
        const double T=double(J)/Steps,A=Tau*Turns*T,Clear=FMath::SmoothStep(0.,.07,FMath::Min(T,1.-T));
        Run.Add(FMath::Lerp(From,To,T)+(X0*cos(A)+Y0*sin(A))*(Radius*FMath::Lerp(.2,1.,Clear)));
    }
    Strut(M,Run,Wire,Dye,4);
}

// A flat view of the car to paint on. Right and Up belong to the picture, and
// the painter stands on the side that Up^Right points to.
struct FEasel
{
    V Origin,Right,Up;
    V2 Lay(V At) const {return V2((At-Origin)|Right,(At-Origin)|Up);}
    V Place(V2 At,double Lift) const {return Origin+Right*At.X+Up*At.Y+(Up^Right)*Lift;}
};

static double Cross(V2 A,V2 B){return A.X*B.Y-A.Y*B.X;}
static double Handed(const FPoly& Shape)
{
    double Sum=0.;
    for(int J=0;J<Shape.Num();++J)Sum+=Cross(Shape[J],Shape[(J+1)%Shape.Num()]);
    return Sum;
}

// Fans a convex outline whose points were just added. Clockwise in the picture
// is the order that faces the painter.
static void Fan(FReefMesh& M,int Base,bool Clockwise)
{
    const int Last=M.P.Num();
    for(int J=Base+2;J<Last;++J)
    {
        if(Clockwise)M.Tri(Base,J,J-1);
        else M.Tri(Base,J-1,J);
    }
}

// Paints a convex shape on a flat face.
static void Stamp(FReefMesh& M,const FEasel& Easel,const FPoly& Shape,const FPaint& Dye,double Lift)
{
    const int Base=M.P.Num();
    for(const V2& At:Shape)M.Vertex(Easel.Place(At,Lift),Easel.Up^Easel.Right,Dye);
    Fan(M,Base,Handed(Shape)<0.);
}

// The outside of a sheet lies away from a point or, for a flat one, along a way.
struct FFacing{V At;bool Along=false;};
struct FTurning{double Along,Radius;FPaint Dye;};

// Loose triangles that are welded, shaded and printed on before they join the
// mesh. Corners run so that (B-A)^(D-A) points out, as in FReefMesh::Quad.
struct FShell
{
    struct FCorner{V At,Normal;FPaint Dye;};
    TArray<FCorner> Corners;

    void Face(V A,V B,V D,const FPaint& Dye)
    {
        // Poles and tapered ends collapse an edge. Leave out the sliver.
        if(((B-A)^(D-A)).SizeSquared()<1e-5)return;
        Corners.Add({A,V::ZeroVector,Dye});
        Corners.Add({B,V::ZeroVector,Dye});
        Corners.Add({D,V::ZeroVector,Dye});
    }

    // Splits across the shorter way, which follows the bend.
    void Quad(V A,V B,V D,V E,const FPaint& Dye)
    {
        if((D-A).SizeSquared()<=(E-B).SizeSquared()){Face(A,B,D,Dye);Face(A,D,E,Dye);}
        else{Face(A,B,E,Dye);Face(B,D,E,Dye);}
    }

    // One face of a convex part, turned to look away from the part's core.
    // Repeat the last corner for a triangle.
    void Skin(V Core,V A,V B,V D,V E,const FPaint& Dye)
    {
        const V Out=(A+B+D+E)*.25-Core;
        if((((D-A)^(E-B))|Out)<0.)Quad(A,E,D,B,Dye);
        else Quad(A,B,D,E,Dye);
    }

    // A grid of quads. The whole sheet votes on which side is out, so a form
    // can run its rows and columns whichever way reads best.
    template<class FForm,class FCoat>
    void Sheet(int Rows,int Cols,const FFacing& Way,const FForm& Form,const FCoat& Coat)
    {
        TArray<V> Grid;
        Grid.Reserve((Rows+1)*(Cols+1));
        for(int Row=0;Row<=Rows;++Row)
            for(int K=0;K<=Cols;++K)Grid.Add(Form(Row,K));
        double Vote=0.;
        for(int Pass=0;Pass<2;++Pass)
            for(int Row=0;Row<Rows;++Row)
                for(int K=0;K<Cols;++K)
                {
                    const int Id=Row*(Cols+1)+K;
                    const V A=Grid[Id],B=Grid[Id+1],D=Grid[Id+Cols+2],E=Grid[Id+Cols+1];
                    if(Pass==0)Vote+=((D-A)^(E-B))|(Way.Along?Way.At:(A+B+D+E)*.25-Way.At);
                    else if(Vote<0.)Quad(A,E,D,B,Coat(Row,K));
                    else Quad(A,B,D,E,Coat(Row,K));
                }
    }

    // The same round a core, with the paint lighter or darker at every point of the
    // grid, so that padding fades into its stitches. A coat still fills its own cells,
    // and the seam between two cloths stays keen.
    template<class FForm,class FCoat,class FShade>
    void Quilt(int Rows,int Cols,V Core,const FForm& Form,const FCoat& Coat,const FShade& Shade)
    {
        TArray<V> Grid;
        TArray<double> Tones;
        Grid.Reserve((Rows+1)*(Cols+1));
        Tones.Reserve((Rows+1)*(Cols+1));
        for(int Row=0;Row<=Rows;++Row)
            for(int K=0;K<=Cols;++K)
            {
                Grid.Add(Form(Row,K));
                Tones.Add(Shade(Row,K));
            }
        double Vote=0.;
        for(int Pass=0;Pass<2;++Pass)
            for(int Row=0;Row<Rows;++Row)
                for(int K=0;K<Cols;++K)
                {
                    const int Id=Row*(Cols+1)+K,Ids[]={Id,Id+1,Id+Cols+2,Id+Cols+1};
                    const V A=Grid[Ids[0]],B=Grid[Ids[1]],D=Grid[Ids[2]],E=Grid[Ids[3]];
                    if(Pass==0)
                    {
                        Vote+=((D-A)^(E-B))|((A+B+D+E)*.25-Core);
                        continue;
                    }
                    const int First=Corners.Num();
                    if(Vote<0.)Quad(A,E,D,B,Coat(Row,K));
                    else Quad(A,B,D,E,Coat(Row,K));
                    // A corner is a copy of its point, so the two compare exactly.
                    for(int J=First;J<Corners.Num();++J)
                        for(int Each:Ids)
                            if(Corners[J].At==Grid[Each])
                            {
                                Corners[J].Dye=Tone(Corners[J].Dye,Tones[Each]);
                                break;
                            }
                }
    }

    // A turned part. The profile starts on the axis or at an open mouth, runs
    // out, climbs, and comes back in. Each cut paints the band after it.
    void Turn(V Base,V Way,int Sides,std::initializer_list<FTurning> Cuts)
    {
        const V Axis=Way.GetSafeNormal(),Seed=FMath::Abs(Axis.Z)>.9?V(1,0,0):V(0,0,1);
        const V X0=(Seed-Axis*(Seed|Axis)).GetSafeNormal(),Y0=Axis^X0;
        const FTurning* Cut=Cuts.begin();
        const auto At=[&](int Row,int K)
        {
            const double A=Tau*(K%Sides)/Sides;
            return Base+Axis*Cut[Row].Along+(X0*cos(A)+Y0*sin(A))*Cut[Row].Radius;
        };
        for(int Row=0;Row+1<int(Cuts.size());++Row)
            for(int K=0;K<Sides;++K)
                Quad(At(Row,K),At(Row,K+1),At(Row+1,K+1),At(Row+1,K),Cut[Row].Dye);
    }

    // A box with every edge broken. The break shows its own worn coat.
    void Block(V At,V Half,double Edge,const FPaint& Dye,const FPaint& Worn)
    {
        // Each corner of the box owns three points, one on every face it meets.
        const auto Point=[&](int Corner,int Side)
        {
            const V In(Side==0?0.:Edge,Side==1?0.:Edge,Side==2?0.:Edge);
            return At+V((Corner&1)?1.:-1.,(Corner&2)?1.:-1.,(Corner&4)?1.:-1.)*(Half-In);
        };
        for(int Side=0;Side<3;++Side)
        {
            const int Next=(Side+1)%3,Last=(Side+2)%3;
            const int Own=1<<Side,Right=1<<Next,Up=1<<Last;
            for(int Low:{0,Own})
                Skin(At,Point(Low,Side),Point(Low|Right,Side),Point(Low|Right|Up,Side),Point(Low|Up,Side),Dye);
            for(int Low:{0,Right,Up,Right|Up})
                Skin(At,Point(Low,Next),Point(Low|Own,Next),Point(Low|Own,Last),Point(Low,Last),Worn);
        }
        for(int Corner=0;Corner<8;++Corner)
        {
            const V Tip=Point(Corner,2);
            Skin(At,Point(Corner,0),Point(Corner,1),Tip,Tip,Worn);
        }
    }

    // A flat strap through a run of points. Wide is the unit way across it.
    void Strap(const FRun& Run,V Wide,double Half,double Thick,const FPaint& Dye,bool Loop=false)
    {
        const int Count=Run.Num(),Rows=Loop?Count:Count-1;
        const auto Edge=[&](int J,int K)
        {
            const int Near=J%Count;
            const V Ahead=Run[Loop?(Near+1)%Count:FMath::Min(Near+1,Count-1)];
            const V Behind=Run[Loop?(Near+Count-1)%Count:FMath::Max(Near-1,0)];
            const V Lift=((Ahead-Behind)^Wide).GetSafeNormal()*(Thick*.5);
            return Run[Near]+Wide*((K%4==0 || K%4==3)?Half:-Half)+Lift*(K%4<2?1.:-1.);
        };
        for(int J=0;J<Rows;++J)
            for(int K=0;K<4;++K)Quad(Edge(J,K),Edge(J,K+1),Edge(J+1,K+1),Edge(J+1,K),Dye);
        if(Loop)return;
        Quad(Edge(Rows,0),Edge(Rows,1),Edge(Rows,2),Edge(Rows,3),Dye);
        Quad(Edge(0,0),Edge(0,3),Edge(0,2),Edge(0,1),Dye);
    }

    // Welds the corners and joins the mesh. Faces that meet within the crease
    // share a soft normal weighted by area. Sharper meetings stay crisp. Half a
    // right angle lies just inside it, so eight-sided turnings and the broken
    // edges of a block shade round.
    void Pour(FReefMesh& M,double Crease=.7)
    {
        const int Count=Corners.Num();
        TMap<FIntVector,int> Known;
        TArray<int> Knot;
        Known.Reserve(Count/3);
        Knot.Reserve(Count);
        for(const FCorner& Each:Corners)
        {
            const V Cell=Each.At*41.7+V(.31);
            const FIntVector Key(FMath::FloorToInt32(Cell.X),FMath::FloorToInt32(Cell.Y),FMath::FloorToInt32(Cell.Z));
            if(const int* Found=Known.Find(Key))Knot.Add(*Found);
            else
            {
                const int Fresh=Known.Num();
                Known.Add(Key,Fresh);
                Knot.Add(Fresh);
            }
        }
        // Every face around each knot, packed end to end.
        const int Knots=Known.Num();
        TArray<V> Area;
        Area.Reserve(Count/3);
        for(int J=0;J<Count;J+=3)
            Area.Add((Corners[J+1].At-Corners[J].At)^(Corners[J+2].At-Corners[J].At));
        TArray<int> Start,Fill,Around;
        Start.Init(0,Knots+1);
        for(int Id:Knot)++Start[Id+1];
        for(int J=0;J<Knots;++J)Start[J+1]+=Start[J];
        Fill=Start;
        Around.Init(0,Count);
        for(int J=0;J<Count;++J)Around[Fill[Knot[J]]++]=J;
        // Smooth complete fans of connected triangles, including when the
        // paint changes. Computing a separate neighbourhood for each face
        // made a pair of shallow faces disagree near a third steeper one.
        // Only walk across shared edges, never into a piece touching at a tip.
        TArray<V> Unit;
        Unit.Reserve(Area.Num());
        for(const V& A:Area)Unit.Add(A.GetSafeNormal());
        const auto Next=[&](int I){return Knot[I%3==2?I-2:I+1];};
        const auto Prev=[&](int I){return Knot[I%3==0?I+2:I-1];};
        for(int Key=0;Key<Knots;++Key)
        {
            const int End=Start[Key+1];
            for(int Begin=Start[Key];Begin<End;)
            {
                int Until=Begin+1;
                V Sum=V::ZeroVector;
                for(int L=Begin;L<Until;++L)
                {
                    const int A=Around[L];
                    Sum+=Area[A/3];
                    for(int R=Until;R<End;++R)
                    {
                        const int B=Around[R];
                        if((Next(A)==Prev(B) || Prev(A)==Next(B)) && (Unit[A/3]|Unit[B/3])>=Crease)
                            Swap(Around[R],Around[Until++]);
                    }
                }
                const V Soft=Sum.GetSafeNormal(1.e-8,Unit[Around[Begin]/3]);
                for(int L=Begin;L<Until;++L)
                {
                    const int I=Around[L];
                    const V FaceNormal=Unit[I/3];
                    // A tight return may curl away from the large face.
                    // Don't let a bright front leak through a folded edge.
                    Corners[I].Normal=(Soft|FaceNormal)>.08?Soft:FaceNormal;
                }
                Begin=Until;
            }
        }
        // Corners that agree in every respect share one vertex.
        TArray<int> Newest,Older;
        Newest.Init(INDEX_NONE,Knots);
        const int Base=M.P.Num();
        int Ids[3]={0,0,0};
        for(int J=0;J<Count;++J)
        {
            const FCorner& Each=Corners[J];
            int Id=Newest[Knot[J]];
            while(Id!=INDEX_NONE && ((M.N[Base+Id]|Each.Normal)<.9998 || !(M.Colors[Base+Id]==Each.Dye.Color)
                || M.UV[Base+Id].X!=double(Each.Dye.Rough) || M.UV[Base+Id].Y!=double(Each.Dye.Metal)))Id=Older[Id];
            if(Id==INDEX_NONE)
            {
                Id=Older.Num();
                Older.Add(Newest[Knot[J]]);
                Newest[Knot[J]]=Id;
                M.Vertex(Each.At,Each.Normal,Each.Dye);
            }
            Ids[J%3]=Base+Id;
            // A wheel arch can collapse a clipped cell into a line at
            // the tangent. Discard it after welding the coincident corners.
            if(J%3==2 && Ids[0]!=Ids[1] && Ids[0]!=Ids[2] && Ids[1]!=Ids[2])
                M.Tri(Ids[0],Ids[2],Ids[1]);
        }
    }

    // Lays a convex painted shape on the facets under it, so artwork follows
    // the bodywork instead of floating off it or sinking in. Pour first: the
    // paint rises along the same soft normals.
    void Print(FReefMesh& M,const FEasel& Easel,const FPoly& Shape,const FPaint& Dye,double Lift) const
    {
        const V Toward=Easel.Up^Easel.Right;
        const bool Clockwise=Handed(Shape)<0.;
        V2 Low=Shape[0],High=Shape[0];
        for(const V2& At:Shape)
        {
            Low=V2(FMath::Min(Low.X,At.X),FMath::Min(Low.Y,At.Y));
            High=V2(FMath::Max(High.X,At.X),FMath::Max(High.Y,At.Y));
        }
        FPoly Cut,Kept;
        for(int J=0;J+2<Corners.Num();J+=3)
        {
            const FCorner& A=Corners[J];
            const FCorner& B=Corners[J+1];
            const FCorner& D=Corners[J+2];
            if((((B.At-A.At)^(D.At-A.At)).GetSafeNormal()|Toward)<.15)continue;
            const V2 Flat[]={Easel.Lay(A.At),Easel.Lay(B.At),Easel.Lay(D.At)};
            if(FMath::Min3(Flat[0].X,Flat[1].X,Flat[2].X)>High.X || FMath::Max3(Flat[0].X,Flat[1].X,Flat[2].X)<Low.X
                || FMath::Min3(Flat[0].Y,Flat[1].Y,Flat[2].Y)>High.Y || FMath::Max3(Flat[0].Y,Flat[1].Y,Flat[2].Y)<Low.Y)continue;
            Cut=Shape;
            for(int Edge=0;Edge<3;++Edge)
            {
                // A facet that faces the painter runs clockwise in the picture.
                const V2 From=Flat[Edge],Way=Flat[(Edge+1)%3]-From;
                Kept.Reset();
                // A cut through an existing corner can emit both its
                // intersection and the original point. Keep the polygon
                // open and unique before triangulating the paint.
                auto Keep=[&](V2 Point)
                {
                    if(Kept.IsEmpty() || !Kept.Last().Equals(Point,.00002))Kept.Add(Point);
                };
                for(int K=0;K<Cut.Num();++K)
                {
                    const V2 Near=Cut[K],Far=Cut[(K+1)%Cut.Num()];
                    const double In0=Cross(Near-From,Way),In1=Cross(Far-From,Way);
                    if(In0>=0.)Keep(Near);
                    if((In0>=0.)!=(In1>=0.))Keep(Near+(Far-Near)*(In0/(In0-In1)));
                }
                if(Kept.Num()>1 && Kept[0].Equals(Kept.Last(),.00002))Kept.Pop(EAllowShrinking::No);
                Cut=Kept;
            }
            if(Cut.Num()<3 || FMath::Abs(Handed(Cut))<.03)continue;
            const V2 Right=Flat[1]-Flat[0],Up=Flat[2]-Flat[0];
            const double Whole=Cross(Right,Up);
            const int Base=M.P.Num();
            for(const V2& At:Cut)
            {
                const double U=Cross(At-Flat[0],Up)/Whole,W=Cross(Right,At-Flat[0])/Whole;
                const V Normal=(A.Normal*(1.-U-W)+B.Normal*U+D.Normal*W).GetSafeNormal();
                M.Vertex(A.At*(1.-U-W)+B.At*U+D.At*W+Normal*Lift,Normal,Dye);
            }
            Fan(M,Base,Clockwise);
        }
    }
};

// One ring of a smooth turned part: how far along, how far out, how many sides
// it is drawn with, and the coat of the band after it. One side is a pole.
struct FRing{double Along,Radius;int Sides;FPaint Dye;};
using FProfile=TArray<FRing,TInlineAllocator<16>>;

// How the lathe holds a ring: its middle, the way through it, and the way its
// first side points.
struct FChuck{V At,Way,Top;};

// How a turned part is finished. It shades round over any bend whose cosine is
// Crease or more. Where the paint Runs, a coat belongs to its ring and fades into
// the next one. Otherwise it fills the band after the ring.
struct FFinish{double Crease=.7;bool Runs=false;int FadeFrom=MAX_int32;};
// A face in this coat is left out, because another part hides it.
const FPaint Bare(0u,-1.f);

// Turns a part straight into the mesh. The profile runs as it does for
// FShell::Turn and breaks at the same crease, but the normals belong to the
// true curve and not to its facets, so a highlight slides round a polished rim
// without a ripple. Rings may differ as long as the sides of one divide those
// of its neighbour, which keeps a hidden flank plain and opens no seam.
static void Sweep(FReefMesh& M,const FProfile& Rings,TFunctionRef<FChuck(int)> Hold,TFunctionRef<FPaint(int,int)> Coat,
    const FFinish& Finish=FFinish())
{
    const int Bands=Rings.Num()-1;
    // The way each band faces, along the part and out from it, weighed by its
    // area. So a flat stays flat and the rolled edge beside it takes the bend.
    TArray<V2,TInlineAllocator<16>> Lean;
    for(int J=0;J<Bands;++J)
    {
        const FRing& A=Rings[J];
        const FRing& B=Rings[J+1];
        Lean.Add(V2(A.Radius-B.Radius,B.Along-A.Along)*(A.Radius+B.Radius));
    }
    const auto Soft=[&](int Ring){return Ring>0 && Ring<Bands && (Lean[Ring-1].GetSafeNormal()|Lean[Ring].GetSafeNormal())>=Finish.Crease;};
    const auto Facing=[&](int Ring,int Band)
    {
        // A pole looks straight along the part.
        if(Rings[Ring].Sides==1)return V2(FMath::Sign(Lean[Band].X),0.);
        return (Soft(Ring)?Lean[Ring-1]+Lean[Ring]:Lean[Band]).GetSafeNormal();
    };
    TArray<int,TInlineAllocator<48>> Near,Far;
    for(int J=0;J<Bands;++J)
    {
        const FRing* Ends[]={&Rings[J],&Rings[J+1]};
        const FChuck Held[]={Hold(J),Hold(J+1)};
        const V2 Faces[]={Facing(J,J),Facing(J+1,J)};
        const int Steps=FMath::Max(Ends[0]->Sides,Ends[1]->Sides);
        check(Steps%Ends[0]->Sides==0 && Steps%Ends[1]->Sides==0);
        // Corners carry over from the band before, except across a crease.
        if(!Soft(J))Near.Init(INDEX_NONE,Ends[0]->Sides);
        Far.Init(INDEX_NONE,Ends[1]->Sides);
        const auto Corner=[&](int End,int K,const FPaint& Dye)
        {
            const int Sides=Ends[End]->Sides,Slot=(K*Sides/Steps)%Sides;
            int& Id=(End?Far:Near)[Slot];
            if(Id==INDEX_NONE || !(M.Colors[Id]==Dye.Color) || M.UV[Id]!=V2(Dye.Rough,Dye.Metal))
            {
                const double Turn=Tau*Slot/Sides;
                const V Out=Held[End].Top*cos(Turn)+(Held[End].Way^Held[End].Top)*sin(Turn);
                Id=M.P.Num();
                M.Vertex(Held[End].At+Out*Ends[End]->Radius,Held[End].Way*Faces[End].X+Out*Faces[End].Y,Dye);
            }
            return Id;
        };
        for(int K=0;K<Steps;++K)
        {
            const FPaint Dye=Coat(J,K);
            if(Dye.Rough<0.f)continue;
            const bool Gradient=Finish.Runs || J>=Finish.FadeFrom;
            const FPaint& Start=Gradient?Ends[0]->Dye:Dye;
            const FPaint& Stop=Gradient?Ends[1]->Dye:Dye;
            const int A=Corner(0,K,Start),B=Corner(0,K+1,Start),D=Corner(1,K+1,Stop),E=Corner(1,K,Stop);
            // The split leans toward the plainer ring, where an edge can be a point.
            if(Ends[0]->Sides<Steps)
            {
                if(A!=B)M.Tri(A,E,B);
                M.Tri(B,E,D);
            }
            else
            {
                M.Tri(A,D,B);
                if(D!=E)M.Tri(A,E,D);
            }
        }
        Near=Far;
    }
}

// The same on a straight axle. Its first side points up, or as near as it can.
static void Spin(FReefMesh& M,V Base,V Way,const FProfile& Rings,TFunctionRef<FPaint(int,int)> Coat,const FFinish& Finish=FFinish())
{
    const V Axis=Way.GetSafeNormal(),Seed=FMath::Abs(Axis.Z)>.9?V(1,0,0):V(0,0,1);
    const V Top=(Seed-Axis*(Seed|Axis)).GetSafeNormal();
    Sweep(M,Rings,[&](int Ring){return FChuck{Base+Axis*Rings[Ring].Along,Axis,Top};},Coat,Finish);
}
static void Spin(FReefMesh& M,V Base,V Way,const FProfile& Rings,const FFinish& Finish=FFinish())
{
    Spin(M,Base,Way,Rings,[&](int Band,int){return Rings[Band].Dye;},Finish);
}

// A soft tube through points that lie flat to Top. Its ends stay open, because
// they are always buried. A wrap stands off what it is wrapped round by Hem, and
// rolls over at both ends until it has sunk in. The paint falls into shade where a
// tube runs under a wrap, and over the rolled edge of the wrap itself.
static void Hose(FReefMesh& M,const FRun& Path,V Top,double Radius,int Sides,const FPaint& Dye,double Hem=0.)
{
    const int Last=Path.Num()-1;
    const V Start=(Path[1]-Path[0]).GetSafeNormal(),Finish=(Path[Last-1]-Path[Last]).GetSafeNormal();
    const FPaint Dusk=Tone(Dye,.66);
    FRun Run;
    FProfile Rings;
    const auto Lay=[&](V At,double Wide,const FPaint& Coat)
    {
        const double Along=Run.IsEmpty()?0.:Rings.Last().Along+(At-Run.Last()).Size();
        Rings.Add({Along,Wide,Sides,Coat});
        Run.Add(At);
    };
    const double Roll=Hem>0.?.4:0.;
    if(Hem>0.)
    {
        Lay(Path[0],Radius-Hem,Dusk);
        Lay(Path[0]+Start*.1,Radius-.42*Hem,Dusk);
    }
    Lay(Path[0]+Start*Roll,Radius,Hem>0.?Dye:Dusk);
    for(int J=1;J<Last;++J)Lay(Path[J],Radius,Dye);
    Lay(Path[Last]+Finish*Roll,Radius,Hem>0.?Dye:Dusk);
    if(Hem>0.)
    {
        Lay(Path[Last]+Finish*.1,Radius-.42*Hem,Dusk);
        Lay(Path[Last],Radius-Hem,Dusk);
    }
    Sweep(M,Rings,[&](int Ring)
    {
        const V In=Ring>0?(Run[Ring]-Run[Ring-1]).GetSafeNormal():V::ZeroVector;
        const V On=Ring+1<Run.Num()?(Run[Ring+1]-Run[Ring]).GetSafeNormal():V::ZeroVector;
        return FChuck{Run[Ring],(In+On).GetSafeNormal(),Top};
    },[&](int,int){return Dye;},FFinish{.7,true});
}

// A tube of changing girth through any run of points. The first side of every
// ring looks toward Top, which keeps it from twisting. A ring without girth
// closes an end on a pole, and any other end stays open.
static void Tube(FReefMesh& M,const FRun& Run,TFunctionRef<double(int)> Girth,V Top,int Sides,const FPaint& Dye)
{
    FProfile Rings;
    double Along=0.;
    for(int J=0;J<Run.Num();++J)
    {
        if(J)Along+=(Run[J]-Run[J-1]).Size();
        const double Wide=Girth(J);
        Rings.Add({Along,Wide,Wide>0.?Sides:1,Dye});
    }
    Sweep(M,Rings,[&](int Ring)
    {
        const V In=Ring>0?(Run[Ring]-Run[Ring-1]).GetSafeNormal():V::ZeroVector;
        const V On=Ring+1<Run.Num()?(Run[Ring+1]-Run[Ring]).GetSafeNormal():V::ZeroVector;
        const V Way=(In+On).GetSafeNormal();
        return FChuck{Run[Ring],Way,(Top-Way*(Top|Way)).GetSafeNormal()};
    },[&](int,int){return Dye;});
}

// A key or a small plate that stands on a surface, from Low under it to High above. It
// is open below, where it has sunk in. The edge round its face is broken at half a right
// angle, which Pour shades round, and the four corners stay crisp.
static void Keycap(FShell& Shell,V At,V Out,V Up,V2 Half,double Low,double High,double Edge,const FPaint& Dye)
{
    const V Side=Up^Out,Core=At+Out*(.5*(Low+High));
    // Rows climb from the foot to the shoulder and then in to the face.
    const auto Corner=[&](int Row,int K)
    {
        const double In=Row<2?0.:Edge,Lift=Row==0?Low:Row==1?High-Edge:High;
        return At+Out*Lift+Side*((K%4==0 || K%4==3)?Half.X-In:In-Half.X)+Up*(K%4<2?Half.Y-In:In-Half.Y);
    };
    Shell.Sheet(2,4,{Core},Corner,[&](int,int)->FPaint{return Dye;});
    Shell.Skin(Core,Corner(2,0),Corner(2,1),Corner(2,2),Corner(2,3),Dye);
}

// Paint for one car. Hood lists the stripes from the crown of the bonnet out:
// 0 body, 1 deep, 2 second, 3 accent, 4 ink.
struct FLivery
{
    FPaint Body,Deep,Guard,Tip,Second,Accent,Ink,Cloth,Welt,Field,Main,Shade,Spark,Dust;
    const int* Hood;
};

static FLivery Dress(int Livery)
{
    // One row for each biome. The bodies keep clear of the ground they race on,
    // and the guards take the strongest contrast because they are what shows.
    static constexpr uint32 Hues[8][14]={
        {0xf7e6c0,0x1d7a5c,0x23936a,0x8fd08a,0x2a9d72,0xff7a33,0x17352f,0xb9502e,0xffd28a,0xfff1d6,0x2f9e5f,0x1b6b4a,0xff9a3c,0x9a7a4a},
        {0xd93a33,0x8e1f2c,0xf2f5fb,0x8fc4ee,0xf7f3ea,0x2f7fd0,0x1c2347,0x2c4a8c,0xf4d38a,0xfff1d6,0x2c6fc0,0x1d4a90,0x9fe0ff,0xe6eefb},
        {0xf2708f,0xb53a63,0xfff1e4,0xf9a3b4,0xfff1e4,0x1f9f96,0x4a1840,0x1f8a86,0xffd6a0,0xfff1d6,0xf4668a,0xcf3f6c,0xffcf5a,0xa07f58},
        {0x12737a,0x0b4650,0xd9502b,0xf6a53a,0xffe2b0,0xffb53d,0x2b1730,0x8a4a2e,0xf6c56a,0xfff1d6,0xdd4526,0xa82a25,0xffb53d,0xb0623a},
        {0xffb62b,0xd97a1f,0x149aa0,0x7fe0cf,0xfff0c8,0xc92f52,0x4a2036,0xb23a4c,0xffd98a,0xfff1d6,0xf28a1e,0xc94f1f,0xffd44a,0xe0a05c},
        {0x2462b5,0x173c7c,0xfff0d2,0xffc23a,0xfff0d2,0xea4a3c,0x18244e,0xd9902f,0xfff0d2,0xfff1d6,0x2c74c4,0xea4a3c,0xffc23a,0xc4a447},
        {0x46c2cc,0x1f7f90,0xff7a62,0xffc9a0,0xf8fffc,0xffdc5e,0x173f52,0xf6e6cf,0xff7a62,0xfff1d6,0x2fb4cf,0x7d74dd,0xff9a78,0xe4f3f0},
        {0x4a40a8,0x2a2468,0xc9b4f6,0x5fe0cf,0xf6efcf,0x4ff0cf,0x1a1440,0x6a3f9a,0xf2d98c,0x2c2a6b,0xf6dd8f,0xcda45c,0x4ff0cf,0x6b5a96}};
    static constexpr int Stripes[8][8]={
        {0,3,2,3,0,0,0,0},{2,2,2,4,0,0,0,0},{3,2,2,2,0,0,0,0},{0,4,3,4,0,0,0,0},
        {2,2,3,4,0,0,0,0},{3,3,2,2,0,0,0,0},{2,2,3,2,0,0,0,0},{1,3,1,3,0,0,0,0}};
    const uint32* Hue=Hues[Livery];
    // The marsh car carries glowing trim. It is the one livery raced by night.
    const float Lit=Livery==7?.5f:0.f;
    return FLivery{
        FPaint(Hue[0],.34f,.04f),FPaint(Hue[1],.4f,.04f),FPaint(Hue[2],.36f,.04f),FPaint(Hue[3],.36f,.04f),
        FPaint(Hue[4],.4f,.02f),FPaint(Hue[5],.36f,.04f,Lit),FPaint(Hue[6],.5f,.04f),FPaint(Hue[7],.86f),
        FPaint(Hue[8],.8f),FPaint(Hue[9],.5f),FPaint(Hue[10],.42f),FPaint(Hue[11],.44f),
        FPaint(Hue[12],.4f,0.f,Lit),FPaint(Hue[13],.96f),Stripes[Livery]};
}

static V2 Polar(double Degrees,double Radius)
{
    const double A=Degrees*Tau/360.;
    return V2(cos(A)*Radius,sin(A)*Radius);
}

// A place to paint a badge. Shapes are drawn in a unit circle and each level
// sits a hair above the last, so no two coats fight for the same depth.
struct FSign
{
    FBrush Brush;
    V2 At;
    double Size,Lift;

    void Fill(const FPoly& Shape,const FPaint& Dye,int Level,double Turn=0.,V2 Root=V2(0,0)) const
    {
        const V2 X0=Polar(Turn,1.),Y0(-X0.Y,X0.X);
        FPoly Out;
        for(const V2& Each:Shape)Out.Add(At+(Root+X0*Each.X+Y0*Each.Y)*Size);
        Brush(Out,Dye,Lift+.15*Level);
    }
    void Disc(V2 Middle,double Radius,int Sides,const FPaint& Dye,int Level) const
    {
        FPoly Out;
        for(int K=0;K<Sides;++K)Out.Add(Middle+Polar(360.*(K+.5)/Sides,Radius));
        Fill(Out,Dye,Level);
    }
    // Two halves meet on the vein, one lit and one in shade.
    void Leaf(V2 Root,double Turn,double Long,double Wide,const FPaint& Left,const FPaint& Right,int Level) const
    {
        for(double Side:{-1.,1.})
            Fill({V2(0,0),V2(.18*Long,.62*Wide*Side),V2(.42*Long,Wide*Side),V2(.7*Long,.72*Wide*Side),V2(Long,0)},
                 Side>0.?Left:Right,Level,Turn,Root);
    }
};

// The team badge of each biome.
static void Emblem(int Livery,const FLivery& Car,const FSign& Sign)
{
    const FPaint& Main=Car.Main;
    const FPaint& Shade=Car.Shade;
    const FPaint& Spark=Car.Spark;
    switch(Livery)
    {
    case 0: // Two leaves and a bud, the pluck of a tea garden.
        Sign.Leaf(V2(0,-.42),32,.98,.28,Main,Shade,0);
        Sign.Leaf(V2(0,-.42),148,.98,.28,Shade,Main,0);
        Sign.Leaf(V2(0,-.34),90,1.26,.18,Main,Spark,1);
        Sign.Fill({V2(-.05,-.36),V2(.05,-.36),V2(.035,-.92),V2(-.035,-.92)},Shade,1);
        break;
    case 1: // A six-armed snow crystal.
        for(int J=0;J<6;++J)
        {
            const FPaint& Arm=J%2?Shade:Main;
            Sign.Fill({V2(.1,-.07),V2(.1,.07),V2(.8,.065),V2(.96,0),V2(.8,-.065)},Arm,0,60.*J+30.);
            for(double Side:{-1.,1.})
                Sign.Fill({V2(.42,0),V2(.57,0),V2(.75,.25*Side),V2(.62,.28*Side)},Arm,0,60.*J+30.);
        }
        Sign.Disc(V2(0,0),.26,6,Spark,1);
        break;
    case 2: // Five notched petals of the blossom wood.
        for(int J=0;J<5;++J)
        {
            for(double Side:{-1.,1.})
                Sign.Fill({V2(.12,0),V2(.3,.2*Side),V2(.55,.33*Side),V2(.8,.3*Side),V2(.95,.14*Side),V2(.84,0)},
                          Side>0.?Main:Shade,0,90.+72.*J);
            Sign.Fill({V2(.1,-.03),V2(.1,.03),V2(.44,.045),V2(.44,-.045)},Spark,1,90.+72.*J);
        }
        Sign.Disc(V2(0,0),.17,7,Spark,2);
        break;
    case 3: // A seven-lobed maple leaf.
    {
        static constexpr double Lobes[][2]={{90,1.1},{126,.98},{54,.98},{164,.8},{16,.8},{206,.52},{-26,.52}};
        for(int J=0;J<7;++J)
        {
            const double Turn=Lobes[J][0],Long=Lobes[J][1];
            const int Level=((J+1)/2)%2?0:1;
            Sign.Fill({V2(0,0),V2(.4*Long,.21*Long),V2(Long,0)},Turn>90.?Shade:Main,Level,Turn,V2(0,-.2));
            Sign.Fill({V2(0,0),V2(.4*Long,-.21*Long),V2(Long,0)},Turn>90.?Main:Shade,Level,Turn,V2(0,-.2));
        }
        Sign.Fill({V2(-.035,-.18),V2(.035,-.18),V2(.09,-.92),V2(.01,-.92)},Spark,2);
        break;
    }
    case 4: // The dune sun, twelve rays about a hot face.
        for(int J=0;J<12;++J)
            Sign.Fill({V2(.4,-.115),V2(J%2?.76:.98,0),V2(.4,.115)},J%2?Shade:Main,0,30.*J);
        Sign.Disc(V2(0,0),.46,12,Main,1);
        Sign.Disc(V2(0,0),.31,10,Spark,2);
        break;
    case 5: // A paper windmill, folded and spinning.
        for(int J=0;J<6;++J)
        {
            Sign.Fill({V2(0,0),Polar(0,.96),Polar(34,.74),Polar(40,.34)},Main,0,60.*J+15.);
            Sign.Fill({Polar(0,.96),Polar(34,.74),Polar(12,.52)},Shade,1,60.*J+15.);
        }
        Sign.Disc(V2(0,0),.17,8,Spark,2);
        break;
    case 6: // Three salt crystals grown from one root.
        for(int J=0;J<3;++J)
        {
            const double Long=J?.58:.95,Turn=J==0?90.:J==1?108.:72.;
            const V2 Root=J==0?V2(0,-.02):V2(J==1?-.52:.52,-.28);
            for(double Side:{-1.,1.})
                Sign.Fill({V2(Long,0),V2(.62*Long,.27*Side*Long),V2(-.62*Long,.22*Side*Long),V2(-.8*Long,0)},
                          Side>0.?(J?Spark:Main):Shade,J?0:1,Turn,Root);
        }
        break;
    default: // The marsh moon holding a star.
    {
        constexpr int Steps=9;
        const auto Rim=[](int J){return Polar(FMath::Lerp(62.7,322.4,double(J)/Steps),.92);};
        const auto Bay=[](int J){return V2(.36,.08)+Polar(FMath::Lerp(85.1,299.9,double(J)/Steps),.74);};
        for(int J=0;J<Steps;++J)
            Sign.Fill({Rim(J),Rim(J+1),Bay(J+1),Bay(J)},Mix(Main,Shade,double(J)/Steps),0);
        Sign.Fill({V2(-.34,0),V2(0,.08),V2(.34,0),V2(0,-.08)},Spark,0,0.,V2(.42,.12));
        Sign.Fill({V2(-.42,0),V2(0,.08),V2(.42,0),V2(0,-.08)},Spark,1,90.,V2(.42,.12));
    }
    }
}

// A badge on its field inside a dark ring.
static void Roundel(int Livery,const FLivery& Car,const FBrush& Brush,V2 At,double Radius,double Lift,int Sides=16)
{
    const FSign Plate{Brush,At,Radius,Lift};
    Plate.Disc(V2(0,0),1.,Sides,Car.Ink,0);
    Plate.Disc(V2(0,0),.87,Sides,Car.Field,1);
    Emblem(Livery,Car,FSign{Brush,At,Radius*.79,Lift+.3});
}

// A stroke of the signwriter's brush, thin where it lands and lifts.
static void Stroke(const FBrush& Brush,const FPoly& Path,double Wide,const FPaint& Dye,double Lift)
{
    const int Last=Path.Num()-1;
    const auto Edge=[&](int J,double Side)
    {
        const V2 Way=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
        const double Half=Wide*FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*(J+.3)/(Last+.6))));
        return Path[J]+V2(-Way.Y,Way.X)*(Side*Half);
    };
    for(int J=0;J<Last;++J)Brush({Edge(J,1.),Edge(J+1,1.),Edge(J+1,-1.),Edge(J,-1.)},Dye,Lift);
}

// Brushwork along the flank between the guards, in the car's own X and Z. The
// roundel covers its middle, so the pieces keep to either side of X 8.
static void Frieze(int Livery,const FLivery& Car,const FBrush& Brush)
{
    constexpr double Coat=.2;
    switch(Livery)
    {
    case 0: // Terraces.
        for(int Row=0;Row<3;++Row)
        {
            FPoly Path;
            for(int J=0;J<=8;++J)
            {
                const double X=-52.+14.5*J;
                Path.Add(V2(X,53.8+5.4*Row+1.9*sin(J*.9+Row*.8)+5.*FMath::SmoothStep(30.,66.,X)));
            }
            Stroke(Brush,Path,Row==1?1.15:.85,Row==1?Car.Accent:Car.Second,Coat);
        }
        break;
    case 1: // A range of peaks, sunlit from the front.
        for(double X:{-47.,-32.,-17.,30.,45.,60.})
        {
            const double High=12.+3.5*sin(X*.21);
            Brush({V2(X-7.2,52.6),V2(X+.6,52.6+High),V2(X-1.2,52.6)},Car.Tip,Coat);
            Brush({V2(X-1.2,52.6),V2(X+.6,52.6+High),V2(X+7.2,52.6)},Car.Second,Coat);
        }
        break;
    case 2: // Petals on the wind.
        for(int J=0;J<10;++J)
        {
            const FSign Petal{Brush,V2(-50.+12.4*J,60.+6.*sin(J*2.3)),1.,Coat};
            Petal.Fill({V2(-4.4,0),V2(-1.4,1.9),V2(2.2,2.1),V2(4.2,.6),V2(3.6,-1.),V2(-.6,-1.6)},
                       J%3==1?Car.Spark:J%3?Car.Tip:Car.Second,0,20.+47.*J);
        }
        break;
    case 3: // Chevrons that crowd toward the nose.
        for(int J=0;J<10;++J)
        {
            const double X=J<5?28.+8.4*J:-19.-8.4*(J-5),High=8.4-.8*(J%5);
            for(double Side:{-1.,1.})
                Brush({V2(X-3.5,60.),V2(X-9.5,60.+High*Side),V2(X-5.5,60.+High*Side),V2(X+.5,60.)},
                      J%2?Car.Second:Car.Accent,Coat);
        }
        break;
    case 4: // Dunes under a sun, with the roundel for its face.
        for(int J=0;J<14;++J)
        {
            const FSign Ray{Brush,V2(8,59),1.,Coat};
            Ray.Fill({V2(12.,-1.9),V2(J%2?17.:19.5,0),V2(12.,1.9)},J%2?Car.Second:Car.Accent,0,360.*(J+.5)/14.);
        }
        for(double X:{-47.,-31.,39.,56.})
            Brush({V2(X-10.,51.6),V2(X-5.,56.),V2(X+1.,58.2),V2(X+4.5,56.4),V2(X+8.,51.6)},Car.Second,Coat);
        break;
    case 5: // Wind that curls over at its leading edge.
        for(int Row=0;Row<2;++Row)
        {
            FPoly Path;
            for(int J=0;J<=7;++J)Path.Add(V2(-54.+8.*Row+15.*J,54.6+7.4*Row+2.2*sin(J*.8+Row*1.1)));
            const V2 Eye=Path.Last()+V2(0,3.6);
            for(int J=1;J<=6;++J)Path.Add(Eye+Polar(-90.+42.*J,3.6-.3*J));
            Stroke(Brush,Path,Row?1.1:1.5,Row?Car.Accent:Car.Second,Coat);
        }
        break;
    case 6: // Salt lozenges with a bright heart.
        for(double X:{-49.,-34.5,-20.,36.,50.5,65.})
        {
            for(int Ring=0;Ring<2;++Ring)
            {
                const double Wide=Ring?3.:6.4,High=Ring?3.7:7.8;
                Brush({V2(X-Wide,60.5),V2(X,60.5+High),V2(X+Wide,60.5),V2(X,60.5-High)},Ring?Car.Accent:Car.Second,Coat+.15*Ring);
            }
        }
        break;
    default: // Marsh light drifting between stars.
    {
        FPoly Path,Trail;
        for(int J=0;J<=9;++J)
        {
            Path.Add(V2(-54.+13.*J,60.+4.6*sin(J*.75)));
            Trail.Add(V2(-54.+13.*J,60.-4.6*sin(J*.75)));
        }
        Stroke(Brush,Trail,.6,Car.Welt,Coat);
        Stroke(Brush,Path,1.45,Car.Accent,Coat+.15);
        for(const V2& At:{V2(-44,69),V2(-22,53.5),V2(36,69),V2(53,54)})
        {
            const FSign Star{Brush,At,4.2,Coat};
            Star.Fill({V2(-1,0),V2(0,.24),V2(1,0),V2(0,-.24)},Car.Second,0);
            Star.Fill({V2(-1.2,0),V2(0,.24),V2(1.2,0),V2(0,-.24)},Car.Second,1,90.);
        }
    }
    }
}

// One column of a table of stations, read at any place along the smooth curve
// through them. A whole number gives the station itself.
template<class FStop,int Count>
static double Between(const FStop (&Stops)[Count],double FStop::*Of,double T)
{
    const int J=FMath::Clamp(int(T),0,Count-2);
    const auto At=[&](int K){return Stops[FMath::Clamp(K,0,Count-1)].*Of;};
    const double From=At(J),To=At(J+1);
    return FMath::CubicInterp(From,(To-At(J-1))*.5,To,(At(J+2)-From)*.5,T-J);
}

// A place on the smooth curve through a table of knots. It is the curve of Flow,
// for a part that wants its rings closest where it turns the most.
struct FKnot{double X,Y,Z;};
template<int Count>
static V Trace(const FKnot (&Knots)[Count],double T)
{
    return V(Between(Knots,&FKnot::X,T),Between(Knots,&FKnot::Y,T),Between(Knots,&FKnot::Z,T));
}

// The tub, rib by rib from tail to nose: station, half beam, gunwale height,
// crown of the deck and keel. The cockpit lies open between Aft and Fore, cut
// low so the driver shows from the hip up.
struct FRib{double X,Beam,Side,Crown,Keel;};
constexpr FRib Ribs[]={
    {-112,56,95,101,40},{-94,59,93,102,33},{-77,60,89.2,102.3,29},{-60,60,85,102,27},
    {-51,60,82.2,92.6,27},{-42,60,80,85.1,27},{-18,60,76.3,79.1,27},{8,60,75,77.6,27},
    {34,59,76.8,80.3,27},{56,57,82,92.3,27.3},{65,55.6,85.2,101.7,27.6},{74,54,89,113,28},
    {90,50.5,93,111.5,29.5},{107,46.8,94.8,108.8,32},{124,43,94.6,104.8,35.5},{140,38,91.6,98.8,40},
    {153,31.6,85.4,91.2,46},{162.5,22,76,81,52.5},{168,10,67,70.5,58.5},{169.8,0,64,64,64}};
constexpr int Aft=3,Fore=11,Stem=19;
// Keel to gunwale as shares of the beam and of the drop from the gunwale.
constexpr double Strakes[][2]={{0,1},{.62,1},{.8,.955},{.885,.84},{.948,.545},{.957,.495},{.99,.18},{1,0}};
// Gunwale to crown as shares of the beam. The narrow gaps are painted lines.
constexpr double Decks[]={.97,.88,.7,.4,.36,.17,.13,0};

static double Arch(double Share){return FMath::Pow(1.-FMath::Pow(Share,2.3),1./2.3);}

// A rib, or the shape of the tub between two of them.
static FRib Stand(double T)
{
    const int J=int(T);
    if(T==J)return Ribs[J];
    return {Between(Ribs,&FRib::X,T),Between(Ribs,&FRib::Beam,T),Between(Ribs,&FRib::Side,T),
        Between(Ribs,&FRib::Crown,T),Between(Ribs,&FRib::Keel,T)};
}

// One point of the body section. K climbs from the keel up the right flank to
// the gunwale at 7, crosses the crown at 15 and comes down the left. Between
// two lines of the deck it stays on the true curve.
static V Frame(double Rib,double K)
{
    const FRib R=Stand(Rib);
    const double Half=K>15.?30.-K:K,Side=K>15.?-1.:1.;
    const int Low=int(Half);
    if(Low<8)return V(R.X,Side*R.Beam*Strakes[Low][0],FMath::Lerp(R.Side,R.Keel,Strakes[Low][1]));
    const double Share=FMath::Lerp(Decks[Low-8],Decks[FMath::Min(Low-7,7)],Half-Low);
    return V(R.X,Side*R.Beam*Share,FMath::Lerp(R.Side,R.Crown,Arch(Share)));
}

// The right side deck. Its planked strip is laid flat between the same two
// lines the bonnet and tail use, so all three meet without a step.
static V Deck(int Rib,double Share)
{
    const FRib& R=Ribs[Rib];
    const double Rise=Share>=.88?Arch(Share):FMath::Lerp(Arch(.7),Arch(.88),(Share-.7)/.18);
    return V(R.X,R.Beam*Share,FMath::Lerp(R.Side,R.Crown,Rise));
}

// Height of the bonnet or tail deck over any spot.
static double Topside(double X,double Y)
{
    int J=0;
    while(J<Stem-1 && Ribs[J+1].X<X)++J;
    const auto Rise=[&](const FRib& R)
    {
        return FMath::Lerp(R.Side,R.Crown,Arch(FMath::Min(1.,FMath::Abs(Y)/FMath::Max(1.,R.Beam))));
    };
    return FMath::Lerp(Rise(Ribs[J]),Rise(Ribs[J+1]),(X-Ribs[J].X)/(Ribs[J+1].X-Ribs[J].X));
}

static const FPaint& Strake(const FLivery& Car,int K)
{
    const int Half=K<15?K:29-K;
    if(Half<2)return Under;
    if(Half<4)return Car.Deep;
    if(Half==4)return Car.Second;
    if(Half<7)return Car.Body;
    switch(Car.Hood[14-Half])
    {
    case 1:return Car.Deep;
    case 2:return Car.Second;
    case 3:return Car.Accent;
    case 4:return Car.Ink;
    default:return Car.Body;
    }
}

static void Hull(FReefMesh& M,int Livery,const FLivery& Car,double Beam=1.,double Bay=1.)
{
    FShell Shell;
    // The deck has one line more on either shoulder, where it rolls over into the
    // flank, and the nose has ribs between its ribs, because it turns the fastest.
    static constexpr double Lines[]={0,1,2,3,4,5,6,7,8,8.4,9,10,11,12,13,14,15,16,17,18,19,20,21,21.6,22,23,24,25,26,27,28,29,30};
    static constexpr double Nose[]={11,12,13,14,15,15.5,16,16.5,17,17.5,18,19};
    constexpr int Cols=UE_ARRAY_COUNT(Lines)-1,Rows=UE_ARRAY_COUNT(Nose)-1;
    static_assert(Fore==11 && Stem==19);
    Shell.Sheet(Aft,Cols,{V(-86,0,66)},[](int Row,int K){return Frame(Row,Lines[K]);},[&](int,int K){return Strake(Car,int(Lines[K]));});
    Shell.Sheet(Fore-Aft,14,{V(7,0,90)},[](int Row,int K){return Frame(Aft+Row,(K+23)%30);},
                [&](int,int K){return Strake(Car,(K+23)%30);});
    Shell.Sheet(Rows,Cols,{V(112,0,70)},[](int Row,int K){return Frame(Nose[Row],Lines[K]);},[&](int Row,int K)
    {
        // The nose is dipped in the second colour.
        const FPaint& Coat=Strake(Car,int(Lines[K]));
        return Nose[Row]>=16. && &Coat==&Car.Body?Car.Second:Coat;
    });
    for(int K=0;K<Cols;++K)
    {
        const V Next=Frame(0,Lines[K+1]);
        Shell.Skin(V(-90,0,72),V(-112,0,72),Frame(0,Lines[K]),Next,Next,Car.Deep);
    }
    // Teak side decks with inked caulking, painted where they sweep up. Their
    // shoulder carries on the extra line of the bonnet and the tail.
    constexpr double Plan[]={1.,.97,.934,.88,.868,.797,.785,.7};
    for(double Side:{-1.,1.})
        Shell.Sheet(Fore-Aft,7,{V(0,0,1),true},[&](int Row,int K)
        {
            const V At=Deck(Aft+Row,Plan[K]);
            return V(At.X,At.Y*Side,At.Z);
        },[&](int Row,int K)->FPaint
        {
            if(K<3 || Row<2 || Row>5)return Car.Body;
            return K==4?Teak:K==6?Plank:Car.Ink;
        });
    Shell.Pour(M);

    // The flank brushwork, then its mirror image for the left.
    const FMark Right=Here(M);
    const FEasel Flank{V(0,0,0),V(1,0,0),V(0,0,1)};
    const auto Sign=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Shell.Print(M,Flank,Shape,Dye,Lift);};
    Frieze(Livery,Car,Sign);
    // The crew versions insert space between the front and rear axles.
    // Compensate the stencil on the curve before widening the panel.
    auto DoorSeal=[&](FPoly Shape,const FPaint& Dye,double Lift)
    {
        for(auto& At:Shape)At.X=8.+(At.X-8.)/Bay;
        Sign(Shape,Dye,Lift);
    };
    Roundel(Livery,Car,DoorSeal,V2(8,59),13.5,.45);
    Reflect(M,Right);
    // The bonnet badge goes on a coarse copy of the crown, because the painted
    // stripes would cut it into slivers. Its lift clears the true curve.
    FShell Canvas;
    Canvas.Sheet(3,2,{V(0,0,1),true},[](int Row,int K)
    {
        const FRib& R=Ribs[Fore+1+Row];
        const double Share=.4*(K-1);
        return V(R.X,R.Beam*Share,FMath::Lerp(R.Side,R.Crown,Arch(FMath::Abs(Share))));
    },[&](int,int){return Car.Ink;});
    FReefMesh Scratch;
    Canvas.Pour(Scratch,.5);
    const FEasel Bonnet{V(112,0,0),V(0,1,0),V(1,0,0)};
    const auto Badge=[&](FPoly Shape,const FPaint& Dye,double Lift)
    {
        for(auto& At:Shape)At.X/=Beam;
        Canvas.Print(M,Bonnet,Shape,Dye,Lift);
    };
    Roundel(Livery,Car,Badge,V2(0,0),16.,.5,20);

    // Inside of the tub. The walls lean in to a flat floor, and the footwell
    // runs on under the bonnet to a sloping toe board.
    FShell Tub;
    const FPaint Dim=Tone(Car.Deep,.8);
    for(double Side:{-1.,1.})
    {
        Tub.Sheet(Fore-Aft,2,{V(0,-Side,0),true},[&](int Row,int K)
        {
            const V Lip=Deck(Aft+Row,.7);
            const double High=K==0?Lip.Z:K==1?60.:40.;
            return V(Lip.X,Side*FMath::Lerp(37.5,Lip.Y,(High-40.)/(Lip.Z-40.)),High);
        },[&](int,int K)->FPaint{return K?Under:Dim;});
        const V Low(74,37.5*Side,40),Heel(84,35.75*Side,40),Toe(94,34.*Side,60),Top(94,34.*Side,96),Knee(74,37.7*Side,96.5);
        const V Beyond(84,200.*Side,70);
        Tub.Skin(Beyond,Low,Heel,Toe,Top,Under);
        Tub.Skin(Beyond,Low,Top,Knee,Knee,Under);
    }
    Tub.Skin(V(7,0,0),V(-60,-37.5,40),V(-60,37.5,40),V(74,37.5,40),V(74,-37.5,40),Under);
    Tub.Skin(V(79,0,0),V(74,-37.5,40),V(74,37.5,40),V(84,35.75,40),V(84,-35.75,40),Under);
    Tub.Skin(V(200,0,50),V(84,-35.75,40),V(84,35.75,40),V(94,34,60),V(94,-34,60),Under);
    Tub.Skin(V(200,0,78),V(94,-34,60),V(94,34,60),V(94,34,96),V(94,-34,96),Under);
    Tub.Skin(V(81,0,200),V(68,-38.6,96.5),V(68,38.6,96.5),V(94,34,96),V(94,-34,96),Under);
    Tub.Sheet(1,4,{V(1,0,0),true},[](int Row,int K)
    {
        constexpr int Rim[]={20,19,15,11,10};
        const V Top=Frame(Aft,Rim[K]);
        return Row?V(Top.X,Top.Y*37.5/42.,40):Top;
    },[&](int,int){return Dim;});
    // The dash stands under the cowl. Alternate planks show the grain.
    Tub.Sheet(1,8,{V(-1,0,.27),true},[](int Row,int K)
    {
        const FRib& R=Ribs[Fore];
        const double Y=FMath::Clamp(-40.+10.*K,-38.6,38.6);
        const double Z=Row?FMath::Lerp(R.Side,R.Crown,Arch(FMath::Abs(Y)/R.Beam))-.8:96.5;
        return V(68.+.267*(Z-96.5),Y,Z);
    },[](int,int K){return K%2?Teak:Plank;});
    Tub.Pour(M);

    // A bright rub rail runs round the whole gunwale and across the tail.
    FRun Rail;
    for(double J:{0.,1.,2.,3.,5.,6.,7.,8.,9.,11.,12.,13.,14.,15.,15.5,16.,16.5,17.,17.5,18.,19.})Rail.Add(Frame(J,7));
    for(double J:{18.,17.5,17.,16.5,16.,15.5,15.,14.,13.,12.,11.,9.,8.,7.,6.,5.,3.,2.,1.,0.})Rail.Add(Frame(J,23));
    for(int K:{21,20,19,15,11,10,9})Rail.Add(Frame(0,K));
    Bar(M,Rail,1.8,Car.Accent,5,true);

    // A padded leather roll edges the cockpit and bends round its four corners.
    FRun Roll;
    const auto Edge=[](int Rib,double Side){const V At=Deck(Rib,.7);return V(At.X,At.Y*Side,At.Z+.7);};
    const auto Crest=[](int Rib,int K){return Frame(Rib,K)+V(0,0,.7);};
    const auto Corner=[&](V Before,V At,V After)
    {
        // Three equal turns. The middle one stays close enough to hide the raw corner.
        const V In=(Before-At).GetSafeNormal()*4.5,On=(After-At).GetSafeNormal()*4.5;
        Roll.Add(At+In);
        Roll.Add(At+(In+On)*.366);
        Roll.Add(At+On);
    };
    Corner(Crest(Aft,11),Edge(Aft,1.),Edge(Aft+1,1.));
    for(int J=Aft+1;J<Fore;++J)Roll.Add(Edge(J,1.));
    Corner(Edge(Fore-1,1.),Edge(Fore,1.),Crest(Fore,11));
    for(int K:{11,15,19})Roll.Add(Crest(Fore,K));
    Corner(Crest(Fore,19),Edge(Fore,-1.),Edge(Fore-1,-1.));
    for(int J=Fore-1;J>Aft;--J)Roll.Add(Edge(J,-1.));
    Corner(Edge(Aft+1,-1.),Edge(Aft,-1.),Crest(Aft,19));
    for(int K:{19,15,11})Roll.Add(Crest(Aft,K));
    Bar(M,Roll,2.5,Car.Cloth,6,true);

    // The bonnet is held by one strap and breathes through four louvres a side.
    FShell Trim;
    FRun Belt;
    for(double K:{8.,8.4,9.,10.,11.,13.,15.,17.,19.,20.,21.,21.6,22.})
        Belt.Add(FMath::Lerp(Frame(Fore,K),Frame(Fore+1,K),.72)+V(0,0,.35));
    Trim.Strap(Belt,V(1,0,0),1.7,.9,Car.Cloth);
    // Its buckle leans with the bonnet, and its foot is bedded in the paint on either side
    // of the strap.
    const V Ahead=(Frame(Fore+1,15)-Frame(Fore,15)).GetSafeNormal();
    Keycap(Trim,Belt[6],Ahead^V(0,1,0),Ahead,V2(2.3,2.7),-.6,1.1,.45,Brass);
    const FMark Vents=Here(M);
    for(int J=0;J<4;++J)
    {
        const double X0=95.+5.6*J;
        const auto On=[](double X,double Y,double Lift){return V(X,Y,Topside(X,Y)+Lift);};
        // Bedded a little, because the painted facets lie just under the curve.
        const V A=On(X0,22,-.5),B=On(X0,33,-.5),D=On(X0,32.2,1.7),E=On(X0,22.8,1.7),F=On(X0+4.2,22,-.3),G=On(X0+4.2,33,-.3);
        const V L=On(X0+2.2,22.6,1.15),N=On(X0+2.2,32.4,1.15),Core=(A+B+F+G)*.25;
        // A pressed hood: it leans in at both ends and curves down to the front.
        FShell Louvre;
        Louvre.Skin(Core,D,E,L,N,Car.Body);
        Louvre.Skin(Core,N,L,F,G,Car.Body);
        Louvre.Skin(Core,A,B,D,E,Under);
        Louvre.Skin(Core,A,E,L,F,Car.Body);
        Louvre.Skin(Core,B,D,N,G,Car.Body);
        Louvre.Pour(M);
    }
    Reflect(M,Vents);
    Trim.Pour(M);
}

// The guards, nose to tail: one wave of sheet metal a side that crests over
// each wheel and lies flat between them as a running board. Every station
// stays 47 or more from its axle, which clears a wheel at full lock.
struct FVane{double X,Z,In,Out,Thick;};
constexpr FVane Vanes[]={
    {177,73,70,87,0},{174,79.5,59,97,.6},{165,86.5,49,102,1},{147,93,36,104,1},{124,95.5,39,104,1},
    {103,93,44,104,1},{87,84.5,47.5,103.5,1},{75.5,72,50,102,1},{68,58.5,50,99.5,1},{60,47,50,96,1},
    {48,41.5,52,93,.9},{16,40.5,53,92,.85},{-16,40.5,53,92,.85},{-48,41.5,53,93,.9},{-60,47,53,96.5,1},
    {-68,59,54,100,1},{-76,73.5,54,103,1},{-88,86.5,53,104,1},{-104,95,50,104,1},{-124,98,49,104,1},
    {-144,96,49,104,1},{-161,89.5,50,103,1},{-174,82.5,54,100,.9},{-184,79.5,60,95,.6},{-191,81,70,86,0}};
// Where the sheet is bent, counted in stations. The arches are swept through
// theirs on a smooth curve, tightest where they run out into the board.
constexpr double Bends[]={0,.5,1,1.5,2,2.5,3,4,4.5,5,5.5,6,6.5,7,8,8.5,9,9.33,9.67,10,11,12,13,13.33,13.67,14,14.5,15,
    16,16.5,17,17.5,18,18.5,19,20,20.5,21,22,22.5,23,23.5,24};
// Its section, inner lip to outer and back underneath: share across, then
// height. Both lips are rolled, and the crown falls away all the way to them.
constexpr double Blade[][2]={{0,-5.2},{.013,-3.3},{.045,-1.9},{.24,.15},{.54,1},{.8,-.75},{.835,-1.1},{.91,-2.35},{.968,-4.05},
    {.991,-5.05},{1,-6.2},{.975,-6.6},{.935,-4.6},{.58,-1.4},{.08,-3.6}};

static void Guards(FReefMesh& M,const FLivery& Car)
{
    constexpr int Rows=UE_ARRAY_COUNT(Bends)-1,Cols=UE_ARRAY_COUNT(Blade),Hem=10;
    static_assert(UE_ARRAY_COUNT(Vanes)==25);
    FShell Wing;
    Wing.Sheet(Rows,Cols,{V(0,0,0)},[&](int Row,int K)
    {
        const int Point=K%Cols;
        // Underneath, where nobody looks, it is bent at the stations alone.
        double T=Bends[Row];
        if(Point>Hem && T>1. && T<23.)T=FMath::FloorToDouble(T);
        const auto Of=[](double FVane::*Which,double Stop){return Between(Vanes,Which,Stop);};
        const double Ahead=FMath::Min(T+.05,24.),Behind=FMath::Max(T-.05,0.);
        const V Run=V(Of(&FVane::X,Ahead)-Of(&FVane::X,Behind),0,Of(&FVane::Z,Ahead)-Of(&FVane::Z,Behind)).GetSafeNormal();
        const double Off=Blade[Point][1]*Of(&FVane::Thick,T);
        return V(Of(&FVane::X,T)+Run.Z*Off,FMath::Lerp(Of(&FVane::In,T),Of(&FVane::Out,T),Blade[Point][0]),Of(&FVane::Z,T)-Run.X*Off);
    },[&](int,int K)->FPaint
    {
        if(K<2)return Car.Ink;
        if(K==5)return Car.Accent;
        if(K<8)return Car.Guard;
        return K<Hem?Brass:Under;
    });
    // The paint fades toward both tips.
    for(FShell::FCorner& Each:Wing.Corners)
        if(Each.Dye.Color==Car.Guard.Color)
            Each.Dye=Mix(Car.Guard,Car.Tip,FMath::SmoothStep(118.,186.,FMath::Abs(Each.At.X)));

    const FMark Right=Here(M);
    Wing.Pour(M);
    FShell Trim;
    // Three planks to step up on, their edges worn round. They are open below,
    // where they sink into the board, and the outer one wears a brass nosing.
    const FPaint Worn=Tone(Teak,1.16);
    const auto Tread=[&](double Y,double Top,const FPaint& Dye,const FPaint& Nosing)
    {
        Trim.Sheet(5,7,{V(0,Y,Top-3.4)},[&](int Row,int K)
        {
            constexpr double Ends[][2]={{-44,9},{-44,.55},{-43.1,0},{43.1,0},{44,.55},{44,9}};
            constexpr double Board[][2]={{-4.4,-3.4},{-4.4,-1.1},{-4.1,-.45},{-3.4,-.05},{3.4,-.05},{4.1,-.45},{4.4,-1.1},{4.4,-3.4}};
            return V(Ends[Row][0],Y+Board[K][0],Top+FMath::Max(Board[K][1]-Ends[Row][1],-3.4));
        },[&](int,int K)->FPaint{return K==3?Dye:K>3?Nosing:Worn;});
    };
    Tread(62,42.3,Teak,Worn);
    Tread(72.5,42.8,Plank,Worn);
    Tread(83,42.1,Teak,Brass);
    // Rally flaps behind the back wheels.
    Trim.Strap({V(-183,79,78.5),V(-184.5,79,66),V(-187.5,79,53)},V(0,1,0),15.,1.,Rubber);
    Trim.Pour(M);
    const FEasel Flap{V(-186.5,79,59.6),V(0,1,0),V(.225,0,.974)};
    Stamp(M,Flap,{V2(-8,0),V2(0,5.2),V2(8,0),V2(0,-5.2)},Car.Accent,.15);
    Stamp(M,Flap,{V2(-4,0),V2(0,2.6),V2(4,0),V2(0,-2.6)},Car.Second,.3);
    Reflect(M,Right);
    // Two racing hashes on the left front guard alone.
    const FMark Left=Here(M);
    const FEasel Above{V(0,0,0),V(0,1,0),V(1,0,0)};
    for(int J=0;J<2;++J)
        Wing.Print(M,Above,{V2(50,110+10*J),V2(84,113+10*J),V2(84,118+10*J),V2(50,115+10*J)},Car.Accent,.25);
    Flip(M,Left);
}

// A small round lamp. Its rim is rolled over to the front, and a dome of glass starts
// right at its edge. Sides counts the outline and has to be even. The back and the
// middle of the glass have half as many. The lamps that the driver looks at from behind
// have a Bull's-eye: a shallow ring of deep colour, and a round eye that stands out of
// it where the light gathers.
static void Beacon(FReefMesh& M,V Base,V Way,double Radius,double Long,int Sides,const FPaint& Coat,const FPaint& Glass,const FPaint& Core,bool Bull=false)
{
    const int Half=Sides/2;
    const double Lip=Long+.07*Radius,Edge=.85*Radius;
    // One rolled profile keeps the highlight continuous where the brass
    // meets the lens. Only the bands of the glass fade toward the bright core.
    FProfile Rings={{0.,0.,1,Coat},{.15*Long,.62*Radius,Half,Coat},{.7*Long,.97*Radius,Sides,Brass},{Long-.12*Radius,Radius,Sides,Gilt},
        {Lip,Edge,Sides,Tone(Glass,Bull?.6:.76)}};
    if(Bull)
    {
        Rings.Add({Long+.16*Radius,.6*Radius,Sides,Glass});
        Rings.Add({Long+.36*Radius,.3*Radius,Half,Mix(Glass,Core,.8)});
        Rings.Add({Long+.41*Radius,0.,1,Core});
    }
    else
    {
        Rings.Add({Long+.21*Radius,.46*Radius,Half,Mix(Glass,Core,.6)});
        Rings.Add({Long+.27*Radius,0.,1,Core});
    }
    Spin(M,Base,Way,Rings,FFinish{.5,false,4});
}

// The lid over an eye is a hood of sheet metal with a rolled brass lip. It grows out
// of the pod, runs forward over the glass and comes back underneath to the bezel, so
// no gap shows from the seat or from the road. It comes down lower on the inside,
// which gives the car its scowl.
static void Lid(FReefMesh& M,V Eye,V Gaze,V High,double Lip,const FPaint& Coat)
{
    constexpr double Inner=-88.,Outer=56.,Ease=15.;
    constexpr int Rows=15;
    // Its section, from the foot over the crown to the lip and back under. A cut has its
    // place along, which some count from the lip of the lid, how far out it stands, and
    // how far out it lies at either end, where the lid has sunk into the bezel.
    constexpr double Cuts[][4]={{24.6,0,12.8,12.8},{25.1,0,15.3,12.9},{26.7,0,16.3,13.25},{-.35,1,16.3,14.1},{0,1,15.6,13.9},
        {-.35,1,14.9,13.7},{34.4,0,14.3,14.3}};
    // A column of points has its cut, its coat, and whether it shades round with the cut
    // before it and the cut after. The brass rolls over both of its edges.
    struct FSeam{int Cut,Dye;bool Back,On;};
    constexpr FSeam Seams[]={{0,0,false,true},{1,0,true,true},{2,0,true,true},{3,0,true,false},{3,1,true,true},{4,1,true,true},{5,1,true,true},
        {5,2,false,true},{6,2,true,false}};
    constexpr int Cols=UE_ARRAY_COUNT(Seams);
    const FPaint* Dyes[]={&Coat,&Brass,&Under};
    const V Aside=High^Gaze;
    const auto Place=[&](double Turn,int Cut)
    {
        // It swells out of the bezel in an easy curve, and reaches farthest in the middle.
        const double In=FMath::Min(Turn-Inner,Outer-Turn),Swell=In<Ease?1.-FMath::Square(1.-In/Ease):1.;
        const double Span=sin(UE_DOUBLE_PI*(Turn-Inner)/(Outer-Inner));
        const double Ahead=Lip-.6+7.6*FMath::Pow(FMath::Max(Span,0.),.75);
        const double* At=Cuts[Cut];
        const V2 Out=Polar(Turn,FMath::Lerp(At[3],At[2],Swell));
        return Eye+Gaze*(At[0]+At[1]*Ahead)+High*Out.X+Aside*Out.Y;
    };
    const int First=M.P.Num();
    for(int Row=0;Row<=Rows;++Row)
    {
        // Rows stand closer together where the ends swell.
        const double Turn=Row<2?Inner+5.*Row:Row>Rows-2?Outer-5.*(Rows-Row):FMath::Lerp(Inner+13.,Outer-13.,(Row-2.)/(Rows-4.));
        for(const FSeam& Seam:Seams)
        {
            const V At=Place(Turn,Seam.Cut);
            V Along=V::ZeroVector;
            if(Seam.Back)Along+=(At-Place(Turn,Seam.Cut-1)).GetSafeNormal();
            if(Seam.On)Along+=(Place(Turn,Seam.Cut+1)-At).GetSafeNormal();
            const V Across=Place(FMath::Min(Turn+.5,Outer),Seam.Cut)-Place(FMath::Max(Turn-.5,Inner),Seam.Cut);
            M.Vertex(At,(Along^Across).GetSafeNormal(),*Dyes[Seam.Dye]);
        }
    }
    for(int Row=0;Row<Rows;++Row)
        for(int K:{0,1,2,4,5,7})
        {
            const int A=First+Row*Cols+K,B=A+Cols,D=A+1,E=B+1;
            // Split across the shorter way, which follows the bend.
            if((M.P[E]-M.P[A]).SizeSquared()<=(M.P[D]-M.P[B]).SizeSquared()){M.Tri(A,B,E);M.Tri(A,E,D);}
            else{M.Tri(A,B,D);M.Tri(B,E,D);}
        }
}

static void Front(FReefMesh& M,int Livery,const FLivery& Car,double Widen=1.)
{
    FShell Part;
    const FMark Right=Here(M);
    // Big round eyes nest between the bonnet and the guards. From the seat they are
    // seen as two egg-shaped pods.
    const V Eye(116,35,104),Gaze=V(.995,.05,-.06).GetSafeNormal(),High=(V(0,0,1)-Gaze*Gaze.Z).GetSafeNormal();
    constexpr double Lip=36.,Rim=14.6;
    constexpr int Eyes=36;
    Spin(M,Eye,Gaze,{{0.,0.,1,Car.Body},{.9,3.8,Eyes/4,Car.Body},{4.2,7.8,Eyes/2,Car.Body},{11.,11.,Eyes/2,Car.Body},{26.,13.2,Eyes,Car.Body}});
    // From the road they are a bezel turned from one piece of brass, which rolls over
    // the front and back in. The lid stands over thirteen sides of its barrel.
    const FProfile Bezel={{26.,13.2,Eyes,Brass},{28.,13.9,Eyes,Gilt},{31.,Rim,Eyes,Gilt},{Lip-1.4,Rim,Eyes,Gilt},{Lip-.1,13.75,Eyes,Brass},
        {Lip-.45,12.75,Eyes,Brass}};
    Spin(M,Eye,Gaze,Bezel,[&](int Band,int K){return Band<3 && (K<8 || K>30)?Bare:Bezel[Band].Dye;},FFinish{.2});
    // The glass sits deep behind a dark seat. It is a true dome, hottest in the middle,
    // and it deepens toward the edge the way thick glass does.
    Spin(M,Eye,Gaze,{{Lip-.45,12.75,Eyes,Under},{Lip-3.,12.2,Eyes,Under}});
    Spin(M,Eye,Gaze,{{Lip-3.,12.2,Eyes,Tone(Lens,.74)},{Lip-.6,8.4,Eyes/2,Lens},{Lip+.7,4.6,Eyes/2,Mix(Lens,Glare,.8)},{Lip+1.2,0.,1,Glare}},FFinish{.2,true});
    Lid(M,Eye,Gaze,High,Lip,Car.Guard);
    Beacon(M,V(176,15,84),V(1,0,0),6.2,8.,24,Iron,Lens,Glare);
    Strut(M,{V(179,15,80),V(186.5,15,76.5)},1.5,Iron,6,1.,1);
    Beacon(M,V(160.5,84,87.2),V(.9,.1,.42),3.6,6.,16,Iron,Amber,Amber);

    // Double wishbones, a knuckle and a coil-over reach out to the wheel. The
    // stub stops short of the rim, where a steered wheel still clears it. All but
    // the lower rear arm start inside the tub.
    for(double X:{108.,137.})
    {
        Strut(M,{V(X,29,X<120.?36.:38.),V(122,70,33)},1.9,Iron,5,1.,X<120.?2:3);
        Strut(M,{V(X<120.?112.:133.,35,59.5),V(122,68,53)},1.5,Iron,5,1.,2);
    }
    Strut(M,{V(106,26,46),V(111,66,43)},1.1,Steel,5,1.,2);
    M.Box(V(122,70.5,43),V(3.4,2.6,11.5),Iron);
    Part.Turn(V(122,68,40),V(0,1,0),8,{{0.,0.,Iron},{0.,7.,Iron},{7.,7.,Steel},{7.,4.,Steel},{11.,4.,Iron},{11.,0.,Iron}});
    Bar(M,{V(121,57,36),V(117,47,86)},2.2,Steel,8);
    Coil(M,V(120.7,56.2,40),V(117.6,48.4,79),5.,4.,.95,Car.Accent,36);
    // One arm tapers away inside the bumper, which hangs on it. The other props the
    // guard up from the sleeve.
    Strut(M,{V(146,22,39),V(187.4,20,45.4)},2.6,Iron,6,.75,1);
    Strut(M,{V(170,60,56),V(172,71,78)},1.3,Iron,5,1.,2);
    Part.Pour(M);
    Reflect(M,Right);

    // The bumper smiles. It is one round tube whose rings stand closest where it turns
    // the most, and each end runs into a soft sleeve with a domed tip.
    constexpr FKnot Smile[]={{169,-62,57},{180,-46,49},{187,-24,45.5},{189,0,45},{187,24,45.5},{180,46,49},{169,62,57}};
    FRun Grin;
    for(double T:{.42,.85,1.1,1.45,1.85,2.45,3.,3.55,4.15,4.55,4.9,5.15,5.58})Grin.Add(Trace(Smile,T));
    Tube(M,Grin,[](int){return 2.8;},V(1,0,0),10,Iron);
    for(double End:{0.,6.})
    {
        const V Tip=Trace(Smile,End);
        Spin(M,Tip,Trace(Smile,End>0.?5.5:.5)-Tip,{{0.,0.,1,Car.Accent},{.5,2.5,10,Car.Accent},{2.3,3.7,10,Car.Accent},
            {8.3,3.7,10,Car.Accent},{9.6,2.4,10,Car.Accent}});
    }
    // A hoop above it carries the badge and guards the winch. Each leg swells toward
    // the weld it stands on.
    FRun Hoop=Bent({V(186,-29,46),V(187,-27,76),V(187,27,76),V(186,29,46)},13.,5,true);
    const V Rise=(Hoop[1]-Hoop[0]).GetSafeNormal()*2.4;
    Hoop.Insert(Hoop[0]+Rise,1);
    Hoop.Insert(Hoop.Last()+V(Rise.X,-Rise.Y,Rise.Z),Hoop.Num()-1);
    Tube(M,Hoop,[&](int J)
    {
        const int Near=FMath::Min(J,Hoop.Num()-1-J);
        return Near==0?2.3:Near==1?3.2:2.6;
    },V(1,0,0),8,Car.Accent);
    Strut(M,{V(186.7,-27.8,62),V(186.7,27.8,62)},1.6,Iron,6);
    M.Box(V(163,0,39),V(23.5,17,.9),Steel,FRotator(7.4,0,0).Quaternion());

    // The winch. Its rope is latched to the crossbar by a red ring, beside the
    // plate and inside the drum's flange.
    FShell Gear;
    const FPaint Rope=Tone(Car.Welt,.92),Red(0xe03c30,.38f,.06f);
    Gear.Turn(V(175,-27,53),V(0,1,0),8,{{0.,0.,Iron},{0.,5.4,Iron},{8.6,6.2,Iron},{9.4,9.,Steel},{11.,9.,Steel},
        {11.2,5.6,Rope},{15.,6.9,Rope},{19.,5.6,Rope},{23.,6.9,Rope},{27.,5.6,Rope},{31.,6.9,Rope},{35.,5.6,Rope},{39.,6.9,Rope},
        {42.8,5.6,Steel},{43.,9.,Steel},{44.6,9.,Car.Accent},{45.4,7.2,Car.Accent},{52.,7.,Car.Accent},{54.,4.6,Iron},{54.,0.,Iron}});
    M.Box(V(175,0,43.4),V(9.5,23,1.2),Iron);
    Bar(M,{V(180.6,11.4,56.2),V(183.4,13,58.8)},.7,Rope,3);
    FRun Latch;
    for(int K=0;K<10;++K)
    {
        const V2 Turn=Polar(36.*K,3.7);
        Latch.Add(V(186.7+Turn.X,13.4,60.4+Turn.Y));
    }
    Bar(M,Latch,.9,Red,4,true);
    Gear.Pour(M);

    // The round race plate. The ring and field of its roundel are turned with it.
    const int FirstLetter=M.P.Num();
    Spin(M,V(188.4,0,62),V(1,0,0),{{0.,0.,1,Iron},{0.,10.,20,Brass},{1.5,10.,20,Car.Ink},{1.5,8.1,20,Car.Field},{1.5,0.,1,Car.Field}});
    const FEasel Plate{V(189.9,0,62),V(0,-1,0),V(0,0,1)};
    const auto Badge=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Stamp(M,Plate,Shape,Dye,Lift);};
    Emblem(Livery,Car,FSign{Badge,V2(0,0),7.35,.15});
    if(Widen>1.)for(int J=FirstLetter;J<M.P.Num();++J)
    {
        M.P[J].Y/=Widen;
        M.N[J].Y*=Widen;
        M.N[J].Normalize();
    }

    // A brass wave breaks off the end of the nose. It swells out of the paint, and
    // the curl turns by much the same at every ring until it closes on a round tip.
    constexpr FKnot Wave[]={{150,0,93.5},{157,0,88.5},{163,0,84},{169,0,84},{174,0,88},{175.5,0,94},{172,0,99},{166.5,0,99.5},
        {163.5,0,96},{165,0,92.5},{168.5,0,92.5}};
    constexpr double Stops[]={.3,1.3,2.1,2.75,3.4,4.05,4.65,5.15,5.7,6.2,6.75,7.15,7.65,8.05,8.4,8.8,9.15,9.65,9.88};
    constexpr int Final=UE_ARRAY_COUNT(Stops);
    FRun Curl={V(149.4,0,93.1)};
    for(double T:Stops)Curl.Add(Trace(Wave,T));
    Curl.Add(Trace(Wave,10.));
    Tube(M,Curl,[&](int J)
    {
        if(J==0 || J>Final)return 0.;
        return (2.1-.105*Stops[J-1])*(J==1?.75:J==Final?.65:1.);
    },V(0,1,0),8,Gilt);
}

static void Rear(FReefMesh& M,const FLivery& Car)
{
    const FPaint Cast=Tone(Steel,.55);
    FShell Part;
    const FMark Right=Here(M);
    // Trailing arm, link, half shaft and coil-over, all inside the tyre. The arm
    // starts in the tub, the link in a rail and the shaft in the engine.
    Strut(M,{V(-74,47,37),V(-122,69,40)},2.6,Iron,5,1.,2);
    Strut(M,{V(-146,46.3,38),V(-122,69,36)},1.7,Iron,5,1.,2);
    Strut(M,{V(-122,14,47.3),V(-122,70,40)},2.,Steel,6);
    Part.Turn(V(-122,14.4,47.2),V(0,.992,-.128),8,{{0.,6.2,Rubber},{4.,4.,Rubber},{6.,5.2,Rubber},{9.,3.2,Rubber},{11.,4.,Rubber},{13.,1.8,Rubber}});
    Part.Turn(V(-122,68,40),V(0,1,0),8,{{0.,0.,Iron},{0.,7.,Iron},{7.,7.,Steel},{7.,4.,Steel},{11.,4.,Iron},{11.,0.,Iron}});
    Bar(M,{V(-124,60,43),V(-112,50,90)},2.2,Steel,8);
    Coil(M,V(-123,59.2,47),V(-114,51.6,82),5.,4.,.95,Car.Accent,36);

    // A flat twin hangs out in the open air behind the tub. Each barrel has three broad
    // fins, bright at the rim and dark in the grooves, where half as many sides will do.
    // A steel flange carries the head, and a bevelled cover in the accent colour shuts it.
    const FPaint Groove=Tone(Cast,.45),Soot=Tone(Under,.3);
    const V Barrel(-138,13,51),Outward(0,1,0);
    Spin(M,Barrel,Outward,{{1.4,6.9,6,Groove},{3.9,10.,12,Steel},{5.3,10.,12,Steel},{6.9,6.9,6,Groove},{8.4,10.,12,Steel},{9.8,10.,12,Steel},
        {11.4,6.9,6,Groove},{12.9,10.,12,Steel},{14.3,10.,12,Steel},{15.7,6.9,6,Groove},{17.,9.7,12,Steel},{18.4,9.7,12,Steel},{18.4,8.4,6,Groove}},
        FFinish{.7,true});
    Spin(M,Barrel,Outward,{{18.2,8.9,16,Tone(Car.Accent,.7)},{25.2,8.6,16,Tone(Car.Accent,1.1)},{27.9,5.9,16,Tone(Car.Accent,1.25)},
        {28.,0.,1,Tone(Car.Accent,.85)}},FFinish{.7,true});
    // A brass trumpet stands on each barrel. Its lip is rolled over, and its throat goes
    // down into the dark.
    Spin(M,V(-134,25,58),V(0,0,1),{{-2.8,2.4,6,Tone(Brass,.6)},{7.6,2.6,6,Brass},{11.7,4.85,12,Gilt},{12.2,4.5,12,Gilt},{12.15,3.9,12,Tone(Brass,.4)},
        {5.,1.9,6,Soot},{5.,0.,1,Soot}},FFinish{.3,true});

    // The pipes leave the heads through an iron nut, dip under the cross tube and curl up
    // inside the bumper. Each is one skin from the nut to the bottom of its bore. The brass
    // tip steps up round the end of the pipe like a clamp, and its lip is rolled over.
    constexpr FKnot Bend[]={{-140,30,43},{-148,33,34},{-162,32,33},{-174,34,45},{-181,37,62}};
    const V Mouth=V(-7,3,17).GetSafeNormal();
    // A stop counts knots along the bend. Past the last one it counts centimetres straight
    // on, and before the first it runs in to the middle of the barrel.
    const auto Route=[&](double At)
    {
        if(At<0.)return FMath::Lerp(Trace(Bend,0.),V(-138.4,29.6,50),-At);
        return At>4.?Trace(Bend,4.)+Mouth*(At-4.):Trace(Bend,At);
    };
    constexpr double Stops[]={-1,.36,.36,1,1.5,1.8,2.1,2.4,2.8,3.4,3.85,3.85,9.9,10.3,10.1,3.7,3.7};
    FProfile Pipe={{0.,3.7,6,Iron},{0.,3.7,6,Iron},{0.,2.6,6,Tone(Steel,.42)},{0.,2.6,6,Tone(Steel,.62)},{0.,2.6,6,Tone(Steel,.85)},{0.,2.6,6,Steel},
        {0.,2.6,6,Steel},{0.,2.6,6,Steel},{0.,2.6,6,Steel},{0.,2.6,6,Steel},{0.,2.6,6,Tone(Steel,.5)},{0.,3.35,12,Brass},{0.,4.8,12,Gilt},{0.,4.35,12,Gilt},
        {0.,3.8,12,Tone(Brass,.4)},{0.,2.2,6,Soot},{0.,0.,1,Soot}};
    constexpr int Bottom=UE_ARRAY_COUNT(Stops)-1;
    check(Pipe.Num()==Bottom+1);
    for(int J=1;J<=Bottom;++J)
        Pipe[J].Along=Pipe[J-1].Along+(Route(Stops[J])-Route(Stops[J-1])).Size()*(Stops[J]<Stops[J-1]?-1.:1.);
    Sweep(M,Pipe,[&](int Ring)
    {
        const V Way=(Route(Stops[Ring]+.05)-Route(Stops[Ring]-.05)).GetSafeNormal();
        return FChuck{Route(Stops[Ring]),Way,(Outward-Way*Way.Y).GetSafeNormal()};
    },[&](int Band,int){return Pipe[Band].Dye;},FFinish{.3,true});

    // Tail lamps are sunk in the crest of the back guards, ruby then amber.
    Beacon(M,V(-152,79,94),V(-1,0,-.05),6.3,15.,18,Car.Guard,Ruby,Tone(Ruby,1.5),true);
    Beacon(M,V(-154,92.5,92.8),V(-1,0,-.1),3.7,11.,14,Car.Guard,Amber,Tone(Amber,1.4),true);
    Part.Pour(M);
    Reflect(M,Right);

    FShell Core;
    Core.Block(V(-134,0,50),V(24,15,13),2.6,Cast,Tone(Cast,1.35));
    // A bevelled cover lies on top of the casting, with a brass oil filler behind it.
    Keycap(Core,V(-131,0,63),V(0,0,1),V(1,0,0),V2(9.5,15),-.6,1.8,1.3,Tone(Steel,.92));
    Spin(M,V(-151.5,-7.5,63),V(0,0,1),{{-.3,2.9,8,Brass},{1.1,2.9,8,Gilt},{1.9,2.,8,Gilt},{2.1,0.,1,Brass}},FFinish{.5});
    // The crank pulley has a raised rim round a sunken web, and a nut in the middle. The
    // generator is half let into the casting, and its own pulley stands out behind.
    Spin(M,V(-158,0,47),V(-1,0,0),{{0.,7.2,12,Iron},{3.2,7.2,12,Tone(Car.Accent,1.2)},{3.7,6.5,12,Tone(Car.Accent,.6)},{2.5,5.2,12,Car.Accent},
        {2.5,2.8,6,Steel},{4.4,2.4,6,Steel},{4.6,0.,1,Steel}});
    // Round the cast end cap onto the generator sleeve. The pulley
    // retains a square lip and a six-sided fastener on the belt side.
    Spin(M,V(-154,11,61),V(-1,0,0),{{-6.,0.,1,Cast},{-5.7,4.52,18,Cast},{-5.38,5.18,18,Cast},{-4.91,5.52,18,Cast},
        {-4.4,5.6,18,Cast},{1.8,5.6,18,Steel},{3.2,4.2,18,Iron},{7.,4.3,18,Steel},
        {7.,1.9,6,Steel},{8.,0.,1,Steel}});
    // The belt lies round both pulleys and runs straight from one to the other.
    FRun Belt;
    const V Crank(-159.6,0,47),Idler(-159.6,11,61);
    const V Rise=(Idler-Crank).GetSafeNormal(),Across=V(1,0,0)^Rise;
    for(int J=0;J<12;++J)
    {
        const bool Small=J<5;
        const V2 Turn=Polar(Small?40.5*(J-2):81.+33.*(J-5),Small?4.7:7.5);
        Belt.Add((Small?Idler:Crank)+Rise*Turn.X+Across*Turn.Y);
    }
    Core.Strap(Belt,V(1,0,0),1.,.7,Rubber,true);
    Core.Pour(M);

    // Chassis rails run back from the tub, pass under the half shafts and wrap round as
    // the bumper. That is one round tube like the one in front, and its rings stand
    // closest at the two corners.
    constexpr FKnot Rails[]={{-97,-39,38},{-150,-47,38},{-176,-50,47},{-187,-38,52},{-189,0,53},{-187,38,52},{-176,50,47},{-150,47,38},{-97,39,38}};
    FRun Wrap;
    for(double T:{0.,1.,1.5,1.95,2.2,2.38,2.54,2.7,2.9,3.4,4.,4.6,5.1,5.3,5.46,5.62,5.8,6.05,6.5,7.,8.})Wrap.Add(Trace(Rails,T));
    Tube(M,Wrap,[](int){return 2.8;},V(0,0,1),10,Iron);
    Strut(M,{V(-150,-47,38),V(-150,47,38)},2.,Iron,5);
    // The hoop on it matches the one in front too. Its legs swell toward their welds and
    // end in the middle of the bumper.
    FRun Hoop=Bent({V(-188.7,-22,53),V(-186,-17,71),V(-186,17,71),V(-188.7,22,53)},9.,5,true);
    const V Weld=(Hoop[1]-Hoop[0]).GetSafeNormal()*3.2;
    Hoop.Insert(Hoop[0]+Weld,1);
    Hoop.Insert(Hoop.Last()+V(Weld.X,-Weld.Y,Weld.Z),Hoop.Num()-1);
    Tube(M,Hoop,[&](int J)
    {
        const int Near=FMath::Min(J,Hoop.Num()-1-J);
        return Near==0?2.1:Near==1?3.:2.2;
    },V(-1,0,0),8,Car.Accent);
    FRun Tow;
    for(int K=0;K<12;++K)
    {
        const V2 Turn=Polar(30.*K,3.7);
        Tow.Add(V(-187.6+Turn.X,30,50.4+Turn.Y));
    }
    Bar(M,Tow,.95,FPaint(0xe03c30,.38f,.06f),5,true);
}

// A point on a wheel lying across Y. The angle runs from the top toward the
// nose, which is the way it rolls.
static V Round(double Degrees,double Y,double Radius)
{
    const V2 Turn=Polar(Degrees,Radius);
    return V(Turn.Y,Y,Turn.X);
}

// A fat dune tyre, outside toward +Y. Two staggered rows of lugs sweep back
// from the middle, so the point of the tread meets the ground first. Sides
// counts the wall that shows, in fours. The flank facing the car has half.
static void Tyre(FReefMesh& M,const FLivery& Car,int Sides,int Lugs,bool Covered=false)
{
    check(Sides%4==0);
    const int From=M.P.Num(),Half=Sides/2;
    // The wall that shows rolls over the shoulder and bellies out to the bead.
    // The one that faces the car is plainer, and so is the crown under the lugs.
    FProfile Wall={{-12.6,23.2,Half,Rubber},{-15.,29.,Half,Rubber},{-14.5,34.,Half,Rubber},{-11.8,37.2,Half,Under},{11.4,37.2,Half,Rubber},
        {13.3,36.2,Half,Rubber},{14.5,34.2,Sides,Rubber},{14.9,31.8,Sides,Car.Second},{15.,29.9,Sides,Rubber},{14.4,26.2,Sides,Rubber},{12.6,23.2,Sides,Rubber}};
    // The spare's back cap meets the sidewall at a shallow angle. Turn
    // them together so that even the first ring shares a single normal.
    if(Covered)Wall.Insert(FRing{-11.,0.,1,Under},0);
    Spin(M,V(0,0,0),V(0,1,0),Wall,[&](int Band,int K)->FPaint
    {
        // A painted ring with odd blocks in it shows the wheel turning.
        return Band==(Covered?8:7) && K%(Sides/4)<2?Car.Accent:Wall[Band].Dye;
    });

    const int FirstLug=M.P.Num();
    const FPaint Flank=Mix(Rubber,Car.Dust,.1);
    // Four stops from the middle of the tread out over the shoulder. Each has its
    // place on the axle, its height, half its share of the pitch, and how far the
    // edge of the lug is rolled down there, along the axle and in toward it.
    constexpr double Stops[][5]={{1.2,40,.23,0,.55},{11.5,39.6,.27,.2,.54},{13.9,37.8,.265,.47,.33},{14.95,34.4,.25,0,0}};
    // In degrees, how broad that roll is and how much wider a lug stands at its foot.
    constexpr double Roll=1.1,Splay=1.2;
    const double Pitch=360./Lugs;
    FShell Shell;
    for(int J=0;J<2*Lugs;++J)
    {
        const double Side=J%2?1.:-1.,Lead=Pitch*(.5*J+.2),Trail=Pitch*(.5*J-.2);
        const auto Crest=[&](int Stop,double Edge)
        {
            const double* At=Stops[Stop];
            return Round((Stop?Trail:Lead)+Edge*(At[2]*Pitch-(Stop<3?Roll:0.)),At[0]*Side,At[1]);
        };
        const auto Brink=[&](int Stop,double Edge)
        {
            const double* At=Stops[Stop];
            return Round((Stop?Trail:Lead)+Edge*(At[2]*Pitch),(At[0]-At[3])*Side,At[1]-At[4]);
        };
        // The feet end out of sight in the carcass, and so does the heel that
        // closes a lug where it runs out on the wall.
        const auto Foot=[&](int Stop,double Edge)
        {
            return Round((Stop?Trail:Lead)+Edge*(Stops[Stop][2]*Pitch+Splay),(Stop?11.5:.7)*Side,36.4);
        };
        const auto Heel=[&](double Edge){return Round(Trail+Edge*(.24*Pitch),14.2*Side,34.1);};
        const V Heart=Round(.5*Pitch*J,6.4*Side,36.),Shoulder=Round(Trail,11.5*Side,35.5);
        Shell.Skin(Heart,Crest(0,-1.),Crest(0,1.),Brink(0,1.),Brink(0,-1.),Flank);
        Shell.Skin(Heart,Brink(0,-1.),Brink(0,1.),Foot(0,1.),Foot(0,-1.),Flank);
        int Last=0;
        for(int Stop:{1,2,3})
        {
            // Lugs on the outside turn down over the shoulder in two easy steps,
            // and those facing the car in one.
            if(Stop==2 && Side<0.)continue;
            const bool Closed=Stop==3 && Side>0.;
            const V Core=Stop==1?Heart:Shoulder;
            Shell.Skin(Core,Crest(Last,-1.),Crest(Last,1.),Crest(Stop,1.),Crest(Stop,-1.),Flank);
            for(double Edge:{-1.,1.})
            {
                Shell.Skin(Core,Crest(Last,Edge),Crest(Stop,Edge),Brink(Stop,Edge),Brink(Last,Edge),Flank);
                Shell.Skin(Core,Brink(Last,Edge),Brink(Stop,Edge),Closed?Heel(Edge):Foot(1,Edge),Foot(Stop==1?0:1,Edge),Flank);
            }
            if(Closed)Shell.Skin(Core,Crest(3,-1.),Crest(3,1.),Heel(1.),Heel(-1.),Flank);
            Last=Stop;
        }
    }
    // Looser than usual, because a lug twists as it sweeps and its rolled edges
    // still have to shade round. The ends stay crisp.
    Shell.Pour(M,.55);
    // Rubber keeps its own dark, in the grooves at the foot of the lugs and where
    // both beads tuck in behind the rim.
    for(int K=From;K<M.P.Num();++K)
    {
        const double Radius=V2(M.P[K].X,M.P[K].Z).Size();
        if(K>=FirstLug)
        {
            // Dust gathers toward the face that touches the ground. The
            // colour now follows the continuous roll over each shoulder.
            const double Deposit=.1+.24*FMath::SmoothStep(36.6,40.,Radius);
            M.Colors[K]=Mix(Rubber,Car.Dust,Deposit).Color;
        }
        if(Radius<24. || (Radius<36.8 && FMath::Abs(M.P[K].Y)<12.))M.Colors[K]=Under.Color;
    }
}

// The rim: deep dish and five cast spokes outside, a hollow for the hub inside.
static void Rim(FReefMesh& M,const FLivery& Car,int Sides)
{
    const V Middle(0,0,0),Axle(0,1,0);
    const int From=M.P.Num();
    // The wheel wears the colours of the body under a harder glaze.
    const auto Glazed=[](FPaint Dye){Dye.Rough*=.7f;return Dye;};
    const FPaint Bright=Glazed(Car.Accent),Deep=Glazed(Car.Deep),Cap=Glazed(Car.Second);
    // The side that faces the car ends in a plainer roll.
    Spin(M,Middle,Axle,{{-4.,0.,1,Iron},{-4.,20.4,32,Iron},{-12.9,21.2,32,Brass},{-13.45,22.55,32,Brass},{-12.95,23.95,32,Brass}});
    // The lip is rolled over to the bead, with as many sides as the tyre, and
    // falls away into the dish.
    Spin(M,Middle,Axle,{{12.9,24.05,Sides,Brass},{13.75,23.8,Sides,Gilt},{14.2,23.1,Sides,Gilt},{14.1,22.3,Sides,Gilt},{13.5,21.7,Sides,Deep},
        {1.,19.4,Sides,Under},{1.,0.,1,Under}});
    // The brake disc shows behind the spokes.
    Spin(M,Middle,Axle,{{1.,16.3,32,Steel},{2.8,15.8,32,Steel},{2.8,0.,1,Steel}});
    // A collar stands off the spokes, and the cap is pressed into it.
    Spin(M,Middle,Axle,{{8.8,6.55,24,Brass},{10.3,6.45,24,Gilt},{11.1,5.95,24,Gilt},{11.4,5.1,24,Gilt},{11.25,4.5,24,Cap},{12.2,3.9,24,Cap},
        {12.95,2.3,24,Cap},{13.2,0.,1,Cap}});

    // Five spokes cast in one piece. A station gives the crest of a spoke and
    // then its edge: degrees off its middle, radius and height. The first lies on
    // the web it shares with the next spoke, and the last runs a little into the
    // barrel, so no light shows between.
    constexpr double Stations[][6]={{36,5.4,9.9,36,7.7,8.3},{0,6.2,9.9,26.3,8.36,8.3},{0,9.4,10.1,20.1,9.9,8.2},
        {0,17.2,10.8,13.6,17.7,8.6},{0,19.4,11.1,14.6,19.6,8.9},{0,21.8,11.4,18.9,21.45,9.3}};
    // A nut from its flats over the chamfer to the crown: height, then radius.
    constexpr double Nut[][2]={{.6,1.25},{1.7,1.25},{2.,.78},{2.08,0.}};
    FShell Cast,Studs;
    for(int J=0;J<5;++J)
    {
        const double Turn=72.*J;
        for(double Side:{-1.,1.})
            Cast.Sheet(5,3,{Axle,true},[&](int Row,int K)->V
            {
                const double* At=Stations[Row];
                const V Crest=Round(Turn+Side*At[0],At[2],At[1]),Edge=Round(Turn+Side*At[3],At[5],At[4]);
                const V In=V(Crest.X-Edge.X,0,Crest.Z-Edge.Z).GetSafeNormal();
                if(K==0)return Crest;
                // The edge is rolled over, and the wall under it flares a little.
                // It stops short of the disc, which shows through behind it.
                if(K==1)return Edge+In+Axle*(.55*(Crest.Y-Edge.Y));
                return K==2?Edge:V(Edge.X,4.2,Edge.Z)-In*.3;
            },[&](int,int)->FPaint{return Bright;});
        // A flanged nut on every spoke, with one corner toward the rim.
        const V Out=Round(Turn,0,1),Across=Round(Turn+90.,0,1),Boss=Out*8.8+Axle*9.3;
        Studs.Turn(Boss,Axle,8,{{0.,1.9,Brass},{1.15,1.05,Brass}});
        Studs.Sheet(3,6,{Boss+Axle},[&](int Row,int K)
        {
            const V2 Corner=Polar(60.*(K%6),Nut[Row][1]);
            return Boss+Axle*Nut[Row][0]+Out*Corner.X+Across*Corner.Y;
        },[](int Row,int)->FPaint{return Row<2?Gilt:Brass;});
    }
    // The casting is soft all over. On a nut only the chamfer shades round.
    Cast.Pour(M,.5);
    Studs.Pour(M);
    // The dish shades itself toward the floor. Glowing trim is left alone.
    for(int K=From;K<M.P.Num();++K)
    {
        C& Coat=M.Colors[K];
        const float Glow=Coat.A;
        if(Glow>.12f)continue;
        Coat*=float(FMath::Lerp(.55,1.,FMath::SmoothStep(1.,11.,FMath::Abs(M.P[K].Y))));
        Coat.A=Glow;
    }
}

// The spare leans on the tail with its painted cover to the car behind.
static void Spare(FReefMesh& M,int Livery,const FLivery& Car)
{
    FReefMesh Part;
    Tyre(Part,Car,40,11,true);
    const V Hub(-138,0,102),Up(.5,0,.866),Out(-.866,0,.5);
    Fit(M,Part,FRotationMatrix::MakeFromXZ(V(0,1,0),Up).ToQuat(),Hub,V(.825,.7,.825));
    // The cover is a dome in a rolled brass rim. It faces the driver when the car climbs,
    // and is full enough for the light to travel over it then. The ring and field of the
    // roundel are turned with it.
    const auto Dome=[](double Radius){return FMath::Sqrt(51.9*51.9-Radius*Radius)-37.3;};
    Spin(M,Hub,Out,{{9.5,21.15,40,Brass},{10.75,21.,40,Gilt},{11.4,20.4,40,Gilt},{11.45,19.6,40,Gilt},{Dome(19.),19.,40,Car.Body},
        {Dome(15.6),15.6,40,Car.Ink},{Dome(13.6),13.6,40,Car.Field},{Dome(7.),7.,20,Car.Field},{Dome(0.),0.,1,Car.Field}});
    // The badge goes on a coarse copy of the field, which cuts it into fewer
    // pieces. Its lift clears the true curve.
    FShell Canvas;
    Canvas.Turn(Hub,Out,12,{{Dome(13.6),13.6,Car.Field},{Dome(7.),7.,Car.Field},{Dome(0.),0.,Car.Field}});
    FReefMesh Scratch;
    Canvas.Pour(Scratch);
    const FEasel Cover{Hub,V(0,1,0),Up};
    const auto Badge=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Canvas.Print(M,Cover,Shape,Dye,Lift);};
    Emblem(Livery,Car,FSign{Badge,V2(0,0),12.3,.24});
    // A post off the tail deck and two legs off the engine carry it. Both ends of the
    // post are out of sight.
    Strut(M,{V(-136,0,96),V(-107,0,97)},3.2,Iron,6);
    for(double Side:{-1.,1.})Bar(M,{V(-142,13.*Side,82),V(-121,14.*Side,60)},1.6,Iron,5);
}

// The back, from the cushion up. Each station has its height, the face of the pad, the
// painted shell behind, its width as a share, how full the bolsters and the pleats are,
// how deep the edge lies between face and paint, and how far a row droops at its ends.
struct FStave{double Z,Face,Paint,Wide,Bolster,Pleat,Edge,Droop;};
constexpr FStave Staves[]={
    {79,-25.4,-36,.96,1,1,.4,0},{92,-28.6,-40,1.02,1.2,1,.447,0},{104,-31.7,-43.5,1.02,1,1,.36,0},{115,-34.6,-46,.96,.6,1,.3,.1},
    {124,-37,-47,.82,.2,1,.3,.5},{129,-40.5,-46,.66,0,.6,.34,1.4},{130.6,-43.4,-43.4,.58,0,0,.4,2}};

// NightSeatFit measures every driver against two planes, a cushion at Z 82 and a back
// that leans away from X -26.2. So the crests of the rolls have to stay where they are,
// and only the hollows between them can be filled out.
static void Seat(FReefMesh& M,FReefMesh& Backrest,const FLivery& Car)
{
    // Columns run across the front from its left edge to its right one.
    using namespace NightSeatPan;
    // The cloth between a column and the next. The middle roll wears the second colour.
    const auto Stitch=[&](int K)->FPaint
    {
        const int Place=FMath::Max(FMath::Abs(K-Edge),FMath::Abs(K+1-Edge));
        return Place>Ridge?Car.Welt:Place<3?Car.Second:Car.Cloth;
    };

    FShell Shell;
    Shell.Quilt(Rows,Cols,V(-8,0,40),[&](int Row,int K)
    {
        if(K>0 && K<Cols)return Pan(Row,K-1-Edge);
        // Both sides hang down to the foot, and begin behind the round of the corner.
        const V Toe=Pan(0,K?Edge:-Edge),Brim=Pan(Row,K?Edge:-Edge);
        return V(FMath::Min(Toe.X,Brim.X),Toe.Y,Toe.Z);
    },[&](int,int K)->FPaint{return K==0 || K==Cols-1?Car.Cloth:Stitch(K-1);},[&](int Row,int K)
    {
        return K>0 && K<Cols?Courses[Row][6]*Pleats[FMath::Abs(K-1-Edge)].Tone:.6;
    });
    // An open harness lies ready on the cushion. It comes out of the bight under the back.
    for(double Side:{-1.,1.})
        Shell.Strap({V(-26.4,8.1*Side,83.3),V(-22.5,7.*Side,82.5),V(-13.,4.2*Side,82.05)},V(0,1,0),2.3,.7,Car.Accent);
    // The buckle's sides reach down past the pleats, so no gap shows under it.
    Keycap(Shell,V(-11.5,0,82.7),V(0,0,1),V(1,0,0),V2(5.4,2.6),-3.2,.9,.5,Gilt);
    Shell.Pour(M,.7);

    // The back closes round behind into a painted shell, a broad arch from one edge to the
    // other. Its crown is round too. There the pleats are gathered in to the few points
    // where the arch ends, so pad and shell are one skin along the top.
    constexpr double Climb[]={0,1,2,3,4,5,5.5,6};
    constexpr double Gather[]={0,3.5,3.5,3.5,10.5,10.5,10.5,10.5,17.5,17.5,17.5,17.5,21,21,21,21,25,25};
    constexpr double Turns[]={0,20,42,62,78,90},Crown[]={25,21,17.5,10.5,3.5,0};
    static_assert(UE_ARRAY_COUNT(Gather)==UE_ARRAY_COUNT(Pleats) && UE_ARRAY_COUNT(Turns)==UE_ARRAY_COUNT(Crown));
    constexpr int Tiers=UE_ARRAY_COUNT(Climb)-1,Arc=2*(UE_ARRAY_COUNT(Turns)-1),Loop=PleatSpan+Arc;
    FShell Upper;
    Upper.Quilt(Tiers,Loop,V(-38,0,104),[&](int Row,int K)
    {
        const auto Of=[&](double FStave::*Which){return Between(Staves,Which,Climb[Row]);};
        const double Face=Of(&FStave::Face),Paint=Of(&FStave::Paint),Pleat=Of(&FStave::Pleat),Brink=Of(&FStave::Edge)*(Paint-Face);
        const int Post=K%Loop;
        double X=Face,Y=0.;
        if(Post<=PleatSpan)
        {
            const int Place=FMath::Abs(Post-Edge);
            Y=(Post<Edge?-1.:1.)*(Row==Tiers?Gather[Place]:Pleats[Place].Y);
            X+=Plump(Place,Pleat,1.7*FMath::Max(0.,Of(&FStave::Bolster)),Brink);
        }
        else
        {
            const int Step=Post-PleatSpan,Place=FMath::Min(Step,Arc-Step);
            const V2 Turn=Polar(Turns[Place],1.);
            Y=(2*Step>Arc?-1.:1.)*(Row==Tiers?Crown[Place]:25.*FMath::Pow(FMath::Max(0.,Turn.X),.8));
            X+=Brink+(Paint-2.1*Pleat-Face-Brink)*FMath::Pow(Turn.Y,.8);
        }
        return V(X,Y*Of(&FStave::Wide),Of(&FStave::Z)-Of(&FStave::Droop)*FMath::Square(Y/25.));
    },[&](int,int K)->FPaint{return K<PleatSpan?Stitch(K):Car.Body;},[&](int Row,int K)
    {
        // It is dark in the bight, and the stitching fades out with the pleats.
        constexpr double Dusk[]={.5,.92,1,1.02,1.04,1.04,1.02,1};
        const int Post=K%Loop;
        if(Post>PleatSpan)return Dusk[Row]*FMath::Lerp(.86,1.05,sin(UE_DOUBLE_PI*(Post-PleatSpan)/Arc));
        return Dusk[Row]*FMath::Lerp(1.,Pleats[FMath::Abs(Post-Edge)].Tone,Between(Staves,&FStave::Pleat,Climb[Row]));
    });
    // The rest of the harness comes over the pad and lies close to it.
    for(double Side:{-1.,1.})
        Upper.Strap({V(-37.8,8.6*Side,119.4),V(-34.9,8.6*Side,117.9),V(-33.2,8.6*Side,115.2),V(-27.05,8.1*Side,92),V(-24.9,8.*Side,83.2)},V(0,1,0),2.3,.7,Car.Accent);
    Upper.Pour(Backrest,.7);
    M.Box(V(-10,0,53.5),V(20,20,13.5),Under);
}

static void Helm(FReefMesh& M,const FLivery& Car)
{
    // The wheel faces the driver. Both hands fall at its widest points.
    const V Hub=NightCabin::Hub,Out=NightCabin::Column,Up=V(0,1,0)^Out;
    const auto On=[&](V2 Spot){return Hub+Up*Spot.X+V(0,Spot.Y,0);};
    constexpr int Sides=10;
    const FPaint Cloth=Tone(Car.Cloth,.7);
    // The hoop is drawn only where it is bare, and stops just inside its wraps.
    for(double Side:{-1.,1.})
    {
        FRun Arc;
        for(int K=0;K<7;++K)Arc.Add(On(Polar(Side*FMath::Lerp(8.,64.4,K/6.),23.)));
        Hose(M,Arc,Out,1.8,Sides,Cloth);
    }
    // It is cut flat over the knees, with an easy bend at either end.
    FRun Flat;
    for(int K=0;K<12;++K)
    {
        const int Step=FMath::Min(K,11-K);
        V2 Spot=Step<1?Polar(115.6,23.):V2(-10.,13.124)+Polar(FMath::Lerp(127.3,180.,(Step-1)*.25),6.5);
        if(K>5)Spot.Y=-Spot.Y;
        Flat.Add(On(Spot));
    }
    Hose(M,Flat,Out,1.8,Sides,Cloth);
    // The leather keeps to the three pieces the hands are tested against. Easing
    // its two elbows moves it by less than two millimetres. A piped seam runs down
    // the middle of one face of the tube, toward the driver and the boss. Its crest
    // stays under the full radius of the leather, so it is never in a finger's way.
    FPaint Hide=Car.Accent;
    Hide.Rough=.5f;
    const double Lean=1.5*Tau/Sides,Face=NightCabin::Leather*cos(.5*Tau/Sides);
    FShell Trim;
    for(int Hand:{0,1})
    {
        FRun Grip;
        for(int K=0;K<4;++K)Grip.Add(Hub+NightCabin::Wrap(Hand,K));
        FRun Path=Bent(Grip,2.2,2);
        Hose(M,Path,Out,NightCabin::Leather,Sides,Hide,.6);
        // The seam stops where the hems begin to roll over.
        const int Last=Path.Num()-1;
        Path[0]+=(Path[1]-Path[0]).GetSafeNormal()*.4;
        Path[Last]+=(Path[Last-1]-Path[Last]).GetSafeNormal()*.4;
        const auto Cord=[&](int Row,int K)
        {
            const V Back=(Path[Row]-Path[FMath::Max(Row-1,0)]).GetSafeNormal(),Ahead=(Path[FMath::Min(Row+1,Last)]-Path[Row]).GetSafeNormal();
            const V Along=(Back+Ahead).GetSafeNormal(),Rise=Out*cos(Lean)+(Along^Out)*(Hand?sin(Lean):-sin(Lean));
            // Both edges have sunk in, and the crest slopes down to them at either end.
            const double Short=K!=1?0.:Row==0?.5:Row==Last?-.5:0.;
            return Path[Row]+Along*Short+Rise*(Face+(K==1?.08:-.03))+(Along^Rise)*(.24*(K-1));
        };
        Trim.Sheet(Last,2,{Out,true},Cord,[&](int,int)->FPaint{return Car.Welt;});
        for(int End:{0,Last})Trim.Skin(Path[End],Cord(End,0),Cord(End,2),Cord(End,1),Cord(End,1),Car.Welt);
    }
    Hose(M,{On(Polar(-9.,23.)),On(Polar(0.,23.)),On(Polar(9.,23.))},Out,2.3,Sides,Car.Welt,.6);

    // Three flat spokes, drawn in at the waist. They leave the boss level and rise to the
    // rim, with a low crown and rolled edges toward the driver. Most of the sweep lies near
    // the boss, clear of the fingers that curl round behind the rim. Both ends run out of
    // sight, into the boss and into the wraps, and the paint falls into shade there.
    const FPaint Edge=Tone(Steel,1.14),Shade=Tone(Steel,.8);
    for(double Turn:{-97.,97.,180.})
    {
        const V Way=On(Polar(Turn,1.))-Hub,Wide=Way^Out;
        const double Reach=Turn>100.?12.5:18.5;
        const auto Spine=[&](double T){return Hub+Way*(3.5+Reach*T)+Out*(4.*T*T*(2.-T)-4.);};
        const int First=Trim.Corners.Num();
        Trim.Sheet(4,7,{Spine(.5)},[&](int Row,int K)
        {
            // Its section, from one foot over the crown to the other: which side of the
            // middle, how far in from the edge, and how high.
            constexpr double Cuts[][3]={{1,0,-.5},{1,0,.08},{1,.3,.38},{0,0,.5},{-1,.3,.38},{-1,0,.08},{-1,0,-.5}};
            const double* At=Cuts[K%7];
            const double T=.25*Row,Half=1.72+FMath::Pow(FMath::Abs(2.*T-1.04),2.6);
            // The section stands square to the slope of the spine.
            const V Lift=(Out*Reach-Way*(4.*T*(4.-3.*T))).GetSafeNormal();
            return Spine(T)+Wide*(At[0]*(Half-At[1]))+Lift*At[2];
        },[&](int,int K)->FPaint{return K==1 || K==4?Edge:K==2 || K==3?Steel:Shade;});
        for(int J=First;J<Trim.Corners.Num();++J)
        {
            FShell::FCorner& Each=Trim.Corners[J];
            const double T=(((Each.At-Hub)|Way)-3.5)/Reach;
            Each.Dye=Tone(Each.Dye,1.-.45*FMath::Cube(FMath::Abs(2.*T-1.)));
        }
    }
    Trim.Pour(M,.6);
    // The boss is a rolled bezel with the horn button pressed into it. The inside of
    // the bezel lies in shade, and the enamel brightens from the groove to the middle.
    Spin(M,Hub-Out*6.,Out,{{0.,0.,1,Iron},{0.,3.4,8,Iron},{1.3,5.5,24,Brass},{3.25,5.5,24,Gilt},{4.,5.1,24,Gilt},{4.3,4.35,24,Tone(Brass,.62)},
        {3.85,3.7,24,Tone(Car.Accent,.45)},{4.6,3.15,24,Car.Accent},{5.,0.,1,Tone(Car.Accent,1.2)}},FFinish{.5,false,6});
}
static void Cockpit(FReefMesh& M,const FLivery& Car)
{
    FShell Part;
    const V Hub=NightCabin::Hub,Out=NightCabin::Column,Face(-.966,0,.258);
    // The column comes up through a brass collar that lies flat on the dash, and flares
    // to meet the boss. It is round about its own axle, so the wheel turns on it freely.
    Spin(M,Hub-Out*45.,Out,{{8.,2.1,10,Iron},{33.,2.1,10,Iron},{39.5,3.,10,Iron}});
    Spin(M,Hub-Out*34.4,Face,{{-.3,3.9,10,Brass},{.9,3.3,10,Brass},{1.6,1.5,10,Brass}});

    // Two big dials and two small ones, lit from behind. Each bezel is turned to one slope
    // that runs on into the glass. The light bends over that join, as it does on the lamps,
    // so the flat face reads as a low dome.
    const FPaint Dial(0xfff1d6,.4f,0.f,.45f),Hand(0xe03c30,.4f,0.f,.45f);
    for(double Y:{-22.5,-11.5,11.5,22.5})
    {
        const bool Big=FMath::Abs(Y)<20.;
        const double R=Big?5.6:3.4,Z=Big?104.4:103.4;
        const int Sides=Big?18:14;
        const V At(68.+.267*(Z-96.5),Y,Z);
        Spin(M,At,Face,{{-.1,R,Sides,Gilt},{1.3,.84*R,Sides,Dial},{1.3,0.,1,Dial}},FFinish{.3});
        const FEasel Glass{At+Face*1.3,V(0,1,0),V(.258,0,.966)};
        for(int J=0;J<(Big?7:0);++J)
        {
            const V2 Way=Polar(-30.+40.*J,1.),Aside=V2(-Way.Y,Way.X)*.22;
            Stamp(M,Glass,{Way*3.4-Aside,Way*3.4+Aside,Way*4.4+Aside,Way*4.4-Aside},Car.Ink,.06);
        }
        const V2 Way=Polar(Y<0.?128.:62.,1.),Aside=V2(-Way.Y,Way.X)*.4;
        Stamp(M,Glass,{Way*-1.-Aside,Way*-1.+Aside,Way*(.74*R)+Aside*.3,Way*(.74*R)-Aside*.3},Hand,.12);
    }
    // Four switches, set square to the lean of the dash.
    for(double Y:{-31.,-28.,28.,31.})Keycap(Part,V(69.068,Y,100.5),Face,V(.258,0,.966),V2(.7,1.3),-.2,1.4,.35,Gilt);

    // The gear lever stands by the right hand. A gilt ring clamps its leather boot to the
    // floor, and the stick carries an enamel ball in a gilt cup, inlaid with the second
    // colour on top.
    const V Gate(27,31,40.5),Lever(-.05,0,1);
    Spin(M,Gate,Lever,{{-.6,6.3,10,Gilt},{1.9,5.4,10,Gilt}});
    Spin(M,Gate,Lever,{{1.3,5.3,10,Tone(Car.Cloth,.55)},{4.3,4.6,10,Car.Cloth},{8.8,1.3,10,Tone(Car.Cloth,1.15)}},FFinish{.7,true});
    Tube(M,{V(26.7,31,46.5),V(25.4,31,70),V(22,30,94)},[](int J){return 1.15-.15*J;},V(1,0,0),6,Steel);
    Spin(M,V(22,30,93.6),V(-.13,-.04,1),{{-.1,.95,10,Gilt},{1.9,2.7,10,Car.Accent},{3.6,2.85,10,Car.Accent},{5.2,1.45,10,Car.Second},
        {5.8,0.,1,Car.Second}},FFinish{.6});

    // The brake lever is by the left hand and pivots in an iron foot. Its rubber grip rolls
    // over at both ends, where it has worn a little lighter, and a gilt button closes it.
    const V Pivot(0,-31,42),Pull(7,0,10);
    const FPaint Worn=Tone(Rubber,1.5);
    Keycap(Part,V(.9,-31,40),V(0,0,1),V(1,0,0),V2(2.3,3.7),-.3,4.4,.9,Iron);
    Spin(M,Pivot,Pull,{{1.5,1.3,8,Steel},{23.7,1.,8,Steel}});
    Spin(M,Pivot,Pull,{{23.3,.95,8,Tone(Rubber,.7)},{24.,1.9,8,Worn},{35.,1.75,8,Worn},{35.9,.9,8,Rubber}},FFinish{.4,true});
    Spin(M,Pivot,Pull,{{35.9,.9,8,Gilt},{36.7,0.,1,Gilt}});

    // Teak duckboards for the boots, with their upper edges broken. The far ends are left
    // open, because the dash hides them.
    for(int J=0;J<5;++J)
    {
        const V Core(42,12.*(J-2),40);
        const FPaint& Wood=J%2?Teak:Plank;
        const auto Edge=[&](int Row,int K)
        {
            constexpr double Cuts[][2]={{-4.5,-.2},{-4.5,1.1},{-4.,1.6},{4.,1.6},{4.5,1.1},{4.5,-.2}};
            return Core+V(Row?25.:-25.,Cuts[K][0],Cuts[K][1]);
        };
        Part.Sheet(1,5,{Core},Edge,[&](int,int)->FPaint{return Wood;});
        Part.Skin(Core,Edge(0,0),Edge(0,1),Edge(0,4),Edge(0,5),Wood);
        Part.Skin(Core,Edge(0,1),Edge(0,2),Edge(0,3),Edge(0,4),Wood);
    }
    // Three pedals hang from the top of the bulkhead on flat arms. Each has a rubber tread
    // laid on a steel plate.
    const V Push(-.9135,0,.4067),Rise(.4067,0,.9135);
    for(double Y:{-11.,0.,12.})
    {
        const V Pad(77,Y,53);
        Keycap(Part,Pad,Push,Rise,V2(3.7,5.2),-.7,.7,.5,Steel);
        Stamp(M,FEasel{Pad+Push*.7,V(0,1,0),Rise},{V2(-2.7,-4.2),V2(2.7,-4.2),V2(2.7,4.2),V2(-2.7,4.2)},Rubber,.08);
        Part.Strap({Pad+Rise*1.5-Push*.2,V(94.6,Y,94.4)},V(0,1,0),.9,1.,Iron);
    }
    Part.Pour(M);
}

// One hoop stands behind the driver's head. Nothing else rises above the
// shoulders, so any player shows clearly from every side.
static void Rollover(FReefMesh& M,const FLivery& Car)
{
    // Its legs stay plain where they pass through the tail deck, because the frame can
    // slide down into it. The crossbar swells into the weld at either end, and the stays
    // run into the lips of the back guards.
    Strut(M,Bent({V(-62,-45,92),V(-70,-41,163),V(-70,41,163),V(-62,45,92)},24.,4,true),3.2,Car.Accent,8);
    Tube(M,{V(-65.2,-42.8,120),V(-65.2,-38.2,120),V(-65.2,38.2,120),V(-65.2,42.8,120)},[](int J){return J%3?2.2:2.8;},V(0,0,1),8,Car.Accent);
    const FMark Right=Here(M);
    const V Head(-68.4,40.3,149),Foot(-128,50.7,95.1),Way=(Foot-Head).GetSafeNormal();
    // A stay swells into a foot with a round sole, where it comes to rest on the guard.
    Tube(M,{Head,Foot-Way*4.6,Foot-Way*2.2,Foot-Way*.2,Foot+Way*.5},[](int J)
    {
        constexpr double Girth[]={2.5,2.5,3.1,2.,0.};
        return Girth[J];
    },V(0,0,1),8,Car.Accent);
    Beacon(M,V(-71.5,27,156.5),V(-1,0,-.04),6.3,9.,18,Car.Body,Amber,Tone(Amber,1.6),true);
    Reflect(M,Right);
    // The pad is a soft sleeve, fullest in the middle and drawn in at its piped ends.
    Spin(M,V(-65.2,-17,120),V(0,1,0),{{0.,1.9,12,Car.Welt},{2.1,4.5,12,Car.Cloth},{17.,4.8,12,Car.Cloth},{31.9,4.5,12,Car.Welt},
        {34.,1.9,12,Car.Welt}},FFinish{.5});
    {
        FShell Tools;
        // A long shovel rides outside the right stay, blade down on the back guard. Two
        // iron clips hold its haft to the stay.
        const V Haft(-71.7,45.1,146.1),Throat(-106.8,51.1,114.3),Toe(-122,54,100.6);
        Strut(M,{Haft,Throat},1.1,Teak,6,1.,2);
        Spin(M,Haft-V(3.2,0,-3.5),V(3.2,0,-3.5),{{-.1,0.,1,Iron},{.6,1.2,8,Iron},{8.9,1.2,8,Iron},{9.6,0.,1,Iron}},FFinish{.4});
        const V Aside=(Haft-Head-Way*((Haft-Head)|Way)).GetSafeNormal();
        const FQuat Clip=FRotationMatrix::MakeFromXY(Way,Aside).ToQuat();
        for(double T:{.1,.74})M.Box(FMath::Lerp(Haft,Throat,T)-Aside*1.1,V(1.,1.7,1.4),Iron,Clip);
        Tools.Strap({FMath::Lerp(Haft,Throat,.95),FMath::Lerp(Throat,Toe,.45)+V(0,.9,0),Toe},V(.6714,0,-.7411),6.3,.8,Steel);
        Tools.Pour(M);
    }
}

// The kit a dune crew carries.
static void Luggage(FReefMesh& M,const FLivery& Car)
{
    FShell Part;
    const FPaint Canvas=Tone(Car.Welt,.84),Red(0xe03c30,.38f,.06f);
    // A canvas tool roll, drawn in by two belts and riding on teak runners. The two
    // sides that lie over the deck are left out. Its ends show the spiral it was
    // rolled in.
    const V End(-86,-36,111.6),Axis(0,1,0);
    constexpr int Sides=14;
    const auto Hidden=[](int K){return K==Sides/2-1 || K==Sides/2;};
    Spin(M,End,Axis,{{0.,0.,1,Canvas},{0.,7.6,Sides,Canvas},{1.2,8.5,Sides,Canvas},{15.,8.8,Sides,Canvas},{19.,7.8,Sides,Canvas},{23.,8.8,Sides,Canvas},
        {49.,8.8,Sides,Canvas},{53.,7.8,Sides,Canvas},{57.,8.8,Sides,Canvas},{70.8,8.5,Sides,Canvas},{72.,7.6,Sides,Canvas},{72.,0.,1,Canvas}},
        [&](int Band,int K)->FPaint{return Band>0 && Band<10 && Hidden(K)?Bare:Canvas;});
    const FQuat Lean=FRotationMatrix::MakeFromXZ(V(-.57,0,.82),V(.82,0,.57)).ToQuat();
    for(double Y:{-17.,17.})
    {
        // A belt lies flush, because its edges meet the canvas where the roll swells out.
        Spin(M,V(-86,Y-2.,111.6),Axis,{{0.,8.4,Sides,Car.Cloth},{4.,8.4,Sides,Car.Cloth}},[&](int,int K)->FPaint{return Hidden(K)?Bare:Car.Cloth;});
        M.Box(V(-90.95,Y,118.7),V(.7,2.7,1.9),Gilt,Lean);
        M.Box(V(-86,1.4*Y,102.1),V(9,1.8,1.2),Teak);
    }
    FPoly Spiral;
    for(int J=0;J<=11;++J)Spiral.Add(Polar(40.*J,6.8-.51*J));
    for(double Side:{-1.,1.})
    {
        const FEasel Face{V(-86,36.*Side,111.6),V(Side,0,0),V(0,0,1)};
        const auto Seam=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Stamp(M,Face,Shape,Dye,Lift);};
        Stroke(Seam,Spiral,.55,Car.Cloth,.12);
    }
    // A mallet, a spanner and a driver poke out of it.
    const FPaint Dull=Tone(Car.Accent,.7);
    Strut(M,{V(-83,-34,113.5),V(-83.6,-49,114)},1.1,Teak,6);
    Spin(M,V(-88.9,-51,114.1),V(1,0,0),{{0.,0.,1,Dull},{.5,2.65,8,Car.Accent},{9.9,2.65,8,Dull},{10.4,0.,1,Dull}});
    Strut(M,{V(-89,-34,110),V(-89.6,-46.5,110.4)},.9,Steel,4);
    M.Box(V(-89.6,-47,110.4),V(2.7,1.2,.8),Steel);
    for(double X:{-87.7,-91.5})M.Box(V(X,-49.4,110.4),V(.8,1.4,.8),Steel);
    Spin(M,V(-85.5,-34,106.4),V(-.2,-10,.1),{{0.,1.25,8,Car.Accent},{8.7,1.55,8,Car.Accent},{10.,0.,1,Car.Accent}},FFinish{.4});

    // A fuel can is strapped to the left running board.
    Part.Block(V(-34,-66,57.6),V(13,7.5,16),2.2,Car.Accent,Tone(Car.Accent,1.18));
    const FEasel Can{V(-34,-73.6,57.6),V(-1,0,0),V(0,0,1)};
    for(double Side:{-1.,1.})
    {
        const V2 Way(.594*Side,.804),Wide(-.9*Way.Y,.9*Way.X);
        Stamp(M,Can,{Way*-13.5-Wide,Way*-13.5+Wide,Way*13.5+Wide,Way*13.5-Wide},Tone(Car.Accent,.66),Side>0.?.15:.05);
    }
    Strut(M,Bent({V(-42,-66,73),V(-42,-66,78.5),V(-28,-66,78.5),V(-28,-66,73)},3.,1),1.1,Iron,5);
    Part.Turn(V(-24.6,-66,73.2),V(0,0,1),8,{{0.,2.6,Brass},{2.4,2.6,Gilt},{2.8,0.,Gilt}});
    Part.Strap({V(-34,-58.5,73.9),V(-34,-72.4,73.9),V(-34,-74.1,72.2),V(-34,-74.1,42)},V(1,0,0),1.8,.6,Car.Cloth);

    // Fire bottle on the left of the tail, fuel filler on the right. The bottle stands in an
    // iron boot that is let into the deck, and its shoulder runs up into a brass neck.
    Spin(M,V(-71.5,-50,96),V(0,0,1),{{-2.6,5.1,10,Iron},{3.,4.2,10,Red},{13.4,4.2,10,Red},{17.,2.1,10,Brass},{19.2,1.5,10,Iron},{22.6,2.3,10,Iron},
        {23.8,0.,1,Iron}},FFinish{.5});
    // The filler is one soft casting, from its flange to the cap.
    Spin(M,V(-102,30,99.4),V(-.05,.2,1),{{0.,5.4,12,Brass},{2.3,5.4,12,Gilt},{2.95,3.65,12,Gilt},{4.1,3.2,12,Brass},{4.35,0.,1,Brass}},FFinish{.2});

    // A sprung whip flies a swallowtail pennant, so the car shows over a dune.
    Strut(M,Flow({V(-150,-56,93),V(-152,-57,125),V(-158,-58,150),V(-168,-59,171)},2),.9,Gilt,4,.55);
    Part.Turn(V(-150,-56,92.5),V(-.04,0,1),8,{{0.,2.8,Brass},{5.,1.3,Brass}});
    // The bead at its tip is a lamp, and it is lit as a ball.
    Spin(M,V(-168,-59,170.4),V(-.42,0,.9),{{0.,0.,1,Amber},{1.6,1.6,8,Amber},{3.2,0.,1,Amber}},FFinish{-.1});
    for(double Side:{-1.,1.})
        Part.Sheet(5,2,{V(0,Side,0),true},[&](int Row,int K)
        {
            const V Root=FMath::Lerp(V(-161,-58.3,157),V(-166.5,-58.9,168.4),K*.5);
            const double Reach=Row==5 && K==1?18.:5.*Row;
            return Root+V(-Reach,2.1*sin(1.25*Row)+.2*Side,(1.-K)*.35*Row-.4*Row);
        },[&](int Row,int){return Row%2?Car.Second:Car.Accent;});

    // Two mirrors on brass stalks look back past the driver. Each is one skin, from the
    // painted back over the rim to the glass, which is lit as if it bulged a little.
    Part.Pour(M);
    const FMark Right=Here(M);
    const FPaint Pane(0xd6ecff,.1f,.55f);
    // A stalk is thickest where it comes out of the deck.
    Tube(M,{V(64,47,92),V(64.9,51.4,98.6),V(66.6,61.5,113.5)},[](int J){return J?1.05:2.3;},V(1,0,0),6,Brass);
    Spin(M,V(70,63,116),V(-1,-.16,.05),{{0.,0.,1,Car.Body},{1.,4.4,8,Car.Body},{4.1,6.4,16,Gilt},{4.9,5.5,16,Pane},{4.9,0.,1,Pane}},FFinish{.1});
    Reflect(M,Right);
}

// The original canopy, tyres and controls stay at their physical size.
// Widen the tub through the middle planks and move the axle ends out as
// rigid assemblies. The touring car splices a second bay between the axles.
static void Touring(FReefMesh& M,int Livery,const FLivery& Car,int Seats)
{
    const V FrontRow=NightCabin::Chassis(Seats,0),BackRow=NightCabin::Chassis(Seats,Seats-1);
    const double Width=BackRow.Y;
    const bool Long=Seats==4;
    const double ForeShift=FrontRow.X,AftShift=BackRow.X;
    auto Stretch=[&](int From,double Keel)
    {
        for(int K=From;K<M.P.Num();++K)
        {
            V& P=M.P[K];
            const double X=FMath::Clamp((P.X+53.)/118.,0.,1.);
            const double Y=FMath::Clamp(P.Y/Keel,-1.,1.);
            const double Kx=X>0. && X<1.?1.+(ForeShift-AftShift)/118.:1.;
            const double Ky=FMath::Abs(Y)<1.?1.+Width/Keel:1.;
            P+=V(FMath::Lerp(AftShift,ForeShift,X),Width*Y,0.);
            M.N[K]=(M.N[K]/V(Kx,Ky,1.)).GetSafeNormal();
        }
    };
    int Begin=M.P.Num();
    Hull(M,Livery,Car,1.+Width/37.,1.+(ForeShift-AftShift)/118.);
    Guards(M,Car);
    Stretch(Begin,37.);
    Begin=M.P.Num();
    Front(M,Livery,Car,1.+Width/17.);
    Stretch(Begin,17.);
    Begin=M.P.Num();
    Rear(M,Car);
    Stretch(Begin,11.);
    // Driver instruments, column and pedals all follow the steering station.
    FReefMesh Wheelhouse,Cargo;
    Cockpit(Wheelhouse,Car);
    Fit(M,Wheelhouse,FQuat::Identity,NightCabin::Station(Seats,0),V::OneVector);
    Luggage(Cargo,Car);
    if(Long)Spare(Cargo,Livery,Car);
    Fit(M,Cargo,FQuat::Identity,V(AftShift,0,0),V::OneVector);
    const V Tail(AftShift-131,0,65);
    Spin(M,Tail,V::RightVector,{{-Width-16.,9.,12,Iron},{Width+16.,9.,12,Iron}});
    // Twin slatted vents on the low sports car, centre-mounted spare on
    // the touring car. Stack the two marker lights above the wing stops.
    for(double Side:{-1.,1.})
    {
        const V End=Tail+V(4.,Side*(Width+30.),19.);
        Bar(M,{End+V(13.,0.,-14.),End,End+V(8.,0.,12.)},4.4,Car.Ink,10);
        for(int L=0;L<(Long?2:1);++L)
        {
            Spin(M,End+V(2.,0.,11.*L),-V::ForwardVector,
                {{0.,5.,14,Iron},{5.,5.25,14,Gilt},{6.,4.7,14,Gilt},{6.3,4.,14,L?Amber:Ruby},
                 {7.,3.,14,L?Amber:Ruby},{7.5,0.,1,L?Amber:Ruby}});
        }
        if(!Long)
        {
            const V Duct=Tail+V(7.,Side*25.,24.);
            M.Box(Duct,V(10.,20.,11.),Car.Deep);
            for(int L=0;L<5;++L)
                Bar(M,{Duct+V(-10.,-17.,4.*(L-2)),Duct+V(-10.,17.,4.*(L-2))},1.15,L==4?Brass:Car.Second,8);
        }
        // A rising rail and boarding step on each flank. Each passenger can
        // leave to the nearer side without crossing the front seating row.
        for(int Row=0;Row<(Long?2:1);++Row)
        {
            const V Rail(NightCabin::Station(Seats,2*Row).X,Side*(Width+58.),78.);
            const FRun Run=Flow({Rail+V(-42.,-Side*4.,-4.),Rail+V(-38.,0.,14.),
                Rail+V(-24.,0.,Long?24.:19.),Rail+V(22.,0.,14.),Rail+V(42.,-Side*4.,-4.)},5);
            Bar(M,Run,2.6,Long?Car.Guard:Brass,10);
            Bar(M,{Rail+V(-40.,0.,-24.),Rail+V(-38.,Side*12.,-41.),
                Rail+V(38.,Side*12.,-41.),Rail+V(40.,0.,-24.)},3.6,Car.Ink,9);
            for(int K=-4;K<=4;++K)
            {
                const V PlankAt=Rail+V(K*8.,Side*9.,-37.);
                M.Box(PlankAt,V(3.65,7.,1.25),K%2?Teak:Plank);
                Spin(M,PlankAt+V(0.,Side*4.,1.),V::UpVector,
                    {{0.,1.,6,Iron},{.6,.75,6,Brass},{.6,0.,1,Brass}});
            }
        }
    }
    // Matching two-hand grab hoops follow the exact grip curves used by
    // the steering pose, with stationary leather instead of a second wheel.
    for(int I=1;I<Seats;++I)
    {
        const V Place=NightCabin::Station(Seats,I);
        const V Grip=Place+NightCabin::Hub;
        const V Foot=Place+V(0,0,40.);
        if(I>=2)M.Box(Foot-V(0.,0.,7.1),V(58.,33.,7.),Under);
        for(int J=-2;J<=2;++J)M.Box(Foot+V(32.,J*10.,.7),V(25.,4.65,.9),J%2?Teak:Plank);
        for(int Hand=0;Hand<2;++Hand)
        {
            FRun Sleeve;
            for(int K=0;K<4;++K)Sleeve.Add(Grip+NightCabin::Wrap(Hand,K));
            const V High=Sleeve[0].Z>Sleeve.Last().Z?Sleeve[0]:Sleeve.Last();
            const V Low=Sleeve[0].Z>Sleeve.Last().Z?Sleeve.Last():Sleeve[0];
            const V Base=Foot+V(60.,Hand?-21.:21.,I<2?58.:0.);
            Bar(M,Flow({Base-V(0,0,1),Base+V(1.,0.,7.),Low+V(5.,0.,-5.),Low},4),2.2,Steel,9);
            Bar(M,{High,Grip+V(10.,0.,12.7)},2.1,Brass,9);
            Bar(M,Sleeve,NightCabin::Leather,Car.Cloth,10);
            for(V End:{High,Low})M.Globe(End,V(2.8),Gilt,8);
        }
        M.Globe(Grip+V(10.,0.,12.7),V(3.,4.,3.),Car.Accent,10);
    }
}

// Evening light and road dust, worked into the vertex colours once the car is
// whole. Lamps and glowing trim are left alone.
static void Weather(FReefMesh& M,int From,const FLivery& Car)
{
    for(int K=From;K<M.P.Num();++K)
    {
        C& Coat=M.Colors[K];
        const float Glow=Coat.A;
        if(Glow>.12f)continue;
        const V At=M.P[K];
        const double Sky=M.N[K].Z;
        double Light=.95+(Sky<0.?.3:.07)*Sky;
        // The tub shades itself toward the floor.
        if(FMath::Abs(At.Y)<40. && At.X>-60.5 && At.X<96.)Light*=FMath::Lerp(.62,1.,FMath::SmoothStep(38.,84.,At.Z));
        const double Road=(1.-FMath::SmoothStep(26.,62.,At.Z))*(.3+.14*sin(At.X*.11+At.Y*.07));
        Coat=FMath::Lerp(Coat*float(Light),Car.Dust.Color,float(Road));
        Coat.A=Glow;
    }
}
}

void Body(Reef::FReefMesh& Out,int Livery,int Seats)
{
    using namespace Coachwork;
    const int Index=FMath::Clamp(Livery,0,7),From=Out.P.Num();
    const FLivery Car=Dress(Index);
    const auto Grow=[](auto& Data,int More){Data.Reserve(Data.Num()+More);};
    Grow(Out.P,26600);Grow(Out.N,26600);Grow(Out.Colors,26600);Grow(Out.UV,26600);Grow(Out.I,62400);
    if(Seats==2 || Seats==4)
    {
        Touring(Out,Index,Car,Seats);
        Weather(Out,From,Car);
        return;
    }
    Hull(Out,Index,Car);
    Guards(Out,Car);
    Front(Out,Index,Car);
    Rear(Out,Car);
    Spare(Out,Index,Car);
    Cockpit(Out,Car);
    Luggage(Out,Car);
    Weather(Out,From,Car);
}

void Upholstery(Reef::FReefMesh& Bottom,Reef::FReefMesh& Back,int Livery)
{
    using namespace Coachwork;
    const int A=Bottom.P.Num(),B=Back.P.Num();
    const auto Car=Dress(FMath::Clamp(Livery,0,7));
    Seat(Bottom,Back,Car);
    Weather(Bottom,A,Car);
    Weather(Back,B,Car);
}

void Rollbar(Reef::FReefMesh& Out,int Livery)
{
    using namespace Coachwork;
    const auto Car=Dress(FMath::Clamp(Livery,0,7));
    const int From=Out.P.Num();
    Rollover(Out,Car);
    Weather(Out,From,Car);
}

void Handwheel(Reef::FReefMesh& Out,int Livery)
{
    using namespace Coachwork;
    const int From=Out.P.Num();
    const FLivery Car=Dress(FMath::Clamp(Livery,0,7));
    Helm(Out,Car);
    Weather(Out,From,Car);
    for(int I=From;I<Out.P.Num();++I)Out.P[I]-=NightCabin::Hub;
}

// At less than a few dozen pixels across, individual lugs become
// subpixel highlights. Keep the rolling stripe, brass lip, five spoke
// silhouette and exact tyre dimensions in a single continuous profile.
static void DistantWheel(Reef::FReefMesh& Out,const Coachwork::FLivery& Car)
{
    using namespace Coachwork;
    const FPaint Crown=Mix(Rubber,Car.Dust,.22);
    const FProfile Profile={{-6.,0.,1,Iron},{-11.,22.,16,Under},{-15.,30.,16,Rubber},
        {-13.6,36.3,16,Crown},{-10.5,40.,16,Crown},{10.5,40.,16,Crown},
        {14.2,36.,16,Rubber},{15.,31.9,16,Car.Second},{15.,29.9,16,Rubber},
        {12.9,24.,16,Gilt},{13.9,21.5,16,Car.Deep},{2.,19.5,16,Under},
        {3.,6.,16,Brass},{12.,5.4,16,Car.Second},{13.,0.,1,Car.Second}};
    Spin(Out,V::ZeroVector,V::RightVector,Profile,[&](int Band,int K)
    {
        return Band==7 && K%4==0?Car.Accent:Profile[Band].Dye;
    });
    FShell Spokes;
    for(int J=0;J<5;++J)
    {
        const double T=72.*J;
        const V A=Round(T-25.,9.8,4.),B=Round(T+25.,9.8,4.);
        const V D=Round(T+14.,11.,21.),E=Round(T-14.,11.,21.);
        const V Hub=Round(T,4.,12.);
        Spokes.Skin(Hub,A,B,D,E,Car.Accent);
        const V Step(0,6.,0);
        Spokes.Skin(Hub,A,E,E-Step,A-Step,Tone(Car.Accent,.74));
        Spokes.Skin(Hub,B,D,D-Step,B-Step,Tone(Car.Accent,.74));
    }
    Spokes.Pour(Out);
}

void Wheel(Reef::FReefMesh& Out,int Livery,int Side,bool Distant)
{
    using namespace Coachwork;
    const FLivery Car=Dress(FMath::Clamp(Livery,0,7));
    const FMark From=Here(Out);
    // The tracks in NightTyres.inl are printed to the pitch of these fifteen lugs.
    if(Distant)DistantWheel(Out,Car);
    else
    {
        Tyre(Out,Car,48,15);
        Rim(Out,Car,48);
    }
    if(Side<0)Flip(Out,From);
}
}

// The sprint car, the roadster and the pickup, built with the tools above.
#include "NightMotorSpecial.inl"
