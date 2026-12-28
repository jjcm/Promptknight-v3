#include "NightDuneHouse.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace DuneHomestead
{
using V=FVector;
using Tone=Reef::FPaint;
using Part=ENightPart;

// Brightness without touching alpha, which carries lamp light.
static Tone Tint(Tone Base,float Gain)
{
    const float Glow=Base.Color.A;
    Base.Color*=Gain;
    Base.Color.A=Glow;
    return Base;
}
static Tone Mix(const Tone& A,const Tone& B,double T)
{
    const float Share=float(FMath::Clamp(T,0.,1.));
    return Tone(FMath::Lerp(A.Color,B.Color,Share),FMath::Lerp(A.Rough,B.Rough,Share),FMath::Lerp(A.Metal,B.Metal,Share));
}

// ---- Sculpted forms. A skin is welded where it should look round and cut where it is keen.

// How a skin ends. It closes to a point at its foot or its tip, or is a sheet and not a tube.
constexpr int ShutFoot=1,ShutTip=2,Unrolled=4;
// One corner of a skin and the paint on it. Its light is worked out from the faces round it.
struct FKnot
{
    V P;
    Tone Dye;
};
// One corner that already knows which way it faces.
struct FSpot
{
    V P,N;
    Tone Dye;
};
// One row of a turned piece.
struct FHoop
{
    double R,Z;
    Tone Dye;
};
// How a turned piece is parted into lobes: their number and the cells across each of them, how
// far the valleys lie in, by shares of the radius, how far the light takes them to lie in, and
// the shade on a ridge and in a valley.
struct FFlutes
{
    int Count,Cells;
    double Notch,Light;
    float Ridge,Valley;
};
using FOutline=TArray<FKnot,TInlineAllocator<24>>;

// A number from 0 to 1 that belongs to a key. The grain of a plot keeps its own sequence, so
// nothing that is carved here can change the wear of a wall somewhere else.
static double Chance(int Key)
{
    uint32 H=uint32(Key)*0x9e3779b1u+0x7f4a7c15u;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
// A smooth curve through every node, with U from 0 to 1.
static V Sweep(TConstArrayView<V> Nodes,double U)
{
    const int Last=Nodes.Num()-1;
    const double Place=FMath::Clamp(U,0.,1.)*Last;
    const int K=FMath::Min(int(Place),Last-1);
    const double T=Place-K;
    const V B=Nodes[K],D=Nodes[K+1],A=K?Nodes[K-1]:B*2.-D,E=K+2<=Last?Nodes[K+2]:D*2.-B;
    return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*T)*T)*(.5*T);
}
// The way a curve runs through a point, from the step before it and the step after. The
// shorter one counts for more, since it keeps closer to the curve, so that light turns at an
// even pace over rows of uneven height.
static FVector2D Through(const FVector2D& Back,const FVector2D& Ahead)
{
    return (Back.GetSafeNormal()*Ahead.Size()+Ahead.GetSafeNormal()*Back.Size()).GetSafeNormal();
}
// The same for a turned piece, which may have straight stretches between its curves. A step that
// is many times as long as the one next to it is straight, and keeps nearly all of its own light.
// Without a step on one side it runs as the other one does.
static FVector2D Flow(const FVector2D& Back,const FVector2D& Ahead)
{
    const double A=Back.Size(),B=Ahead.Size();
    const double Straight=FMath::SmoothStep(2.5,5.,FMath::Max(A,B)/FMath::Max(FMath::Min(A,B),1.e-6));
    return (Through(Back,Ahead)*(1.-Straight)+(Back+Ahead).GetSafeNormal()*Straight).GetSafeNormal();
}
// How many corners go round a turned thing that people come close to. A broad one takes more, so
// the outline of any of them stays within 4 mm of a true circle, and a small one costs little.
static int Spokes(double Girth)
{
    return 2*int(2.*FMath::Sqrt(Girth)+.5);
}

// One side of a wall. Out leaves the masonry, Side runs along it.
struct FFace
{
    V Foot;
    FQuat Turn;
    FFace(V Start,double Yaw):Foot(Start),Turn(V::UpVector,Yaw){}
    V operator()(double Out,double Side,double Up) const
    {
        return Foot+Turn.RotateVector(V(Out,Side,Up));
    }
};

// Plans are drawn once, for one handedness, in their own axes. The mirror is
// applied here and nowhere else, so a reflected house keeps exactly the
// clearances, slopes and supports of the plan that was checked.
struct FPlot
{
    FNightBuild Kit;
    const double Hand;
    FRandomStream Grain;
    // Sculpted forms only. A headless server keeps the same panels, colliders, lamps, routes
    // and sequence of wear, and never works out a curve.
    const bool Ornate;

    FPlot(FNightLandscape& Site,V Origin,double Yaw,bool Flipped,int Seed)
        :Kit(Site,Origin,Yaw),Hand(Flipped?-1.:1.),Grain(Seed),Ornate(FApp::CanEverRender()){}

    V Mirror(V P) const {return V(P.X,P.Y*Hand,P.Z);}
    FQuat Mirror(FQuat Q) const {return Hand>0.?Q:FQuat(-Q.X,Q.Y,-Q.Z,Q.W);}
    V World(V P) const {return Kit.At(Mirror(P));}
    V Aim(V N) const {return Kit.Heading.RotateVector(Mirror(N));}

    // Colour wear only. Nothing that collides may read this stream.
    Tone Worn(Tone Base,float Range=.05f)
    {
        return Tint(Base,Grain.FRandRange(1.f-Range,1.f+Range));
    }

    int Panel(Part Type,std::initializer_list<int> Under={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(const int Support:Under)Kit.RestOn(Id,Support);
        return Id;
    }

    // Axis-aligned masonry by opposite corners. Mass is both of the others.
    void Stop(int Id,V Lo,V Hi){Kit.Block(Id,Mirror((Lo+Hi)*.5),(Hi-Lo)*.5);}
    void Trim(int Id,V Lo,V Hi,Tone Paint){Kit.Box(Id,Mirror((Lo+Hi)*.5),(Hi-Lo)*.5,Paint);}
    void Mass(int Id,V Lo,V Hi,Tone Paint){Stop(Id,Lo,Hi);Trim(Id,Lo,Hi,Paint);}

    void Block(int Id,V Center,V Half,FQuat R=FQuat::Identity){Kit.Block(Id,Mirror(Center),Half,Mirror(R));}
    void Box(int Id,V Center,V Half,Tone Paint,FQuat R=FQuat::Identity){Kit.Box(Id,Mirror(Center),Half,Paint,Mirror(R));}
    void Solid(int Id,V Center,V Half,Tone Paint,FQuat R=FQuat::Identity){Kit.Solid(Id,Mirror(Center),Half,Paint,Mirror(R));}

    // Faces (P1-P0)^(P2-P0). Its four corners are all apart. What has only three is a Facet,
    // because a quad with one corner given twice leaves a triangle behind that has no area.
    void Quad(int Id,V P0,V P1,V P2,V P3,Tone Paint)
    {
        auto& Mesh=Kit.Art(Id);
        if(Hand>0.)Mesh.Quad(World(P0),World(P1),World(P2),World(P3),Paint);
        else Mesh.Quad(World(P1),World(P0),World(P3),World(P2),Paint);
    }
    void Facet(int Id,V P0,V P1,V P2,Tone Paint)
    {
        if(Hand<0.)Swap(P1,P2);
        const V A=World(P0),B=World(P1),D=World(P2);
        const V Normal=((B-A)^(D-A)).GetSafeNormal();
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Vertex(A,Normal,Paint);Mesh.Vertex(B,Normal,Paint);Mesh.Vertex(D,Normal,Paint);
        Mesh.Tri(First,First+2,First+1);
    }

    // Flat inlays cost two triangles and stay crisp at range.
    void Plate(int Id,const FFace& F,double Out,double Side,double Up,double HalfW,double HalfH,Tone Paint)
    {
        Quad(Id,F(Out,Side-HalfW,Up-HalfH),F(Out,Side+HalfW,Up-HalfH),
                F(Out,Side+HalfW,Up+HalfH),F(Out,Side-HalfW,Up+HalfH),Paint);
    }
    void Gem(int Id,const FFace& F,double Out,double Side,double Up,double HalfW,double HalfH,Tone Paint)
    {
        Quad(Id,F(Out,Side,Up-HalfH),F(Out,Side+HalfW,Up),F(Out,Side,Up+HalfH),F(Out,Side-HalfW,Up),Paint);
    }
    void Tile(int Id,V Center,double HalfX,double HalfY,Tone Paint)
    {
        Quad(Id,Center+V(-HalfX,-HalfY,0),Center+V(HalfX,-HalfY,0),
                Center+V(HalfX,HalfY,0),Center+V(-HalfX,HalfY,0),Paint);
    }

    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,Tone Paint,int Sides,
                FQuat R=FQuat::Identity)
    {
        Kit.Art(Id).Lathe(World(Foot),Lo,Hi,R0,R1,Paint,Sides,0.,UE_DOUBLE_TWO_PI,Kit.Turn(Mirror(R)));
    }
    // A round pole with a cut face at each end.
    void Pole(int Id,V A,V B,double R0,double R1,Tone Paint,int Sides)
    {
        const V P=World(A),Along=World(B)-P;
        const double Long=Along.Size();
        const FQuat R=FQuat::FindBetweenNormals(V::UpVector,Along/Long);
        auto& Mesh=Kit.Art(Id);
        Mesh.Lathe(P,0,Long,R0,R1,Paint,Sides,0.,UE_DOUBLE_TWO_PI,R);
        for(const bool Far:{false,true})
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<Sides;++K)
            {
                const double T=UE_DOUBLE_TWO_PI*K/Sides;
                Mesh.Vertex((Far?P+Along:P)+R.RotateVector(V(cos(T),sin(T),0)*(Far?R1:R0)),R.GetAxisZ()*(Far?1.:-1.),Paint);
                if(K>1)Mesh.Tri(First,First+(Far?K:K-1),First+(Far?K-1:K));
            }
        }
    }

    // ---- Sculpted skins. All of them are drawn on the plan, like everything else, and turn
    // over with it when the house is reflected.

    // A flat field with any outline, given in order round it. Out is the side it is seen
    // from. Without a list of faces it is spread from its first corner.
    void Field(int Id,const FOutline& Corners,V Out,const TArray<int,TInlineAllocator<64>>& Faces={})
    {
        if(!Ornate || Corners.Num()<3)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),One=Faces.IsEmpty()?1:Faces[1],Two=Faces.IsEmpty()?2:Faces[2],Hub=Faces.IsEmpty()?0:Faces[0];
        const bool Flip=(((Corners[One].P-Corners[Hub].P)^(Corners[Two].P-Corners[Hub].P))|Out)*Hand<0.;
        const V Lit=Aim(Out.GetSafeNormal());
        for(const FKnot& Corner:Corners)Mesh.Vertex(World(Corner.P),Lit,Corner.Dye);
        auto Close=[&](int A,int B,int D)
        {
            if(Flip)Mesh.Tri(First+A,First+B,First+D);
            else Mesh.Tri(First+A,First+D,First+B);
        };
        if(Faces.IsEmpty())for(int K=1;K+1<Corners.Num();++K)Close(0,K,K+1);
        else for(int K=0;K+2<Faces.Num();K+=3)Close(Faces[K],Faces[K+1],Faces[K+2]);
    }
    // A flat round, for half the corners of a Turned one. It starts a quarter of the way about,
    // because boards run along the first edge.
    void Disc(int Id,V Center,double R,Tone Paint,int Sides,FQuat Q=FQuat::Identity)
    {
        FOutline Rim;
        for(int K=0;K<Sides;++K)
        {
            const double A=UE_DOUBLE_TWO_PI*(K+Sides/4)/Sides;
            Rim.Add(FKnot{Center+Q.RotateVector(V(cos(A)*R,sin(A)*R,0)),Paint});
        }
        Field(Id,Rim,Q.GetAxisZ());
    }
    // A sheet in rows and columns. Every corner is lit the way it says it faces, and that
    // also settles which side is out. Corners are shared, so a curve costs little more than
    // a flat card. A row may draw together into a point.
    template<class TForm>
    void Veneer(int Id,int Rows,int Cols,TForm Form)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        for(int R=0;R<=Rows;++R)
        for(int K=0;K<=Cols;++K)
        {
            const FSpot Spot=Form(R,K);
            Mesh.Vertex(World(Spot.P),Aim(Spot.N.GetSafeNormal()),Spot.Dye);
            if(!R || !K)continue;
            const int D=Mesh.P.Num()-1,E=D-1,B=D-Cols-1,A=B-1;
            const bool Flip=(((Mesh.P[D]-Mesh.P[A])^(Mesh.P[E]-Mesh.P[B]))|(Mesh.N[A]+Mesh.N[D]))<0.;
            if(!Mesh.P[A].Equals(Mesh.P[B],.001))Mesh.Tri(A,Flip?B:D,Flip?D:B);
            if(!Mesh.P[D].Equals(Mesh.P[E],.001))Mesh.Tri(A,Flip?D:E,Flip?E:D);
        }
    }
    // A body from corners and faces that run counterclockwise from outside. Light runs on
    // over every bend gentler than Crease, a cosine, and breaks at the rest. A corner counts
    // by its angle and by the breadth of its face, so no diagonal ever shows.
    void Weld(int Id,const TArray<FKnot>& Knots,const TArray<int>& Faces,double Crease)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Count=Faces.Num()/3,Total=Knots.Num();
        TArray<V> Unit;
        TArray<double> Share;
        TArray<int> First,Around;
        Unit.Reserve(Count);
        Share.Reserve(Faces.Num());
        First.SetNumZeroed(Total+1);
        for(int F=0;F<Count;++F)
        {
            const V Tip[]={Knots[Faces[3*F]].P,Knots[Faces[3*F+1]].P,Knots[Faces[3*F+2]].P};
            const V Cross=(Tip[1]-Tip[0])^(Tip[2]-Tip[0]);
            const double Twice=Cross.Size();
            Unit.Add(Cross.GetSafeNormal(1.e-6));
            for(int K=0;K<3;++K)
            {
                Share.Add(Twice*atan2(Twice,(Tip[(K+1)%3]-Tip[K])|(Tip[(K+2)%3]-Tip[K])));
                ++First[Faces[3*F+K]+1];
            }
        }
        for(int K=1;K<=Total;++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(Faces.Num());
        for(int K=0;K<Faces.Num();++K)Around[Next[Faces[K]]++]=K;
        struct FTwin {int Point;V Normal;};
        TArray<TArray<FTwin,TInlineAllocator<2>>> Twins;
        Twins.SetNum(Total);
        const int Second=Hand>0.?2:1,Third=3-Second;
        for(int F=0;F<Count;++F)
        {
            if(Unit[F].IsZero())continue;
            int Ends[3]={};
            for(int K=0;K<3;++K)
            {
                const int Spot=Faces[3*F+K];
                V Sum=V::ZeroVector;
                for(int G=First[Spot];G<First[Spot+1];++G)
                {
                    const int Other=Around[G];
                    if((Unit[Other/3]|Unit[F])>=Crease)Sum+=Unit[Other/3]*Share[Other];
                }
                const V Normal=Sum.GetSafeNormal(1.e-12,Unit[F]);
                Ends[K]=INDEX_NONE;
                for(const FTwin& Twin:Twins[Spot])if((Twin.Normal|Normal)>.9995)Ends[K]=Twin.Point;
                if(Ends[K]!=INDEX_NONE)continue;
                Ends[K]=Mesh.P.Num();
                Twins[Spot].Add(FTwin{Ends[K],Normal});
                Mesh.Vertex(World(Knots[Spot].P),Aim(Normal),Knots[Spot].Dye);
            }
            Mesh.Tri(Ends[0],Ends[Second],Ends[Third]);
        }
    }
    // The same in rows that climb and columns that go round, counterclockwise from above.
    // Form answers the knot in row R and column K.
    template<class TForm>
    void Weave(int Id,int Rows,int Cols,int Shut,double Crease,TForm Form)
    {
        if(!Ornate)return;
        TArray<FKnot> Knots;
        TArray<int> Faces;
        TArray<int,TInlineAllocator<32>> Line;
        const bool Rolled=!(Shut&Unrolled);
        auto Pinched=[&](int R){return (R==0 && (Shut&ShutFoot)) || (R==Rows && (Shut&ShutTip));};
        auto Tri=[&](int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);};
        for(int R=0;R<=Rows;++R)
        {
            Line.Add(Knots.Num());
            for(int K=0;K<(Pinched(R)?1:Rolled?Cols:Cols+1);++K)Knots.Add(Form(R,K));
        }
        for(int R=0;R<Rows;++R)
        for(int K=0;K<Cols;++K)
        {
            const bool Low=Pinched(R),High=Pinched(R+1);
            const int Beside=Rolled?(K+1)%Cols:K+1;
            const int A=Line[R]+(Low?0:K),B=Line[R]+(Low?0:Beside),D=Line[R+1]+(High?0:Beside),E=Line[R+1]+(High?0:K);
            if(Low && High)continue;
            if(Low)Tri(A,D,E);
            else if(High)Tri(A,B,D);
            // Folded along the shorter diagonal.
            else if((Knots[A].P-Knots[D].P).SizeSquared()<=(Knots[B].P-Knots[E].P).SizeSquared()){Tri(A,B,D);Tri(A,D,E);}
            else {Tri(A,B,E);Tri(B,D,E);}
        }
        Weld(Id,Knots,Faces,Crease);
    }
    // Turned in one piece from its foot up. A radius of nothing closes an end, and Q tilts it.
    // Every ring takes its light from the outline and not from the faces that meet there, so a
    // sheen goes evenly round the piece and over its belly. Light breaks where the outline turns
    // by more than Crease, a cosine, allows. A row that is given twice parts two paints, and by
    // itself does nothing to the light.
    void Cast(int Id,V Foot,const TArray<FHoop>& Rows,int Steps,double Crease=.6,FQuat Q=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Last=Rows.Num()-1;
        // The step from row J to the one after it, and whether it goes anywhere.
        auto Stride=[&](int J){return J<0 || J>=Last?FVector2D::ZeroVector:FVector2D(Rows[J+1].R-Rows[J].R,Rows[J+1].Z-Rows[J].Z);};
        auto Real=[&](int J){return Stride(J).SizeSquared()>1.e-6;};
        // The nearest one that does, from J on or back.
        auto Nearest=[&](int J,int Way)
        {
            while(J>=0 && J<Last && !Real(J))J+=Way;
            return Stride(J);
        };
        // Three corners that run counterclockwise from outside.
        auto Face=[&](int A,int B,int D){Mesh.Tri(A,Hand>0.?D:B,Hand>0.?B:D);};
        int Lower=INDEX_NONE;
        for(int J=0;J<=Last;++J)
        {
            const FHoop& Row=Rows[J];
            const bool Tip=Row.R<.01;
            const FVector2D Back=Nearest(J-1,-1),Ahead=Nearest(J,1);
            const bool Keen=!Back.IsZero() && !Ahead.IsZero() && (Back.GetSafeNormal()|Ahead.GetSafeNormal())<Crease;
            // A keen edge has one ring for the light below it and another for the light above.
            for(const bool Upper:{false,true})
            {
                if(Keen?!Real(Upper?J:J-1):Upper)continue;
                const FVector2D Run=Keen?(Upper?Ahead:Back).GetSafeNormal():Flow(Back,Ahead);
                const int First=Mesh.P.Num();
                for(int K=0;K<(Tip?1:Steps);++K)
                {
                    const double A=UE_DOUBLE_TWO_PI*K/Steps;
                    const V Ray(cos(A),sin(A),0.),Lit=Tip?V(0,0,Run.X>0.?-1.:1.):V(Ray.X*Run.Y,Ray.Y*Run.Y,-Run.X);
                    Mesh.Vertex(World(Foot+Q.RotateVector(Ray*Row.R+V(0,0,Row.Z))),Aim(Q.RotateVector(Lit)),Row.Dye);
                }
                const bool Shut=J>0 && Rows[J-1].R<.01;
                for(int K=0;!Upper && Real(J-1) && K<Steps;++K)
                {
                    const int Next=(K+1)%Steps,Here=Lower+(Shut?0:K),Over=First+(Tip?0:Next);
                    if(!Shut)Face(Here,Lower+Next,Over);
                    if(!Tip)Face(Here,Over,First+K);
                }
                Lower=First;
            }
        }
    }
    // Turned like that, but in round lobes, the first of which is centred on X. Light turns
    // evenly from one side of a lobe to the other and breaks only in the valley where two of
    // them meet. A row that is given twice is a clean edge.
    void Lobed(int Id,V Foot,const TArray<FHoop>& Rows,const FFlutes& Cut)
    {
        if(!Ornate)return;
        const double Pitch=UE_DOUBLE_TWO_PI/Cut.Count;
        auto Step=[&](int J){return FVector2D(Rows[J+1].R-Rows[J].R,Rows[J+1].Z-Rows[J].Z);};
        for(int First=0,Last=0;First+1<Rows.Num();First=Last+1)
        {
            Last=First+1;
            while(Last+1<Rows.Num() && Step(Last).SizeSquared()>1.e-4)++Last;
            // Both ends of a stretch go on turning as the row next to them does.
            auto Way=[&](int J)->FVector2D
            {
                if(Last-First<2)return Step(First).GetSafeNormal();
                const int Joint=FMath::Clamp(J,First+1,Last-1);
                const FVector2D Bend=Through(Step(Joint-1),Step(Joint));
                return J==Joint?Bend:(Step(J<Joint?First:Last-1).GetSafeNormal()*2.-Bend).GetSafeNormal();
            };
            for(int Lobe=0;Lobe<Cut.Count;++Lobe)Veneer(Id,Last-First,Cut.Cells,[&](int R,int K)
            {
                const FHoop& Row=Rows[First+R];
                const FVector2D Run=Way(First+R);
                // U is -1 in one valley, 1 in the next and 0 on the ridge.
                const double U=2.*K/Cut.Cells-1.,A=(Lobe+.5*U)*Pitch,Lean=A+4.*Cut.Light*U/Pitch,Far=Row.R*(1.-Cut.Notch*U*U);
                return FSpot{Foot+V(cos(A)*Far,sin(A)*Far,Row.Z),V(cos(Lean)*Run.Y,sin(Lean)*Run.Y,-Run.X),
                    Tint(Row.Dye,FMath::Lerp(Cut.Ridge,Cut.Valley,float(U*U)))};
            });
        }
    }

    // A round bar that bends through its nodes and draws in from one girth to the other. Sky
    // is any direction that it never runs along.
    void Cord(int Id,TConstArrayView<V> Nodes,V Sky,double R0,double R1,int Rows,int Cols,Tone Paint,bool Pointed=true)
    {
        Weave(Id,Rows,Cols,Pointed?ShutTip:0,-.2,[&](int R,int K)
        {
            const double U=double(R)/Rows,A=UE_DOUBLE_TWO_PI*K/Cols,Girth=Pointed && R==Rows?0.:FMath::Lerp(R0,R1,U);
            const V Run=(Sweep(Nodes,U+.02)-Sweep(Nodes,U-.02)).GetSafeNormal(),Over=(Sky-Run*(Sky|Run)).GetSafeNormal();
            return FKnot{Sweep(Nodes,U)+((Over^Run)*cos(A)+Over*sin(A))*Girth,Tint(Paint,float(1.+.1*sin(A)))};
        });
    }

    // ---- Worked edges. The broad faces stay flat, so they keep the plaster, the grain or the
    // straw that is laid on them, and only the edges between them roll.

    // Earth shaped by hand. Four sides that may lean in, a lid, and those corners rubbed off
    // that Round names: 1 is toward -X -Y, and the rest follow counterclockwise from above.
    void Cob(int Id,V Foot,double Height,FVector2D Low,FVector2D High,Tone Paint,int Round,double Ease=5.)
    {
        static constexpr double Signs[][2]={{-1.,-1.},{1.,-1.},{1.,1.},{-1.,1.}},Ways[][2]={{1.,0.},{0.,1.},{-1.,0.},{0.,-1.}};
        // The place where the side called Edge ends at a corner.
        auto Spot=[&](int Corner,int Edge,bool Top)
        {
            const FVector2D& Half=Top?High:Low;
            const double Cut=Round>>Corner&1?FMath::Min(Ease,.6*FMath::Min(Half.X,Half.Y))*(Corner==Edge?1.:-1.):0.;
            return Foot+V(Signs[Corner][0]*Half.X+Ways[Edge][0]*Cut,Signs[Corner][1]*Half.Y+Ways[Edge][1]*Cut,Top?Height:0.);
        };
        auto Lit=[&](int Edge)
        {
            return V(Ways[Edge][1],-Ways[Edge][0],(Edge%2?Low.X-High.X:Low.Y-High.Y)/Height);
        };
        FOutline Lid;
        for(int K=0;K<4;++K)
        {
            const int Next=(K+1)%4,Last=(K+3)%4;
            Quad(Id,Spot(K,K,false),Spot(Next,K,false),Spot(Next,K,true),Spot(K,K,true),Paint);
            if(Round>>K&1)Lid.Add(FKnot{Spot(K,Last,true),Paint});
            Lid.Add(FKnot{Spot(K,K,true),Paint});
        }
        Field(Id,Lid,V::UpVector);
        for(int K=0;K<4;++K)if(Round>>K&1)Veneer(Id,1,1,[&](int R,int N)
        {
            const int Edge=N?K:(K+3)%4;
            return FSpot{Spot(K,Edge,R>0),Lit(Edge),Paint};
        });
    }
    // The same as Mass, for a wall that ends in the open.
    void Adobe(int Id,V Lo,V Hi,Tone Paint,int Round,double Ease=5.)
    {
        Stop(Id,Lo,Hi);
        const FVector2D Half((Hi.X-Lo.X)*.5,(Hi.Y-Lo.Y)*.5);
        Cob(Id,V((Lo.X+Hi.X)*.5,(Lo.Y+Hi.Y)*.5,Lo.Z),Hi.Z-Lo.Z,Half,Half,Paint,Round,Ease);
    }
    // A squared timber with its long edges eased. Its ends are only drawn where they show. One
    // that is let into masonry, which X of its frame points out of, has no back.
    void Hewn(int Id,V Center,V Half,Tone Paint,FQuat R=FQuat::Identity,bool Ends=false,double Ease=1.5,bool Let=false)
    {
        const double Size[]={Half.X,Half.Y,Half.Z};
        const V Axes[]={R.GetAxisX(),R.GetAxisY(),R.GetAxisZ()};
        const int L=Size[0]>=Size[1] && Size[0]>=Size[2]?0:Size[1]>=Size[2]?1:2,U=(L+1)%3,W=(L+2)%3;
        const int Back=!Let?INDEX_NONE:U==0?2:W==0?3:INDEX_NONE;
        const double A=Size[U],B=Size[W];
        const double Section[][2]={{A,Ease-B},{A,B-Ease},{A-Ease,B},{Ease-A,B},{-A,B-Ease},{-A,Ease-B},{Ease-A,-B},{A-Ease,-B}};
        auto Spot=[&](int J,double End){return Center+Axes[U]*Section[J%8][0]+Axes[W]*Section[J%8][1]+Axes[L]*(End*Size[L]);};
        auto Plane=[&](int K){if(K!=Back)Quad(Id,Spot(2*K,-1.),Spot(2*K+1,-1.),Spot(2*K+1,1.),Spot(2*K,1.),Paint);};
        Plane(0);Plane(1);
        // The ends lie among the sides on purpose. Paint only gets its grain, and a cut its
        // rings, where the faces that share a corner are close together in the mesh.
        if(Ends)for(const double End:{-1.,1.})
        {
            FOutline Face;
            for(int K=0;K<8;++K)Face.Add(FKnot{Spot(K,End),Paint});
            Field(Id,Face,Axes[L]*End);
        }
        Plane(2);Plane(3);
        const V Lit[]={Axes[U],Axes[W],-Axes[U],-Axes[W]};
        for(int K=0;K<4;++K)if(K!=Back && (K+1)%4!=Back)
            Veneer(Id,1,1,[&](int J,int N){return FSpot{Spot(2*K+1+N,J?1.:-1.),Lit[(K+N)%4],Paint};});
    }
    void Bedded(int Id,V Center,V Half,Tone Paint,FQuat R,bool Ends=false){Hewn(Id,Center,Half,Paint,R,Ends,1.5,true);}
    // A block that has gone soft along every edge. Bare leaves out its underside.
    void Soft(int Id,V Center,V Half,double Ease,Tone Paint,FQuat R=FQuat::Identity,bool Bare=true)
    {
        const double Size[]={Half.X,Half.Y,Half.Z};
        const V Axes[]={R.GetAxisX(),R.GetAxisY(),R.GetAxisZ()};
        // The corner that the bits of S name, on the face that Axis is square to.
        auto Spot=[&](int Axis,int S)
        {
            V P=Center;
            for(int K=0;K<3;++K)
            {
                const bool Up=(S>>K&1)!=0,Whole=K==Axis || (K==2 && !Up && Bare);
                P+=Axes[K]*((Up?1.:-1.)*(Whole?Size[K]:Size[K]-Ease));
            }
            return P;
        };
        auto Lit=[&](int Axis,int S){return Axes[Axis]*(S>>Axis&1?1.:-1.);};
        for(int Axis=0;Axis<3;++Axis)for(const int Up:{1,0})
        {
            if(Bare && Axis==2 && !Up)continue;
            const int Base=Up<<Axis,U=1<<(Axis+1)%3,W=1<<(Axis+2)%3;
            Quad(Id,Spot(Axis,Base),Spot(Axis,Base|(Up?U:W)),Spot(Axis,Base|U|W),Spot(Axis,Base|(Up?W:U)),Paint);
        }
        if(!Ornate)return;
        for(int Axis=0;Axis<3;++Axis)for(int Side=0;Side<4;++Side)
        {
            const int One=(Axis+1)%3,Two=(Axis+2)%3,Base=(Side&1)<<One|(Side>>1)<<Two;
            if(Bare && ((One==2 && !(Side&1)) || (Two==2 && !(Side>>1))))continue;
            Veneer(Id,1,1,[&](int J,int N){return FSpot{Spot(N?Two:One,Base|J<<Axis),Lit(N?Two:One,Base),Paint};});
        }
        auto& Mesh=Kit.Art(Id);
        for(int S=Bare?4:0;S<8;++S)
        {
            const int First=Mesh.P.Num();
            for(int Axis=0;Axis<3;++Axis)Mesh.Vertex(World(Spot(Axis,S)),Aim(Lit(Axis,S)),Paint);
            const bool Flip=(((Mesh.P[First+1]-Mesh.P[First])^(Mesh.P[First+2]-Mesh.P[First]))|(Mesh.N[First]+Mesh.N[First+1]+Mesh.N[First+2]))<0.;
            Mesh.Tri(First,First+(Flip?1:2),First+(Flip?2:1));
        }
    }
    // A lozenge with a full face. Only its middle stands Proud, but it is lit as if it swelled
    // from its very edge. Right and Rise reach out to two of its corners, and it looks along
    // Right crossed with Rise.
    void Boss(int Id,V Center,V Right,V Rise,double Proud,Tone Paint)
    {
        if(!Ornate)return;
        const V Out=(Right^Rise).GetSafeNormal(),Arms[]={-Rise,Right,Rise,-Right};
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Vertex(World(Center+Out*Proud),Aim(Out),Tint(Paint,1.08f));
        for(const V& Arm:Arms)Mesh.Vertex(World(Center+Arm),Aim((Out+Arm.GetSafeNormal()*.8).GetSafeNormal()),Tint(Paint,.9f));
        for(int K=0;K<4;++K)
        {
            const int One=First+1+K,Two=First+1+(K+1)%4;
            Mesh.Tri(First,Hand>0.?Two:One,Hand>0.?One:Two);
        }
    }
    void Boss(int Id,const FFace& F,double Out,double Side,double Up,double HalfW,double HalfH,double Proud,Tone Paint)
    {
        Boss(Id,F(Out,Side,Up),F.Turn.GetAxisY()*HalfW,V(0,0,HalfH),Proud,Paint);
    }
    // A row of small points below an edge that runs from A to B. Each of them is one Drop long.
    void Dags(int Id,V A,V B,V Drop,V Out,int Count,Tone Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Tipped=Out+Drop.GetSafeNormal()*.55;
        for(int K=0;K<=2*Count;++K)
        {
            const bool Tip=K%2==1;
            Mesh.Vertex(World(FMath::Lerp(A,B,.5*K/Count)+(Tip?Drop:V::ZeroVector)),Aim((Tip?Tipped:Out).GetSafeNormal()),Tint(Paint,Tip?1.06f:.84f));
        }
        const int Turn=(((B-A)^Drop)|Out)*Hand>0.?1:2;
        for(int K=0;K<2*Count;K+=2)Mesh.Tri(First+K,First+K+Turn,First+K+3-Turn);
    }

    // ---- Household things.

    // A turned bar on a face. It is as flat as a Plate, and lit as if it were round.
    void Bead(int Id,const FFace& F,double Out,double Side,double Up,double HalfW,double HalfH,Tone Paint)
    {
        const bool Upright=HalfH>HalfW;
        Veneer(Id,1,1,[&](int R,int N)
        {
            const double S=2.*N-1.,T=2.*R-1.;
            return FSpot{F(Out,Side+S*HalfW,Up+T*HalfH),F.Turn.RotateVector(V(1.,Upright?.95*S:0.,Upright?0.:.95*T)),Paint};
        });
    }
    // A pointed leaf on one sheet, seen from either side. Its corners climb the two edges by
    // turns, so the outline is round, and it arches up from its foot and over to its tip.
    void Blade(int Id,V Foot,V Tip,double Wide,V Out,Tone Paint)
    {
        if(!Ornate)return;
        const V Run=Tip-Foot,Way=Run.GetSafeNormal(),Side=(Way^Out).GetSafeNormal(),Lit=Side^Way;
        const double Bow=.4*Run.Size();
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        // How far along each corner stands, how far out, and its share of the light.
        static constexpr double Outline[][3]={{0.,0.,.8},{.22,-.8,.92},{.38,1.,.98},{.6,-.96,1.04},{.78,.66,1.08},{1.,0.,1.14}};
        for(const auto& Mark:Outline)
        {
            const double U=Mark[0];
            Mesh.Vertex(World(Foot+Run*U+Side*(Mark[1]*Wide)+Lit*(Bow*U*(1.-U))),Aim((Lit+Side*(.55*Mark[1])+Way*(U-.5)).GetSafeNormal()),Tint(Paint,float(Mark[2])));
        }
        for(int K=0;K<4;++K)
        {
            const int Turn=(K%2==1)==(Hand>0.)?1:0;
            Mesh.Tri(First+K,First+K+1+Turn,First+K+2-Turn);
        }
    }
    // An opening with a pointed head, painted on a face.
    void Niche(int Id,const FFace& F,double Out,double Side,double Up,double HalfW,double HalfH,Tone Paint)
    {
        static constexpr double Line[][2]={{-1.,-1.},{1.,-1.},{1.,.42},{.66,.76},{0.,1.},{-.66,.76},{-1.,.42}};
        FOutline Shape;
        for(const auto& Mark:Line)Shape.Add(FKnot{F(Out,Side+Mark[0]*HalfW,Up+Mark[1]*HalfH),Paint});
        Field(Id,Shape,F.Turn.GetAxisX());
    }
    // Thrown on a wheel: a full belly, and a neck that flares into a thick round lip. Neck and lip
    // go by the girth alone, so a squat pot has as good ones as a tall pot. The glaze of the lip
    // has run a little way down the shoulder, to an edge that wanders, but gilding ends at a clean
    // line. Behind the lip the throat goes down into the dark, where nothing shines. A broad pot
    // that stands on the ground has a low foot as well, and one more row to its lip.
    void Pot(int Id,V Foot,double Height,double Girth,Tone Body,Tone Lip)
    {
        if(!Ornate)return;
        const bool Broad=Girth>17.;
        const double G=Girth,Neck=Height-.36*G,Stand=Broad?.02*Height+.25:0.,Roll=.045*G+.25;
        // A slim one bends less from its foot to its neck, and needs fewer rows for it.
        const int Steps=Spokes(G),Belly=Broad || Height<2.5*G?6:5,Turns=Broad?3:2;
        const Tone Hollow(Tint(Body,.13f).Color,.92f);
        // From the ground, or the top of that foot, to the narrowest place of the neck.
        const V Side[]={V((Broad?.46:.5)*G,0,Stand),V(.77*G,0,.19*Neck),V(.96*G,0,.385*Neck),V(G,0,.575*Neck),
            V(.93*G,0,.703*Neck),V(.76*G,0,.82*Neck),V(.54*G,0,Neck-.126*G),V(.5*G,0,Neck)};
        TArray<FHoop> Rows;
        Rows.Reserve(24);
        if(Broad)Rows.Add(FHoop{.5*G,0.,Tint(Body,.6f)});
        for(int J=0;J<=Belly;++J)
        {
            // T counts the places of Side. The last one but one is where the two paints meet.
            const double T=6.*J/Belly;
            const V Spot=Sweep(Side,T/7.);
            Rows.Add(FHoop{Spot.X,Spot.Z,Tint(Body,float(1.12-(T<3.?.044:.016)*FMath::Square(T-3.)))});
        }
        const int Line=Rows.Num()-1;
        const FHoop Edge=Rows[Line];
        Rows.Add(FHoop{Edge.R,Edge.Z,Tint(Lip,.86f)});
        Rows.Add(FHoop{.5*G,Neck,Tint(Lip,.92f)});
        Rows.Add(FHoop{.54*G,Neck+.126*G,Tint(Lip,.97f)});
        // Round the lip, from its outer side over the top to the inner one.
        for(int J=0;J<=Turns;++J)
        {
            const double A=(Broad?.96:1.31)*J-.52;
            Rows.Add(FHoop{.66*G-Roll*(1.-cos(A)),Height-Roll*(1.-sin(A)),Tint(Lip,float(1.+.13*sin(A)))});
        }
        Rows.Add(FHoop{.43*G,Neck+.03*G,Mix(Lip,Hollow,.62)});
        Rows.Add(FHoop{0.,Neck-(Broad?.5:.3)*G,Hollow});

        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Cast(Id,Foot,Rows,Steps,-1.);
        if(Lip.Metal>.2f)return;
        // Nothing before the paints meet is a point or a keen edge, so each row is one ring there.
        // The corners of both paints slide along the clay together, mostly down, and take the
        // light of the place that they come to.
        const double Phase=.13*Foot.X+.21*Foot.Y;
        for(int K=0;K<Steps;++K)
        {
            const double A=UE_DOUBLE_TWO_PI*K/Steps,Slip=.2*sin(2.*A+Phase)+.13*sin(3.*A-1.7*Phase)-.12,Share=FMath::Abs(Slip);
            const int Here=First+Line*Steps+K,There=Slip<0.?Here-Steps:Here+2*Steps;
            Mesh.P[Here]=FMath::Lerp(Mesh.P[Here],Mesh.P[There],Share);
            Mesh.N[Here]=FMath::Lerp(Mesh.N[Here],Mesh.N[There],Share).GetSafeNormal();
            Mesh.P[Here+Steps]=Mesh.P[Here];
            Mesh.N[Here+Steps]=Mesh.N[Here];
        }
    }

    // Cord, paper and iron all share the panel they hang from. The paper is brightest above the
    // wick. People mostly see a lantern from below, so its foot is an iron ring round a lit floor.
    // Eye is the fitting at the top of the cord, for one that hangs from timber.
    void Lantern(int Id,V Hook,double Drop,double Size,uint32 Hue,bool Eye=true)
    {
        const V Heart=Hook-V(0,0,Drop);
        Kit.Kindle(Id,World(Heart),Size,Hue);
        if(!Ornate)return;
        constexpr int Folds=5;
        const double S=Size;
        const int Steps=Spokes(S);
        const Tone Iron(0x3f2741,.6f,.2f),Lower(Hue,.5f,0.f,.8f),Upper(0xffbd55,.5f,0.f,1.15f);
        // One skin of paper, which swells evenly from inside the foot to inside the cap.
        TArray<FHoop> Paper;
        Paper.Reserve(Folds+1);
        for(int K=0;K<=Folds;++K)
        {
            const double T=2.03*K/Folds-1.03;
            Paper.Add(FHoop{S*(.99-(T<0.?.38:.34)*FMath::Pow(FMath::Abs(T),2.2)),S*T,Mix(Lower,Upper,FMath::SmoothStep(-1.12,.68,T))});
        }
        Cast(Id,Heart,Paper,Steps,-1.);
        // The cap is flat below, and rolls over its brim to run up to the cord in one curve.
        Cast(Id,Heart,{{.6*S,.95*S,Tint(Iron,.8f)},{.775*S,.95*S,Tint(Iron,.9f)},{.8*S,.985*S,Tint(Iron,1.5f)},{.36*S,1.115*S,Tint(Iron,1.1f)},
            {1.,1.33*S,Iron}},Steps,-1.);
        // The floor, and the ring that holds it. The paper comes up out of the top of that ring.
        Cast(Id,Heart,{{0.,-1.07*S,Mix(Lower,Upper,.4)},{.45*S,-1.055*S,Lower},{.45*S,-1.055*S,Tint(Iron,.7f)},{.5*S,-1.13*S,Iron},
            {.69*S,-1.03*S,Tint(Iron,1.5f)},{.57*S,-.95*S,Iron}},Steps,-1.);
        // A drop of iron hangs from the middle of the floor.
        Cast(Id,Heart,{{0.,-1.27*S,Iron},{.1*S,-1.2*S,Tint(Iron,1.5f)},{.04*S,-1.125*S,Iron},{.12*S,-1.06*S,Tint(Iron,.9f)}},6,-1.);
        // The cord starts inside the cap, and its upper end is let into whatever holds it.
        if(Eye)Cast(Id,Heart,{{1.3,1.24*S,Iron},{1.3,Drop-2.4,Iron},{2.5,Drop-.3,Tint(Iron,1.2f)},{2.5,Drop+1.,Iron}},6,-1.);
        else Cast(Id,Heart,{{1.3,1.24*S,Iron},{1.3,Drop+1.,Iron}},6,-1.);
    }

    // A lit pane behind a carved screen. In an adobe house the screen is cut to an ogee.
    void Grille(int Id,const FFace& F,double Side,double Up,double HalfW,double HalfH,
                Tone Wood,Tone Pane,bool Framed,bool Ogee=false)
    {
        Plate(Id,F,1.,Side,Up,HalfW,HalfH,Pane);
        for(const int K:{-1,0,1})Bead(Id,F,2.6,Side+K*HalfW*.5,Up,2.4,HalfH,Wood);
        for(const int K:{-1,1})Bead(Id,F,2.2,Side,Up+K*HalfH*.36,HalfW,2.2,Wood);
        if(Ogee)for(const int K:{-1,1})
        {
            // One spandrel to each side of the point, spread from the corner of the frame.
            static constexpr double Line[][2]={{0.,1.},{.1,.8},{.3,.64},{.62,.46},{.86,.24},{1.,-.06}};
            FOutline Corner;
            Corner.Add(FKnot{F(3.2,Side+K*HalfW,Up+HalfH),Wood});
            for(const auto& Mark:Line)Corner.Add(FKnot{F(3.2,Side+K*HalfW*Mark[0],Up+HalfH*Mark[1]),Tint(Wood,1.25f)});
            Field(Id,Corner,F.Turn.GetAxisX());
        }
        Bedded(Id,F(5,Side,Up-HalfH-4),V(9,HalfW+10,5),Wood,F.Turn,true);
        if(!Framed)
        {
            // Indoors a slim round moulding runs up one side, over the top and down the other.
            for(const int Run:{-1,0,1})Veneer(Id,1,2,[&](int R,int N)
            {
                const double Far=3.6*N-2.,End=2.*R-1.,S=Run?Run:End,T=Run?End:1.;
                return FSpot{F(N==1?5.2:N?-.3:1.2,Side+S*(HalfW+Far),Up+(T>0.?HalfH+Far:-HalfH)),
                    F.Turn.RotateVector(V(N==1?1.:.35,Run*(N-1.),Run?0.:N-1.)),Tint(Wood,N==1?1.3f:.9f)};
            });
            return;
        }
        Bedded(Id,F(4,Side,Up+HalfH+4),V(7,HalfW+12,5),Wood,F.Turn,true);
        for(const int K:{-1,1})Bedded(Id,F(3,Side+K*(HalfW+4),Up),V(5,5,HalfH),Wood,F.Turn);
    }

    // Striped cloth from a high edge to a low one, with an underside and a hem of round tongues,
    // which hang from one sheet. It is full between its seams. Low-High crossed with B-A must
    // point up.
    void Sail(int Id,V HighA,V HighB,V LowA,V LowB,double Sag,int Stripes,double Hem,Tone One,Tone Two)
    {
        if(!Ornate)return;
        auto Cloth=[&](double S,double T)
        {
            return FMath::Lerp(FMath::Lerp(HighA,HighB,S),FMath::Lerp(LowA,LowB,S),T)-V(0,0,4.*Sag*T*(1.-T));
        };
        const V Span=(HighB-HighA).GetSafeNormal();
        for(int J=0;J<Stripes;++J)
        {
            const Tone Fabric=J%2?Two:One,Shaded=Tint(Fabric,.82f);
            for(const double Face:{1.,-1.})
                Veneer(Id,4,1,[&](int R,int N)
                {
                    const double S=double(J+N)/Stripes,T=R/4.;
                    const V Up=((Cloth(S,T+.02)-Cloth(S,T-.02))^Span).GetSafeNormal();
                    return FSpot{Cloth(S,T)-V(0,0,Face>0.?0.:1.6),(Up+Span*(.42*(2*N-1)))*Face,Face>0.?Fabric:Shaded};
                });
            if(Hem<=0.)continue;
            const V Left=Cloth(double(J)/Stripes,1.),Right=Cloth(double(J+1)/Stripes,1.),Out=(V(0,0,-1)^Span).GetSafeNormal();
            static constexpr double Tongue[][2]={{0.,0.},{.07,.46},{.25,.84},{.5,1.},{.75,.84},{.93,.46},{1.,0.}};
            FOutline Lappet;
            for(const auto& Mark:Tongue)Lappet.Add(FKnot{FMath::Lerp(Left,Right,Mark[0])-V(0,0,Hem*Mark[1]),Fabric});
            Field(Id,Lappet,Out);
        }
    }

    // Start and end are walkable points on the centreline.
    int Stairs(V Start,double Yaw,double Run,double Rise,double Width,Tone Treads,Tone Stringer)
    {
        return Kit.Stairs(Mirror(Start),Yaw*Hand,Run,Rise,Width,Treads,Stringer);
    }

    // A chest and the route that proves it can be reached travel together.
    // The last step is always 140 cm in front of the lid.
    void Room(V Foot,double Yaw,int Under,TArray<V> Feet)
    {
        Feet.Add(Foot+V(cos(Yaw),sin(Yaw),0)*140.);
        for(V& Step:Feet)Step=Mirror(Step);
        Kit.Chest(Mirror(Foot),Yaw*Hand,Under);
        Kit.Walk(MoveTemp(Feet));
    }
};

// A bent iron, stayed from below, holds a lantern clear of the wall. Both spring from one oval
// plate, and the lantern hangs from inside the iron.
static void Sconce(FPlot& H,int Id,const FFace& F,double Side,double Up,double Size,uint32 Hue)
{
    const double Reach=Size*1.9;
    const Tone Iron(0x3f2741,.6f,.2f);
    const V Aside=F.Turn.GetAxisY();
    const V Arm[]={F(-2,Side,Up-2),F(Reach*.5,Side,Up+2.6),F(Reach-2.,Side,Up+.4),F(Reach+4.4,Side,Up+4.6)};
    const V Stay[]={F(-2,Side,Up-15),F(Reach*.24,Side,Up-8),F(Reach*.56,Side,Up+1.6)};
    H.Weave(Id,2,12,ShutTip,-.3,[&](int R,int K)
    {
        // Its corners draw together toward the top and the bottom, where an oval bends most.
        const double B=UE_DOUBLE_TWO_PI*K/12.,A=B+.2*sin(2.*B),Far=R==0?1.:R==1?.74:0.;
        return FKnot{F(R==0?-.4:R==1?2.2:2.8,Side+5.*Far*cos(A),Up-8.5+11.5*Far*sin(A)),Tint(Iron,R?1.25f:.85f)};
    });
    H.Cord(Id,Arm,Aside,3.2,2.2,6,7,Iron);
    H.Cord(Id,Stay,Aside,2.2,1.8,3,6,Iron,false);
    H.Lantern(Id,F(Reach-3,Side,Up),Size*1.7,Size,Hue,false);
}

// A soft four-centred arch with an ogee tip, drawn inside a square-headed
// collider. Band adds a glazed surround on the outward face, rolled like a rope.
static void Arch(FPlot& H,int Id,const FFace& F,double Half,double Spring,double Rise,double Top,
                 double Depth,Tone Body,Tone Tiles,double Band)
{
    // S is -1 at one spring, 1 at the other and 0 at the point. The arch leaves its jambs
    // upright and bends over a round shoulder.
    auto Curve=[&](double S,double Grow)
    {
        const double A=FMath::Abs(S),Shoulder=.42*FMath::Sqrt(FMath::Max(0.,1.-A))*FMath::Pow(A,6.);
        const double Lift=.8*(1.-FMath::Pow(A,2.2))+.2*FMath::Pow(FMath::Max(0.,1.-2.6*A),1.4)+Shoulder;
        return FVector2D(S*(Half+Grow),Spring+Lift*(Rise+Grow*1.25));
    };
    // Its corners stand close together on the shoulder. The rest of a tiled one are as far
    // apart as its tiles, which are light and dark by turns.
    static constexpr double Plain[]={1.,.99,.955,.87,.7,.4,0.},Tiled[]={1.,.984,.945,.875,.75,.625,.5,.375,.25,.125,0.};
    const double* Stand=Band>0.?Tiled:Plain;
    const int Steps=int(Band>0.?UE_ARRAY_COUNT(Tiled):UE_ARRAY_COUNT(Plain))-1;
    auto Sheen=[](double S){return float(1.1-.18*FMath::Abs(FMath::Fmod(8.*(1.-FMath::Abs(S)),2.)-1.));};
    // Either face is one field of plaster, spread from its two upper corners.
    for(const double Back:{0.,-Depth})
    {
        FOutline Corners;
        TArray<int,TInlineAllocator<64>> Faces;
        for(const double S:{-1.,1.})Corners.Add(FKnot{F(Back,S*Half,Top),Body});
        for(int K=0;K<=2*Steps;++K)
        {
            const FVector2D P=Curve(K<Steps?-Stand[K]:Stand[2*Steps-K],0.);
            Corners.Add(FKnot{F(Back,P.X,P.Y),Body});
        }
        auto Close=[&](int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);};
        Close(0,2+Steps,1);
        for(int K=0;K<2*Steps;++K)Close(K<Steps?0:1,2+K,3+K);
        H.Field(Id,Corners,F.Turn.GetAxisX()*(Back<0.?-1.:1.),Faces);
    }
    // Both halves run from the spring to the point, and the point between them stays keen.
    for(const double Side:{-1.,1.})
    {
        const double Low=FMath::Min(Side,0.),High=FMath::Max(Side,0.);
        auto Away=[&](double S,double Grow)
        {
            const FVector2D Run=Curve(FMath::Min(High,S+.004),Grow)-Curve(FMath::Max(Low,S-.004),Grow);
            return F.Turn.RotateVector(V(0,-Run.Y,Run.X)).GetSafeNormal();
        };
        H.Veneer(Id,Steps,1,[&](int R,int N)
        {
            const double S=Side*Stand[R];
            const FVector2D P=Curve(S,0.);
            return FSpot{F(N?-Depth:0.,P.X,P.Y),-Away(S,0.),Tiles};
        });
        if(Band>0.)H.Veneer(Id,Steps,2,[&](int R,int N)
        {
            const double S=Side*Stand[R],Grow=.5*Band*N;
            const FVector2D P=Curve(S,Grow);
            return FSpot{F(N==1?3.2:N?.4:0.,P.X,P.Y),F.Turn.GetAxisX()*(N==1?1.:.4)+Away(S,Grow)*(N-1.),Tint(Tiles,Sheen(S))};
        });
    }
    // Close the ends and top for when a jamb or the deck has been shot away.
    H.Quad(Id,F(-Depth,-Half,Top),F(0,-Half,Top),F(0,Half,Top),F(-Depth,Half,Top),Body);
    H.Quad(Id,F(-Depth,-Half,Spring),F(0,-Half,Spring),F(0,-Half,Top),F(-Depth,-Half,Top),Body);
    H.Quad(Id,F(0,Half,Spring),F(-Depth,Half,Spring),F(-Depth,Half,Top),F(0,Half,Top),Body);
}

// The upright tiles belong to the masonry on either side of an arch. They carry its roll on
// down to the ground.
static void Jambs(FPlot& H,int Left,int Right,const FFace& F,double Half,double Spring,double Band,Tone Tiles)
{
    for(const double Side:{-1.,1.})H.Veneer(Side<0.?Left:Right,1,2,[&](int R,int N)
    {
        return FSpot{F(N==1?3.2:N?.4:0.,Side*(Half+.5*Band*N),R?Spring:0.),F.Turn.RotateVector(V(N==1?1.:.4,Side*(N-1.),0)),Tint(Tiles,R?.92f:.8f)};
    });
}

// A glazed coping, rounded off along both sides and closed at both ends. Its lips lie inside
// whatever it covers.
static void Coping(FPlot& H,int Id,V Lo,V Hi,Tone Glaze)
{
    const V Size=Hi-Lo,Mid((Lo.X+Hi.X)*.5,(Lo.Y+Hi.Y)*.5,Lo.Z);
    const bool Lengthwise=Size.X>Size.Y;
    const V Along=Lengthwise?V(1,0,0):V(0,1,0),Aside=V::UpVector^Along;
    const double Far=.5*(Lengthwise?Size.X:Size.Y),Wide=.5*(Lengthwise?Size.Y:Size.X),Tall=Size.Z;
    // From one lip over the top to the other.
    const double Section[][3]={{Wide-6.,0.,.7},{Wide,.18*Tall,.8},{Wide,.6*Tall,1.},{Wide-3.6,Tall,1.1},{3.6-Wide,Tall,1.1},{-Wide,.6*Tall,1.},{-Wide,.18*Tall,.8},{6.-Wide,0.,.7}};
    auto Spot=[&](int K,double End){return FKnot{Mid+Along*(End*Far)+Aside*Section[K][0]+V(0,0,Section[K][1]),Tint(Glaze,float(Section[K][2]))};};
    H.Weave(Id,1,7,Unrolled,.3,[&](int J,int K){return Spot(K,J?1.:-1.);});
    for(const double End:{-1.,1.})
    {
        FOutline Face;
        for(int K=0;K<8;++K)Face.Add(Spot(K,End));
        H.Field(Id,Face,Along*End);
    }
}
// One step of a battlement: two flat faces, and a rim that rolls over both upper corners.
// Foot is the middle of its base.
static void Step(FPlot& H,int Id,V Foot,V Along,double Half,double Deep,double Tall,double Round,Tone Paint)
{
    const V Aside=V::UpVector^Along;
    const double Line[][2]={{Half,0.},{Half,Tall-Round},{Half-Round,Tall},{Round-Half,Tall},{-Half,Tall-Round},{-Half,0.}};
    auto Spot=[&](int K,double Side){return FKnot{Foot+Along*Line[K][0]+Aside*(Side*Deep)+V(0,0,Line[K][1]),Paint};};
    for(const double Side:{-1.,1.})
    {
        FOutline Face;
        for(int K=0;K<6;++K)Face.Add(Spot(K,Side));
        H.Field(Id,Face,Aside*Side);
    }
    H.Weave(Id,1,5,Unrolled,.3,[&](int J,int K){return Spot(K,J?-1.:1.);});
}

// A roof edge on a centreline at deck level. The slots between merlons are
// far narrower than a shoulder, so one collider per run tells the truth.
static void Parapet(FPlot& H,int Id,V From,V To,Tone Clay,Tone Glaze,int Crest)
{
    const V Along=To-From,Mid=(From+To)*.5;
    const double Length=Along.Size();
    const FQuat R(V::UpVector,FMath::Atan2(Along.Y,Along.X));
    auto Rise=[&](double X,double Z){return Mid+R.RotateVector(V(X,0,Z));};
    const double Body=Crest?33.:46.;
    H.Block(Id,Rise(0,51),V(Length*.5,13,51),R);
    H.Box(Id,Rise(0,Body),V(Length*.5,13,Body),Clay,R);
    const V Way=Along/Length,Reach=V(FMath::Abs(Way.X),FMath::Abs(Way.Y),0)*(Length*.5)+V(FMath::Abs(Way.Y),FMath::Abs(Way.X),0)*16.;
    Coping(H,Id,Mid-Reach+V(0,0,2.*Body),Mid+Reach+V(0,0,2.*Body+8.),Glaze);
    if(!Crest)return;
    const V Aside=V::UpVector^Way;
    const int Count=FMath::Max(1,FMath::RoundToInt(Length/124.));
    const double Pitch=Length/Count,Half=Pitch*.5-7.;
    for(int K=0;K<Count;++K)
    {
        const double X=(K+.5)*Pitch-Length*.5;
        Step(H,Id,Rise(X,70),Way,Half,12,24,5.5,Clay);
        if(Crest==1)
        {
            Step(H,Id,Rise(X,92),Way,Half*.46,12,16,4.,Glaze);
            continue;
        }
        // A glazed horn, hollow along its sides and keen at its four corners.
        static constexpr double Spur[][3]={{1.,93.,.85},{.58,99.5,1.},{.26,106.,1.1},{0.,113.,1.2}};
        H.Weave(Id,3,4,ShutTip,.6,[&](int J,int N)
        {
            const double* Row=Spur[J];
            return FKnot{Rise(X,Row[1])+Way*((N==1 || N==2?1.:-1.)*Half*.62*Row[0])+Aside*((N<2?-1.:1.)*11.*FMath::Min(1.,1.25*Row[0])),Tint(Glaze,float(Row[2]))};
        });
    }
}

// Seven thick leaves, hollow above and keeled below, that bend up to a dark spine.
static void Agave(FPlot& H,int Id,V Foot,double Size,Tone Leaf)
{
    for(int K=0;K<7;++K)
    {
        const double A=K*2.399,Lift=K<4?.55:1.15,Reach=Size*(1.-.05*K);
        const V Ray(cos(A)*cos(Lift),sin(A)*cos(Lift),sin(Lift)),Side(-sin(A),cos(A),0),Over=Ray^Side;
        static constexpr double Rows[][3]={{0.,.085,1.2},{.36,.14,1.},{.74,.095,.95},{1.,0.,.45}};
        H.Weave(Id,3,4,ShutTip,-.3,[&](int R,int N)
        {
            const double U=Rows[R][0],Wide=Rows[R][1]*Size;
            const V Spine=Foot+Ray*(Reach*U)+Over*(Size*(.05*sin(UE_DOUBLE_PI*U)+.07*U*U*U));
            const V Arm=N%2?Over*(N==1?-.02*Wide:-.36*Wide):Side*((1-N)*Wide)+Over*(.16*Wide);
            return FKnot{Spine+Arm,Tint(Leaf,float(Rows[R][2]*(N==3?.6:N==1?.9:1.12)))};
        });
    }
}

// ---- Things that grow, and small goods.

// A cushion of leaves or blossom, flat below and heaped above. It is darkest underneath and in
// its folds, and loose leaves break up the rim. Every other tier is turned by half a step, so
// the corners never line up into ribs.
static void Bush(FPlot& H,int Id,V Center,V Size,Tone Leaf,int Key,int Cols,int Loose)
{
    if(!H.Ornate)return;
    constexpr int Tiers=5;
    static constexpr double Reach[]={0.,.74,1.,.84,.5,0.},Rise[]={-.58,-.66,-.08,.5,.88,1.};
    const double Phase=UE_DOUBLE_PI*Chance(Key);
    auto Rind=[&](int R,int K)
    {
        const bool Middle=R==0 || R==Tiers;
        const double A=UE_DOUBLE_TWO_PI*(K+.5*(R%2))/Cols,Heap=Middle?.6:FMath::Abs(sin(2.*A+Phase+.8*R)),Full=Reach[R]*(.84+.2*Heap);
        return FKnot{Center+V(cos(A)*Size.X*Full,sin(A)*Size.Y*Full,Size.Z*(Rise[R]+(R>2?.14*Heap:0.))),
                     Tint(Leaf,float(.68+.42*FMath::SmoothStep(-.6,.9,Rise[R])+.3*(Heap-.6)))};
    };
    H.Weave(Id,Tiers,Cols,ShutFoot|ShutTip,-.1,Rind);
    const double Broad=.5*(Size.X+Size.Y);
    for(int N=0;N<Loose;++N)
    {
        // Each leaf grows from a corner and hides it.
        const V Seat=Rind(2+N%2,int(Cols*(.618*N+.1*Chance(Key+N)))).P;
        const V Out=((Seat-Center)/(Size*Size)).GetSafeNormal(),Aside=(Out^V::UpVector).GetSafeNormal(),Fall=Out^Aside;
        const V Way=(Fall*(Fall.Z>0.?-1.:1.)+Out*.5+Aside*(1.4*Chance(Key+N+30)-.7)).GetSafeNormal();
        H.Blade(Id,Seat-Out*.8,Seat+Way*(Broad*(.26+.1*Chance(Key+N+60))),.085*Broad,Out,Tint(Leaf,1.12f));
    }
}
// A flower of five petals about a dark throat. Out is the way it looks.
static void Blossom(FPlot& H,int Id,V Center,V Out,double Size,Tone Petal,Tone Throat,double Turn)
{
    if(!H.Ornate)return;
    const V Side=(Out^V(.31,.17,.94)).GetSafeNormal(),Over=Out^Side;
    // It is woven from its rim in to the throat. Every petal has two round shoulders. The
    // notch after it lies a little lower.
    H.Weave(Id,1,15,ShutTip,-1.,[&](int R,int K)
    {
        if(R)return FKnot{Center,Throat};
        const bool Notch=K%3==2;
        const double A=Turn+UE_DOUBLE_TWO_PI*(K/3+(Notch?.5:K%3?.25:-.25))/5.,Far=Notch?.76:1.;
        return FKnot{Center+(Side*cos(A)+Over*sin(A))*(Size*Far)+Out*(Size*(Notch?.22:.34)),Tint(Petal,Notch?.86f:1.1f)};
    });
}
// A square cushion, fullest in the middle and drawn out at its four corners. A welt runs all the
// way round its seam.
static void Cushion(FPlot& H,int Id,V Foot,double Half,double Tall,double Turn,Tone Cloth)
{
    // How far out and how high each row lies, how far its corners are drawn out, and its shade.
    static constexpr double Rows[][4]={{.76,0.,.16,.6},{.97,.36,.34,.82},{1.03,.47,.4,1.2},{.96,.58,.34,.88},{.68,.98,.2,1.04},{0.,1.15,0.,1.08}};
    H.Weave(Id,5,12,ShutTip,-.3,[&](int R,int K)
    {
        // Two places keep a side straight, and the third is a corner. The top hangs a little there.
        const bool Corner=K%3==2;
        const double* Row=Rows[R];
        const double A=Turn+UE_DOUBLE_HALF_PI*(K/3)+(Corner?UE_DOUBLE_PI*.25:K%3?.36:-.36),Far=Half*Row[0]*(Corner?1.+Row[2]:1.015);
        return FKnot{Foot+V(cos(A)*Far,sin(A)*Far,Tall*Row[1]*(Corner && R==4?.86:1.)),Tint(Cloth,float(Row[3]))};
    });
}
// A flat loaf with a pale cross cut in its crust.
static void Loaf(FPlot& H,int Id,V Center,V Size,Tone Crust)
{
    static constexpr double Reach[]={.8,1.,.62,0.},Rise[]={-1.,-.1,.82,1.};
    H.Weave(Id,3,12,ShutTip,-.3,[&](int R,int K)
    {
        const double A=UE_DOUBLE_TWO_PI*K/12.;
        return FKnot{Center+V(cos(A)*Size.X*Reach[R],sin(A)*Size.Y*Reach[R],Size.Z*Rise[R]),Tint(Crust,R==0?.6f:R==3 || (R==2 && K%3==0)?1.45f:.95f)};
    });
}

// Fruit spread out to dry on a roof. It lies in low, uneven heaps, no deeper than the sole of
// a boot, and thins out toward a ragged rim.
static void Spread(FPlot& H,int Id,V Center,FVector2D Half,Tone Fruit,int Key)
{
    constexpr int Cells=7;
    H.Weave(Id,Cells,Cells,Unrolled,-1.,[&](int R,int K)
    {
        const int Own=Key+(Cells+2)*R+K;
        const double Heap=Chance(Own),S=2.*K/Cells-1.,T=2.*R/Cells-1.;
        if(R%Cells==0 || K%Cells==0)return FKnot{Center+V(S*Half.X,T*Half.Y,0.)*(1.-.09*Heap),Tint(Fruit,.8f)};
        // Every other corner is the top of a heap. The ones between are the folds round it, which
        // lie deeper in the shade. None of them keeps to its line.
        const bool Top=(R+K)%2==0;
        const V Spot((S+.1*(Chance(Own+101)-.5))*Half.X,(T+.1*(Chance(Own+202)-.5))*Half.Y,Top?2.+1.8*Heap:.5+.5*Heap);
        return FKnot{Center+Spot,Tint(Fruit,float(Top?1.02+.18*Heap:.76+.1*Heap))};
    });
}
// A string of peppers, hung up to dry under a beam. Each is full at its shoulder, curls in at the
// tip, and is still green at the stalk that ties it to the string.
static void Peppers(FPlot& H,int Id,V Hook,double Long,Tone Skin)
{
    constexpr int Count=6;
    // How far along a pepper each row lies, and how thick it is there.
    static constexpr double Rows[][2]={{0.,0.},{.34,3.5},{.66,2.9},{1.,0.}};
    const Tone Stalk(0x7d8a3a,.7f),Twine(0xb98a52,.9f);
    H.Cast(Id,Hook,{{.8,8.5-.8*Long,Twine},{.8,1.,Twine}},4,-1.);
    for(int K=0;K<Count && H.Ornate;++K)
    {
        const double A=2.4*K+Hook.X,Low=Long*(.08+.72*K/(Count-1.));
        const V Way(cos(A),sin(A),0),Aside(-Way.Y,Way.X,0),Pod[]={Hook-V(0,0,Low-9.),Hook+Way*5.4-V(0,0,Low),Hook+Way*4.6-V(0,0,Low+12.)};
        const Tone Flesh=Tint(Skin,K%2?.86f:1.1f);
        H.Weave(Id,3,5,ShutFoot|ShutTip,-1.,[&](int R,int N)
        {
            const double U=Rows[R][0],B=UE_DOUBLE_TWO_PI*N/5.;
            const V Run=(Sweep(Pod,U+.02)-Sweep(Pod,U-.02)).GetSafeNormal(),Over=(Aside-Run*(Aside|Run)).GetSafeNormal();
            return FKnot{Sweep(Pod,U)+((Over^Run)*cos(B)+Over*sin(B))*Rows[R][1],R?Flesh:Stalk};
        });
    }
}
// Eight round lobes to the basin and eight to the bowl above it, which stands on a turned stem.
// Water lies in both and falls from every lobe.
static void Fountain(FPlot& H,int Id,V Foot,Tone Glaze,Tone Cream)
{
    const Tone Water(0x35c4c0,.08f,.1f,.12f),Foam(0x9fe8e0,.08f,.1f,.16f),Deep=Tint(Glaze,.7f),Pale=Tint(Cream,1.06f);
    // Water meets the glaze all the way round, and none of its corners comes out behind it.
    auto Pool=[&](double Z,double Ridge,double Valley)
    {
        FOutline Rim;
        for(int K=0;K<16;++K)
        {
            const double A=UE_DOUBLE_PI*.125*K,Far=K%2?Valley:Ridge;
            Rim.Add(FKnot{Foot+V(cos(A)*Far,sin(A)*Far,Z),Water});
        }
        H.Field(Id,Rim,V::UpVector);
    };
    // Up the outside, over a rolled rim and down to just below the water.
    H.Lobed(Id,Foot,{{96.,-12.,Deep},{93.,35.,Glaze},{93.,35.,Tint(Cream,.8f)},{96.4,38.8,Cream},{96.2,44.,Cream},{92.8,46.6,Pale},
        {92.8,46.6,Pale},{79.,46.6,Cream},{79.,46.6,Glaze},{75.,36.,Deep}},{8,4,.06,.06,1.06f,.86f});
    Pool(37.,78.,75.5);
    H.Cast(Id,Foot,{{17.,34.,Tint(Cream,.8f)},{12.4,41.,Cream},{9.8,55.,Cream},{13.,73.,Pale},{8.8,86.,Cream},{13.4,99.,Tint(Cream,.8f)}},14,.2);
    H.Lobed(Id,Foot,{{12.,96.4,Deep},{31.,101.4,Tint(Glaze,.86f)},{46.,113.,Glaze},{46.,113.,Tint(Cream,.86f)},{48.2,116.4,Pale},{42.,117.,Cream},
        {42.,117.,Glaze},{40.,110.,Deep}},{8,4,.08,.08,1.06f,.86f});
    Pool(111.,42.,39.2);
    H.Cast(Id,Foot,{{7.,110.,Water},{2.7,121.,Water},{2.4,135.,Foam},{5.2,144.,Foam},{0.,148.,Foam}},8,-1.);
    for(int K=0;K<8;++K)
    {
        const double A=UE_DOUBLE_PI*.25*K;
        const V Way(cos(A),sin(A),0),Aside(-Way.Y,Way.X,0);
        // Over the lip, clear of the bowl and down to the basin: how far out and how high, half
        // the breadth, and how far it looks up.
        static constexpr double Fall[][4]={{45.,117.5,3.4,2.4},{49.4,116.6,3.2,.9},{55.4,96.,2.8,.2},{59.,37.,2.2,.1}};
        H.Veneer(Id,3,1,[&](int R,int N)
        {
            const double S=2.*N-1.;
            return FSpot{Foot+Way*Fall[R][0]+Aside*(S*Fall[R][2])+V(0,0,Fall[R][1]),Way+V(0,0,Fall[R][3])+Aside*(.5*S),R>1?Water:Foam};
        });
    }
}
// An old tree on two boughs, with three cushions of leaf.
static void Olive(FPlot& H,int Id,V Foot,Tone Bark,Tone Leaf)
{
    if(!H.Ornate)return;
    const V Stem[]={Foot+V(2,-2,44),Foot+V(-5,1,94),Foot+V(-6,6,150),Foot+V(-20,-8,190),Foot+V(-38,-26,232)},Fork[]={Foot+V(-6,6,138),Foot+V(14,17,178),Foot+V(40,33,226)};
    H.Weave(Id,8,9,ShutTip,-.2,[&](int R,int K)
    {
        // It is roped with bark, and spreads where it takes root.
        const double U=R/8.,A=UE_DOUBLE_TWO_PI*K/9.,Rope=cos(2.*A+8.*U),Girth=R==8?0.:FMath::Lerp(13.,5.6,FMath::Pow(U,.8))*(1.+.1*Rope+.08*sin(11.*U)+.5*exp(-14.*U));
        const V Run=(Sweep(Stem,U+.02)-Sweep(Stem,U-.02)).GetSafeNormal(),Sky(.94,.31,.14),Over=(Sky-Run*(Sky|Run)).GetSafeNormal();
        return FKnot{Sweep(Stem,U)+((Over^Run)*cos(A)+Over*sin(A))*Girth,Tint(Bark,float(1.+.18*Rope))};
    });
    H.Cord(Id,Fork,V(.94,.31,.14),8.,4.,4,5,Bark);
    Bush(H,Id,Foot+V(-40,-28,248),V(58,54,42),Leaf,11,14,7);
    Bush(H,Id,Foot+V(40,32,242),V(54,56,40),Tint(Leaf,.86f),23,14,7);
    Bush(H,Id,Foot+V(-2,-4,286),V(54,50,38),Tint(Leaf,1.16f),37,14,7);
}
// A beehive oven, still lit, with the first loaves out to cool.
static void Oven(FPlot& H,int Id,V Foot,Tone Clay,Tone Glaze,Tone Cream,Tone Dusk)
{
    const FFace Mouth(Foot,0.);
    // The upright wall keeps its plaster. A glazed belt covers the place where the dome leaves it.
    constexpr int Sides=28;
    H.Turned(Id,Foot,-10,31,82.6,82,Clay,Sides);
    H.Cast(Id,Foot,{{82.,30.,Clay},{80.,37.,Clay},{76.,49.,Clay},{67.,66.,Clay},{53.,83.,Tint(Clay,1.06f)},{32.,96.,Tint(Clay,1.1f)},{0.,103.,Tint(Clay,1.12f)}},Sides,-.2);
    H.Cast(Id,Foot,{{80.,25.4,Glaze},{84.6,27.4,Glaze},{84.6,34.4,Glaze},{79.,36.6,Glaze}},Sides,.2);
    H.Cob(Id,Foot+V(-24,0,80),82,FVector2D(17,17),FVector2D(12,12),Clay,15,4.);
    H.Soft(Id,Foot+V(-24,0,166),V(16,16,4),2.,Glaze,FQuat::Identity,false);
    H.Soft(Id,Foot+V(83,0,11),V(19,38,21),3.,Cream);
    // The mouth is a hood with a thick lip. Its dark back leans with the dome, just clear of
    // it, and the embers lie at the foot of that, clear of the belt.
    constexpr int Steps=8;
    constexpr double Front=90.,Sill=31.5;
    auto Vault=[&](int K,double Out,double Wide,double Tall)
    {
        const double A=UE_DOUBLE_PI*K/Steps;
        return Mouth(Out,-Wide*cos(A),Sill+Tall*sin(A));
    };
    auto Inner=[&](int K){return Vault(K,83.6-.33*41.*sin(UE_DOUBLE_PI*K/Steps),23.,41.);};
    auto Away=[&](int K){const double A=UE_DOUBLE_PI*K/Steps;return V(0,-cos(A),sin(A));};
    H.Veneer(Id,Steps,1,[&](int R,int N){return FSpot{Vault(R,N?Front:46.,31.,51.),Away(R)+V(N?.5:0.,0,0),Clay};});
    H.Veneer(Id,Steps,1,[&](int R,int N){return FSpot{Vault(R,Front,N?23.:31.,N?41.:51.),V(1,0,0)+Away(R)*(N?-.6:.6),Tint(Clay,1.08f)};});
    H.Veneer(Id,Steps,1,[&](int R,int N){return FSpot{N?Inner(R):Vault(R,Front,23.,41.),-Away(R),Tint(Clay,N?.22f:.7f)};});
    FOutline Throat;
    for(int K=0;K<=Steps;++K)Throat.Add(FKnot{Inner(K),Dusk});
    H.Field(Id,Throat,V(1,0,.33));
    H.Plate(Id,Mouth,85.4,0,38,18,6,Tone(0xff7a2a,.4f,0.f,1.6f));
    for(const int K:{-1,0,1})Loaf(H,Id,Foot+V(86,K*25,38),V(13,11,9),Tone(0xd98a3a,.8f));
}
// A rug hung over a plain parapet to air. It is one cloth from the hem behind, over the top
// and down the front, where slight folds deepen toward the other hem. Floor is the level that
// the parapet stands on, and F the face of the wall below it.
static void Rug(FPlot& H,int Id,const FFace& F,double Floor,double Half,Tone One,Tone Two)
{
    // How far out and how high each row lies, and how far it faces that way and up.
    static constexpr double Rows[][4]={{-31.,86.,-1.,.1},{-30.6,95.6,-1.,.4},{-26.4,101.,-.5,1.},{.4,101.,.5,1.},{4.6,96.,1.,.4},{5.2,86.,1.,.05},
        {5.4,74.,1.,0.},{4.8,36.,1.,0.},{5.6,-2.,1.,0.},{5.9,-14.,1.,0.},{6.4,-28.,1.,0.}};
    // The first and the last row of every stripe.
    static constexpr int Stripes[][2]={{0,5},{5,6},{6,8},{8,9},{9,10}};
    for(int K=0;K<int(UE_ARRAY_COUNT(Stripes));++K)H.Veneer(Id,Stripes[K][1]-Stripes[K][0],4,[&](int R,int N)
    {
        const double* Row=Rows[Stripes[K][0]+R];
        const double Side=.5*N-1.,Slack=FMath::Clamp((86.-Row[1])/114.,0.,1.),Wave=5.2*Side+1.;
        return FSpot{F(Row[0]+1.1*Slack*sin(Wave),Side*Half,Floor+Row[1]),F.Turn.RotateVector(V(Row[2],-.3*Slack*cos(Wave),Row[3])),
            Tint(K%2?Two:One,float(1.+.08*Slack*sin(Wave)))};
    });
}
// A rug with two bars along it, woven in one piece. Its edge is turned under all the way round.
// Across and Along reach from its middle to one side and to one end.
static void Carpet(FPlot& H,int Id,V Heart,V Across,V Along,double Bar,double Broad,Tone One,Tone Two)
{
    constexpr double Hem=2.,Thick=1.6;
    const double Wide=Across.Size(),Long=Along.Size();
    const V Side=Across/Wide,Way=Along/Long;
    const double Seams[]={-Wide,-Bar-Broad,Broad-Bar,Bar-Broad,Bar+Broad,Wide};
    for(int K=0;K<5;++K)
    {
        // Only the outer two strips have a hem along one side as well.
        const int Edge=K==0?-1:K==4?1:0;
        H.Veneer(Id,3,Edge?2:1,[&](int R,int N)
        {
            const int Col=Edge<0?N-1:N;
            const bool Selvage=Col<0 || Col>1,End=R%3==0;
            const double S=Seams[K+FMath::Clamp(Col,0,1)]+(Selvage?Edge*Hem:0.),T=(R<2?-1.:1.)*(Long+(End?Hem:0.));
            const V Lit=V::UpVector+Side*(Selvage?1.6*Edge:.05*(2*Col-1))+Way*(End?(R?1.6:-1.6):0.);
            return FSpot{Heart+Side*S+Way*T+V(0,0,End || Selvage?-1.2:Thick),Lit,Tint(K%2?Two:One,End || Selvage?.8f:1.f)};
        });
    }
}
// A hanging on a gilded rod, sewn from widths of cloth that are full between their seams. It goes
// over the rod, leans back to the wall as it falls, and ends in a row of small points. Middle and
// Rod give the middle of the rod on that face, Half is half its breadth and Hem the foot of it.
static void Hanging(FPlot& H,int Id,const FFace& F,double Middle,double Half,double Rod,double Hem,Tone One,Tone Two,Tone Crest,Tone Gold)
{
    // How far out and how high each row lies, and how far it looks up.
    const double Knee=.5*(Rod+Hem)-4.5,Rows[][3]={{4.,Rod+4.3,2.},{8.3,Rod,.3},{6.4,Rod-17.,.1},{4.6,Knee,.03},{3.4,Hem,.02}};
    static constexpr double Seams[]={-1.,-.64,-.49,-.163,.163,.49,.64,1.};
    for(int K=0;K<7;++K)H.Veneer(Id,4,1,[&](int R,int N)
    {
        return FSpot{F(Rows[R][0],Middle+Half*Seams[K+N],Rows[R][1]),F.Turn.RotateVector(V(1.,(.1+.09*R)*(2*N-1),Rows[R][2])),Tint(K%4==1?Two:One,R?1.f:.9f)};
    });
    // Three lozenges are sewn on. They lie as the cloth does, with a bend at the same height.
    auto Fall=[&](double Up)
    {
        return Up>Knee?FMath::Lerp(Rows[3][0],Rows[2][0],(Up-Knee)/(Rows[2][1]-Knee)):FMath::Lerp(Rows[4][0],Rows[3][0],(Up-Hem)/(Knee-Hem));
    };
    for(const int K:{-1,0,1})H.Veneer(Id,2,2,[&](int R,int N)
    {
        const double T=R-1.,S=R==1?N-1.:0.,Up=Knee+34.*T;
        const bool Full=R==1 && N==1;
        return FSpot{F(Fall(Up)+(Full?2.:.8),Middle+56.*K+24.*S,Up),F.Turn.RotateVector(V(1.,.55*S,.4*T)),Tint(Crest,Full?1.1f:.92f)};
    });
    H.Dags(Id,F(3.1,Middle-Half,Hem+.6),F(3.1,Middle+Half,Hem+.6),V(0,0,-9.4),F.Turn.GetAxisX(),14,Two);
    // The rod ends in a bud on either side, and rests on two roses.
    const double Long=2.*Half+10.;
    H.Cast(Id,F(4.,Middle-.5*Long,Rod),{{0.,-9.,Gold},{4.4,-5.,Gold},{2.9,-.6,Gold},{2.9,Long+.6,Gold},{4.4,Long+5.,Gold},{0.,Long+9.,Gold}},8,-1.,
        F.Turn*FQuat(V::ForwardVector,-UE_DOUBLE_HALF_PI));
    for(const double End:{-1.,1.})
        H.Cast(Id,F(0.,Middle+End*(Half+3.),Rod),{{6.2,-.4,Tint(Gold,.8f)},{0.,3.4,Gold}},8,-1.,F.Turn*FQuat(V::RightVector,UE_DOUBLE_HALF_PI));
}
// A doorstep of glazed tiles, rolled off along its four edges, with three lozenges let into it.
static void Doorstep(FPlot& H,int Id,V Foot,double HalfX,double HalfY,Tone Glaze,Tone Cream)
{
    constexpr double Roll=3.,Tall=2.6;
    H.Tile(Id,Foot+V(0,0,Tall),HalfX-Roll,HalfY-Roll,Glaze);
    for(int K=0;K<4;++K)
    {
        // Out is +X, +Y, -X and -Y by turns.
        const V Out=K%2?V(0,2-K,0):V(1-K,0,0),Along=V::UpVector^Out;
        const double Far=K%2?HalfY:HalfX,Wide=K%2?HalfX:HalfY;
        H.Veneer(Id,1,1,[&](int R,int N)
        {
            const double In=R?Roll:0.;
            return FSpot{Foot+Out*(Far-In)+Along*((2*N-1)*(Wide-In))+V(0,0,R?Tall:0.),Out*(R?.3:1.)+V(0,0,R?1.:.5),Tint(Glaze,R?1.1f:.78f)};
        });
    }
    const bool Lengthwise=HalfX>HalfY;
    for(const int K:{-1,0,1})H.Boss(Id,Foot+(Lengthwise?V(.6*HalfX*K,0,0):V(0,.6*HalfY*K,0))+V(0,0,Tall+.2),
        V(Lengthwise?22:13,0,0),V(0,Lengthwise?13:22,0),.9,Cream);
}

// Sunwash. Street, court, stair and terrace make one open loop. The sala and
// kitchen make a second one under cover, through three tiled arches.
static void Riad(FPlot& H,int Look)
{
    // Every opening, landing and roof below is measured from these.
    constexpr double Deck=332.,Soffit=308.,Clear=266.,Crown=592.,Sunk=-30.;
    constexpr double Run=458.,Toe=208.,Lane=110.,Breadth=184.,Quarter=UE_DOUBLE_PI*.5;
    static_assert(Deck/Run<=.74 && Breadth>=170.);
    static_assert(Clear>=260. && Soffit-22.>=260. && Crown-Deck>=255.);
    static_assert(Toe-Run==-250.);

    static constexpr uint32 Clays[]={0xe8ab63,0xdd9557,0xf0c486,0xdb8a5c,0xe4b476};
    static constexpr uint32 Glazes[]={0x1d64c8,0x1394ad,0x2f86da,0x2b50b4};
    static constexpr uint32 Weaves[][2]={{0xffb02e,0xfff0cf},{0xee5540,0xfff0cf},{0x1fa08c,0xffe7b0},
                                         {0xd8437c,0xffd27a},{0x4d58c0,0xffc65a}};
    const int Kiosk=Look%3,Court=Look/3%3,Crest=1+Look/2%2,Weave=(Look%5*2+Look/5%5)%5;
    const Tone Clay(Clays[Look%5],.93f),Plinth=Tint(Clay,.66f),Earthen=Tint(Clay,.86f);
    const Tone Glaze(Glazes[Look/3%4],.27f,.1f),Cream(0xf8e8c6,.42f),Stone(0xf0cf9a,.88f);
    const Tone Wood(0x5d303c,.78f),Cedar(0x9d5341,.83f),Gold(0xffb653,.36f,.51f,.14f);
    const Tone Amber(0xffb148,.31f,.22f,.69f),Fired(0xb5603f,.86f),Dusk(0x3a2340,.9f);
    const Tone ClothA(Weaves[Weave][0],.9f),ClothB(Weaves[Weave][1],.92f),Leaf(0x4f8f72,.7f);
    constexpr uint32 Coral=0xff5a3c;

    const FFace Street(V(160,0,0),0.),SouthOut(V(0,-640,0),-Quarter),SouthIn(V(0,-608,0),Quarter);
    const FFace WestOut(V(-640,0,0),UE_DOUBLE_PI),WestIn(V(-608,0,0),0.);
    const FFace NorthOut(V(0,470,0),Quarter),NorthIn(V(0,438,0),-Quarter),Salon(V(0,-16,0),-Quarter);

    // Paving. Terrain is the floor, so the only collider here is a buried
    // footing that neither boots, bullets nor the bots' chart can touch.
    const int Earth=H.Panel(Part::Masonry);
    H.Stop(Earth,V(-600,-600,-30),V(570,660,-8));
    H.Tile(Earth,V(-240,-312,.8),368,296,Tint(Fired,.82f));
    for(int I=0;I<7;++I)for(int J=I%2;J<6;J+=2)
        H.Tile(Earth,V(-555.4+I*105.1,-558.7+J*98.7,1.5),50,47,H.Worn(Fired,.09f));
    H.Tile(Earth,V(-445,227,.8),163,211,Fired);
    H.Tile(Earth,V(169,342,.6),419,326,Stone);
    H.Tile(Earth,V(-445,569,.6),195,99,Stone);
    H.Tile(Earth,V(345,-312,.6),185,296,Stone);
    Doorstep(H,Earth,V(144,-202,0),30,97,Glaze,Cream);
    Doorstep(H,Earth,V(604,322,0),34,99,Glaze,Cream);
    Doorstep(H,Earth,V(-266,318,0),30,91,Glaze,Cream);
    Doorstep(H,Earth,V(-445,0,0),99,30,Glaze,Cream);
    H.Turned(Earth,V(120,480,0),1.6,1.6,152,130,Glaze,44);

    // --- Ground floor masonry.
    const int South=H.Panel(Part::Masonry);
    H.Adobe(South,V(-640,-640,Sunk),V(160,-608,Soffit),H.Worn(Clay),2);
    H.Trim(South,V(-645,-647,-8),V(164,-636,38),Plinth);
    for(const double X:{-430.,-30.})
    {
        H.Grille(South,SouthOut,X,182,42,52,Wood,Amber,true,true);
        H.Grille(South,SouthIn,-X,182,42,52,Wood,Amber,false,true);
    }
    for(const double X:{-624.,-230.})
        H.Cob(South,V(X,-640,-20),322,FVector2D(34,27),FVector2D(18,6),Clay,3,7.);

    const int West=H.Panel(Part::Masonry);
    H.Mass(West,V(-640,-608,Sunk),V(-608,0,Soffit),H.Worn(Clay));
    H.Trim(West,V(-647,-608,-8),V(-636,0,38),Plinth);
    H.Grille(West,WestOut,440,196,42,46,Wood,Amber,true,true);
    H.Grille(West,WestIn,-440,196,42,46,Wood,Amber,false,true);
    // Shelves run back into the wall, and so do the shutters of the counter.
    H.Hewn(West,V(-592.5,-235,149.5),V(18.5,95,3.5),Cedar,FQuat::Identity,true,1.2,true);
    H.Pot(West,V(-590,-300,153),42,13,Glaze,Gold);
    H.Pot(West,V(-590,-240,153),30,15,Fired,Cream);
    H.Pot(West,V(-590,-178,153),48,12,Cream,Glaze);

    const int Pantry=H.Panel(Part::Masonry);
    H.Adobe(Pantry,V(-640,0,Sunk),V(-608,470,Soffit),H.Worn(Clay),8);
    H.Trim(Pantry,V(-647,0,-8),V(-636,475,38),Plinth);
    for(const double Z:{121.,181.})H.Hewn(Pantry,V(-593.5,150,Z),V(17.5,106,3),Cedar,FQuat::Identity,true,1.2,true);
    H.Pot(Pantry,V(-591,78,124),34,15,Fired,Cream);
    H.Pot(Pantry,V(-591,152,124),40,13,Glaze,Gold);
    H.Pot(Pantry,V(-591,222,124),30,16,Fired,Glaze);
    H.Pot(Pantry,V(-591,120,184),44,12,Cream,Glaze);

    const int Hearth=H.Panel(Part::Masonry);
    H.Adobe(Hearth,V(-608,438,Sunk),V(-250,470,Soffit),H.Worn(Clay),4);
    H.Trim(Hearth,V(-640,466,-8),V(-246,477,38),Plinth);
    H.Grille(Hearth,NorthOut,430,186,44,50,Wood,Amber,true,true);
    H.Grille(Hearth,NorthIn,-430,186,44,50,Wood,Amber,false,true);

    const int CookDoor=H.Panel(Part::Masonry);
    const FFace CookFace(V(-250,318,0),0.);
    H.Mass(CookDoor,V(-282,16,Sunk),V(-250,226,Soffit),Clay);
    H.Mass(CookDoor,V(-282,410,Sunk),V(-250,438,Soffit),Clay);
    H.Stop(CookDoor,V(-282,226,Clear),V(-250,410,Soffit));
    Arch(H,CookDoor,CookFace,92,238,54,Soffit,32,Clay,Glaze,12);
    Jambs(H,CookDoor,CookDoor,CookFace,92,238,12,Glaze);

    // The arch between sala and kitchen.
    const int Inner=H.Panel(Part::Masonry);
    const FFace InnerFace(V(-445,-16,0),-Quarter);
    H.Mass(Inner,V(-608,-16,Sunk),V(-545,16,Soffit),Clay);
    H.Mass(Inner,V(-345,-16,Sunk),V(-250,16,Soffit),Clay);
    H.Stop(Inner,V(-545,-16,Clear),V(-345,16,Soffit));
    Arch(H,Inner,InnerFace,100,238,54,Soffit,32,Clay,Glaze,14);
    Jambs(H,Inner,Inner,InnerFace,100,238,14,Glaze);

    // An L of masonry behind the stair turns the corner to the front door.
    const int Flank=H.Panel(Part::Masonry);
    H.Adobe(Flank,V(-250,-16,Sunk),V(160,16,Soffit),Clay,4);
    H.Mass(Flank,V(128,-104,Sunk),V(160,-16,Soffit),Clay);
    Sconce(H,Flank,Street,-48,234,13,Coral);
    Hanging(H,Flank,Salon,-80,92,252,121,ClothA,ClothB,Tone(Glaze.Color,.88f),Gold);

    // The counter window is a real opening, 105 cm to its sill.
    const int Facade=H.Panel(Part::Masonry);
    H.Mass(Facade,V(128,-608,Sunk),V(160,-300,104),Clay);
    H.Mass(Facade,V(128,-608,104),V(160,-540,236),Clay);
    H.Mass(Facade,V(128,-370,104),V(160,-300,236),Clay);
    H.Mass(Facade,V(128,-608,236),V(160,-300,Soffit),Clay);
    H.Soft(Facade,V(147,-455,102.5),V(25,95,3.5),1.7,Glaze,FQuat::Identity,false);
    H.Hewn(Facade,V(145.5,-455,239),V(20.5,99,6),Wood,FQuat::Identity,true);
    for(const double Y:{-590.,-364.})
    {
        H.Hewn(Facade,V(161,Y+22,170),V(4,22,62),Glaze,FQuat::Identity,true,1.2,true);
        // Two raised panels to a leaf, each given by its diagonals.
        for(const int K:{-1,1})H.Boss(Facade,Street(5.2,Y+22,170+K*30),V(0,16,20),V(0,-16,20),1.8,Tint(Glaze,.76f));
    }
    const int Lintel=H.Panel(Part::Masonry,{Facade,Flank});
    const FFace DoorFace(V(160,-202,0),0.);
    H.Stop(Lintel,V(128,-300,Clear),V(160,-104,Soffit));
    Arch(H,Lintel,DoorFace,98,238,54,Soffit,32,Clay,Glaze,14);
    Jambs(H,Facade,Flank,DoorFace,98,238,14,Glaze);

    // --- Three decks. Poles run through the walls and show outside.
    const int DeckW=H.Panel(Part::Floor,{South,West,Inner});
    H.Mass(DeckW,V(-646,-646,Soffit),V(-250,0,Deck),Earthen);
    for(const double X:{-560.,-440.,-320.})H.Pole(DeckW,V(X,-674,297.5),V(X,-4,297.5),11.5,11.5,Wood,12);
    H.Lantern(DeckW,V(-440,-250,286),27,17,0xff8a34);
    Carpet(H,DeckW,V(-450,-300,Deck),V(120,0,0),V(0,170,0),84,12,ClothA,ClothB);

    const int DeckE=H.Panel(Part::Floor,{South,Facade,Flank});
    H.Mass(DeckE,V(-250,-646,Soffit),V(166,16,Deck),Earthen);
    for(const double X:{-190.,-70.,50.})H.Pole(DeckE,V(X,-674,297.5),V(X,-4,297.5),11.5,11.5,Wood,12);
    H.Lantern(DeckE,V(-70,-440,286),27,17,0xff8a34);

    const int DeckK=H.Panel(Part::Floor,{Pantry,Hearth,CookDoor,Inner});
    H.Mass(DeckK,V(-646,0,Soffit),V(-250,476,Deck),Earthen);
    for(const double Y:{112.,238.,364.})H.Pole(DeckK,V(-674,Y,297.5),V(-262,Y,297.5),11.5,11.5,Wood,12);
    for(const int K:{0,1,2})Peppers(H,DeckK,V(-583+K*24,238,289),61+K%2*14,Tone(K%2?0xffa733:0xe2402e,.5f));
    // Peppers and apricots drying in the sun by the west parapet.
    for(const int K:{0,1})Spread(H,DeckK,V(-560,250+K*110,Deck+.9),FVector2D(42,46),Tone(K?0xffa02c:0xd93a2b,.8f),90+40*K);

    // --- One flight against the flank. Masonry closes the space below it.
    const int Steps=H.Stairs(V(Toe,Lane,0),UE_DOUBLE_PI,Run,Deck,Breadth,Stone,Clay);
    H.Stop(Steps,V(-250,18,Sunk),V(-110,202,206));
    H.Stop(Steps,V(-110,18,Sunk),V(30,202,105));
    const int Treads=FMath::CeilToInt(Deck/17.);
    for(int K=0;K<Treads;++K)
        H.Plate(Steps,FFace(V(Toe-K*Run/Treads+1.,Lane,0),0.),0,0,(K+.5)*Deck/Treads,80,Deck*.5/Treads-1.4,K%2?Cream:Glaze);
    const FFace Wedge(V(0,202,0),Quarter);
    H.Facet(Steps,V(177,202,0),V(-250,202,0),V(-250,202,310),Clay);
    for(const int K:{0,1,2})H.Boss(Steps,Wedge,.4,202-K*78,112-K*28,24-K*4,38-K*8,3.4,Glaze);

    // --- Parapets. Outer runs carry the merlons, inner ones stay plain.
    const int RimW=H.Panel(Part::Masonry,{DeckW,DeckK});
    Parapet(H,RimW,V(-627,-640,Deck),V(-627,470,Deck),H.Worn(Clay),Glaze,Crest);
    const int RimS=H.Panel(Part::Masonry,{DeckW,DeckE});
    Parapet(H,RimS,V(-614,-627,Deck),V(160,-627,Deck),H.Worn(Clay),Glaze,Crest);
    const int RimK=H.Panel(Part::Masonry,{DeckK});
    Parapet(H,RimK,V(-614,457,Deck),V(-250,457,Deck),Clay,Glaze,Crest);
    Parapet(H,RimK,V(-263,206,Deck),V(-263,444,Deck),Clay,Glaze,0);
    // A rug airing over the edge, above the kitchen door.
    Rug(H,RimK,CookFace,Deck,46,ClothA,ClothB);
    const int RimE=H.Panel(Part::Masonry,{DeckE});
    Parapet(H,RimE,V(147,-614,Deck),V(147,16,Deck),H.Worn(Clay),Glaze,Crest);
    Parapet(H,RimE,V(-250,3,Deck),V(134,3,Deck),Clay,Glaze,0);
    const FQuat Outward(V::RightVector,Quarter);
    H.Cast(RimE,V(159,-202,Deck+46),{{34.6,-1.,Gold},{34.,5.,Gold},{31.6,7.8,Gold},{29.2,6.6,Gold},{28.8,6.2,Glaze},{0.,7.8,Tint(Glaze,1.15f)}},20,.3,Outward);
    H.Boss(RimE,DoorFace,6.9,0,Deck+46,17,25,2.4,Cream);

    // --- Terrace kiosk. Three crowns share one footprint, height and route.
    const bool Pergola=Kiosk==1;
    const Part Frame=Pergola?Part::Timber:Part::Masonry;
    const int PierN=H.Panel(Frame,{DeckE}),PierS=H.Panel(Frame,{DeckE});
    const double Girth=Pergola?8.:18.;
    for(const double X:{-122.,146.})
    for(const bool Outer:{false,true})
    {
        const int Id=Outer?PierS:PierN;
        const double Y=Outer?-626.:-358.;
        if(Pergola)
        {
            H.Stop(Id,V(X-Girth,Y-Girth,Deck),V(X+Girth,Y+Girth,Crown));
            H.Hewn(Id,V(X,Y,(Deck+Crown)*.5),V(Girth,Girth,(Crown-Deck)*.5),Wood);
            continue;
        }
        H.Adobe(Id,V(X-Girth,Y-Girth,Deck),V(X+Girth,Y+Girth,Crown),Clay,15,4.5);
        H.Soft(Id,V(X,Y,Crown-41),V(Girth+4,Girth+4,5),2.4,Glaze,FQuat::Identity,false);
    }
    const int Canopy=H.Panel(Part::Roof,{PierN,PierS},Pergola?80:0);
    const V Heart(12,-492,0);
    if(Pergola)
    {
        H.Stop(Canopy,V(-156,-653,Crown),V(180,-331,Crown+27));
        for(const double Y:{-626.,-358.})H.Hewn(Canopy,V(12,Y,Crown+7),V(174,9,7),Wood,FQuat::Identity,true);
        for(const double X:{-122.,146.})H.Hewn(Canopy,V(X,-492,Crown+20.5),V(9,173,6.5),Cedar,FQuat::Identity,true);
        H.Sail(Canopy,V(-156,-653,Crown+32),V(-156,-331,Crown+32),V(180,-653,Crown+32),V(180,-331,Crown+32),
               11,7,24,ClothA,ClothB);
        H.Lantern(Canopy,V(12,-358,Crown),34,15,Coral);
        H.Lantern(Canopy,V(146,-492,Crown+14),48,15,Coral);
    }
    else
    {
        H.Mass(Canopy,V(-152,-656,Crown),V(176,-328,Crown+20),Earthen);
        const FFace Openings[]={FFace(V(154,-492,0),0.),FFace(V(12,-350,0),Quarter),
                                FFace(V(-130,-492,0),UE_DOUBLE_PI),FFace(V(12,-634,0),-Quarter)};
        for(const FFace& F:Openings)Arch(H,Canopy,F,116,Crown-36,30,Crown,16,Clay,Glaze,0);
        if(Kiosk==0)
        {
            H.Stop(Canopy,V(-78,-582,Crown+20),V(102,-402,Crown+124));
            // Ten round lobes run up the dome from a cream moulding to a gilt finial. The moulding
            // reaches in under the valleys between them. The foot of the finial laps over the
            // crown, where they all run out.
            const V Eaves=Heart+V(0,0,Crown);
            H.Cast(Canopy,Eaves,{{138.,19.4,Tint(Cream,.74f)},{141.4,25.6,Cream},{138.4,33.6,Tint(Cream,1.04f)},{127.,39.4,Tint(Cream,.84f)}},36,.2);
            H.Lobed(Canopy,Eaves,{{133.,34.,Tint(Glaze,.78f)},{131.,54.,Tint(Glaze,.93f)},{125.,72.,Glaze},{114.,90.,Glaze},{97.,108.,Glaze},
                {72.5,128.6,Tint(Glaze,1.03f)},{43.5,145.9,Tint(Glaze,1.05f)},{12.,157.3,Tint(Glaze,.8f)}},{10,4,.035,.035,1.1f,.84f});
            H.Cast(Canopy,Eaves,{{15.4,153.6,Tint(Gold,.6f)},{15.,157.6,Gold},{6.4,161.2,Tint(Gold,.85f)},{4.,165.4,Tint(Gold,.7f)},{11.,172.,Gold},{13.6,180.6,Gold},
                {10.6,189.,Tint(Gold,1.1f)},{3.6,194.6,Tint(Gold,.75f)},{5.4,199.,Gold},{0.,209.,Tint(Gold,1.12f)}},12,.3);
        }
        else
        {
            // A wind catcher, with slots for all four breezes.
            H.Adobe(Canopy,V(-88,-592,Crown+20),V(112,-392,Crown+154),Clay,15,8.);
            for(const int K:{0,1,2,3})
            {
                const FFace F(Heart,K*Quarter);
                H.Plate(Canopy,F,100.9,0,Crown+92,76,50,Glaze);
                for(const int S:{-1,0,1})H.Niche(Canopy,F,101.8,S*46,Crown+92,13,40,Dusk);
            }
            H.Soft(Canopy,Heart+V(0,0,Crown+159),V(109,109,5),2.6,Glaze,FQuat::Identity,false);
            for(const double X:{-70.,94.})for(const double Y:{-574.,-410.})
            {
                // A clay horn at each corner. It leans out a little on its way up.
                const V Lean(X<Heart.X?-1.:1.,Y<Heart.Y?-1.:1.,0);
                static constexpr double Rows[][3]={{20.,0.,.86},{15.,.42,1.},{8.6,.8,1.06},{0.,1.,1.1}};
                H.Weave(Canopy,3,9,ShutTip,-.2,[&](int R,int K)
                {
                    const double A=UE_DOUBLE_TWO_PI*K/9.,U=Rows[R][1];
                    return FKnot{V(X,Y,Crown+162.+37.*U)+Lean*(5.*U*U)+V(cos(A),sin(A),0)*Rows[R][0],Tint(Clay,float(Rows[R][2]))};
                });
            }
        }
    }

    // --- Three rooms, reached by three different ways in.
    H.Room(V(-505,-480,0),0.,INDEX_NONE,{V(1290,-202,0),V(300,-202,0),V(40,-202,0)});
    H.Room(V(-535,360,0),0.,INDEX_NONE,{V(-1200,569,0),V(-330,569,0),V(-160,569,0),V(-160,318,0),V(-330,318,0)});
    H.Room(V(60,-490,Deck),UE_DOUBLE_PI,DeckE,{V(1290,322,0),V(604,322,0),V(400,322,0),V(300,Lane,0),
        V(Toe,Lane,0),V(Toe-Run,Lane,Deck),V(-345,Lane,Deck),V(-345,-200,Deck),V(-260,-490,Deck)});

    // --- Court walls and the street gate.
    const int GateS=H.Panel(Part::Masonry),GateN=H.Panel(Part::Masonry);
    const FFace GateFace(V(632,322,0),0.);
    H.Adobe(GateS,V(588,-16,Sunk),V(620,166,216),Clay,2);
    H.Adobe(GateS,V(576,166,Sunk),V(632,222,296),Clay,3);
    H.Adobe(GateN,V(576,422,Sunk),V(632,478,296),Clay,12);
    H.Adobe(GateN,V(588,478,Sunk),V(620,700,216),Clay,4);
    Coping(H,GateS,V(583,-21,216),V(625,166,225),Glaze);
    Coping(H,GateN,V(583,478,216),V(625,705,225),Glaze);
    H.Trim(GateS,V(616,-16,-8),V(627,166,38),Plinth);
    H.Trim(GateN,V(616,478,-8),V(627,704,38),Plinth);
    Sconce(H,GateS,GateFace,-131,252,13,Coral);
    Sconce(H,GateN,GateFace,131,252,13,Coral);
    const int Portal=H.Panel(Part::Masonry,{GateS,GateN});
    H.Stop(Portal,V(576,158,Clear+2),V(632,486,372));
    H.Soft(Portal,V(604,322,320),V(32,164,24),4.,Clay,FQuat::Identity,false);
    Coping(H,Portal,V(568,154,344),V(640,490,352),Glaze);
    Step(H,Portal,V(604,322,350),V(0,1,0),60,24,24,6.,Clay);
    Step(H,Portal,V(604,322,372),V(0,1,0),30,20,21,7.,Glaze);
    Arch(H,Portal,GateFace,100,238,54,296,56,Clay,Glaze,14);
    Jambs(H,GateS,GateN,GateFace,100,238,14,Glaze);
    for(int K=-3;K<=3;++K)H.Boss(Portal,GateFace,4.3,K*42,320,13,17,2.2,K%2?Cream:Glaze);

    // The garden wall stops short of the kitchen, leaving a 198 cm back way.
    const int Garden=H.Panel(Part::Masonry);
    H.Adobe(Garden,V(-290,668,Sunk),V(588,700,216),H.Worn(Clay),9);
    Coping(H,Garden,V(-294,663,216),V(588,705,225),Glaze);
    for(const int K:{0,1,2,3})
        Bush(H,Garden,V(330+K*52,682+K%2*8,228+K%3*9),V(36,24,21),Tone(K%2?0xe04a8c:0xf06aa0,.8f),41+K,9,5);
    for(const int K:{0,1})Bush(H,Garden,V(356+K*104,684,213),V(44,23,26),Leaf,61+K,9,4);

    // A low bed of agaves divides porch and court. It can be vaulted.
    const int Hedge=H.Panel(Part::Masonry);
    H.Mass(Hedge,V(160,-16,Sunk),V(588,16,92),Clay);
    Coping(H,Hedge,V(160,-21,92),V(583,21,100),Glaze);
    H.Tile(Hedge,V(372,0,100.8),206,13,Dusk);
    for(const int K:{0,1,2})Agave(H,Hedge,V(236+K*138,0,99),54+K%2*14,Leaf);
    for(const int K:{0,1,2,3,4})H.Boss(Hedge,Salon,.4,212+K*81,50,22,22,2.8,K%2?Cream:Glaze);

    // --- Porch. The hem still clears 244 cm at its lowest point.
    const int Awning=H.Panel(Part::Roof,{},70);
    for(const double Y:{-600.,-40.})
    {
        H.Stop(Awning,V(494,Y-6,-20),V(506,Y+6,256));
        H.Hewn(Awning,V(500,Y,118),V(6,6,138),Wood);
    }
    H.Hewn(Awning,V(503,-320,259),V(7,296,5),Cedar,FQuat::Identity,true);
    H.Trim(Awning,V(160,-610,292),V(170,-30,303),Cedar);
    H.Sail(Awning,V(166,-608,304),V(166,-32,304),V(508,-608,266),V(508,-32,266),9,9,21,ClothA,ClothB);
    H.Block(Awning,V(337,-320,281),V(171,288,3.5),FQuat(V::RightVector,FMath::Atan2(38.,342.)));
    for(const double Y:{-450.,-354.})H.Lantern(Awning,V(503,Y,254),24,13,0xffa23c);

    const int Wares=H.Panel(Part::Prop);
    H.Stop(Wares,V(170,-604,-10),V(250,-524,70));
    H.Pot(Wares,V(198,-580,0),78,25,Fired,Cream);
    H.Pot(Wares,V(232,-546,0),54,19,Glaze,Gold);
    // A basket of apricots. Its canes pass over and under each other, light and dark by turns, and
    // are bound off with a rolled rim.
    const V Basket(190,-536,0);
    const Tone Apricot(0xffa02c,.6f);
    const int Canes=Spokes(20.6);
    H.Weave(Wares,2,Canes,0,-1.,[&](int R,int K)
    {
        static constexpr double Wicker[][2]={{13.6,0.},{17.2,10.5},{19.5,22.}};
        const double A=UE_DOUBLE_TWO_PI*K/Canes;
        return FKnot{Basket+V(cos(A)*Wicker[R][0],sin(A)*Wicker[R][0],Wicker[R][1]),Tint(Cedar,(R+K)%2?1.2f:.7f)};
    });
    H.Cast(Wares,Basket,{{19.3,21.4,Tint(Cedar,.9f)},{21.,24.,Tint(Cedar,1.35f)},{18.8,25.6,Tint(Cedar,1.1f)},{0.,22.,Tint(Cedar,.4f)}},Canes,-1.);
    for(int K=0;K<5;++K)
    {
        const double Far=K<4?9.4:0.;
        H.Cast(Wares,Basket+V(cos(1.57*K)*Far,sin(1.57*K)*Far,K<4?26.:31.5),{{0.,-6.4,Tint(Apricot,.7f)},{7.,-3.2,Tint(Apricot,.84f)},{7.6,.6,Tint(Apricot,K%2?.92f:1.06f)},
            {5.2,4.9,Tint(Apricot,1.12f)},{0.,6.2,Tint(Apricot,1.05f)}},10,-1.);
    }

    // --- Sala furniture stays 160 cm from the line between door and chest.
    const int Table=H.Panel(Part::Prop);
    const V Tray(-60,-470,0);
    H.Stop(Table,V(-102,-512,-10),V(-18,-428,38));
    H.Cast(Table,Tray,{{46.,29.,Tint(Cedar,.7f)},{52.4,31.4,Cedar},{52.4,36.,Tint(Cedar,1.1f)},{50.,38.,Tint(Cedar,1.2f)}},26,.2);
    H.Disc(Table,Tray+V(0,0,38),50,Cedar,26);
    H.Cast(Table,Tray,{{23.,0.,Wood},{21.,3.,Wood},{10.4,10.,Wood},{9.4,18.,Wood},{15.,26.,Wood},{30.,30.4,Wood}},14,.2);
    H.Pot(Table,Tray+V(8,5,38),26,10,Glaze,Gold);
    Carpet(H,Table,Tray+V(0,0,1.4),V(0,118,0),V(138,0,0),92,9,ClothA,ClothB);
    for(const int K:{0,1,2})
    {
        const double A=.6+K*2.1;
        Cushion(H,Table,Tray+V(cos(A)*88,sin(A)*88,.8),24,14.4,A,K==1?ClothA:ClothB);
    }

    // --- The heart of the court changes with the edition.
    const V Basin(120,480,0);
    const int Centre=H.Panel(Part::Masonry);
    if(Court==0)
    {
        H.Stop(Centre,V(44,404,-20),V(196,556,46));
        H.Stop(Centre,V(84,444,46),V(156,516,114));
        Fountain(H,Centre,Basin,Glaze,Cream);
    }
    else if(Court==1)
    {
        H.Adobe(Centre,V(50,410,-20),V(190,550,42),Clay,15);
        H.Soft(Centre,V(120,480,46),V(75,75,4),1.8,Glaze,FQuat::Identity,false);
        H.Tile(Centre,V(120,480,50.8),58,58,Dusk);
        H.Stop(Centre,V(106,466,50),V(134,494,214));
        Olive(H,Centre,Basin,Cedar,Leaf);
    }
    else
    {
        H.Stop(Centre,V(62,422,-20),V(204,538,92));
        H.Stop(Centre,V(78,462,92),V(114,498,168));
        Oven(H,Centre,Basin,Clay,Glaze,Cream,Dusk);
    }
}

// A painted batten between two points on a face, for two triangles.
static void Bar(FPlot& H,int Id,const FFace& F,double Out,FVector2D From,FVector2D To,double Half,Tone Paint)
{
    const FVector2D Along=(To-From).GetSafeNormal(),Wide(-Along.Y*Half,Along.X*Half);
    const FVector2D A=From-Wide,B=To-Wide,D=To+Wide,E=From+Wide;
    H.Quad(Id,F(Out,A.X,A.Y),F(Out,B.X,B.Y),F(Out,D.X,D.Y),F(Out,E.X,E.Y),Paint);
}
// The same line as a board nailed on, with its edges rubbed down. Its middle is flat and stands
// Proud of the face. An end that runs in under another board can stay open.
static void Batten(FPlot& H,int Id,const FFace& F,double Out,double Proud,FVector2D From,FVector2D To,double Half,bool Closed,Tone Paint)
{
    constexpr double Ease=1.4;
    const FVector2D Along=(To-From).GetSafeNormal(),Aside(-Along.Y,Along.X);
    const int Last=Closed?3:1;
    H.Veneer(Id,Last,3,[&](int R,int N)
    {
        // Which way this corner slopes, along the board and across it, if it does.
        const double T=Closed && R%3==0?(R?1.:-1.):0.,S=N%3==0?(N?1.:-1.):0.;
        const bool Rubbed=T!=0. || S!=0.;
        const FVector2D Spot=(2*R>Last?To:From)+Along*(Closed && T==0.?(R==1?Ease:-Ease):0.)+Aside*((N<2?-1.:1.)*(Half-(S==0.?Ease:0.)));
        const FVector2D Lean=(Along*T+Aside*S)*1.2;
        return FSpot{F(Out+(Rubbed?0.:Proud),Spot.X,Spot.Y),F.Turn.RotateVector(V(1.,Lean.X,Lean.Y)),Tint(Paint,Rubbed?.84f:1.f)};
    });
}

// The same line as a square timber, for braces seen from every side.
static void Strut(FPlot& H,int Id,const FFace& F,double Out,FVector2D From,FVector2D To,double Half,Tone Paint)
{
    const FVector2D Along=To-From,Mid=(From+To)*.5;
    H.Hewn(Id,F(Out,Mid.X,Mid.Y),V(Half,Along.Size()*.5,Half),Paint,
           F.Turn*FQuat(V::ForwardVector,FMath::Atan2(Along.Y,Along.X)),true,1.2);
}

// Hay pressed square, with its edges rubbed round. Two loops of twine run up the front, over
// the top and down the back. Bare leaves out the underside.
static void Bale(FPlot& H,int Id,const FFace& F,V Center,V Half,Tone Hay,bool Bare=true)
{
    constexpr double Ease=4.6;
    const Tone Twine(0xb4532f,.8f);
    H.Soft(Id,F(Center.X,Center.Y,Center.Z),Half,Ease,Hay,F.Turn,Bare);
    // Each place on a loop, and the way it faces there.
    const double Loop[][4]={{Half.X,-Half.Z,1.,0.},{Half.X,Half.Z-Ease,.95,.3},{Half.X-Ease,Half.Z,.3,.95},
                            {Ease-Half.X,Half.Z,-.3,.95},{-Half.X,Half.Z-Ease,-.95,.3},{-Half.X,-Half.Z,-1.,0.}};
    for(const int K:{-1,1})H.Veneer(Id,5,1,[&](int R,int N)
    {
        const double* Row=Loop[R];
        return FSpot{F(Center.X+Row[0]+.8*Row[2],Center.Y+K*Half.Y*.45+(N?2.2:-2.2),Center.Z+Row[1]+.8*Row[3]),F.Turn.RotateVector(V(Row[2],0,Row[3])),Twine};
    });
}
// A milk churn, straight below and drawn in over a round shoulder. Its lid is shaped like a
// mushroom and sits on the neck as a piece of its own, with a keen edge where the two metals meet.
static void Churn(FPlot& H,int Id,V Foot,double Height,double Girth,Tone Body,Tone Lid)
{
    H.Cast(Id,Foot,{{.88*Girth,0.,Tint(Body,.66f)},{.97*Girth,.3*Height,Tint(Body,1.08f)},{.95*Girth,.56*Height,Tint(Body,1.02f)},{.84*Girth,.69*Height,Tint(Body,1.06f)},
        {.6*Girth,.785*Height,Tint(Body,.92f)},{.54*Girth,.845*Height,Tint(Body,.68f)},{.54*Girth,.845*Height,Tint(Lid,.56f)},{.73*Girth,.86*Height,Tint(Lid,.8f)},
        {.76*Girth,.89*Height,Tint(Lid,1.08f)},{.66*Girth,.955*Height,Tint(Lid,1.12f)},{0.,Height,Lid}},Spokes(Girth),.2);
}
// One tall stem that leans to its light, with leaves below and four open flowers up it.
static void Hollyhock(FPlot& H,int Id,V Foot,double Tall,Tone Stem,Tone Petal,int Key)
{
    const double Lean=6.*Chance(Key)-3.;
    const V Nodes[]={Foot,Foot+V(1.4,Lean*.4,Tall*.5),Foot+V(3.4,Lean,Tall)};
    H.Cord(Id,Nodes,V(1,0,0),2.7,1.4,3,4,Stem);
    for(int J=0;J<4;++J)
    {
        const double Side=J%2?1.:-1.,Size=11.-J*1.6;
        const V Seat=Sweep(Nodes,.1+.11*J);
        H.Blade(Id,Seat,Seat+V(8.-J,Side*(21.-3.*J),9.-3.*J),7.4-J,V(.62,0,.78),Tint(Stem,J%2?1.1f:.92f));
        Blossom(H,Id,Sweep(Nodes,.45+.15*J)+V(3.6,Side*5.,0),V(.96,.22*Side,.17),Size,Petal,Tint(Petal,.4f),.6*Key+J);
    }
}
// A cart wheel seen from Out. Its rim is rolled over where the road has worn it, and drops to a
// painted disc. Six spokes stand up out of that and broaden toward a turned hub, which has the
// end of the axle in it.
static void Wheel(FPlot& H,int Id,const FFace& F,double Girth,Tone Rim,Tone Disc)
{
    const FQuat Axle=F.Turn*FQuat(V::RightVector,UE_DOUBLE_HALF_PI);
    // Rim and disc are one piece, from the middle of the back round the tread to that of the front.
    H.Cast(Id,F.Foot,{{0.,-4.4,Tint(Rim,.5f)},{Girth,-5.,Tint(Rim,.6f)},{Girth,3.2,Tint(Rim,.95f)},{Girth-2.,5.2,Tint(Rim,1.25f)},
        {.81*Girth,5.2,Rim},{.785*Girth,1.9,Tint(Rim,.55f)},{.785*Girth,1.9,Tint(Disc,.74f)},{0.,2.8,Disc}},Spokes(Girth),.5,Axle);
    // The spokes run right through from rim to rim in three lengths. Each has a round back, and
    // both of its edges are let into the disc.
    for(int K=0;K<3;++K)
    {
        const double A=K*UE_DOUBLE_PI/3.+.2;
        const V Arm=F.Turn.RotateVector(V(0,cos(A),sin(A))),Aside=F.Turn.RotateVector(V(0,-sin(A),cos(A)));
        H.Veneer(Id,2,2,[&](int R,int N)
        {
            const double S=N-1.,Middle=R==1?1.:0.;
            return FSpot{F(N==1?4.6+1.8*Middle:1.6+.8*Middle,0,0)+Arm*(.815*Girth*(R-1.))+Aside*(S*(2.5+1.1*Middle)),
                F.Turn.GetAxisX()+Aside*(1.5*S),Tint(Rim,N==1?1.2f:.86f)};
        });
    }
    H.Cast(Id,F.Foot,{{9.6,1.8,Tint(Rim,.66f)},{9.2,6.2,Tint(Rim,1.05f)},{5.2,7.4,Tint(Rim,1.25f)},{4.5,9.,Tint(Rim,.9f)},{0.,9.7,Tint(Rim,1.2f)}},
        Spokes(9.6),.3,Axle);
}
// The sawn end of a log in a stack, inside a ring of its bark. Hardly one of them is truly round,
// and some were split before they were stacked. Far is how far out it reaches.
static void Billet(FPlot& H,int Id,const FFace& F,double Side,double Up,double Far,double Girth,int Key,Tone Log)
{
    if(!H.Ornate)return;
    constexpr int Round=12;
    const double Phase=UE_DOUBLE_TWO_PI*Chance(Key),Cleft=UE_DOUBLE_TWO_PI*Chance(Key+1);
    const bool Split=Chance(Key+2)<.3;
    // The flat side of a split one is a third of the way out from its heart. Its corners lie in
    // one line there, so they are counted from the far side. The face fans out from the first of
    // them, and no part of it can come out without any breadth.
    auto Bark=[&](int K,double Share,double Out)
    {
        const double A=Cleft+UE_DOUBLE_PI+UE_DOUBLE_TWO_PI*K/Round,Whole=Girth*(1.+.05*sin(2.*A+Phase)+.035*sin(3.*A-2.*Phase));
        const double Reach=Share*(Split?FMath::Min(Whole,.34*Girth/FMath::Max(.05,cos(A-Cleft))):Whole);
        return F(Out,Side+cos(A)*Reach,Up+sin(A)*Reach);
    };
    H.Weave(Id,1,Round,0,.7,[&](int R,int K){return FKnot{Bark(K,R?.88:1.,R?Far:-.8),Tint(Log,R?.58f:.42f)};});
    FOutline Face;
    for(int K=0;K<Round;++K)Face.Add(FKnot{Bark(K,.88,Far),Log});
    H.Field(Id,Face,F.Turn.GetAxisX());
}
// A log that lies along a face, as far as it shows there: a strip of its bark, and the sawn end
// on the side that End gives. Half is half its length.
static void Lain(FPlot& H,int Id,const FFace& F,double Up,double Half,double End,Tone Log)
{
    if(!H.Ornate)return;
    constexpr double Girth=17.,Sunk=11.,Bend=.87;
    auto Way=[&](int R){const double A=Bend*(.5*R-1.);return V(cos(A),0,sin(A));};
    auto Spot=[&](int R,double Side){const V P=Way(R)*Girth;return F(P.X-Sunk,Side,Up+P.Z);};
    // It is a strip of pairs that point along it. That is how the relief knows a turned piece.
    H.Veneer(Id,4,1,[&](int R,int N){return FSpot{Spot(R,N?Half:-Half),F.Turn.RotateVector(Way(R)),Tint(Log,R==4?.56f:.48f)};});
    FOutline Face;
    for(int R=0;R<=4;++R)Face.Add(FKnot{Spot(R,End*Half),Log});
    H.Field(Id,Face,F.Turn.GetAxisY()*End);
}
// A gilded herring in the round, with a keen back and a forked tail.
static void Herring(FPlot& H,int Id,const FFace& F,Tone Scales)
{
    // Along the fish from its nose, half its depth and half its thickness.
    static constexpr double Rows[][3]={{36.,0.,0.},{30.,5.6,2.3},{17.,11.6,3.6},{0.,13.4,4.},{-17.,9.6,3.1},{-29.,4.2,1.8},{-42.,9.4,1.1},{-54.,16.5,.7}};
    H.Weave(Id,7,6,ShutFoot,-.2,[&](int R,int K)
    {
        const double A=UE_DOUBLE_PI*(.5+K/3.),Up=sin(A),Fork=R==7?9.*(1.-FMath::Abs(Up)):0.;
        return FKnot{F(Rows[R][2]*cos(A),Rows[R][0]+Fork,Rows[R][1]*Up),Tint(Scales,float(R%2?1.1+.12*Up:.92+.12*Up))};
    });
}

// Roof coordinates. Q runs down one slope from the ridge and N leaves it.
// N=0 is the underside, the surface that sets headroom over the loft.
struct FSlope
{
    const int S;
    const double Ridge,Cs,Sn;
    const FQuat Lean;
    FSlope(int Side,double Top,double Angle)
        :S(Side),Ridge(Top),Cs(FMath::Cos(Angle)),Sn(FMath::Sin(Angle)),Lean(V::ForwardVector,-Side*Angle){}
    V operator()(double X,double Q,double N) const {return V(X,S*(Q*Cs+N*Sn),Ridge-Q*Sn+N*Cs);}
    V Out() const {return V(0,S*Sn,Cs);}
    V Down() const {return V(0,S*Cs,-Sn);}
    // Corners that face out of one slope face into the other.
    void Lay(FPlot& H,int Id,V A,V B,V D,V E,Tone Paint) const
    {
        if(S>0)H.Quad(Id,A,B,D,E,Paint);
        else H.Quad(Id,B,A,E,D,Paint);
    }
    // The same with three corners, for a slope that runs out to a point.
    void Lay(FPlot& H,int Id,V A,V B,V D,Tone Paint) const
    {
        if(S>0)H.Facet(Id,A,B,D,Paint);
        else H.Facet(Id,B,A,D,Paint);
    }
};

// The end of a bargeboard above the ridge, where it crosses its neighbour. It is carved to a
// horn that draws in as it climbs and curls over, away from the roof.
static void Horn(FPlot& H,int Id,const FSlope& R,double X,Tone Wood)
{
    // How far down the slope and off it, half the breadth and half the thickness. It starts
    // inside the board, a little slimmer.
    static constexpr double Rows[][4]={{14.,10.,16.4,3.7},{-20.,10.,15.6,4.},{-48.,12.5,12.6,3.8},{-71.,13.,10.6,3.6},{-87.,5.,9.,3.3},{-88.,-9.,7.2,2.9},{-77.,-18.,5.,2.4},{-65.,-16.,0.,0.}};
    static constexpr double Section[][2]={{1.,0.},{.72,1.},{-.72,1.},{-1.,0.},{-.72,-1.},{.72,-1.}};
    constexpr int Last=int(UE_ARRAY_COUNT(Rows))-1;
    auto Spine=[&](int J){return R(X,Rows[J][0],Rows[J][1]);};
    H.Weave(Id,Last,6,ShutTip,.55,[&](int J,int K)
    {
        const V Run=(Spine(FMath::Min(J+1,Last))-Spine(FMath::Max(J-1,0))).GetSafeNormal(),Aside=V::ForwardVector^Run;
        // Hands and weather have worn both of its edges pale.
        return FKnot{Spine(J)+Aside*(Rows[J][2]*Section[K][0])+V(Rows[J][3]*Section[K][1],0,0),Tint(Wood,K%3?1.f:1.55f)};
    });
}

// A quarter of the roof. Boards and rafters face the loft, four courses of
// reed face the weather, and Gable marks the end that carries a bargeboard.
// Every bundle is flat above and at its cut, where the straw is laid on it, and rolls over
// from the one into the other.
static void Thatch(FPlot& H,int Id,const FSlope& R,double X0,double X1,double Drop,int Gable,bool Horns,
                   Tone Straw,Tone Board,Tone Trim)
{
    constexpr int Rows=4,Bundles=5;
    constexpr double Roll=7.;
    const double Mid=(X0+X1)*.5,Verge=Gable>0?X1:X0,Start=Horns?8.:0.;
    const V Up=R.Out(),Down=R.Down(),End(Gable,0,0);
    H.Solid(Id,R(Mid,Drop*.5,13),V((X1-X0)*.5,Drop*.5,13),Board,R.Lean);
    // The underside of the eave leaves the boards just before they end, and falls away to the hem.
    auto Under=[&](double Q){return -.4-.12*FMath::Max(0.,Q-Drop+12.);};
    for(int Row=0;Row<Rows;++Row)
    {
        const double High=Drop*Row/Rows,Low=Drop*(Row+1)/Rows;
        const bool Last=Row==Rows-1;
        // The length of every bundle and its colour come from the grain, one after the other.
        double Cut[Bundles]={};
        TArray<Tone,TInlineAllocator<Bundles>> Reeds;
        for(int K=0;K<Bundles;++K)
        {
            Cut[K]=Low+H.Grain.FRandRange(4.f,15.f);
            Reeds.Add(H.Worn(Straw,.1f));
        }
        // Between two bundles the hem draws up to a point that both of them share.
        auto Hem=[&](int K){return .5*(Cut[FMath::Max(0,K-1)]+Cut[FMath::Min(Bundles-1,K)])-3.5;};
        auto Rise=[&](double Q){return 28.+14.*(Q-High)/(Low+9.5-High);};
        for(int K=0;K<Bundles && H.Ornate;++K)
        {
            const Tone Reed=Reeds[K];
            const double A=FMath::Lerp(X0,X1,double(K)/Bundles),B=FMath::Lerp(X0,X1,double(K+1)/Bundles);
            const double Across[]={A,(A+B)*.5,B},Along[]={Hem(K),Cut[K],Hem(K+1)};
            // At the gable the top stops short of the verge, and rolls over that too.
            const int Brim=Gable>0 && K==Bundles-1?2:Gable<0 && K==0?0:INDEX_NONE;
            auto Inset=[&](int N){return Across[N]-(N==Brim?Gable*5.:0.);};
            auto Crown=[&](int N){return R(Inset(N),Along[N]-Roll,Rise(Along[N]-Roll));};
            const Tone Pale=Tint(Reed,1.06f),Worn=Tint(Reed,.9f);
            H.Field(Id,{FKnot{R(Inset(0),High,28),Worn},FKnot{R(Inset(2),High,28),Worn},FKnot{Crown(2),Pale},FKnot{Crown(1),Pale},FKnot{Crown(0),Pale}},Up);
            const int Bends=Last?2:1;
            H.Veneer(Id,Bends,2,[&](int J,int N)
            {
                const double T=UE_DOUBLE_HALF_PI*J/Bends,Q=Along[N]-Roll;
                return FSpot{R(J?Across[N]:Inset(N),Q+Roll*sin(T),Rise(Q)-Roll*(1.-cos(T))),Up*cos(T)+Down*sin(T),Tint(Reed,J==0?1.06f:J==Bends?.8f:.96f)};
            });
            for(const int N:{0,1})
            {
                const double Top0=Rise(Along[N]-Roll)-Roll,Top1=Rise(Along[N+1]-Roll)-Roll;
                const Tone Butt=Tint(Reed,.76f),Damp=Tint(Reed,.58f);
                H.Field(Id,{FKnot{R(Across[N],Along[N],Top0),Butt},FKnot{R(Across[N+1],Along[N+1],Top1),Butt},FKnot{R(Across[N+1],Along[N+1],Last?Under(Along[N+1]):Top1-18.6),Damp},
                    FKnot{R(Across[N],Along[N],Last?Under(Along[N]):Top0-18.6),Damp}},Down-V((Along[N+1]-Along[N])/(Across[N+1]-Across[N]),0,0));
            }
            if(Last)
            {
                // The eave is closed from below. Fighters walk under it with their heads up.
                const Tone Shade=Tint(Reed,.62f);
                const double Inner=Drop-12.;
                H.Field(Id,{FKnot{R(A,Inner,Under(Inner)),Shade},FKnot{R(B,Inner,Under(Inner)),Shade},FKnot{R(B,Along[2],Under(Along[2])),Shade},
                    FKnot{R(Across[1],Along[1],Under(Along[1])),Shade},FKnot{R(A,Along[0],Under(Along[0])),Shade}},-Up);
            }
            if(Brim==INDEX_NONE)continue;
            const double Rim=Verge+Gable*.6;
            H.Veneer(Id,1,1,[&](int J,int N)
            {
                const double Q=J?Along[Brim]-Roll:High;
                return FSpot{R(N?Rim:Inset(Brim),Q,Rise(Q)-(N?5.:0.)),N?End:Up,Tint(Reed,N?.84f:J?1.06f:.9f)};
            });
            // Where the two rolls meet, one more facet closes the corner.
            const double Foot=Along[Brim]-Roll;
            FOutline Corner;
            Corner.Add(FKnot{Crown(Brim),Pale});
            Corner.Add(FKnot{R(Rim,Foot,Rise(Foot)-5.),Worn});
            Corner.Add(FKnot{R(Across[Brim],Along[Brim],Rise(Foot)-Roll),Worn});
            if(Last)Corner.Add(FKnot{R(Across[Brim],Foot+.707*Roll,Rise(Foot)-.293*Roll),Worn});
            H.Field(Id,Corner,Up+Down+End);
        }
        // Reed ends sit just proud of the boards, so a torn roof stays clean. They stop with the
        // hem, whichever of two neighbours is cut the longer.
        for(const bool Far:{false,true})
        {
            const double X=Far?X1+.6:X0-.6,Slim=Far==(Gable>0)?5.:.4,Foot=Hem(Far?Bundles:0),Lip=Foot-Roll;
            const Tone Sheaf=Tint(Straw,.8f);
            FOutline Flank;
            Flank.Add(FKnot{R(X,High,28.-Slim),Sheaf});
            Flank.Add(FKnot{R(X,High,0),Sheaf});
            if(Last)Flank.Add(FKnot{R(X,Drop-12.,0),Sheaf});
            Flank.Add(FKnot{R(X,Foot,Last?Under(Foot):0.),Sheaf});
            Flank.Add(FKnot{R(X,Foot,Rise(Lip)-Roll),Sheaf});
            if(Last && Slim<1.)Flank.Add(FKnot{R(X,Lip+.707*Roll,Rise(Lip)-.293*Roll),Sheaf});
            Flank.Add(FKnot{R(X,Lip,Rise(Lip)-Slim),Sheaf});
            H.Field(Id,Flank,V(Far?1.:-1.,0,0));
        }
    }
    const double Edge=Verge+Gable*(4.+R.S);
    H.Hewn(Id,R(Edge,(Drop+Start)*.5,10),V(4,(Drop-Start)*.5,17),Trim,R.Lean,true);
    if(Horns)Horn(H,Id,R,Edge,Trim);
    for(const double T:{.17,.5,.83})
        H.Hewn(Id,R(FMath::Lerp(X0,X1,T),Drop*.46,-7),V(6,Drop*.42,7),Trim,R.Lean,true);
}

// The cap over the ridge. A roll of straw runs along the top and swells between its ties, and
// lappets cut to points hang down both slopes.
static void Saddle(FPlot& H,int Id,const FSlope (&Slopes)[2],double X0,double X1,int Blocks,Tone Cap,Tone Cut)
{
    if(!H.Ornate)return;
    constexpr double Brow=.2,Short=.85,Thick=16.;
    const double Ridge=Slopes[0].Ridge;
    // T runs down one side of the cap, from the line of the ridge to the points of its hem.
    auto On=[&](const FSlope& R,double X,double T){return FMath::Lerp(V(X,0,Ridge+56),R(X,106,46),T);};
    auto Lit=[&](const FSlope& R){const V Fall=On(R,0,1)-On(R,0,0);return V(0,-Fall.Z*R.S,FMath::Abs(Fall.Y)).GetSafeNormal();};
    auto Roll=[&](double X,int N,double Swell)
    {
        return N==0?On(Slopes[1],X,Brow):N==4?On(Slopes[0],X,Brow):V(X,N==2?0.:N==1?14.:-14.,Ridge+Swell+(N==2?53.5:47.));
    };
    // Every stretch is a strip of pairs that point along the ridge. That is how the relief knows
    // a turned piece, and it lays its straw the same way.
    for(int K=0;K<Blocks;++K)H.Veneer(Id,4,1,[&](int N,int J)
    {
        const bool Full=(K+J)%2!=0;
        const V Way=N==0?Lit(Slopes[1]):N==4?Lit(Slopes[0]):V(0,N==2?0.:N==1?.5:-.5,1);
        return FSpot{Roll(FMath::Lerp(X0,X1,double(K+J)/Blocks),N,Full?1.6:-1.4),Way,Tint(Cap,Full?1.12f:.94f)};
    });
    for(const FSlope& R:Slopes)for(int K=0;K<Blocks;++K)
    {
        const double A=FMath::Lerp(X0,X1,double(K)/Blocks),B=FMath::Lerp(X0,X1,double(K+1)/Blocks);
        const V Line[]={On(R,A,Short),On(R,(A+B)*.5,1.),On(R,B,Short)};
        const Tone Pale=Tint(Cap,K%2?1.12f:1.03f);
        H.Field(Id,{FKnot{On(R,A,Brow),Cap},FKnot{On(R,B,Brow),Cap},FKnot{Line[2],Pale},FKnot{Line[1],Pale},FKnot{Line[0],Pale}},Lit(R));
        for(const int N:{0,1})
        {
            const V Low=R.Out()*Thick,Face=(Line[N+1]-Line[N])^R.Out();
            H.Field(Id,{FKnot{Line[N],Cut},FKnot{Line[N+1],Cut},FKnot{Line[N+1]-Low,Tint(Cut,.8f)},FKnot{Line[N]-Low,Tint(Cut,.8f)}},(Face|R.Down())<0.?-Face:Face);
        }
    }
    for(const double X:{X0,X1})
    {
        FOutline Face;
        Face.Add(FKnot{V(X,0,Ridge+10),Cut});
        for(const int Hand:{1,0})
        {
            const FSlope& R=Slopes[Hand];
            const V Top=On(R,X,Short),Foot=Top-R.Out()*Thick;
            Face.Add(FKnot{Hand?Foot:Roll(X,4,0.),Cut});
            Face.Add(FKnot{Top,Cut});
            if(Hand)for(int N=0;N<4;++N)Face.Add(FKnot{Roll(X,N,-1.4),Cut});
            else Face.Add(FKnot{Foot,Cut});
        }
        H.Field(Id,Face,V(X>X0?1.:-1.,0,0));
    }
}

// A harvest crown: a ring of plaited straw on four cords, with ribbons down its side. Heart is
// the middle of the plait, and the cords meet at Rise above it.
static void Garland(FPlot& H,int Id,V Heart,double Reach,double Rise,Tone Straw,Tone One,Tone Two)
{
    constexpr int Round=16,Strands=5;
    TArray<FKnot> Knots;
    TArray<int> Faces;
    for(int K=0;K<Round;++K)for(int R=0;R<Strands;++R)
    {
        // The plait is thick by turns on the outside of the ring and on the inside.
        const double A=UE_DOUBLE_TWO_PI*K/Round,B=UE_DOUBLE_TWO_PI*R/Strands,Full=(K%2?-1.:1.)*cos(B),Thick=6.4*(1.+.18*Full);
        Knots.Add(FKnot{Heart+V(cos(A),sin(A),0)*(Reach+Thick*cos(B))+V(0,0,1.3*Thick*sin(B)),Tint(Straw,float(.88+.2*Full))});
        const int Here=K*Strands,Beside=(K+1)%Round*Strands,Over=(R+1)%Strands;
        for(const int N:{Here+R,Beside+R,Beside+Over,Here+R,Beside+Over,Here+Over})Faces.Add(N);
    }
    H.Weld(Id,Knots,Faces,-1.);
    for(int K=0;K<8;++K)
    {
        const FFace Spoke(Heart,K*UE_DOUBLE_PI*.25);
        if(K%2==0)
        {
            H.Veneer(Id,1,1,[&](int R,int N)
            {
                const double S=2.*N-1.;
                return FSpot{Spoke(R?1.5:Reach-.5,S*(R?1.5:3.),R?Rise:9.),Spoke.Turn.RotateVector(V(.9,.9*S,.45)),Tint(Straw,R?.8f:1.f)};
            });
            continue;
        }
        const Tone Ribbon=K%4==1?One:Two;
        H.Veneer(Id,3,1,[&](int R,int N)
        {
            // It is tied in under the plait, and waves a little on its way down.
            const double U=R/3.,Far=Reach+1.5+4.6*FMath::Min(1.,3.*U)+2.2*sin(4.2*U);
            return FSpot{Spoke(Far,(N?4.5:-4.5)*(1.-.2*U),-5.-54.*U),Spoke.Turn.RotateVector(V(1,N?.3:-.3,.4*cos(4.2*U))),Tint(Ribbon,R%2?1.08f:.94f)};
        });
    }
}

// Windward. Walk in under the loft, turn at the threshing floor and climb
// back toward the street, to a hay door above the one you came in by.
static void Barn(FPlot& H,int Look)
{
    // The roof underside is Eave+(Flank-|Y|)*Pitch, so headroom is arithmetic.
    constexpr double Eave=290.,Flank=420.,Pitch=1.2,Ridge=Eave+Flank*Pitch,Loft=300.,Sunk=-30.;
    constexpr double Run=416.,Toe=-446.,Lane=152.,Breadth=184.,Door=262.,Sill=542.,Quarter=UE_DOUBLE_PI*.5;
    static_assert(Loft/Run<=.74 && Breadth>=170. && Toe+Run==-30.);
    static_assert(Door>=260. && Loft-44.>=255. && Sill-Loft>=240.);
    static_assert(Eave+(Flank-Lane-38.)*Pitch-Loft>=260.);

    static constexpr uint32 Coats[][3]={{0xf8e4bf,0x1f9c8c,0xfff0cf},{0xf0bc5e,0x2c6cc6,0xfff0cf},
                                        {0xd56a52,0xffeccb,0x1f8f84},{0xcfe3cf,0xe4543e,0xfff0cf}};
    static constexpr uint32 Timbers[]={0x4b2b38,0x6b3431,0x33445a};
    static constexpr uint32 Straws[]={0xe2ae4c,0xd09a44,0xeac168};
    const int Coat=Look%4,Tower=Look/2%3,Yard=Look%3;
    const bool Prow=Look/2%2==0,Crossed=Look/3%2==0;
    const Tone Lime(Coats[Coat][0],.92f),Paint(Coats[Coat][1],.6f),Brace(Coats[Coat][2],.7f);
    const Tone Beam(Timbers[(Look+Look/3)%3],.8f),Straw(Straws[Look/4%3],.95f),Hay(0xf0bf4e,.95f);
    const Tone Brick(0x9a4a3c,.86f),Plank(0xa9683f,.84f),Loam(0x8d5c45,.95f),Cobble(0xb79a86,.9f);
    const Tone Gold(0xffb653,.36f,.51f,.14f),Amber(0xffb148,.31f,.22f,.69f),Dusk(0x3a2340,.9f);
    constexpr uint32 Ember=0xff8a34;

    const FFace Gable(V(580,0,0),0.),Within(V(550,0,0),UE_DOUBLE_PI),Rear(V(-660,0,0),UE_DOUBLE_PI);
    const FQuat Outward(V::RightVector,Quarter);

    // Terrain is the floor. Only the footing under it collides.
    const int Earth=H.Panel(Part::Masonry);
    H.Stop(Earth,V(-610,-370,-30),V(530,370,-8));
    H.Tile(Earth,V(-40,0,.8),590,390,Loam);
    H.Tile(Earth,V(-40,-55,1.5),590,112,Plank);
    for(const double Y:{-111.,-55.,1.})H.Tile(Earth,V(-40,Y,2.1),590,1.6,Tint(Plank,.6f));
    H.Tile(Earth,V(634,0,.7),84,152,Cobble);
    H.Tile(Earth,V(-706,-90,.7),76,124,Cobble);

    // --- Half-timbered walls on brick. Posts stand proud, diagonals are paint.
    int Sides[2][2];
    for(const int S:{-1,1})
    for(const int Fore:{0,1})
    {
        const int Id=Sides[S>0][Fore]=H.Panel(Part::Masonry);
        const double Middle=Fore?255.:-335.;
        const FFace Out(V(Middle,S*Flank,0),S*Quarter),In(V(Middle,S*390.,0),-S*Quarter);
        H.Solid(Id,V(Middle,S*405.,130.5),V(295,15,160.5),H.Worn(Lime,.04f));
        H.Box(Id,Out(2,0,19),V(5,295,27),Brick,Out.Turn);
        for(const double X:{-284.,-98.,98.,284.})H.Bedded(Id,Out(1,X,163),V(5,9,120),Beam,Out.Turn);
        H.Bedded(Id,Out(1,0,158),V(4.4,295,6),Beam,Out.Turn,true);
        H.Bedded(Id,Out(1,0,275),V(6,295,8),Beam,Out.Turn,true);
        for(const int K:{-1,1})
        {
            Bar(H,Id,Out,1.2,FVector2D(K*273,50),FVector2D(K*109,150),6,Beam);
            if(Crossed)Bar(H,Id,Out,1.2,FVector2D(K*109,50),FVector2D(K*273,150),6,Beam);
        }
        if(Fore)
        {
            H.Grille(Id,Out,0,216,46,38,Beam,Amber,true);
            H.Grille(Id,In,0,216,46,38,Beam,Amber,false);
        }
        else for(const int K:{-1,0,1})H.Gem(Id,Out,1.2,K*46,214,11,26,Dusk);
    }

    int Jamb[2];
    for(const int S:{-1,1})
    {
        const int Id=Jamb[S>0]=H.Panel(Part::Masonry);
        H.Solid(Id,V(565,S*267.5,135),V(15,152.5,165),H.Worn(Lime,.04f));
        // Brick and timber turn the corner a centimetre clear of the plaster.
        H.Box(Id,Gable(-10.8,S*272,19),V(18.8,155,27),Brick,Gable.Turn);
        // Posts at a corner lap past the plaster, so they keep their backs.
        H.Hewn(Id,Gable(1,S*410.5,163),V(5,11,120),Beam,Gable.Turn);
        H.Hewn(Id,Gable(1,S*124,150),V(6,10,150),Beam,Gable.Turn);
        H.Bedded(Id,Gable(1,S*268,150),V(4.4,150,6),Beam,Gable.Turn);
        H.Hewn(Id,Gable(1,S*268.75,292),V(6.6,152.75,9),Beam,Gable.Turn,true);
        Bar(H,Id,Gable,1.2,FVector2D(S*258,50),FVector2D(S*396,143),6,Beam);
        if(Crossed)Bar(H,Id,Gable,1.2,FVector2D(S*396,50),FVector2D(S*258,143),6,Beam);
        // The street doors stand folded right back against the wall.
        H.Hewn(Id,Gable(11,S*191,131),V(3.5,54,122),Paint,Gable.Turn,true);
        // One brace is housed in the other, and both run in under the ledges.
        Batten(H,Id,Gable,14.3,1.9,FVector2D(S*144,18),FVector2D(S*238,244),5,false,Brace);
        Batten(H,Id,Gable,14.3,1.4,FVector2D(S*144,244),FVector2D(S*238,18),5,false,Brace);
        for(const double Z:{16.,246.})Batten(H,Id,Gable,14.3,2.6,FVector2D(S*191-52,Z),FVector2D(S*191+52,Z),5,true,Brace);
        H.Grille(Id,Gable,S*330,216,36,38,Beam,Amber,true);
        H.Grille(Id,Within,-S*330,216,36,38,Beam,Amber,false);
        Sconce(H,Id,Gable,S*262,248,13,Ember);
    }
    // Hollyhocks against the street wall, below the sill and off the path.
    static constexpr uint32 Petals[]={0xf0527e,0xffe6c8,0xe4543e};
    const Tone Stem(0x5f8f4e,.8f);
    Bush(H,Jamb[0],V(597,-331,8),V(16,60,22),Stem,71,10,6);
    for(const int K:{0,1,2})
        Hollyhock(H,Jamb[0],V(598,-374.+K*43.,0),K==1?132.:156.+K*4.,Stem,Tone(Petals[(K+Look)%3],.8f),17*K+Look);

    int Stern[2];
    for(const int S:{-1,1})
    {
        const int Id=Stern[S>0]=H.Panel(Part::Masonry);
        const double Edge=S>0?5.:-185.,Middle=(Edge+S*Flank)*.5,Half=FMath::Abs(S*Flank-Edge)*.5;
        H.Solid(Id,V(-645,Middle,135),V(15,Half,165),H.Worn(Lime,.04f));
        H.Box(Id,Rear(-10.8,-Middle-S*4.5,19),V(18.8,Half+2.5,27),Brick,Rear.Turn);
        H.Hewn(Id,Rear(1,-S*410.5,163),V(5,11,120),Beam,Rear.Turn);
        H.Hewn(Id,Rear(1,-Edge-S*9,150),V(6,10,150),Beam,Rear.Turn);
        H.Bedded(Id,Rear(1,-Middle,150),V(4.4,Half-2.5,6),Beam,Rear.Turn);
        H.Hewn(Id,Rear(1,-Middle-S*1.25,292),V(6.6,Half+.25,9),Beam,Rear.Turn,true);
        const double Leaf=-Edge-S*70;
        H.Hewn(Id,Rear(11,Leaf,131),V(3.5,46,122),Paint,Rear.Turn,true);
        Batten(H,Id,Rear,14.3,1.9,FVector2D(Leaf-39,18),FVector2D(Leaf+39,244),5,false,Brace);
        for(const double Z:{16.,246.})Batten(H,Id,Rear,14.3,2.6,FVector2D(Leaf-44,Z),FVector2D(Leaf+44,Z),5,true,Brace);
        if(S>0)
        {
            H.Grille(Id,Rear,-330,216,36,38,Beam,Amber,true);
            H.Grille(Id,FFace(V(-630,0,0),0.),330,216,36,38,Beam,Amber,false);
        }
    }

    // --- Gables, let 4 cm into the thatch. Stepped colliders fill the slope.
    const Tone Lining=Tint(Lime,.84f);
    const double Peak=Ridge+4.,Cheek=Eave+4.+(Flank-80.)*Pitch,Base=Flank-(Loft-Eave-4.)/Pitch;
    const int Head=H.Panel(Part::Timber,{Jamb[0],Jamb[1]});
    H.Mass(Head,V(550,-115,Door),V(580,115,Loft),Lime);
    for(const int S:{-1,1})
    {
        H.Block(Head,V(565,S*225,350),V(15,145,50));
        H.Block(Head,V(565,S*174.5,471),V(15,94.5,71));
        const V Near(0,S*80.,Loft),Wide(0,S*Base,Loft),High(0,S*80.,Cheek),Fore(580,0,0),Aft(550,0,0);
        const V First=S>0?Near:Wide,Second=S>0?Wide:Near;
        H.Facet(Head,Fore+First,Fore+Second,Fore+High,Lime);
        H.Facet(Head,Aft+Second,Aft+First,Aft+High,Lining);
        const double A=S<0?580.:550.,B=S<0?550.:580.;
        H.Quad(Head,V(A,S*80,Loft),V(B,S*80,Loft),V(B,S*80,Sill),V(A,S*80,Sill),Beam);
        H.Bedded(Head,Gable(1,S*90,421),V(6,10,121),Beam,Gable.Turn);
        Bar(H,Head,Gable,1.2,FVector2D(S*108,310),FVector2D(S*240,474),6,Beam);
        if(Crossed)Bar(H,Head,Gable,1.2,FVector2D(S*360,308),FVector2D(S*108,528),6,Beam);
        H.Hewn(Head,Gable(10.5,S*146,420),V(3,42,106),Paint,Gable.Turn,true,1.2);
        Batten(H,Head,Gable,13.3,1.9,FVector2D(S*107,318),FVector2D(S*185,522),4.5,true,Brace);
        Batten(H,Head,Gable,13.3,1.4,FVector2D(S*107,522),FVector2D(S*185,318),4.5,true,Brace);
    }
    H.Stop(Head,V(550,-169,Sill),V(580,169,640));
    H.Stop(Head,V(550,-82,640),V(580,82,753));
    H.Quad(Head,V(580,-80,Sill),V(580,80,Sill),V(580,80,Cheek),V(580,-80,Cheek),Lime);
    H.Quad(Head,V(550,80,Sill),V(550,-80,Sill),V(550,-80,Cheek),V(550,80,Cheek),Lining);
    H.Facet(Head,V(580,-80,Cheek),V(580,80,Cheek),V(580,0,Peak),Lime);
    H.Facet(Head,V(550,80,Cheek),V(550,-80,Cheek),V(550,0,Peak),Lining);
    H.Quad(Head,V(550,-80,Sill),V(550,80,Sill),V(580,80,Sill),V(580,-80,Sill),Beam);
    H.Bedded(Head,Gable(1,0,552),V(7,192,10),Beam,Gable.Turn,true);
    H.Bedded(Head,Gable(1,0,668),V(5,9,106),Beam,Gable.Turn);
    H.Hewn(Head,Gable(-7.5,0,296.2),V(23.5,104,5),Beam,Gable.Turn,true);
    H.Hewn(Head,Gable(2,0,276),V(7,136,12),Beam,Gable.Turn,true);
    H.Cast(Head,Gable(5.5,0,606),{{25.4,-1.,Gold},{25.,4.4,Gold},{23.,6.8,Gold},{21.,5.6,Gold},{20.7,5.3,Paint},{0.,6.8,Tint(Paint,1.12f)}},20,.3,Outward);
    H.Boss(Head,Gable,11.5,0,606,10,17,2.6,Gold);
    // The hoist. Its last bale is drawn up over the door head, out of the way
    // of anyone looking or leaping from the loft.
    const V Sheave(736,0,624);
    const FFace Load(V(736,0,0),.5);
    const FQuat Axle(V::ForwardVector,Quarter);
    H.Hewn(Head,V(649,0,651),V(109,9,11),Beam,FQuat::Identity,true);
    // The sheave is grooved for its rope.
    H.Cast(Head,Sheave,{{0.,-6.2,Gold},{14.6,-6.2,Gold},{16.6,-4.6,Gold},{12.6,0.,Tint(Gold,.7f)},{16.6,4.6,Gold},{14.6,6.2,Gold},{0.,6.2,Gold}},Spokes(16.6),.3,Axle);
    H.Trim(Head,V(734.6,-1.4,598),V(737.4,1.4,640),Dusk);
    H.Block(Head,Load(0,0,578),V(24,36,22),Load.Turn);
    Bale(H,Head,Load,V(0,0,578),V(24,36,22),Hay,false);

    const int Tail=H.Panel(Part::Timber,{Stern[0],Stern[1]});
    static constexpr double Tiers[][3]={{300,400,370},{400,510,282},{510,630,187},{630,753,86}};
    H.Mass(Tail,V(-660,-185,Door),V(-630,5,Loft),Lime);
    for(const auto& Tier:Tiers)H.Stop(Tail,V(-660,-Tier[2],Tier[0]),V(-630,Tier[2],Tier[1]));
    H.Facet(Tail,V(-660,Base,Loft),V(-660,-Base,Loft),V(-660,0,Peak),Lime);
    H.Facet(Tail,V(-630,-Base,Loft),V(-630,Base,Loft),V(-630,0,Peak),Lining);
    H.Bedded(Tail,Rear(1,0,452),V(7,270,10),Beam,Rear.Turn,true);
    H.Bedded(Tail,Rear(1,0,533),V(5.4,9,234),Beam,Rear.Turn,true);
    H.Hewn(Tail,Rear(2,90,276),V(7,116,12),Beam,Rear.Turn,true);
    for(const int S:{-1,1})Bar(H,Tail,Rear,1.2,FVector2D(S*250,310),FVector2D(S*20,440),6,Beam);
    H.Gem(Tail,Rear,6.9,0,610,29,41,Paint);
    H.Gem(Tail,Rear,7.5,0,610,19,30,Dusk);
    Sconce(H,Tail,Rear,90,332,13,Ember);

    // --- Ridge. Crossed sticks pin the cap, as they do on the old farms.
    const double Angle=FMath::Atan(Pitch),Drop=468./FMath::Cos(Angle);
    const FSlope Slopes[]={FSlope(-1,Ridge,Angle),FSlope(1,Ridge,Angle)};
    const Tone Cap=Tint(Straw,.8f),Cut=Tint(Straw,.56f);
    const int Crest=H.Panel(Part::Timber,{Head,Tail});
    const double Prowed=Prow?744.:632.;
    H.Stop(Crest,V(-712,-11,753),V(Prowed,11,785));
    H.Hewn(Crest,V((Prowed-712.)*.5,0,769),V((Prowed+712.)*.5,11,16),Beam,FQuat::Identity,true,2.);
    H.Lantern(Crest,V(170,0,753),64,17,Ember);
    // A harvest crown of plaited straw and ribbons, over the threshing floor.
    // It clears the head of anyone on the stair beside it by over a metre.
    const V Wreath(-250,0,0);
    H.Lantern(Crest,Wreath+V(0,0,753),186,19,Ember);
    Garland(H,Crest,Wreath+V(0,0,532),55,114,Hay,Paint,Brace);
    Saddle(H,Crest,Slopes,-722,642,10,Cap,Cut);
    for(const FSlope& R:Slopes)for(int K=0;K<8;++K)
        H.Pole(Crest,R(-620.+K*168.+R.S*6.,-110,48),R(-620.+K*168.+R.S*6.,94,48),4.2,5.2,Beam,4);
    if(!Prow)
    {
        // Without a hood the ridge is free for a stork's nest, set between
        // two pairs of sticks. Low and wide, it never reads as a player.
        const V Nest(472,0,Ridge+48);
        H.Cast(Crest,Nest,{{0.,-6.,Cut},{46.,-5.,Cut},{66.5,21.,Tint(Plank,.8f)},{63.,34.,Cut},{54.,35.,Tint(Straw,.8f)},{0.,19.,Straw}},16,-.3);
        for(int K=0;K<6;++K)
        {
            // Every stick lies across the rim and pokes out of it at both ends.
            const double A=.4+K*1.05,Turn=A+1.25+.3*(K%3);
            const V Heart=Nest+V(cos(A)*56,sin(A)*56,23+K%3*5),Half(cos(Turn)*36,sin(Turn)*36,K%2?3.:-3.);
            H.Pole(Crest,Heart-Half,Heart+Half,2.8,1.7,Beam,4);
        }
    }
    for(const FSlope& R:Slopes)
    for(const bool Fore:{false,true})
    {
        const int Id=H.Panel(Part::Roof,{Sides[R.S>0][Fore],Crest});
        Thatch(H,Id,R,Fore?-40.:-720.,Fore?640.:-40.,Drop,Fore?1:-1,!(Fore && Prow),Straw,Tint(Plank,.8f),Beam);
        if(!Fore || !Prow)continue;
        // A hay hood. The ridge runs on over the hoist to keep the rope dry.
        const V Low=R(640,330,2),High=R(640,330,44),TipLow(752,0,Ridge+8),TipHigh(752,0,Ridge+54),Root(640,0,Ridge+54);
        H.Block(Id,R(676,92,22),V(36,92,15),R.Lean);
        // The straw rolls over the front, a finger clear of a painted board.
        const V Over=R.Out(),Ahead(.957,.185*R.S,-.222);
        const V Lip[][3]={{FMath::Lerp(High,Root,.07),High-(Over+Ahead)*1.7,R(641.4,330,35)},{TipHigh-V(9,0,0),TipHigh-V(1.6,0,1.4),TipHigh+V(1.4,0,-9)}};
        R.Lay(H,Id,Root,Lip[1][0],Lip[0][0],Cap);
        H.Veneer(Id,1,2,[&](int J,int N){return FSpot{Lip[J][N],N==0?Over:N==1?Over+Ahead:Ahead,Tint(Cap,N==2?.76f:1.04f)};});
        R.Lay(H,Id,TipLow,V(640,0,Ridge+2),Low,Plank);
        R.Lay(H,Id,Low,R(640,330,36),TipHigh-V(0,0,8),TipLow,Paint);
    }

    // --- Loft. A trestle carries its open edge clear of both routes.
    const int Trestle=H.Panel(Part::Timber);
    const FFace Bay(V(-14,0,0),0.),Post(V(-23,-240,0),UE_DOUBLE_PI);
    for(const double Y:{-240.,34.})
    {
        H.Stop(Trestle,V(-23,Y-9,Sunk),V(-5,Y+9,256));
        H.Hewn(Trestle,V(-14,Y,(256.+Sunk)*.5),V(9,9,(256.-Sunk)*.5),Beam);
        for(const int S:{-1,1})Strut(H,Trestle,Bay,0,FVector2D(Y+S*6,188),FVector2D(Y+S*62,254),5,Beam);
    }
    H.Stop(Trestle,V(-26,-394,256),V(-2,394,276));
    H.Hewn(Trestle,V(-14,0,266),V(12,394,10),Beam,FQuat::Identity,true);
    Sconce(H,Trestle,Post,0,216,13,Ember);
    int Attic[2];
    for(const int S:{-1,1})
    {
        const int Id=Attic[S>0]=H.Panel(Part::Floor,{Sides[S>0][1],Jamb[S>0],Trestle});
        H.Solid(Id,V(262,S*197,288),V(292,197,12),H.Worn(Plank));
        for(const double Y:{96.,224.,346.})H.Hewn(Id,V(274,S*Y,269.5),V(276,7,7.5),Beam,FQuat::Identity,true);
        for(const double Y:{66.,132.,198.,264.,330.})H.Tile(Id,V(262,S*Y,Loft+.7),292,1.8,Tint(Plank,.6f));
    }
    H.Stairs(V(Toe,Lane,0),0.,Run,Loft,Breadth,Plank,Beam);

    // --- Two rooms. One route proves the street door, the other the back.
    H.Room(V(-530,-290,0),0.,INDEX_NONE,{V(1300,0,0),V(565,0,0),V(300,-20,0),V(-120,-120,0)});
    H.Room(V(400,-135,Loft),UE_DOUBLE_PI,Attic[0],{V(-1290,-90,0),V(-645,-90,0),V(-540,-90,0),V(-540,Lane,0),
        V(Toe,Lane,0),V(Toe+Run,Lane,Loft),V(60,Lane,Loft),V(180,10,Loft)});

    // --- Cover indoors: bales, a half-height stall, and barrels.
    const int Stack=H.Panel(Part::Prop,{},120);
    H.Stop(Stack,V(-182,-384,-10),V(-40,-284,52));
    H.Stop(Stack,V(-152,-382,52),V(-72,-290,98));
    Bale(H,Stack,FFace(V(-111,-334,0),0.),V(-36,0,26),V(33,48,26),Hay);
    Bale(H,Stack,FFace(V(-111,-334,0),0.),V(36,3,26),V(33,46,26),Tint(Hay,.93f));
    Bale(H,Stack,FFace(V(-112,-336,52),.24),V(0,0,23),V(31,45,23),Tint(Hay,1.05f));

    const int Stall=H.Panel(Part::Timber);
    H.Mass(Stall,V(262,-390,Sunk),V(274,-196,108),Plank);
    H.Hewn(Stall,V(268,-290,112),V(12,100,4),Beam,FQuat::Identity,true);
    H.Hewn(Stall,V(268,-196,63),V(11,10,73),Beam,FQuat::Identity,true,2.);
    for(const FFace& F:{FFace(V(274,-298,0),0.),FFace(V(262,-298,0),UE_DOUBLE_PI)})
    {
        Bar(H,Stall,F,1.,FVector2D(-84,8),FVector2D(84,102),5,Beam);
        Bar(H,Stall,F,1.,FVector2D(-84,102),FVector2D(84,8),5,Beam);
    }

    const int Loose=H.Panel(Part::Prop,{Attic[0]},120);
    H.Stop(Loose,V(-22,-350,Loft),V(62,-152,Loft+52));
    H.Stop(Loose,V(-16,-310,Loft+52),V(56,-204,Loft+98));
    Bale(H,Loose,FFace(V(20,-251,Loft),0.),V(0,-50,26),V(40,48,26),Hay);
    Bale(H,Loose,FFace(V(20,-251,Loft),0.),V(0,50,26),V(39,47,26),Tint(Hay,.93f));
    Bale(H,Loose,FFace(V(20,-257,Loft+52),.2),V(0,0,23),V(31,47,23),Tint(Hay,1.05f));

    const int Cellar=H.Panel(Part::Prop);
    H.Stop(Cellar,V(232,284,-10),V(382,360,88));
    for(const double X:{270.,344.})
    {
        const V Barrel(X,322,0);
        // Its outline is that of the rim and the hoops, so these get the corners and the staves
        // between them make do with fewer.
        constexpr int Round=18;
        const int Outer=Spokes(34.6);
        // The hoops lie over the places where the staves bend.
        H.Turned(Cellar,Barrel,0,22,29,34.6,Plank,Round);
        H.Turned(Cellar,Barrel,22,66,34.6,34.6,Plank,Round);
        H.Turned(Cellar,Barrel,66,88,34.6,29,Plank,Round);
        // The head lies a finger deep inside a worn rim, which laps over the ends of the staves.
        H.Disc(Cellar,Barrel+V(0,0,87),27.6,Tint(Plank,1.2f),Outer);
        H.Cast(Cellar,Barrel,{{29.9,86.,Plank},{29.4,89.3,Tint(Plank,1.4f)},{26.8,86.2,Tint(Plank,.7f)}},Outer,-1.);
        for(const double Z:{22.,66.})
            H.Cast(Cellar,Barrel,{{32.6,Z-4.6,Beam},{36.,Z,Tint(Beam,1.3f)},{32.6,Z+4.6,Beam}},Outer,-1.);
    }

    // --- Silo. Staves below, and one of three crowns over the eaves.
    const V Silo(-300,790,0);
    const double Rim=Tower==0?640.:Tower==1?556.:600.,Tip=Rim+(Tower==0?168.:Tower==1?172.:154.);
    const Tone Stave=H.Worn(Plank),Hoop=Coat==2?Tone(Coats[2][2],.6f):Paint;
    const int Cask=H.Panel(Part::Timber,{},260),Turret=H.Panel(Part::Timber,{Cask});
    for(const V& Girth:{V(138,90,0),V(90,138,0)})
    {
        H.Stop(Cask,Silo-Girth+V(0,0,Sunk),Silo+Girth+V(0,0,330));
        H.Stop(Turret,Silo-Girth+V(0,0,330),Silo+Girth+V(0,0,Rim));
    }
    H.Stop(Turret,Silo+V(-86,-86,Rim),Silo+V(86,86,Rim+92));
    constexpr int Staves=28;
    H.Turned(Cask,Silo,-12,24,166,162,Cobble,Staves);
    H.Turned(Cask,Silo,24,24,162,146,Cobble,Staves);
    H.Turned(Cask,Silo,20,330,150,150,Stave,Staves);
    H.Disc(Cask,Silo+V(0,0,329),150,Beam,Staves);
    H.Turned(Turret,Silo,330,Rim,150,150,Stave,Staves);
    // Round hoops, sunk into the staves above and below. One is under eye level.
    auto Hooped=[&](int Id,double Z){H.Cast(Id,Silo,{{149.,Z-7.6,Tint(Hoop,.86f)},{154.,Z,Tint(Hoop,1.08f)},{149.,Z+7.6,Hoop}},Staves,-1.);};
    for(const double Z:{92.,204.,316.})Hooped(Cask,Z);
    for(const double Z:{(330.+Rim)*.5,Rim-20.})Hooped(Turret,Z);
    // One long curve from the eave to the tip, laid in fourteen pans. They follow the round of
    // the soffit, and only the light shows how each swells between its seams.
    auto Roofed=[&](TConstArrayView<FVector2D> Line)
    {
        TArray<FHoop> Rows;
        for(int K=0;K<Line.Num();++K)
        {
            const FHoop Row{Line[K].X,Line[K].Y,Hoop};
            Rows.Add(Row);
            // The eave is a clean edge.
            if(K==1)Rows.Add(Row);
        }
        H.Lobed(Turret,Silo+V(0,0,Rim),Rows,{Staves/2,2,0.,.012,1.05f,.9f});
    };
    const FFace Rungs(Silo,0.);
    for(const int S:{-1,1})H.Box(Cask,Rungs(154,S*19,163),V(3,3,163),Beam);
    for(int K=0;K<8;++K)H.Cast(Cask,Rungs(154,-19,30+K*38),{{2.4,0.,Beam},{2.4,38.,Beam}},6,-1.,FQuat(V::ForwardVector,-Quarter));
    if(Tower==0)
    {
        const FVector2D Hat[]={{184,-8},{186,-4},{154,24},{123,53},{102,75},{69,106},{35,137},{0,Tip-Rim}};
        H.Turned(Turret,Silo,Rim-8,Rim-8,146,184,Beam,Staves);
        Roofed(Hat);
    }
    else if(Tower==1)
    {
        const FVector2D Bell[]={{184,-8},{186,-4},{160,12},{138,35},{123,66},{107,98},{80,127},{44,150},{0,Tip-Rim}};
        H.Turned(Turret,Silo,Rim-8,Rim-8,146,184,Beam,Staves);
        Roofed(Bell);
    }
    else
    {
        // A harvest lantern, bright enough to find the farm by at dusk.
        H.Disc(Turret,Silo+V(0,0,Rim),166,Beam,Staves);
        H.Turned(Turret,Silo,Rim,Rim+66,104,104,Tone(0xffbd55,.4f,0.f,1.3f),Staves);
        for(int K=0;K<6;++K)
        {
            const FFace Mullion(Silo,K*UE_DOUBLE_PI/3.);
            H.Box(Turret,Mullion(106,0,Rim+33),V(5,5,33),Beam,Mullion.Turn);
        }
        const FVector2D Shade[]={{158,66},{160,70},{124,88},{86,108},{45,131},{0,Tip-Rim}};
        H.Turned(Turret,Silo,Rim+66,Rim+66,100,158,Beam,Staves);
        Roofed(Shade);
    }
    // A gilded herring for a weather vane.
    H.Trim(Turret,Silo+V(-1.8,-1.8,Tip-12),Silo+V(1.8,1.8,Tip+66),Beam);
    H.Cast(Turret,Silo+V(0,0,Tip),{{8.,-7.,Gold},{10.,1.,Gold},{6.6,8.,Gold},{0.,14.,Gold}},9,-1.);
    Herring(H,Turret,FFace(Silo+V(0,0,Tip+50),.7),Gold);

    // --- Yard. One piece of farm work per edition, always useful cover.
    const Tone Steel(0x8fb7c4,.34f,.32f);
    const int Churns=H.Panel(Part::Prop);
    H.Stop(Churns,V(602,326,-10),V(682,414,58));
    Churn(H,Churns,V(628,390,0),62,19,Steel,Gold);
    Churn(H,Churns,V(660,362,0),62,19,Steel,Gold);
    Churn(H,Churns,V(622,344,0),44,14,Paint,Gold);

    const int Chore=H.Panel(Part::Prop,{},130);
    if(Yard==0)
    {
        const FFace Cart(V(400,-640,0),.35);
        H.Block(Chore,Cart(0,0,38),V(114,58,50),Cart.Turn);
        H.Block(Chore,Cart(-24,0,121),V(60,45,33),Cart.Turn);
        H.Box(Chore,Cart(0,0,62),V(116,50,6),Plank,Cart.Turn);
        for(const int S:{-1,1})
        {
            H.Hewn(Chore,Cart(0,S*52,82),V(116,3,15),Paint,Cart.Turn,true,1.2);
            // Shafts leave the bed and rest on the grass, as a parked cart's do.
            H.Hewn(Chore,Cart(166,S*26,31),V(67,3.5,3.5),Beam,Cart.Turn*FQuat(V::RightVector,.42),true,1.2);
            for(const double X:{-70.,72.})Wheel(H,Chore,FFace(Cart(X,S*60,37),.35+S*Quarter),37,Beam,Brace);
        }
        // The bed rests on two bolsters. An axle runs under either of them, from wheel to wheel.
        for(const double X:{-70.,72.})
        {
            H.Turned(Chore,Cart(X,0,37),-57,57,4.4,4.4,Beam,8,Cart.Turn*FQuat(V::ForwardVector,Quarter));
            H.Hewn(Chore,Cart(X,0,47.7),V(6,52,8.9),Beam,Cart.Turn);
        }
        Bale(H,Chore,Cart,V(-54,0,90),V(27,45,22),Hay);
        Bale(H,Chore,Cart,V(4,2,90),V(28,44,22),Tint(Hay,.93f));
        Bale(H,Chore,Cart,V(-24,-2,133),V(28,42,21),Tint(Hay,1.05f));
    }
    else if(Yard==1)
    {
        const V Rick(400,-640,0);
        H.Stop(Chore,Rick+V(-78,-78,-20),Rick+V(78,78,98));
        H.Stop(Chore,Rick+V(-52,-52,98),Rick+V(52,52,198));
        // Built up in rounds. The foot of each hangs a little way over the one below it, so rain
        // runs off.
        static constexpr double Rounds[][5]={{-6.,58.,83.,100.,1.},{50.,110.,104.,99.,.97},{101.,158.,104.,84.,.94},{149.,212.,89.,58.,.9},{203.,266.,64.,7.,.86}};
        constexpr int Cols=28;
        for(const auto& Round:Rounds)H.Turned(Chore,Rick,Round[0],Round[1],Round[2],Round[3],Tint(Hay,float(Round[4])),Cols);
        // The upper two hang at eye level or over it, so they are closed underneath.
        for(const int K:{3,4})
            H.Cast(Chore,Rick,{{Rounds[K][2]-5.6,Rounds[K][0]+3.,Tint(Hay,.5f)},{Rounds[K][2],Rounds[K][0],Tint(Hay,.7f)}},Cols,-1.);
        H.Cast(Chore,Rick,{{72.,181.,Tone(0xb4532f,.8f)},{75.6,186.,Tone(0xb4532f,.8f)},{66.6,193.,Tone(0xb4532f,.8f)}},Cols,-1.);
        H.Trim(Chore,Rick+V(-4,-4,250),Rick+V(4,4,322),Beam);
        H.Cast(Chore,Rick+V(0,0,322),{{6.,-6.,Gold},{9.6,2.,Gold},{6.,9.,Gold},{0.,14.,Gold}},9,-1.);
    }
    else
    {
        const FFace Store(V(444,-640,0),0.);
        H.Stop(Chore,V(352,-748,-20),V(448,-532,132));
        H.Trim(Chore,V(358,-742,-6),V(444,-538,115),Tint(Beam,.9f));
        for(int K=0;K<15;++K)
        {
            // The colour comes from the grain and the shape does not, so nothing after it changes.
            const Tone Log=H.Worn(Plank,.14f);
            const int Key=100+4*K+64*Look;
            Billet(H,Chore,Store,(K%5-2)*39.+(K/5%2?7.:-7.),19+K/5*34,2.4+2.8*Chance(Key+3),14.8+3.*Chance(Key+2048),Key,Log);
        }
        // On both flanks of the stack the outermost logs show their whole length.
        for(const int S:{-1,1})for(int K=0;K<3;++K)
            Lain(H,Chore,FFace(V(401,-640+S*102,0),S*Quarter),19+K*34,43,S,Tint(Plank,K==1?.92f:1.06f));
        // Two posts in front, the stack itself behind.
        for(const int S:{-1,1})H.Hewn(Chore,Store(4,S*104,62),V(5,5,68),Beam);
        H.Hewn(Chore,V(406,-640,127),V(66,122,5),Paint,FQuat(V::RightVector,-.15),true);
    }
}
}

void DuneHouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    const int Look=FMath::Max(1,Edition);
    const int Seed=int32(uint32(Look)*977u+48611u);
    DuneHomestead::FPlot Plot(Site,Origin,Yaw,Look%2==0,Seed);
    if(Second)DuneHomestead::Barn(Plot,Look);
    else DuneHomestead::Riad(Plot,Look);
}
}
