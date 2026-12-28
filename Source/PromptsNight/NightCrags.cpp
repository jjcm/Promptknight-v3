#include "NightCrags.h"

namespace ShoalArt
{
namespace Cragwork
{
using V=Reef::V;
using C=Reef::C;

constexpr double Tau=UE_DOUBLE_TWO_PI;
constexpr double Deg=UE_DOUBLE_PI/180.;

static V Ray(double A,double Z=0.){return V(cos(A),sin(A),Z);}
static V Lift(double Z){return V(0,0,Z);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
// Yaw first, then a dip that lowers the +X end, then a roll about X.
static FQuat Pose(double Yaw,double Dip=0.,double Roll=0.)
{
    return FQuat(V::UpVector,Yaw)*FQuat(V::RightVector,Dip)*FQuat(V::ForwardVector,Roll);
}
// Two axes across a unit direction, chosen so that X ^ Y = Z.
static void Basis(V Z,V& X,V& Y)
{
    X=((FMath::Abs(Z.Z)>.9?V::ForwardVector:V::UpVector)^Z).GetSafeNormal();
    Y=Z^X;
}
// Noise by index, never by sequence. A distant stone can skip detail without
// moving a single cut of the stone it stands in for.
static double Chance(uint32 Seed,int K)
{
    uint32 H=(uint32(K)*0x9e3779b1u)^Seed;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
// The smaller turn between two bearings, in degrees.
static double Apart(double A,double B)
{
    const double Turn=fmod(FMath::Abs(A-B),360.);
    return FMath::Min(Turn,360.-Turn);
}

// Four pigments, from the damp foot of a stone to its worn edges. Every set
// starts in the same plum dusk, so two quarries can meet in one glade.
struct FOre
{
    C Dusk,Body,Lit,Worn;
    FOre(uint32 Shade,uint32 Mid,uint32 Sun,uint32 Edge,float Glow=0.f)
        :Dusk(Reef::Dye(Shade,0.f)),Body(Reef::Dye(Mid,Glow*.5f)),Lit(Reef::Dye(Sun,Glow)),Worn(Reef::Dye(Edge,Glow)){}
    C At(double T) const
    {
        if(T<.42)return Blend(Dusk,Body,T/.42);
        if(T<.76)return Blend(Body,Lit,(T-.42)/.34);
        return Blend(Lit,Worn,(T-.76)/.24);
    }
    // This stone with something else grown over a part of it.
    FOre Under(const FOre& Other,double Share) const
    {
        FOre Mixed=*this;
        Mixed.Dusk=Blend(Dusk,Other.Dusk,Share);
        Mixed.Body=Blend(Body,Other.Body,Share);
        Mixed.Lit=Blend(Lit,Other.Lit,Share);
        Mixed.Worn=Blend(Worn,Other.Worn,Share);
        return Mixed;
    }
};
// How a block is dressed. Wear is the usual width of its rubbed edges, Step
// the depth of a fracture across its broad sides, Edge the light on the wear
// and Dish how far a side has been hollowed.
struct FFinish
{
    double Wear=7.,Step=0.,Shift=0.,Edge=.12,Rough=.86,Metal=0.,Dish=1.6;
};

// ---- Blocks. A stone is what is left between a handful of saw cuts.

struct FSaw
{
    V Out;
    double At;
};
struct FNook
{
    V P;
    int Edge;
};
using FLoop=TArray<FNook,TInlineAllocator<24>>;

// Keeps the part of a convex loop behind one cut. Every edge remembers the
// cut that made it, which is how the wear finds the edges of a block.
static void Trim(FLoop& Loop,const FSaw& Saw,int Id)
{
    FLoop Kept;
    const int N=Loop.Num();
    for(int J=0;J<N;++J)
    {
        const FNook A=Loop[J],B=Loop[(J+1)%N];
        const double DA=(Saw.Out|A.P)-Saw.At,DB=(Saw.Out|B.P)-Saw.At;
        if(DA<=0.)Kept.Add(A);
        if((DA<=0.)!=(DB<=0.))Kept.Add({FMath::Lerp(A.P,B.P,DA/(DA-DB)),DA<=0.?Id:A.Edge});
    }
    Loop=MoveTemp(Kept);
}
static V Middle(const FLoop& Loop)
{
    V Sum=V::ZeroVector;
    for(const FNook& Nook:Loop)Sum+=Nook.P;
    return Sum/FMath::Max(1,Loop.Num());
}
static double Area(const FLoop& Loop,V Out)
{
    V Sum=V::ZeroVector;
    for(int J=2;J<Loop.Num();++J)Sum+=(Loop[J-1].P-Loop[0].P)^(Loop[J].P-Loop[0].P);
    return .5*(Sum|Out);
}
// How wide a circle round a point may grow before it meets an edge.
static double Room(const FLoop& Loop,V From)
{
    double Least=900.;
    for(int J=0;J<Loop.Num();++J)
    {
        const V Edge=(Loop[(J+1)%Loop.Num()].P-Loop[J].P).GetSafeNormal(),Arm=From-Loop[J].P;
        Least=FMath::Min(Least,(Arm-Edge*(Arm|Edge)).Size());
    }
    return Least;
}

// A convex block around a core box in its own frame. A cut is given by its
// direction and by its slack, the distance it stands off the core. Slack of
// zero or more can never open the core, whatever the direction. That leaves
// every side free to face where it likes, so few of them should be square.
struct FHull
{
    V Heart,Half;
    FQuat Turn;
    TArray<FSaw,TInlineAllocator<64>> Saws;

    FHull(V Centre,V Size,FQuat Q=FQuat::Identity):Heart(Centre),Half(Size),Turn(Q){}
    FHull& Cut(V Way,double Slack)
    {
        const V D=Way.GetSafeNormal(),Out=Turn.RotateVector(D);
        Saws.Add({Out,(Out|Heart)+(D.GetAbs()|Half)+Slack});
        return *this;
    }
    // The same by bearing and by how far the side leans back, in degrees. A
    // side that leans forward has a lean below zero, and a crown nearly 90.
    FHull& Face(double Yaw,double Lean,double Slack)
    {
        return Cut(Ray(Yaw*Deg)*cos(Lean*Deg)+Lift(sin(Lean*Deg)),Slack);
    }
    // The six sides of the core.
    FHull& Sides(double Slack=0.)
    {
        for(const V Way:{V(1,0,0),V(-1,0,0),V(0,1,0),V(0,-1,0),V(0,0,1),V(0,0,-1)})Cut(Way,Slack);
        return *this;
    }
    // A cut through a point of the world, for stones that share a joint.
    FHull& Slice(V Way,V Through)
    {
        const V Out=Way.GetSafeNormal();
        Saws.Add({Out,Out|Through});
        return *this;
    }

    // How far a line from inside the block runs before it leaves. Here the
    // sides meet in a bend and not an edge, softer for a lower Keen.
    double Reach(V From,V Way,double Keen) const
    {
        double Sum=0.;
        for(const FSaw& Saw:Saws)
        {
            const double Toward=Saw.Out|Way;
            if(Toward>1.e-4)Sum+=pow(Toward/FMath::Max(1.,Saw.At-(Saw.Out|From)),Keen);
        }
        return pow(Sum,-1./Keen);
    }
    // Height of the crown above one point of the plan, bent the same way.
    double Crest(V P) const
    {
        double Sum=0.;
        for(const FSaw& Saw:Saws)
            if(Saw.Out.Z>.35)Sum+=exp(20.-.2*(Saw.At-Saw.Out.X*P.X-Saw.Out.Y*P.Y)/Saw.Out.Z);
        return 100.-5.*log(Sum);
    }
    // Whether one side of some other block lies wholly inside this one, and
    // deep enough that no break in the surface could show it.
    bool Hides(const FLoop& Loop) const
    {
        for(const FSaw& Saw:Saws)
        for(const FNook& Nook:Loop)if((Saw.Out|Nook.P)>Saw.At-8.)return false;
        return true;
    }

    // The outline of one side, counterclockwise from outside. Empty when
    // another cut has already taken all of it.
    FLoop Side(int K) const
    {
        const FSaw& Own=Saws[K];
        V X,Y;
        Basis(Own.Out,X,Y);
        const V Mid=Own.Out*Own.At;
        FLoop Loop;
        for(int J=0;J<4;++J)
            Loop.Add({Mid+X*(J==1 || J==2?900.:-900.)+Y*(J>1?900.:-900.),INDEX_NONE});
        for(int J=0;J<Saws.Num() && Loop.Num()>2;++J)if(J!=K)Trim(Loop,Saws[J],J);
        for(int J=Loop.Num()-1;J>=0 && Loop.Num()>2;--J)
            if((Loop[J].P-Loop[(J+1)%Loop.Num()].P).SizeSquared()<.0025)Loop.RemoveAt(J);
        if(Loop.Num()<3)Loop.Reset();
        return Loop;
    }
    // Rubs the edges down with one more cut each. A few stay keen, a few go
    // in one broad slant, and hardly any is as wide at one end as the other.
    void Wear(double Width,uint32 Seed)
    {
        const int Count=Saws.Num();
        TArray<FSaw> Facets;
        for(int K=0;K<Count;++K)
        {
            const FLoop Loop=Side(K);
            for(int J=0;J<Loop.Num();++J)
            {
                const int Other=Loop[J].Edge;
                if(Other<=K)continue;
                const V A=Loop[J].P,B=Loop[(J+1)%Loop.Num()].P;
                const double Bend=Saws[K].Out|Saws[Other].Out,Long=(B-A).Size();
                if(Bend>.955 || FMath::Max(A.Z,B.Z)<-26. || Long<5.)continue;
                const int Key=K*61+Other;
                const double Luck=Chance(Seed,Key),Broad=Width*(Luck<.25?.4:Luck<.8?1.:2.3);
                // How deep a facet goes for each centimetre of its width.
                const double Deep=.5*Broad*FMath::Sqrt((1.-Bend)/(1.+Bend));
                const double Here=FMath::Min(7.,Deep*(.4+Chance(Seed,Key+7001)));
                const double There=FMath::Min(7.,Deep*(.4+Chance(Seed,Key+9001)));
                const V Out=((Saws[K].Out+Saws[Other].Out).GetSafeNormal()
                    +(B-A).GetSafeNormal()*((There-Here)/FMath::Max(30.,Long))).GetSafeNormal();
                Facets.Add({Out,(Out|A)-Here});
            }
        }
        Saws.Append(Facets);
    }
};
// One side of a boulder, for FHull::Face.
struct FSide
{
    double Yaw,Lean,Slack;
};
// A crooked stone around the cover box.
static FHull Boulder(std::initializer_list<FSide> Sides)
{
    FHull Block(V(0,0,26),V(100,85,71));
    for(const FSide& Side:Sides)Block.Face(Side.Yaw,Side.Lean,Side.Slack);
    Block.Cut(V(0,0,-1),12.);
    return Block;
}

// ---- Sheets. A welded surface for everything that is not flat.

// A buried knot lies inside the stone. Nothing is drawn between three of them.
struct FKnit
{
    V At;
    C Tint;
    float Rough=.86f,Metal=0.f;
    bool Buried=false;
};
struct FSheet
{
    TArray<FKnit> Knots;
    TArray<int> Faces;

    int Knot(V At,C Tint,double Rough=.86,double Metal=0.)
    {
        return Knots.Add({At,Tint,float(Rough),float(Metal)});
    }
    // Counterclockwise from outside.
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        const double Down=(Knots[A].At-Knots[D].At).SizeSquared(),Up=(Knots[B].At-Knots[E].At).SizeSquared();
        if(Down<=Up){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
};
// One ring of a form sunk into the side of a block. Share runs from its
// outline at one to its heart at zero. Floor fades in a second pigment.
struct FRung
{
    double Share,Depth,Shift,Floor=0.;
};

struct FMason
{
    Reef::FReefMesh& M;
    const bool Far;
    const uint32 Seed;

    FMason(Reef::FReefMesh& Mesh,bool Distant,uint32 Number):M(Mesh),Far(Distant),Seed(Number){}

    double Dice(int K) const {return Chance(Seed,K);}
    double Dice(int K,double Lo,double Hi) const {return FMath::Lerp(Lo,Hi,Chance(Seed,K));}
    // Height across a run of flutes, four steps to each: a sharp rib and then
    // a hollow raked to one side.
    double Flute(int J) const
    {
        constexpr double Rake[]={1.,.34,0.,.46};
        return Rake[J%4]*Dice(J/4,.74,1.);
    }

    // Stone pales toward the sky and sinks into damp shade at the soil. The
    // stones are turned at random, so no side may paint in its own sun.
    static double Tone(V At,V Out,double Shift=0.)
    {
        const double Dry=FMath::SmoothStep(-20.,30.,At.Z);
        return (.35+.2*Out.Z+.17*At.Z/100.+Shift)*(.55+.45*Dry);
    }
    int Put(V At,V Normal,C Tint,double Rough,double Metal)
    {
        M.Vertex(At,Normal,Reef::FPaint(Tint,float(Rough),float(Metal)));
        return M.P.Num()-1;
    }
    // Reef front faces wind clockwise. The normals pick the side.
    void Face(int A,int B,int D)
    {
        const V Front=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
        if(Front.SizeSquared()<1.e-3)return;
        if((Front|(M.N[A]+M.N[B]+M.N[D]))<0.)M.Tri(A,D,B);
        else M.Tri(A,B,D);
    }

    // Bends sharper than Crease, a cosine, keep a hard edge. Everything
    // gentler shades as one curve. What the soil hides is never drawn. Rock
    // is lit by its broad sides. On something soft every face has an Even
    // say, or the wide top of it would flatten the roll at its hem.
    void Lay(const FSheet& Sheet,double Crease,bool Even=false)
    {
        const TArray<int>& I=Sheet.Faces;
        const int Count=I.Num()/3;
        TArray<V> Broad,Unit;
        TArray<int> First,Around;
        First.SetNumZeroed(Sheet.Knots.Num()+1);
        for(int K=0;K<Count;++K)
        {
            const V A=Sheet.Knots[I[3*K]].At;
            const V N=(Sheet.Knots[I[3*K+1]].At-A)^(Sheet.Knots[I[3*K+2]].At-A);
            Broad.Add(N);
            Unit.Add(N.GetSafeNormal(1.e-6));
            for(int J=0;J<3;++J)++First[I[3*K+J]+1];
        }
        for(int K=1;K<First.Num();++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(I.Num());
        for(int K=0;K<I.Num();++K)Around[Next[I[K]]++]=K/3;
        TArray<TArray<int,TInlineAllocator<4>>> Twins;
        Twins.SetNum(Sheet.Knots.Num());
        for(int K=0;K<Count;++K)
        {
            if(Unit[K].IsZero())continue;
            double Top=-100.;
            bool Hidden=true;
            for(int J=0;J<3;++J)
            {
                const FKnit& Knit=Sheet.Knots[I[3*K+J]];
                Top=FMath::Max(Top,Knit.At.Z);
                Hidden=Hidden && Knit.Buried;
            }
            if(Hidden || Top<-36.)continue;
            int Corner[3]={};
            for(int J=0;J<3;++J)
            {
                const int Id=I[3*K+J];
                V Sum=V::ZeroVector;
                for(int F=First[Id];F<First[Id+1];++F)
                    if((Unit[Around[F]]|Unit[K])>=Crease)Sum+=Even?Unit[Around[F]]:Broad[Around[F]];
                const V Normal=Sum.GetSafeNormal(1.e-6,Unit[K]);
                Corner[J]=INDEX_NONE;
                for(const int Twin:Twins[Id])if((M.N[Twin]|Normal)>.9999)Corner[J]=Twin;
                if(Corner[J]!=INDEX_NONE)continue;
                const FKnit& Knit=Sheet.Knots[Id];
                Corner[J]=Put(Knit.At,Normal,Knit.Tint,Knit.Rough,Knit.Metal);
                Twins[Id].Add(Corner[J]);
            }
            Face(Corner[0],Corner[1],Corner[2]);
        }
    }

    // One side of a block, a little hollow and darker at heart.
    void Facet(const FLoop& Loop,V Out,const FOre& Ore,const FFinish& Finish,double Shift,double Hollow)
    {
        const int N=Loop.Num();
        if(!Far && N>3 && Hollow>0.)
        {
            FSheet Dish;
            const V Mid=Middle(Loop)-Out*Finish.Dish;
            Dish.Knot(Mid,Ore.At(Tone(Mid,Out,Shift-Hollow)),Finish.Rough,Finish.Metal);
            for(const FNook& Nook:Loop)Dish.Knot(Nook.P,Ore.At(Tone(Nook.P,Out,Shift)),Finish.Rough,Finish.Metal);
            for(int J=0;J<N;++J)Dish.Tri(0,1+J,1+(J+1)%N);
            Lay(Dish,.5);
            return;
        }
        const int K=M.P.Num();
        for(const FNook& Nook:Loop)Put(Nook.P,Out,Ore.At(Tone(Nook.P,Out,Shift)),Finish.Rough,Finish.Metal);
        for(int J=2;J<N;++J)Face(K,K+J-1,K+J);
    }
    // A shell has sprung from one part of a broad side. The break dies out
    // at both ends, so the outline of the side never moves.
    bool Spall(const FLoop& Loop,V Out,const FOre& Ore,const FFinish& Finish,double Shift,int Key)
    {
        const double Reach=FMath::Sqrt(Area(Loop,Out));
        if(Reach<62. || Out.Z<-.5 || Dice(Key)<.35)return false;
        V X,Y;
        Basis(Out,X,Y);
        const double Slant=Dice(Key+1,-1.1,1.1);
        const V Side=(X*cos(Slant)+Y*sin(Slant))*(Dice(Key+2)<.5?-1.:1.);
        const FSaw Knife{Side,(Side|Middle(Loop))+Reach*Dice(Key+3,-.2,.2)};
        constexpr int Break=-7,Kinks=4;
        FLoop Proud=Loop,Sunk=Loop;
        Trim(Proud,Knife,Break);
        Trim(Sunk,{-Side,-Knife.At},Break);
        auto Find=[](const FLoop& Part)
        {
            return Part.IndexOfByPredicate([](const FNook& Nook){return Nook.Edge==Break;});
        };
        const int High=Find(Proud),Low=Find(Sunk);
        if(High==INDEX_NONE || Low==INDEX_NONE)return false;
        const V From=Proud[High].P,To=Proud[(High+1)%Proud.Num()].P;
        if((To-From).SizeSquared()<1600.)return false;

        FSheet Wall,Bed;
        auto Dye=[&](V At,double More){return Ore.At(Tone(At,Out,Shift+More));};
        V Lip[Kinks+2],Deep[Kinks+2];
        for(int J=0;J<Kinks+2;++J)
        {
            const bool End=J==0 || J==Kinks+1;
            const double T=End?(J?1.:0.):(J+Dice(Key+10+J,-.3,.3))/(Kinks+1.);
            const double Stray=End?0.:(J%2?1.:-1.)*Reach*Dice(Key+20+J,.02,.09);
            Lip[J]=FMath::Lerp(From,To,T)+Side*Stray;
            Deep[J]=Lip[J]-Out*(End?0.:Finish.Step*Dice(Key+30+J,.65,1.1));
            Wall.Knot(Deep[J],Dye(Deep[J],-.2),Finish.Rough,Finish.Metal);
            Wall.Knot(Lip[J],Dye(Lip[J],.16),Finish.Rough,Finish.Metal);
            if(J)Wall.Quad(2*J-2,2*J,2*J+1,2*J-1);
        }
        Lay(Wall,.8);
        for(int J=1;J<=Kinks;++J)Proud.Insert(FNook{Lip[J],Break},High+J);
        Facet(Proud,Out,Ore,Finish,Shift,.06);

        const V Mid=Middle(Sunk)-Out*(.45*Finish.Step);
        Bed.Knot(Mid,Dye(Mid,-.08),Finish.Rough,Finish.Metal);
        for(int J=0;J<Sunk.Num();++J)
        {
            Bed.Knot(Sunk[J].P,Dye(Sunk[J].P,-.02),Finish.Rough,Finish.Metal);
            for(int K=Kinks;J==Low && K>0;--K)Bed.Knot(Deep[K],Dye(Deep[K],-.14),Finish.Rough,Finish.Metal);
        }
        const int Ring=Bed.Knots.Num()-1;
        for(int J=0;J<Ring;++J)Bed.Tri(0,1+J,1+(J+1)%Ring);
        Lay(Bed,.99);
        return true;
    }
    // A point on a side, off its middle by some share of the room there is.
    V Aim(const FLoop& Loop,V Out,int Key,double Stray) const
    {
        V X,Y;
        Basis(Out,X,Y);
        const V Mid=Middle(Loop);
        const double A=Tau*Dice(Key);
        return Mid+(X*cos(A)+Y*sin(A))*(Stray*Room(Loop,Mid));
    }
    // Sinks a turned form into one side of a block. Its first rung lies on
    // the outline, so the edges around it stay closed. With a Circle the
    // other rungs are roughly round and share that radius. From afar three
    // rungs do, all in the mean shade of the form: the outline, the middle
    // one and the heart.
    void Sink(const FLoop& Loop,V Out,V Focus,TConstArrayView<FRung> Rungs,double Crease,const FOre& Ore,
              const FFinish& Finish,double Span,double Circle=0.,const FOre* Floor=nullptr)
    {
        FRung Plain[]={Rungs[0],Rungs[Rungs.Num()/2],Rungs.Last()};
        if(Far)
        {
            double Mean=0.;
            for(const FRung& Rung:Rungs)Mean+=Rung.Shift/Rungs.Num();
            for(FRung& Rung:Plain)Rung.Shift=Mean;
            Rungs=TConstArrayView<FRung>(Plain);
        }
        TArray<V,TInlineAllocator<48>> Hem;
        for(int J=0;J<Loop.Num();++J)
        {
            const V A=Loop[J].P,B=Loop[(J+1)%Loop.Num()].P;
            const int Cuts=Far?1:FMath::Max(1,FMath::RoundToInt32((B-A).Size()/Span));
            for(int K=0;K<Cuts;++K)Hem.Add(FMath::Lerp(A,B,double(K)/Cuts));
        }
        V X,Y;
        Basis(Out,X,Y);
        Focus-=Out*((Focus-Loop[0].P)|Out);
        FSheet Sheet;
        const int N=Hem.Num(),Last=Rungs.Num()-1;
        const double Phase=Tau*Chance(Seed,FMath::RoundToInt32(Circle*40.)+3000);
        for(int R=0;R<=Last;++R)
        for(int J=0;J<(R<Last?N:1);++J)
        {
            const FRung& Rung=Rungs[R];
            V Arm=Hem[J]-Focus;
            if(R && Circle>0.)
            {
                const double A=FMath::Atan2(Arm|Y,Arm|X);
                Arm=(X*cos(A)+Y*sin(A))*(Circle*(1.+.11*sin(2.*A+Phase)+.07*sin(3.*A-2.*Phase)));
            }
            const V P=Focus+Arm*(R<Last?Rung.Share:0.)-Out*Rung.Depth;
            const double T=Tone(P,Out,Finish.Shift+Rung.Shift);
            Sheet.Knot(P,Floor?Blend(Ore.At(T),Floor->At(T),Rung.Floor):Ore.At(T),Finish.Rough,Finish.Metal);
        }
        for(int R=0;R<Last;++R)
        for(int J=0;J<N;++J)
        {
            const int A=R*N+J,B=R*N+(J+1)%N;
            if(R+1==Last)Sheet.Tri(A,B,Last*N);
            else Sheet.Quad(A,B,B+N,A+N);
        }
        Lay(Sheet,Crease);
    }

    // Dresses a block. Carve may take over any of its sides, near or far,
    // and answers true when it has. Distant blocks keep every cut but lose
    // the wear and the breaks. A crystal can name the stone it grew in, and
    // is then only drawn where it has come out.
    void Hew(FHull Block,const FOre& Ore,const FFinish& Finish,int Key,TFunctionRef<bool(const FLoop&,V,int)> Carve,
             const FHull* Around=nullptr)
    {
        const int Count=Block.Saws.Num();
        if(!Far && Finish.Wear>0.)Block.Wear(Finish.Wear,Seed+uint32(Key)*977u);
        for(int K=0;K<Block.Saws.Num();++K)
        {
            const V Out=Block.Saws[K].Out;
            const FLoop Loop=Block.Side(K);
            double Top=-100.;
            for(const FNook& Nook:Loop)Top=FMath::Max(Top,Nook.P.Z);
            if(Top<-30. || (Far && Out.Z<-.7) || Area(Loop,Out)<(Far?10.:1.))continue;
            if(Around && Around->Hides(Loop))continue;
            const bool Rubbed=K>=Count;
            const double Grain=(Dice(Key*131+K)-.5)*(Rubbed?.1:.17);
            if(Rubbed)
            {
                Facet(Loop,Out,Ore,Finish,Finish.Shift+Finish.Edge*(.68+.32*Out.Z)+Grain,0.);
                continue;
            }
            if(Carve(Loop,Out,K))continue;
            if(!Far && Finish.Step>0. && Spall(Loop,Out,Ore,Finish,Finish.Shift+Grain,Key*379+K*41))continue;
            Facet(Loop,Out,Ore,Finish,Finish.Shift+Grain,.07);
        }
    }
    void Hew(const FHull& Block,const FOre& Ore,const FFinish& Finish,int Key)
    {
        Hew(Block,Ore,Finish,Key,[](const FLoop&,V,int){return false;});
    }
    // The dark behind a joint. It lies well inside the cover box and has no
    // square shoulders, for it should be guessed at and never seen.
    void Heart(const FOre& Ore,double Inset=12.)
    {
        FHull Block(V(0,0,26),V(100,85,71));
        Block.Sides(-Inset).Cut(V(1,1,.2),-32.).Cut(V(-1,1,.3),-28.).Cut(V(-1,-1,.2),-34.).Cut(V(1,-1,.3),-30.);
        Block.Cut(V(1,.3,1),-30.).Cut(V(-1,-.2,1),-28.);
        Hew(Block,Ore,{0.,0.,-.24,0.,.92,0.,0.},7);
    }
    // A loose stone with no two of its sides square to each other.
    FHull Rubble(V At,V Size,FQuat Turn,int Key) const
    {
        const int Lot=5000+Key*20;
        FHull Block(At,Size,Turn);
        for(int J=0;J<6;++J)
            Block.Cut(Ray(Tau*(J+Dice(Lot+J,-.3,.3))/6.,Dice(Lot+6+J,-.1,.45)),Dice(Lot+12+J,-5.,0.));
        Block.Cut(V(Dice(Lot+18,.1,.5),Dice(Lot+19,-.4,.4),1),-1.).Cut(V(-Dice(Lot+18,.2,.6),Dice(Lot+17,-.5,.5),1),-3.);
        Block.Cut(V(0,0,-1),0.);
        return Block;
    }

    // A turned form. Rows climb from the buried foot and columns run round it
    // counterclockwise. A closed form ends in one point on top. The distant
    // stone visits a few of the same points and so keeps the same outline.
    template<class TAt,class TInk>
    void Loft(int Rows,std::initializer_list<int> Coarse,int Cols,int Skip,bool Closed,double Crease,TAt At,TInk Ink,bool Even=false)
    {
        const int Count=Far?int(Coarse.size()):Rows,Step=Far?Skip:1,N=Cols/Step;
        FSheet Sheet;
        for(int R=0;R<Count;++R)
        for(int J=0;J<(Closed && R+1==Count?1:N);++J)
        {
            const int Row=Far?Coarse.begin()[R]:R;
            Sheet.Knots.Add(Ink(Row,J*Step,At(Row,J*Step)));
        }
        for(int R=0;R+1<Count;++R)
        for(int J=0;J<N;++J)
        {
            const int A=R*N+J,B=R*N+(J+1)%N;
            if(Closed && R+2==Count)Sheet.Tri(A,B,(R+1)*N);
            else Sheet.Quad(A,B,B+N,A+N);
        }
        Lay(Sheet,Crease,Even);
    }
    // Something soft, seen from close by. Rings climb from its hem to one point
    // on top, and each has as many knots as the ring below it or half as many,
    // since only the hem has a line to draw. At and Ink are told the ring and
    // the share of the way round.
    template<class TAt,class TInk>
    void Cover(std::initializer_list<int> Rings,TAt At,TInk Ink)
    {
        FSheet Sheet;
        const int Count=int(Rings.size());
        int Below=0;
        for(int R=0;R<=Count;++R)
        {
            const int N=R<Count?Rings.begin()[R]:1,Above=Sheet.Knots.Num();
            for(int J=0;J<N;++J)Sheet.Knots.Add(Ink(R,double(J)/N,At(R,double(J)/N)));
            const int Under=R?Rings.begin()[R-1]:0;
            for(int J=0;J<Under;++J)
            {
                const int A=Below+J,B=Below+(J+1)%Under;
                if(N==1)Sheet.Tri(A,B,Above);
                else if(N==Under)Sheet.Quad(A,B,Above+(J+1)%N,Above+J);
                else if(J%2==0)Sheet.Tri(A,B,Above+J/2);
                else
                {
                    const int Next=Above+(J/2+1)%N;
                    Sheet.Tri(A,B,Next);
                    Sheet.Tri(A,Next,Above+J/2);
                }
            }
            Below=Above;
        }
        Lay(Sheet,-.2,true);
    }

    // Moss, snow or salt that has settled over a crown. It lies on the block
    // beneath it as one soft fold. Hem answers how far down it comes at each
    // bearing, in degrees from straight above the eye.
    template<class THem>
    void Shawl(const FHull& Block,V Eye,double Deep,int Cols,const FOre& Ore,int Key,THem Hem)
    {
        if(!Far)
        {
            // Close by, the hem rolls under in three steps. The fold thickens,
            // thins and changes shade in long waves. Chance at every knot would
            // only draw the knots.
            static constexpr double Run[]={1.,.985,.93,.72,.38,0.},Full[]={-.6,.5,1.,1.12,1.06,1.},Pale[]={.24,.42,.6,.7,.75,.77};
            const int Half=FMath::RoundToInt32(.8*Cols);
            const double Phase=Tau*Dice(Key*97);
            auto Wave=[&](int Row,double Yaw){return sin((3.*Yaw)*Deg+Phase+1.1*Row)+.6*sin((5.*Yaw)*Deg-2.*Phase-.9*Row);};
            Cover({2*Half,2*Half,2*Half,Half,Half},
                [&](int Row,double Round)
                {
                    const double Yaw=360.*Round,Down=Hem(Yaw)*Run[Row]*Deg;
                    const V Way=Ray(Yaw*Deg)*sin(Down)+Lift(cos(Down));
                    return Eye+Way*(Block.Reach(Eye,Way,26.)+Deep*(Full[Row]+(Row?.09*Wave(Row,Yaw):0.)));
                },
                [&](int Row,double Round,V P){return FKnit{P,Ore.At(Pale[Row]+.03*Wave(Row,360.*Round)),.93f};});
            return;
        }
        static constexpr double Share[]={1.,.98,.78,.42,0.},Swell[]={-.6,.8,1.15,1.,1.},Shade[]={.3,.5,.66,.74,.76};
        Loft(5,{1,3,4},Cols,2,true,.3,
            [&](int Row,int Col)
            {
                const double Yaw=360.*Col/Cols,Down=Hem(Yaw)*Share[Row]*Deg;
                const V Way=Ray(Yaw*Deg)*sin(Down)+Lift(cos(Down));
                return Eye+Way*(Block.Reach(Eye,Way,26.)+Deep*(Swell[Row]+Dice(Key*97+Row*40+Col,-.14,.14)));
            },
            [&](int Row,int Col,V P)
            {
                return FKnit{P,Ore.At(Shade[Row]+Dice(Key*83+Row*40+Col,-.06,.06)),.93f};
            });
    }
    // Something soft that has gathered at the foot: a drift or a bank of sand.
    // Its hem runs well into the soil, for the ground may fall away there.
    void Heap(V At,V Size,double Yaw,const FOre& Ore,int Key)
    {
        static constexpr double Reach[]={1.05,.92,.55,0.},Rise[]={0.,.4,.86,1.};
        const FQuat Q=Pose(Yaw);
        if(!Far)
        {
            // Close by, the hem goes in one curve through the same ten marks that
            // give the distant one its corners, and the back of it is round.
            static constexpr double Spread[]={1.05,.93,.62,0.},Climb[]={0.,.37,.83,1.},Pale[]={.22,.42,.64,.77};
            auto Mark=[&](int J){return Dice(Key*53+(J+10)%10,.8,1.1);};
            auto Hem=[&](double Round)
            {
                const int J=int(10.*Round+.001);
                const double T=FMath::Max(0.,10.*Round-J),P0=Mark(J-1),P1=Mark(J),P2=Mark(J+1),P3=Mark(J+2);
                return P1+.5*T*(P2-P0+T*(2.*P0-5.*P1+4.*P2-P3+T*(3.*(P1-P2)+P3-P0)));
            };
            Cover({20,20,10},
                [&](int Row,double Round)
                {
                    const double A=Tau*Round,Share=Spread[Row]*(Row<3?Hem(Round):0.);
                    V P=At+Q.RotateVector(Size*V(cos(A)*Share+.3*Climb[Row],sin(A)*Share,Climb[Row]));
                    if(Row==0)P.Z=-46.;
                    return P;
                },
                [&](int Row,double Round,V P){return FKnit{P,Ore.At(Pale[Row]+.035*sin(2.*Tau*Round+Key)),.93f};});
            return;
        }
        Loft(4,{0,1,3},10,2,true,.1,
            [&](int Row,int Col)
            {
                const double A=Tau*Col/10.,Share=Reach[Row]*Dice(Key*53+Col,.8,1.1);
                // The peak has blown toward one end.
                V P=At+Q.RotateVector(Size*V(cos(A)*Share+.3*Rise[Row],sin(A)*Share,Rise[Row]));
                if(Row==0)P.Z=-46.;
                return P;
            },
            [&](int Row,int Col,V P)
            {
                return FKnit{P,Ore.At(.26+.17*Row+Dice(Key*71+Row*10+Col,-.06,.06)),.93f};
            });
    }
};

// ---- 0 Lantern Plaza. Celadon stone and tea moss.

// A small crooked hillside. None of its terraces goes all the way round: each
// starts from bare rock, widens as it climbs or sinks, and runs out again.
static void Terrace(FMason& K)
{
    const FOre Clay(0x3b3953,0x7d9a90,0xbcd3b4,0xf2eed0),Moss(0x23503f,0x3f8f48,0x94c94c,0xdcee86);
    const FHull Hill=Boulder({{2,6,2},{44,4,1},{88,8,1},{131,3,0},{174,-4,3},{226,5,0},{272,-3,4},{321,6,1},
        {18,81,2},{200,79,3},{285,80,4},{60,45,6},{150,38,2},{245,50,3}});
    // Height of a lip, how far it tilts and toward where, the bearing at which
    // its tread is widest, how far that runs to either side, and the width.
    struct FLedge{double Lip,Tilt,Toward,Core,Run,Wide;};
    static constexpr FLedge Ledges[]={{19,7,20,335,100,14},{41,10,190,110,85,12},{60,9,300,225,95,13},{80,7,60,20,90,11}};
    constexpr int Cols=24,Count=UE_ARRAY_COUNT(Ledges),Brow=3*Count;
    auto Height=[&](int S,double Yaw){return Ledges[S].Lip+Ledges[S].Tilt*cos((Yaw-Ledges[S].Toward)*Deg);};
    auto Tread=[&](int S,double Yaw)
    {
        const double Off=Apart(Yaw,Ledges[S].Core)/Ledges[S].Run;
        return Off<1.?Ledges[S].Wide*pow(cos(UE_DOUBLE_HALF_PI*Off),.7):0.;
    };
    // The bare rock at one height, pushed out by all the treads above it.
    auto Wall=[&](int S,double Yaw,double Z)
    {
        double Out=Hill.Reach(Lift(Z),Ray(Yaw*Deg),16.);
        for(int J=S;J<Count;++J)Out+=Tread(J,Yaw);
        return Out;
    };
    auto Bearing=[&](int Row,int Col)
    {
        return 15.*Col+K.Dice(Col,-3.,3.)+K.Dice(700+Row/3*30+Col,-2.5,2.5);
    };
    // Each ledge takes three rows: the riser, its lip and the back of the
    // tread. Four more close the crown.
    K.Loft(Brow+4,{0,1,2,4,5,7,8,10,11,13,15},Cols,2,true,.9,
        [&](int Row,int Col)
        {
            const double Yaw=Bearing(Row,Col);
            const V Way=Ray(Yaw*Deg);
            if(Row<Brow)
            {
                const int S=Row/3,Part=Row%3;
                const double Lip=Height(S,Yaw),Z=Part?Lip:S?.5*(Lip+Height(S-1,Yaw)):-50.;
                const double Worn=Part?0.:K.Dice(40+S*30+Col,-2.5,3.5);
                return Way*(Wall(Part==2?S+1:S,Yaw,Z)+Worn)+Lift(Z);
            }
            constexpr double Share[]={1.,.86,.45,0.};
            V P=Way*(Hill.Reach(Lift(93.),Way,16.)*Share[Row-Brow]);
            P.Z=Row==Brow?93.:Hill.Crest(P);
            return P;
        },
        [&](int Row,int Col,V P)
        {
            const bool Crown=Row>=Brow;
            const int S=Row/3,Part=Row%3;
            const double Lush=Crown?(Row==Brow?.4:1.):Part?(Part==2?1.:.6)*FMath::Min(1.,Tread(S,Bearing(Row,Col))/7.):.1;
            const double T=FMason::Tone(P,Lift(Crown || Part==2?.7:0.),K.Dice(200+Row*30+Col,-.07,.07));
            // Close by the moss changes in patches, and not from knot to knot.
            const double Patch=K.Far?K.Dice(500+Row*30+Col,-.08,.08):.06*sin(.052*P.X+.041*P.Y+.06*P.Z);
            return FKnit{P,Blend(Clay.At(T),Moss.At(.58+.0012*P.Z+Patch),Lush),.88f};
        });
    if(K.Far)return;
    // Cushions of moss lie along the treads and spill a little over the lips.
    for(int S=0;S<Count;++S)
        K.Loft(13,{},5,1,false,.4,
            [&](int Row,int Col)
            {
                constexpr double Across[]={-.3,.5,1.08,1.14,.9},Rise[]={1.5,6.,4.,-2.5,-6.};
                const double Yaw=Ledges[S].Core+Ledges[S].Run*(Row/6.-1.),Lip=Height(S,Yaw),Wide=Tread(S,Yaw);
                // It hangs over in long tongues, some of them longer than others.
                const double Drip=Col>2?3.4+2.8*sin(1.5*Row+2.3*S)+K.Dice(400+S*20+Row,-.6,.6):0.;
                return Ray(Yaw*Deg)*(Wall(S+1,Yaw,Lip)+Wide*Across[Col])+Lift(Lip+(Rise[Col]-Drip)*FMath::Min(1.,Wide/6.));
            },
            [&](int Row,int Col,V P)
            {
                constexpr double Shade[]={.52,.74,.66,.42,.22};
                return FKnit{P,Moss.At(Shade[Col]+.05*sin(1.1*Row+.9*Col+S)),.93f};
            },true);
    K.Shawl(Hill,Lift(38.),5.,20,Moss,5,[](double Yaw){return 56.+8.*sin((2.*Yaw+40.)*Deg)+5.*sin(5.*Yaw*Deg);});
}

// A boulder that split once, slid by a hand and healed with jade. The halves
// were never alike: one shoulders up, and the other leans away from it.
static void Cleft(FMason& K)
{
    const FOre Skin(0x37344e,0x7d9186,0xbccaac,0xf4ebca),Jade(0x0f5b55,0x2fa583,0x9fe6b4,0xf0ffdc,.02f);
    const FOre Moss(0x214d3d,0x3b8745,0x8dc44b,0xd6ea80);
    const FFinish Hewn{9.,6.};
    FHull West=Boulder({{96,7,3},{128,-5,0},{158,13,2},{190,5,3},{232,9,0},{266,-4,5},
        {150,80,0},{262,76,1},{40,83,1},{205,46,2},{118,50,4},{250,33,1}});
    FHull East=Boulder({{279,9,2},{318,3,0},{352,-6,4},{24,6,3},{58,10,0},{92,4,5},
        {300,77,-2},{30,74,-1},{200,84,0},{345,44,4},{75,52,4},{10,30,9}});
    // The crack is bent on one side and straight on the other, so it gapes at
    // both ends, pinches between them and opens as it climbs.
    West.Slice(Ray(29.*Deg,.1),V(10,0,30)).Slice(Ray(50.*Deg,.2),V(14,34,40));
    East.Slice(Ray(213.*Deg,.12),V(16,-4,20));
    K.Hew(West,Skin,Hewn,1);
    K.Hew(East,Skin,Hewn,2);
    // Crystals of jade stand in the crack and all but fill it.
    struct FShard{double X,Y,Top,Long,Yaw,Tip;};
    static constexpr FShard Shards[]={{56,-70,81,22,.62,.5},{37,-42,96,25,.42,-.45},{14,-4,103,28,.6,.35},{-11,38,94,24,.48,.6},{-37,73,83,21,.7,-.5}};
    for(int J=0;J<UE_ARRAY_COUNT(Shards);++J)
    {
        const FShard& Shard=Shards[J];
        FHull Prism(V(Shard.X,Shard.Y,Shard.Top-55.),V(17,Shard.Long,55),Pose(Shard.Yaw,K.Dice(J+10,-.08,.08),K.Dice(J+20,-.1,.1)));
        Prism.Cut(V(1,.12,0),0.).Cut(V(-1,.1,0),0.).Cut(V(.2,1,.1),0.).Cut(V(-.15,-1,.06),0.).Cut(V(0,0,-1),0.);
        Prism.Cut(V(.45,Shard.Tip,1),-7.).Cut(V(-.7,-.4*Shard.Tip,1),-9.);
        K.Hew(Prism,Jade,{4.,0.,.1,.14,.3,.04,0.},10+J,[&](const FLoop&,V Out,int)
        {
            // From afar the sides that face the halves are never seen.
            return K.Far && FMath::Abs(Out|Ray(31.*Deg))>.6;
        });
    }
    K.Shawl(West,V(-42,-4,42),4.5,18,Moss,4,[](double Yaw){return 44.+13.*cos((Yaw-215.)*Deg)+6.*sin((4.*Yaw+30.)*Deg);});
    if(K.Far)return;
    // What fell out of the crack still lies at the foot of it, half sunk.
    K.Hew(K.Rubble(V(110,-78,-14),V(18,14,26),Pose(.5,.2,.15),20),Skin,{4.,0.,.04},20);
    K.Hew(K.Rubble(V(80,-108,-16),V(11,9,22),Pose(1.6,-.2,.1),21),Jade,{3.,0.,.1,.14,.3,.04,0.},21);
}

// ---- 1 Beacon Hill. Indigo slate, frost and lying snow.

// What the weather does to one point of a side: the share of snow in its colour, and how
// much darker a joint next to it makes the stone.
struct FRime
{
    double Frost,Shade;
};
// How the stones of this hill are dressed for someone who stands beside them. Frost has
// folded their sides and sprung their corners, and its bloom carries the snow over into the
// rock. A block only ever loses something here, so none grows past the cuts it came with.
struct FFrostwork
{
    FMason& K;
    const FOre& Rock;
    const FOre& Snow;
    // How deep the deepest chip goes at a corner.
    const double Break;
    // The blocks as they were left, for the snow to lie on.
    TArray<FHull> Laid;
    bool SlateBeds=false;

    FFrostwork(FMason& Mason,const FOre& Stone,const FOre& Fall,double Bite):K(Mason),Rock(Stone),Snow(Fall),Break(Bite){}

    // Stone with some snow on it, in the light of one place.
    C Dusted(double T,double Share) const {return Blend(Rock.At(T),Snow.At(FMath::Max(.45,T+.08)),Share);}

    // One side as a fan. With a Dish it has a middle that lies deeper and is a little darker.
    template<class TBloom>
    void Paint(const FLoop& Loop,V Out,double Shift,double Dish,double Rough,TBloom Bloom)
    {
        auto Knot=[&](V P,double More)
        {
            const FRime Here=Bloom(P,Out);
            return FKnit{P,Dusted(FMason::Tone(P,Out,Shift+More-Here.Shade),Here.Frost),float(FMath::Lerp(Rough,.93,Here.Frost))};
        };
        const int N=Loop.Num();
        FSheet Side;
        if(Dish>0.)Side.Knots.Add(Knot(Middle(Loop)-Out*Dish,-.06));
        for(const FNook& Nook:Loop)Side.Knots.Add(Knot(Nook.P,0.));
        if(Dish>0.)for(int J=0;J<N;++J)Side.Tri(0,1+J,1+(J+1)%N);
        else for(int J=2;J<N;++J)Side.Tri(0,J-1,J);
        K.Lay(Side,.5);
    }
    // Beacon Hill slate splits into irregular leaves. Sweep across a side in
    // the order of the corners and the seams. Every outer knot stays on the
    // original cut, so neighbouring bevels still meet it exactly. Only the
    // insides of the leaves can turn or spring away from one another.
    template<class TBloom>
    void Cleave(const FLoop& Loop,V Out,double Shift,double Rough,int Key,TBloom Bloom)
    {
        // One tilted family of mineral seams goes through all ten beds.
        // The pale vein and the two outside faces take the finest cuts.
        const bool Vein=Key==5;
        const bool Open=FMath::Abs(Out.X)<.75 || Vein ||
            (Out.X<0. && Key==1) || (Out.X>0. && (Key==9 || Key==10));
        const V Grain=V(.17,.26,1.).GetSafeNormal();
        const V Up=(Grain-Out*(Grain|Out)).GetSafeNormal(),Along=Up^Out;
        struct FSeam{double Level,Wide,Bite,Cast;};
        static constexpr FSeam Seams[]={
            {-6.,3.1,.97,.17},{15.,2.3,.78,.04},{42.,4.1,1.12,.24},
            {51.,1.8,.65,.08},{79.,3.7,1.,.19},{108.,3.,.83,.12}};
        TArray<double,TInlineAllocator<40>> Cuts;
        double Low=900.,High=-900.,Left=900.,Right=-900.;
        for(const FNook& Corner:Loop)
        {
            const double H=Corner.P|Grain,X=Corner.P|Along;
            Cuts.Add(H);
            Low=FMath::Min(Low,H);
            High=FMath::Max(High,H);
            Left=FMath::Min(Left,X);
            Right=FMath::Max(Right,X);
        }
        auto Exposed=[&](const FSeam& S){return Open || S.Level==42. || S.Level==79.;};
        for(const FSeam& S:Seams)if(Exposed(S))
        {
            for(double Offset:{-1.,0.,.44,1.})
            {
                const double H=S.Level+S.Wide*Offset;
                if(H>Low+1. && H<High-1.)Cuts.Add(H);
            }
        }
        Cuts.Sort();
        const int Strips=FMath::Clamp(FMath::RoundToInt32((Right-Left)/(Open?16.:36.)),Open?3:2,Open?12:4);
        const double Phase=K.Dice(6240+Key,0.,Tau);
        FSheet Face;
        int Below=0,Stride=0;
        for(int Row=0;Row<Cuts.Num();++Row)
        {
            const double H=Cuts[Row];
            if(Row && H-Cuts[Row-1]<1.e-6)continue;
            // Intersect the cut with both sides of the convex outline.
            V A=V::ZeroVector,B=V::ZeroVector;
            double From=900.,To=-900.;
            for(int I=0;I<Loop.Num();++I)
            {
                const V P=Loop[I].P,Q=Loop[(I+1)%Loop.Num()].P;
                const double HP=P|Grain,HQ=Q|Grain;
                if(H<FMath::Min(HP,HQ) || H>FMath::Max(HP,HQ))continue;
                const V At=HP==HQ?P:FMath::Lerp(P,Q,(H-HP)/(HQ-HP));
                const double X=At|Along;
                if(X<From){From=X;A=At;}
                if(X>To){To=X;B=At;}
            }
            const int Start=Face.Knots.Num(),Step=To-From>.01?1:0;
            for(int J=0;J<=Step*Strips;++J)
            {
                const V Bare=FMath::Lerp(A,B,double(J)/Strips);
                const double RoomHere=Room(Loop,Bare),Free=FMath::SmoothStep(0.,10.,RoomHere);
                const double X=Bare|Along;
                // Long folds and a crooked break, with a different throw at
                // each end. A few lips carry an exposed sliver of mica.
                const double Fold=sin(.048*X+.034*H+Phase)+.47*sin(.099*X-.017*H-2.*Phase);
                const double Turn=1.4*Fold+.81*sin(.128*X+.05*H);
                double Recess=.58+.18*Fold,Cast=.036*Fold,Silver=0.;
                for(const FSeam& S:Seams)if(Exposed(S))
                {
                    const double D=(H-S.Level)/S.Wide;
                    if(FMath::Abs(D)>1.02)continue;
                    const double Run=.3+.7*FMath::SmoothStep(-.8,.68,sin(.051*X+S.Level+.43*Phase)+.42*cos(.102*X-Phase));
                    const double Joint=FMath::Max(0.,1.-FMath::Abs(D)*(D>0.?2.27:1.));
                    const double Lip=FMath::Max(0.,1.-2.2*FMath::Abs(D-.44));
                    Recess+=S.Bite*Run*(1.74*Joint-.35*Lip);
                    Cast+=S.Bite*Run*(.13*Lip-.18*Joint);
                    Silver+=Lip*Run*S.Cast;
                }
                const V P=Bare+(Up*Turn-Out*(Recess*(Vein?.55:1.)))*Free;
                const FRime Here=Bloom(P,Out);
                const double Frost=FMath::Clamp(Here.Frost+.08*Silver,0.,1.);
                const double Tone=FMason::Tone(P,Out,Shift+Cast-.04*Free-Here.Shade);
                C Dye=Blend(Dusted(Tone,Frost),Rock.Worn,Silver*(.25+.75*Free));
                Face.Knot(P,Dye,FMath::Lerp(Rough-.47*Silver,.93,Frost),.18*Silver);
            }
            if(Row)for(int J=0;J<Strips;++J)
            {
                const int Bottom=Below+J*Stride,Top=Start+J*Step;
                if(Stride && Step)Face.Quad(Bottom,Bottom+1,Top+1,Top);
                else if(Stride)Face.Tri(Bottom,Bottom+1,Top);
                else if(Step)Face.Tri(Bottom,Top+1,Top);
            }
            Below=Start;
            Stride=Step;
        }
        K.Lay(Face,.77);
    }
    // Dresses one block. Its first Open cuts face the weather, and any after those lie in a
    // joint. Bloom answers for a point and the way its side looks. Blind is told the outline
    // and the number of a cut, and says whether something else hides it. A distant block has
    // the same cuts and colours, but no folds, chips or wear.
    template<class TBloom,class TBlind>
    void Dress(FHull Block,int Open,const FFinish& Finish,int Key,TBloom Bloom,TBlind Blind)
    {
        if(K.Far)
        {
            for(int J=0;J<Block.Saws.Num();++J)
            {
                const V Out=Block.Saws[J].Out;
                const FLoop Loop=Block.Side(J);
                double Top=-100.;
                for(const FNook& Nook:Loop)Top=FMath::Max(Top,Nook.P.Z);
                if(Top<-30. || Out.Z<-.7 || Area(Loop,Out)<10. || Blind(Loop,J))continue;
                Paint(Loop,Out,Finish.Shift+(K.Dice(Key*131+J)-.5)*.15,0.,Finish.Rough,Bloom);
            }
            return;
        }
        const int Own=Block.Saws.Num();
        // A side too small to have shed a shell is folded once across, on a slant of its own,
        // and falls back beyond the fold. It does so least where it leans back over the edge
        // of the solid, which has to stay covered.
        for(int J=0;J<Open;++J)
        {
            const V Out=Block.Saws[J].Out;
            const FLoop Loop=Block.Side(J);
            const double Reach=FMath::Sqrt(FMath::Max(0.,Area(Loop,Out))),Most=Out.Z>.3?3.:6.5;
            if(FMath::Abs(Out.Z)>.66 || Reach<34. || Reach>=62.)continue;
            V X,Y;
            Basis(Out,X,Y);
            const int Lot=12000+Key*379+J*41;
            const double Turn=Tau*K.Dice(Lot);
            const V Way=X*cos(Turn)+Y*sin(Turn),Crease=Middle(Loop)+Way*(Reach*K.Dice(Lot+1,-.2,.1));
            double Run=1.;
            for(const FNook& Nook:Loop)Run=FMath::Max(Run,(Nook.P-Crease)|Way);
            Block.Slice(Out+Way*FMath::Min(K.Dice(Lot+2,.1,.22),Most/Run),Crease);
        }
        // Some of the corners where three sides meet well apart have been knocked off. They
        // are found before the edges are rubbed, and cut after it, so that a break stays keen.
        const int Count=Block.Saws.Num();
        TArray<FSaw> Chips;
        for(int J=0;J<Count;++J)
        {
            const FLoop Loop=Block.Side(J);
            const int N=Loop.Num();
            for(int M=0;M<N;++M)
            {
                const int A=Loop[M].Edge,B=Loop[(M+N-1)%N].Edge,Lot=30000+Key*1009+J*61+A*7+B*3;
                if(A<=J || B<=J || Loop[M].P.Z<-4. || K.Dice(Lot)>.42)continue;
                const V Sides[]={Block.Saws[J].Out,Block.Saws[A].Out,Block.Saws[B].Out};
                if(FMath::Max3(Sides[0]|Sides[1],Sides[1]|Sides[2],Sides[2]|Sides[0])>.72)continue;
                const V Out=(Sides[0]*K.Dice(Lot+1,.6,1.4)+Sides[1]*K.Dice(Lot+2,.6,1.4)+Sides[2]*K.Dice(Lot+4,.6,1.4)).GetSafeNormal();
                Chips.Add({Out,(Out|Loop[M].P)-Break*K.Dice(Lot+5,.55,1.)});
            }
        }
        Block.Wear(Finish.Wear,K.Seed+uint32(Key)*977u);
        const int Worn=Block.Saws.Num();
        Block.Saws.Append(Chips);

        for(int J=0;J<Block.Saws.Num();++J)
        {
            const V Out=Block.Saws[J].Out;
            const FLoop Loop=Block.Side(J);
            const double Broad=Area(Loop,Out);
            double Top=-100.;
            for(const FNook& Nook:Loop)Top=FMath::Max(Top,Nook.P.Z);
            if(Top<-30. || Broad<2. || Blind(Loop,J))continue;
            const bool Rubbed=J>=Count && J<Worn,Inner=J>=Open && J<Own;
            const double Shift=Finish.Shift+(K.Dice(Key*131+J)-.5)*(Rubbed?.08:.15)+(Rubbed?Finish.Edge*(.68+.32*Out.Z):J>=Worn?.06:0.);
            if(SlateBeds && J<Open && Broad>900. && FMath::Abs(Out.Z)<.65)
            {
                Cleave(Loop,Out,Shift,Finish.Rough,Key,Bloom);
                continue;
            }
            if(J<Open && Finish.Step>0. && K.Spall(Loop,Out,Rock,Finish,Shift,Key*379+J*41))continue;
            Paint(Loop,Out,Shift,Rubbed || Inner || Broad<160. || Loop.Num()<4?0.:Finish.Dish,Finish.Rough,Bloom);
        }
        Laid.Add(MoveTemp(Block));
    }
    template<class TBloom>
    void Dress(const FHull& Block,int Open,const FFinish& Finish,int Key,TBloom Bloom)
    {
        Dress(Block,Open,Finish,Key,Bloom,[](const FLoop&,int){return false;});
    }

    // How far a line runs before it comes to a block. It gives up after Most.
    static double Meet(const FHull& Block,V From,V Way,double Most)
    {
        double Into=0.,Leave=1.e4;
        for(const FSaw& Saw:Block.Saws)
        {
            const double Along=Saw.Out|Way,Gap=Saw.At-(Saw.Out|From);
            if(Along<-1.e-6)Into=FMath::Max(Into,Gap/Along);
            else if(Along>1.e-6)Leave=FMath::Min(Leave,Gap/Along);
            else if(Gap<0.)Leave=-1.;
        }
        return Into<Leave?FMath::Min(Into,Most):Most;
    }
    // Where a line from Eye leaves the last block on its way, and how level the stone is there.
    struct FRest
    {
        double Reach,Up;
    };
    FRest Rest(V Eye,V Way) const
    {
        FRest Last{0.,1.};
        for(const FHull& Block:Laid)
        {
            double Into=0.,Leave=1.e4,Up=1.;
            for(const FSaw& Saw:Block.Saws)
            {
                const double Along=Saw.Out|Way,Gap=Saw.At-(Saw.Out|Eye);
                if(FMath::Abs(Along)<1.e-6)
                {
                    if(Gap<0.)Leave=-1.;
                }
                else if(Along<0.)Into=FMath::Max(Into,Gap/Along);
                else if(Gap/Along<Leave)
                {
                    Leave=Gap/Along;
                    Up=Saw.Out.Z;
                }
            }
            if(Leave>Into && Leave>Last.Reach)Last={Leave,Up};
        }
        return Last;
    }
    // The snow over a crown, from close by. It lies on the blocks themselves, so its hem goes
    // down with them into every joint and step. Where they are level the snow runs out thin,
    // with the stone showing through. Where they fall away it hangs over in a roll. Whole is
    // the block they were all cut from, and Hem answers as it does for a Shawl.
    template<class THem>
    void Cap(const FHull& Whole,V Eye,double Deep,int Cols,int Key,THem Hem)
    {
        static constexpr double Thin[]={1.,.95,.86,.66,.36,0.},Round[]={1.,.985,.93,.72,.38,0.};
        static constexpr double Level[]={.5,.58,.66,.71,.75,.77},Rolled[]={.24,.42,.6,.7,.75,.77};
        static constexpr double Full[]={0.,0.,1.,1.12,1.06,1.};
        const double Phase=Tau*K.Dice(Key*97);
        auto Wave=[&](int Row,double Yaw){return sin(3.*Yaw*Deg+Phase+1.1*Row)+.6*sin(5.*Yaw*Deg-2.*Phase-.9*Row);};
        auto Toward=[](double Yaw,double Down){return Ray(Yaw*Deg)*sin(Down*Deg)+Lift(cos(Down*Deg));};
        // One where the rock falls away under the hem, and nothing where it is level.
        auto Hang=[&](double Yaw)
        {
            double Sum=0.;
            for(double Off:{-7.,0.,7.})Sum+=1.-FMath::SmoothStep(.6,.94,Rest(Eye,Toward(Yaw+Off,Hem(Yaw+Off))).Up);
            return Sum/3.;
        };
        K.Cover({Cols,Cols,Cols,Cols/2,Cols/4},
            [&](int Row,double Share)
            {
                const double Yaw=360.*Share,Droop=Hang(Yaw);
                const V Way=Toward(Yaw,Hem(Yaw)*FMath::Lerp(Thin[Row],Round[Row],Droop));
                const double Soft=Whole.Reach(Eye,Way,26.),Bare=FMath::Clamp(Rest(Eye,Way).Reach,Soft-13.,Soft+5.);
                double Out=Soft+Deep*(Full[Row]+.09*Wave(Row,Yaw));
                // A steep corner can poke through the chord between
                // successive rows even if all the row samples are clear.
                // Round the blanket over the actual cut ridges, including
                // their bevels. Keep the very last edge buried in stone.
                if(Row==0)Out=Bare-FMath::Lerp(.8,2.4,Droop);
                else
                {
                    double Ridge=Bare;
                    for(const V& Corner:K.M.P)
                    {
                        const V Arm=Corner-Eye;
                        const double Reach=Arm|Way;
                        if(Reach<=Ridge)continue;
                        Ridge=FMath::Max(Ridge,Reach-.0208*(Arm-Way*Reach).SizeSquared());
                    }
                    if(Row==1)Out=FMath::Max(Ridge+2.6,Soft-1.8)+1.6*Droop;
                    else Out=FMath::Max(Out,Ridge+7.3);
                }
                return Eye+Way*Out;
            },
            [&](int Row,double Share,V P)
            {
                const double Yaw=360.*Share,Droop=Hang(Yaw);
                C Tint=Snow.At(FMath::Lerp(Level[Row],Rolled[Row],Droop)+.03*Wave(Row,Yaw));
                // A thin edge starts in the same colour as the frosted stone it lies on.
                if(Row<2)Tint=Blend(Tint,Dusted(FMason::Tone(P,Lift(1.)),.8),(Row?.5:1.)*(1.-Droop));
                return FKnit{P,Tint,.93f};
            });
    }
};

// Slate that the mountain tipped on edge. All of its beds lean the same way, like books on a
// shelf, but no two are as thick, as long or as high. The gaps between them open toward one
// end or the other, two thick beds have broken across into steps, and frost has cut every end
// at a slant of its own. Snow lies in the gaps, and over the tops in the lee of their edges.
static void Fins(FMason& K)
{
    const FOre Slate(0x222849,0x505e96,0x8b9ed0,0xd3e1f7),Snow(0x86a3da,0xc6d9f6,0xeff5ff,0xffffff,.01f);
    // One thin bed is mostly quartz.
    const FOre Quartz(0x343a66,0x7f8abc,0xc3cfee,0xf4f8ff);
    constexpr int Pale=4;
    FFrostwork Hill(K,Slate,Snow,7.5),Vein(K,Quartz,Snow,5.);
    Hill.SlateBeds=Vein.SlateBeds=!K.Far;
    // The gaps go right through, so the dark behind them is there from afar as well.
    K.Heart(Slate);
    // A bed in a frame of its own that stands on the ground and leans with it. X is where that
    // is and Deep half the thickness. Peak is the height of the edge on the -X side, and Crown
    // how far along the bed it is highest. The top drops from there by Fall across the bed and
    // by Down0 and Down1 toward either end. End0 and End1 are where the ends meet the ground,
    // and Back is how many degrees they lean in from there. Nose is the end that has broken to
    // a wedge, if one has. Cast is how light the stone is.
    struct FBed{double X,Deep,Peak,Crown,Fall,Down0,Down1,Lean,Yaw,End0,Back0,End1,Back1,Nose,Cast;};
    static constexpr FBed Beds[]={
        {-120,8,92,-30,.1,.5,.24,13,4,-90,14,94,10,0,-.07},
        {-87,22,121,22,.16,.22,.27,15,2,-32,2,114,15,1,-.02},{-86,20,108,-50,.24,.3,.1,15,2,-108,8,-36,5,-1,.02},
        {-37,11,93,44,-.5,.1,.3,16.5,-3,-117,18,103,6,0,-.09},{-19.5,5,117,-6,0,.45,.3,17,-2,-62,22,76,17,0,0},
        {5.5,18,115,-42,.2,.34,.16,14.5,1,-111,14,34,3,-1,.02},{7,17,104,60,.24,.05,.4,14.5,1,38,5,99,7,0,-.04},
        {41.5,11,102,-70,.1,.7,.09,17.5,5,-97,4,118,19,0,-.08},{79.5,14,107,30,.12,.17,.3,16,-2,-109,15,98,5,-1,-.01},
        {100,5.5,56,12,.1,.6,.5,21,5,-30,24,64,28,0,-.05}};
    constexpr int Count=UE_ARRAY_COUNT(Beds);
    FQuat Turns[Count];
    for(int J=0;J<Count;++J)Turns[J]=Pose(Beds[J].Yaw*Deg,Beds[J].Lean*Deg);
    auto Place=[&](int J,double X,double Y,double Z){return V(Beds[J].X,0,0)+Turns[J].RotateVector(V(X,Y,Z));};
    // How high the top of a bed is, in its own frame.
    auto Height=[&](int J,double X,double Y)
    {
        const FBed& Bed=Beds[J];
        return Bed.Peak-Bed.Fall*(X+Bed.Deep)-(Y<Bed.Crown?Bed.Down0*(Bed.Crown-Y):Bed.Down1*(Y-Bed.Crown));
    };
    TArray<FHull> Stones;
    int First[Count]={};
    for(int J=0;J<Count;++J)
    {
        const FBed& Bed=Beds[J];
        const double Tall=.5*(Bed.Peak+54.),Wedge=.01*Bed.Deep;
        auto Look=[&](double X,double Y,double Z){return Turns[J].RotateVector(V(X,Y,Z));};
        FHull Stone(Place(J,0,.5*(Bed.End0+Bed.End1),Bed.Peak-Tall),V(Bed.Deep,.5*(Bed.End1-Bed.End0),Tall),Turns[J]);
        // The broad sides are not quite parallel, so a bed is thicker toward one end.
        Stone.Slice(Look(1,K.Dice(J+10,-.4,.4)*Wedge,.02),Place(J,Bed.Deep,0,50));
        Stone.Slice(Look(-1,K.Dice(J+20,-.4,.4)*Wedge,-.02),Place(J,-Bed.Deep,0,50));
        Stone.Slice(Look(K.Dice(J+30,-.42,.42),-1,tan(Bed.Back0*Deg)),Place(J,0,Bed.End0,0));
        Stone.Slice(Look(K.Dice(J+40,-.42,.42),1,tan(Bed.Back1*Deg)),Place(J,0,Bed.End1,0));
        const V Tip=Place(J,-Bed.Deep,Bed.Crown,Bed.Peak);
        Stone.Slice(Look(Bed.Fall,-Bed.Down0,1),Tip).Slice(Look(Bed.Fall,Bed.Down1,1),Tip).Cut(V(0,0,-1),0.);
        if(Bed.Nose!=0.)Stone.Slice(Look(-K.Dice(J+50,.7,1.15),Bed.Nose,.16),Place(J,-.1*Bed.Deep,Bed.Nose<0.?Bed.End0:Bed.End1,0));
        Stones.Add(Stone);

        const FFinish Split{6.,5.,Bed.Cast,.16,J==Pale?.6:.82};
        // The wind keeps the upper edge of a top bare. White begins in the lee of it. A little
        // frost goes on down the sides, and low between two beds the slate is darker.
        const bool Turned=Bed.Fall+tan(Bed.Lean*Deg)<0.;
        auto Bloom=[&](V P,V Out)
        {
            const V Spot=Turns[J].UnrotateVector(P-V(Bed.X,0,0));
            const double Share=.5+.5*Spot.X/Bed.Deep,Lee=Turned?1.-Share:Share;
            const double Lies=FMath::SmoothStep(.5,.85,Out.Z)*(.16+.84*FMath::SmoothStep(.1,.6,Lee));
            const double Rime=.2*(1.-FMath::SmoothStep(1.,14.,Height(J,Spot.X,Spot.Y)-Spot.Z));
            return FRime{FMath::Min(1.,Lies+Rime),.07*(1.-FMath::SmoothStep(-10.,70.,P.Z))};
        };
        FFrostwork& Work=J==Pale?Vein:Hill;
        First[J]=Work.Laid.Num();
        const int Open=Stone.Saws.Num();
        if(J!=1 || K.Far)
        {
            Work.Dress(Stone,Open,Split,1+J,Bloom);
            continue;
        }
        // The thickest has come apart along its grain. The thinner leaf of it is shorter all
        // round, so that its edges climb in a step.
        const V Grain=Turns[J].GetAxisX(),Joint=Place(J,.3*Bed.Deep,0,50);
        FHull Thick=Stone,Leaf=Stone;
        for(int M=0;M<Open;++M)
        {
            FSaw& Saw=Leaf.Saws[M];
            if(FMath::Abs(Saw.Out|Grain)<.7 && Saw.Out.Z>-.7)Saw.At-=Saw.Out.Z>.5?K.Dice(90+M,2.,4.4):K.Dice(90+M,5.,11.);
        }
        Work.Dress(Thick.Slice(Grain,Joint),Open,Split,1+J,Bloom);
        Work.Dress(Leaf.Slice(-Grain,Joint),Open,Split,11+J,Bloom,[Open](const FLoop&,int Cut){return Cut==Open;});
    }
    // A drift begins on the top of one bed, below the bare edge, and goes on across the gap and
    // up against the next. It thins out toward both ends and slumps there into the gap. The
    // last one has no next, and rolls over the brink. From afar every second line of it will do.
    struct FDrift{int Bed,Next;double From,To,Slump0,Slump1;};
    static constexpr FDrift Drifts[]={{1,3,-30,66,8,30},{2,3,-86,-34,26,6},{5,7,-76,30,28,6},{6,7,35,79,6,30},{7,8,-84,80,24,34},{8,INDEX_NONE,-75,82,0,0}};
    // At walking distance each of the six casts of snow has its own thick
    // end, scoured saddle and tongue to leeward. Clip the ends to where the
    // weathered slate still has a shoulder for them. The gully at the right
    // of the last bed is open, so its tongue can curl right underneath.
    struct FBank{double Begin,End,Thick,Notch,Thin,Roll;};
    static constexpr FBank Banks[]={
        {-23.,67.,.55,.26,.067,7.8},{-84.,-46.,.38,.72,.11,6.4},
        {-77.,25.,.3,.58,.057,7.3},{48.,81.,.66,.29,.104,5.6},
        {-83.,79.,.77,.41,.084,6.1},{-76.,83.,.63,.22,.058,8.4}};
    static_assert(UE_ARRAY_COUNT(Banks)==UE_ARRAY_COUNT(Drifts));
    auto Pillow=[&](const FDrift& Drift,const FBank& Bank)
    {
        const int J=Drift.Bed,Next=Drift.Next;
        const double Deep=Beds[J].Deep,Phase=K.Dice(70+J,.1,.65);
        const V Down=-Turns[J].GetAxisZ(),Wind=Ray(Beds[J].Yaw*Deg);
        const int Rows=6+FMath::RoundToInt32((Bank.End-Bank.Begin)/6.);
        const C Blue=Reef::Dye(0x7398d3,0.f),Ice=Reef::Dye(0xc5ecff,0.f);
        constexpr int Steps=16;
        FSheet Skin;
        int Previous=0;
        for(int Row=0;Row<=Rows;++Row)
        {
            const double T=double(Row)/Rows,U=.44*T+.28*(1.-cos(.5*Tau*T));
            const double Y=FMath::Lerp(Bank.Begin,Bank.End,U);
            auto Top=[&](double X){return Place(J,X,Y,Height(J,X,Y));};
            // Work down to the *cut* surface. Bed one has a second, lower
            // shoulder, sliced off it before the edges were weathered.
            const V Above=Top(0.)-Down*12.;
            double ToRock=FFrostwork::Meet(Hill.Laid[First[J]],Above,Down,80.);
            if(J==1)ToRock=FFrostwork::Meet(Hill.Laid[First[J]+1],Above,Down,ToRock);
            const V Anchor=Above+Down*(ToRock+9.);
            const int Current=Skin.Knots.Num();
            if(!Row || Row==Rows)Skin.Knot(Anchor,Snow.At(.23),.91);
            else
            {
                auto Pocket=[&](double Center,double Width){return exp(-FMath::Square((U-Center)/Width));};
                const double Banked=Pocket(Bank.Thick,.17),Break=Pocket(Bank.Notch,Bank.Thin);
                const double Ripple=.6*sin(.119*Y+J)+.4*sin(.174*Y+3.*Phase);
                const double Sweep=pow(sin(.5*Tau*U),.31);
                const double Rise=Bank.Roll*(.82+.31*Banked-.46*Break+.09*Ripple);
                const double Edge=FMath::Clamp(-Phase-.23*Banked+.57*Break+.17*Ripple,-.68,.26);
                const V Lip=Top(Deep*Edge),Brink=Top(Deep);
                auto Run=[&](double Q,double H){return FMath::Lerp(Lip,Brink,Q)+Lift(Rise*H);};
                // The lit back is broad. It runs out thin on the high side
                // and rolls over a much deeper blue into the shadowed gap.
                V Ring[Steps]={Lip-Lift(5.),Run(.021,.06),Run(.093,.45),Run(.22,.746),
                    Run(.41,.947),Run(.63,1.03),Run(.806,.952),Run(.936,.81),Run(1.,.59)};
                if(Next>=0)
                {
                    const double D=Beds[Next].Deep;
                    const V Rim=Place(Next,-D,Y,Height(Next,-D,Y));
                    const double Slump=Drift.Slump0*pow(1.-U,5.)+Drift.Slump1*pow(U,5.);
                    const double Level=FMath::Min(Brink.Z-2.,Rim.Z-7.)-Slump;
                    const V Low(Brink.X,Brink.Y,Level);
                    const double Gap=FFrostwork::Meet(Hill.Laid[First[Next]],Low,Wind,29.);
                    const V End=Low+Wind*(Gap+4.5);
                    // Scoop down into the crack and back up the other side.
                    const V A=Ring[8]+Wind*(.22*Gap+1.)-Lift(.33*Rise);
                    const V B=Low+Wind*(.71*Gap)-Lift(2.2);
                    for(int I=1;I<=4;++I)
                    {
                        const double W=I*.25,Q=1.-W;
                        Ring[8+I]=Ring[8]*(Q*Q*Q)+A*(3.*W*Q*Q)+B*(3.*W*W*Q)+End*(W*W*W);
                    }
                    Ring[13]=End-Wind*2.-Lift(6.);
                    Ring[14]=FMath::Lerp(Lip,Brink,.87)-Lift(11.+.31*(Brink.Z-Level));
                }
                else
                {
                    const double Hang=6.+10.*Banked+5.*Pocket(.87,.057)-3.*Break+1.7*Ripple;
                    const double Over=2.6+.4*Rise;
                    Ring[9]=Brink+Wind*(.62*Over)+Lift(.29*Rise);
                    Ring[10]=Brink+Wind*Over-Lift(.13*Hang);
                    Ring[11]=Brink+Wind*(.99*Over)-Lift(.54*Hang);
                    Ring[12]=Brink+Wind*(.65*Over)-Lift(.92*Hang);
                    Ring[13]=Brink-Lift(Hang);
                    Ring[14]=FMath::Lerp(Lip,Brink,.71)-Lift(.55*Hang+5.);
                }
                Ring[15]=FMath::Lerp(Lip,Brink,.36)-Lift(11.);
                static constexpr double Light[Steps]={.26,.48,.61,.71,.79,.86,.81,.76,.69,.64,.54,.4,.29,.16,.14,.16};
                for(int I=0;I<Steps;++I)
                {
                    const V P=FMath::Lerp(Anchor,Ring[I],Sweep);
                    const double Value=Light[I]+.035*Ripple+.036*Banked-.13*(1.-Sweep);
                    const C Frost=Blend(Blue,Snow.At(Value),FMath::SmoothStep(.12,.57,Value));
                    const C Tint=Blend(Frost,Ice,.22*Banked*FMath::SmoothStep(.32,.68,Value));
                    Skin.Knot(P,Tint,.86+.075*FMath::SmoothStep(.35,.72,Value));
                }
            }
            if(Row)for(int I=0;I<Steps;++I)
            {
                const int N=(I+1)%Steps;
                if(Row==1)Skin.Tri(Previous,Current+N,Current+I);
                else if(Row==Rows)Skin.Tri(Previous+I,Previous+N,Current);
                else Skin.Quad(Previous+I,Previous+N,Current+N,Current+I);
            }
            Previous=Current;
        }
        K.Lay(Skin,-.36,true);
    };
    static constexpr double Along[]={0.,.09,.28,.5,.72,.91,1.},Lies[]={-6.,2.4,5.,5.8,4.8,2.2,-6.},Slump[]={1.,.5,.14,0.,.14,.5,1.};
    static constexpr double Tint[]={0.,.68,.78,.64,.48};
    constexpr int Skip=2,Cols=3;
    for(int Index=0;Index<UE_ARRAY_COUNT(Drifts);++Index)
    {
        const FDrift& Drift=Drifts[Index];
        if(!K.Far)
        {
            Pillow(Drift,Banks[Index]);
            continue;
        }
        if(Drift.Next<0)continue;
        const double Deep=Beds[Drift.Bed].Deep;
        FSheet Sheet;
        for(int Row=Skip-1;Row<UE_ARRAY_COUNT(Along);Row+=Skip)
        {
            const double Y=FMath::Lerp(Drift.From,Drift.To,Along[Row]);
            auto Top=[&](double X){return Place(Drift.Bed,X,Y,Height(Drift.Bed,X,Y));};
            const V Brink=Top(Deep);
            V Hollow=Brink+V(2.5,0,-2.5),Heel=Brink+V(-6,0,-11);
            if(Drift.Next>=0)
            {
                // It comes up to a hand below the edge of the next bed, and runs on into it.
                const double Rim=Place(Drift.Next,-Beds[Drift.Next].Deep,Y,Height(Drift.Next,-Beds[Drift.Next].Deep,Y)).Z;
                const double Level=FMath::Min(Brink.Z-2.,Rim-7.)-Slump[Row]*(Row<3?Drift.Slump0:Drift.Slump1);
                const double Gap=FFrostwork::Meet(Stones[Drift.Next],V(Brink.X,Brink.Y,Level),V::ForwardVector,34.);
                Heel=V(Brink.X+Gap+5.,Brink.Y,Level);
                Hollow=V(Brink.X+.5*Gap,Brink.Y,FMath::Lerp(Brink.Z+1.,Level,.6)-.2*Gap);
            }
            // The edge on the bare stone wanders, and lies just under the surface there. Some
            // tops are left barer than others.
            const double Hem=Deep*(.25*sin(2.1*Row+Drift.Bed)-K.Dice(70+Drift.Bed,.1,.65));
            const V Line[]={Top(Hem)-Lift(FMath::Max(.6,-Lies[Row])),Top(.32*Deep)+Lift(Lies[Row]*(Lies[Row]>0.?.7:1.)),Top(.82*Deep)+Lift(Lies[Row]),Hollow,Heel};
            for(int I=0;I<UE_ARRAY_COUNT(Line);I+=Skip)
            {
                const C Dye=I?Snow.At(Tint[I]-(Lies[Row]<0.?.1:0.)):Hill.Dusted(FMason::Tone(Line[0],Lift(1.)),.75);
                const int Id=Sheet.Knots.Add(FKnit{Line[I],Dye,.93f});
                if(Id>=Cols && I)Sheet.Quad(Id-Cols-1,Id-Cols,Id,Id-1);
            }
        }
        K.Lay(Sheet,-.2,true);
    }
    if(K.Far)
    {
        K.Heap(V(-55,96,-8),V(38,26,24),-.15,Snow,1);
        return;
    }
    // Lower banks fill the mouths of two clefts. Each has a flat windward
    // skirt and a lip turned down over an older, colder layer. The rise of
    // the lip and the cuts in it are independent of the loose outline below.
    auto Runout=[&](V At,V Size,double Yaw,int Key)
    {
        static constexpr double Spread[]={1.05,1.04,1.,.94,.83,.64,.38,.19,0.};
        static constexpr double Rise[]={0.,.05,.26,.43,.65,.83,.944,.985,1.};
        static constexpr double Level[]={.11,.25,.37,.55,.67,.75,.81,.84,.85};
        const FQuat Turn=Pose(Yaw);
        const double Lobe=Key==1?124.:292.,Cut=Key==1?57.:205.;
        auto Profile=[&](int R,double T)
        {
            const double A=Tau*T,Full=Spread[R],Up=Rise[R];
            const double Tongue=exp(-FMath::Square(Apart(360.*T,Lobe)/29.));
            const double Notch=exp(-FMath::Square(Apart(360.*T,Cut)/17.));
            const double Swell=.065*sin(3.*A+Key)+.033*sin(5.*A-.4*Key)+.12*Tongue-.16*Notch;
            const double Share=Full*(.988+Swell*(.7+.3*Full));
            const double Lip=.08*Tongue-.15*Notch+.04*sin(A+Key);
            const double H=Up+Lip*(4.*Up*(1.-Up));
            V P=At+Turn.RotateVector(Size*V(Share*cos(A)+.28*Up,Share*sin(A)-.065*Key*Up,H));
            if(!R)P.Z=-46.;
            return P;
        };
        K.Cover({48,48,48,48,48,48,24,12},Profile,[&](int R,double T,V P)
        {
            const double Powder=Level[R]+Spread[R]*(.04*cos(2.*Tau*T+Key)-.15*exp(-FMath::Square(Apart(T*360.,Cut)/21.)));
            const C Light=Blend(Snow.At(Powder),Reef::Dye(0xb3ddf1,0.f),.17*Spread[R]);
            return FKnit{P,Light,.93f};
        });
    };
    Runout(V(-55,96,-8),V(38,26,24),-.15,1);
    Runout(V(31,-94,-8),V(36,24,20),.2,2);
    // A shorter curl on the isolated western edge, above the broad face.
    Pillow({0,INDEX_NONE,-51.,12.,0.,0.},{-51.,12.,.36,.69,.081,4.8});
    // One slab has slid off the flank.
    const FHull Slab=K.Rubble(V(110,-66,-8),V(7,26,28),Pose(.1,.42,.05),30);
    Hill.Dress(Slab,Slab.Saws.Num(),{4.,0.,.02,.16,.82},30,[](V,V Out){return FRime{.6*FMath::SmoothStep(.4,.9,Out.Z),0.};});
}

// A whaleback. The ice rode up one end of it and smoothed that down, then
// plucked the other end away in blocks and left them lying.
static void Tor(FMason& K)
{
    const FOre Granite(0x2b2f55,0x6472a2,0xa6b4d8,0xe3eafa),Snow(0x86a3da,0xc6d9f6,0xeff5ff,0xffffff,.01f);
    // Its long sides lean back in two steps on the way to the crown, and so does the head of
    // the plucked end, or they would stand there like the sides of a crate.
    const FHull Back=Boulder({{178,24,0},{140,15,0},{222,17,1},{95,8,4},{268,6,6},{52,3,1},{318,-2,2},{8,-7,2},
        {185,76,0},{60,82,3},{300,80,1},{20,40,2},{340,55,4},{92,30,3},{271,27,3},{96,54,0},{263,52,0},{2,38,9}});
    // Snow lies the way the wind left it, long over the smooth end. It runs down into the
    // nearer joint on both sides.
    const V Eye(-30,-5,40);
    auto Hem=[](double Yaw)
    {
        return 58.+20.*cos((Yaw-170.)*Deg)+6.*sin((3.*Yaw+50.)*Deg)+4.*sin(5.*Yaw*Deg)
            +12.*exp(-FMath::Square(Apart(Yaw,112.)/8.))+10.*exp(-FMath::Square(Apart(Yaw,282.)/8.));
    };
    // How far below the hem a point lies, in the same degrees.
    auto Past=[&](V P)
    {
        const V Arm=P-Eye;
        return acos(FMath::Clamp(Arm.GetSafeNormal().Z,-1.,1.))/Deg-Hem(FMath::Atan2(Arm.Y,Arm.X)/Deg);
    };
    // Two frost joints, not quite upright and not quite side by side.
    const V Ways[]={Ray(18.*Deg,.2).GetSafeNormal(),Ray(350.*Deg,-.15).GetSafeNormal()};
    const V Seats[]={V(-34,0,50),V(36,0,50)},Slips[]={V::ZeroVector,V(0,3,2.5),V(3,-4,-5)};
    // From close by each of the three parts has come apart along two beds. Those follow the
    // slope of the smooth end and lie nearly level in the plucked one. A split gives the middle
    // of its part, the height of both beds there, how steeply and toward where they dip, how
    // far each sheet stands back from the outline, the foot first, and how worn its edges are.
    struct FSplit{double Mid,Low,High,Dip,Toward,Set[3],Worn;};
    static constexpr FSplit Splits[]={{-85,33,69,17,180,{0,4.5,0},14},{0,27,70,5,250,{0,5.5,2},10},{76,46,84,4,340,{0,3,5.5},7}};
    static constexpr double Cast[]={-.03,-.05,.03};
    const int Open=Back.Saws.Num();
    FFrostwork Hill(K,Granite,Snow,13.);
    // Deep enough that no chip beside a joint comes down to it.
    if(!K.Far)K.Heart(Granite,17.);
    for(int J=0;J<3;++J)
    {
        FHull Part=Back;
        if(J<2)Part.Slice(Ways[J],Seats[J]-Ways[J]*2.);
        if(J>0)Part.Slice(-Ways[J-1],Seats[J-1]+Ways[J-1]*2.);
        for(FSaw& Saw:Part.Saws)Saw.At+=Saw.Out|Slips[J];
        if(K.Far)
        {
            K.Hew(Part,Granite,{11.,6.,0.,.12,.88},1+J,[&](const FLoop&,V Out,int)
            {
                return FMath::Max(FMath::Abs(Out|Ways[0]),FMath::Abs(Out|Ways[1]))>.999;
            });
            continue;
        }
        const FSplit& Split=Splits[J];
        V Beds[2],Through[2];
        for(int M=0;M<2;++M)
        {
            const double Dip=Split.Dip*(M?1.15:.85)*Deg;
            Beds[M]=Ray((Split.Toward+(M?20.:-15.))*Deg)*sin(Dip)+Lift(cos(Dip));
            Through[M]=V(Split.Mid,0,M?Split.High:Split.Low)+Slips[J];
        }
        auto Bloom=[&](V P,V Out)
        {
            // Frost thins out over the rock below the hem of the snow.
            const double Up=FMath::Max(0.,Out.Z);
            FRime Here{(1.-FMath::SmoothStep(0.,26.,Past(P)))*(.26+.4*Up)+.16*Up*Up,0.};
            for(int M=0;M<2;++M)
            {
                // Some snow has stayed on every ledge, and it is dark in under the next sheet.
                const double Off=Beds[M]|(Through[M]-P);
                if(Off>-.5)Here.Frost=FMath::Max(Here.Frost,.66*(1.-FMath::SmoothStep(0.,7.,Off))*FMath::SmoothStep(.2,.75,Out.Z));
                if(Out.Z<.6)Here.Shade=FMath::Max(Here.Shade,.12*(1.-FMath::SmoothStep(0.,9.,FMath::Abs(Off))));
            }
            for(int M=FMath::Max(0,J-1);M<=J && M<2;++M)
            {
                const double Off=FMath::Abs(Ways[M]|(P-Seats[M]-Slips[J]));
                if(Out.Z<.6)Here.Shade=FMath::Max(Here.Shade,.1*(1.-FMath::SmoothStep(2.,12.,Off)));
            }
            return Here;
        };
        for(int Tier=0;Tier<3;++Tier)
        {
            FHull Sheet=Part;
            for(int M=0;M<Open;++M)
                if(FMath::Abs(Sheet.Saws[M].Out.Z)<.42)Sheet.Saws[M].At-=Split.Set[Tier]*K.Dice(600+J*90+Tier*30+M,.6,1.3);
            if(Tier<2)Sheet.Slice(Beds[Tier],Through[Tier]);
            if(Tier>0)Sheet.Slice(-Beds[Tier-1],Through[Tier-1]);
            // The middle sheet lies flat on the foot, and nobody sees what is well under snow.
            const int Bottom=Tier==1?Sheet.Saws.Num()-1:INDEX_NONE;
            Hill.Dress(Sheet,Open,{Split.Worn,6.,Cast[Tier],.12,.88},1+J*3+Tier,Bloom,[&](const FLoop& Loop,int Cut)
            {
                return Cut==Bottom || !Loop.ContainsByPredicate([&](const FNook& Nook){return Past(Nook.P)>-9.;});
            });
        }
    }
    if(K.Far)K.Shawl(Back,Eye,5.5,24,Snow,3,Hem);
    else Hill.Cap(Back,Eye,6.5,64,3,Hem);
    // What was plucked out, with a little snow on it.
    const FHull Fallen[]={K.Rubble(V(104,-48,2),V(23,30,38),Pose(.3,-.1,.1),31),K.Rubble(V(105,36,-8),V(27,33,32),Pose(-.35,.08,-.1),32)};
    for(int J=0;J<2;++J)
    {
        const FFinish Plucked{7.,5.,J?0.:.02};
        if(K.Far)K.Hew(Fallen[J],Granite,Plucked,31+J);
        else Hill.Dress(Fallen[J],Fallen[J].Saws.Num(),Plucked,31+J,[](V,V Out){return FRime{.55*FMath::SmoothStep(.45,.95,Out.Z),0.};});
    }
    K.Heap(V(-62,-92,-6),V(48,22,22),.15,Snow,4);
}

// ---- 2 Koi Gardens. Plum river stone, rosy where the water wore it.

// A whirlpool turned to stone. Flutes climb the flanks, crowd together on one
// side and spread on the other, and pour over the shoulder into a basin that
// has kept the last of the rain. One side of the rim stands well below the
// other, which is where to look in.
static void Whorl(FMason& K)
{
    const FOre Plum(0x35294a,0x7c6690,0xbf9fba,0xf6dfdf),Moss(0x1f4f45,0x3d8449,0x8fba55,0xd6e27a);
    const FOre Rain(0x07667c,0x159fb0,0x7fe3d8,0xe8fff6,.02f);
    const FHull Egg=Boulder({{8,10,6},{60,6,8},{97,6,4},{150,4,8},{190,9,5},{243,5,4},{281,-3,4},{334,7,7}});
    const V Eye(-20,12,0);
    constexpr int Cols=40;
    constexpr double Shoulder=93.;
    auto Rim=[&](double A,double Z){return Ray(A)*Egg.Reach(Lift(FMath::Min(Z,Shoulder)),Ray(A),9.);};
    // Up is how far the surface has turned to the sky, and Turn how far the
    // flutes have run round the stone.
    struct FRing{double Z,Share,Flute,Up,Turn;};
    static constexpr FRing Rings[]={{-50,1,5,0,-.55},{-15,1,8,0,-.32},{6,1,10,0,-.16},{26,1,11.5,0,0},{46,1,12,.04,.18},
        {64,1,12,.08,.37},{80,1,11.5,.2,.58},{Shoulder,1,10.5,.45,.82},{102.5,.95,9.5,.72,1.08},{110,.83,8.5,.92,1.38},
        {114.5,.68,7.5,1,1.72},{115.5,.54,6,1,2.08},{111,.45,3,.8,2.34},{101,.4,1,.4,2.5}};
    K.Loft(UE_ARRAY_COUNT(Rings),{0,3,6,8,11,13},Cols,2,false,.86,
        [&](int Row,int Col)
        {
            const FRing& Ring=Rings[Row];
            const double Round=Tau*Col/Cols,A=Round+Ring.Turn+.3*sin(Round+.8)+.07*sin(2.*Round);
            // Here and there a rib has been knocked.
            const double Nick=Col%4==0 && K.Dice(300+Row*20+Col/4)<.2?5.:0.;
            const double Cut=Ring.Flute*(1.-K.Flute(Col))*(.9+.25*cos(Round-1.1))+Nick;
            // The rim tips to one side, but the water in it lies level.
            const double Tilt=Row<12?8.*cos(A-2.3)*FMath::SmoothStep(80.,110.,Ring.Z):0.;
            return Eye+(Rim(A,Ring.Z)-Eye)*Ring.Share-Ray(A)*(Cut*FMath::Sqrt(1.-Ring.Up*Ring.Up))+Lift(Ring.Z-Cut*Ring.Up+Tilt);
        },
        [&](int Row,int Col,V P)
        {
            const double Worn=K.Flute(Col),T=FMason::Tone(P,Lift(Rings[Row].Up),.3*Worn-.13+K.Dice(50+Col/4,-.06,.06));
            const double Damp=(1.-.8*Worn)*(1.-FMath::SmoothStep(-4.,46.,P.Z));
            return FKnit{P,Blend(Plum.At(T),Moss.At(T+.18),.8*Damp),.8f};
        });
    K.Loft(3,{0,2},20,2,true,.1,
        [&](int Row,int Col)
        {
            constexpr double Share[]={.435,.28,0.};
            return Eye+(Rim(Tau*Col/20.,Shoulder)-Eye)*Share[Row]+Lift(105.5);
        },
        [&](int Row,int,V P)
        {
            return FKnit{P,Rain.At(Row==0?.74:Row==1?.4:.12),.08f};
        });
}

// Skins of the same stone, sprung loose one over another and curled at their
// hems, as fins lie along the flank of a carp. Each skin hangs lower on a
// side of its own, and no two lobes are the same size.
static void Mantles(FMason& K)
{
    const FOre Plum(0x35294a,0x715e8c,0xac93b8,0xecd5dc),Rose(0x46305a,0x997694,0xd9aeb4,0xffeadf);
    const FOre Moss(0x1f4f45,0x3d8449,0x8fba55,0xd6e27a);
    const FHull Body=Boulder({{8,7,4},{52,3,3},{97,9,2},{141,6,2},{187,-4,3},{233,8,1},{276,4,5},{320,5,3}});
    const V Crown(18,-12,0);
    constexpr int Cols=36,Rows=6,Lobes=5;
    // A course follows the hem below it as closely as Cling says. The hem of a
    // skin hangs in lobes, with a cusp between two of them. The upper three
    // courses of the lower skins give no height but a share of the climb to
    // the tuck of the next one, so that no tilt can bring two skins across.
    struct FCourse{double Share,Z,Cling,Shade;};
    struct FSkin{FCourse Courses[Rows];int Cusps[Lobes];double Hang,Phase,Tilt,Toward;};
    static constexpr FSkin Skins[]={
        {{{.96,39,.9,-.4},{1.03,33,1,-.05},{1.055,40,1,.24},{1.035,.35,.6,.07},{1.,.7,.3,-.04},{.93,1.08,0,-.2}},{0,9,15,24,30},25,.2,8,35},
        {{{.94,66,.9,-.4},{1.025,62,1,-.05},{1.05,69,1,.24},{1.03,.35,.6,.07},{.98,.7,.3,-.04},{.89,1.08,0,-.2}},{3,12,18,27,33},24,1.3,8,155},
        {{{.9,92,.9,-.4},{1.,92,1,-.05},{1.035,98,1,.24},{.96,108,.25,.04},{.66,115.5,.1,-.05},{0,119,0,-.06}},{0,6,15,21,30},26,2.6,8,275}};
    const std::initializer_list<int> Open={1,2,5},Shut={1,2,3,4,5};
    auto Place=[&](int S,int Row,int Col)
    {
        const FSkin& Skin=Skins[S];
        const FCourse& Course=Skin.Courses[Row];
        int Lobe=Lobes-1;
        while(Lobe>=0 && Skin.Cusps[Lobe]>Col)--Lobe;
        const int From=Lobe<0?Skin.Cusps[Lobes-1]-Cols:Skin.Cusps[Lobe],To=Lobe+1<Lobes?Skin.Cusps[Lobe+1]:Skin.Cusps[0]+Cols;
        const double Fall=pow(sin(UE_DOUBLE_PI*(Col-From)/(To-From)),.7)*K.Dice(S*8+(Lobe+Lobes)%Lobes,.7,1.)*(To-From)/9.;
        const double Round=Tau*Col/Cols+Skin.Phase,A=Round+.1*sin(2.*Round)+.06*sin(3.*Round);
        // A lobe bellies out, and a crease climbs from the cusp beside it.
        const double Flare=Col==From?-5.*FMath::Sqrt(Course.Cling):6.*Fall*Course.Cling;
        auto Level=[&](int Which,int At)
        {
            const FSkin& Own=Skins[Which];
            return Own.Courses[At].Z+Own.Tilt*cos(A-Own.Toward*Deg)*FMath::Min(1.,Own.Courses[At].Share);
        };
        const double Rise=S<2 && Row>2?FMath::Lerp(Level(S,2),Level(S+1,0),Course.Z):Level(S,Row);
        const V Edge=Ray(A)*Body.Reach(Lift(FMath::Min(Rise,92.)),Ray(A),9.),Hub=S==2?Crown:V::ZeroVector;
        return Hub+(Edge-Hub)*Course.Share+Ray(A)*Flare+Lift(Rise-Course.Cling*Skin.Hang*Fall);
    };
    // The body they peel from.
    K.Loft(4,{0,3},Cols,3,false,.1,
        [&](int Row,int Col)
        {
            constexpr double Z[]={-50.,-8.,24.,66.},Share[]={1.01,1.02,1.,.94};
            const V Way=Ray(Tau*Col/Cols+K.Dice(170+Col,-.04,.04));
            return Way*(Body.Reach(Lift(Z[Row]),Way,9.)*(Share[Row]+K.Dice(100+Col,-.02,.015)))+Lift(Z[Row]);
        },
        [&](int Row,int Col,V P)
        {
            const double T=FMason::Tone(P,V::ZeroVector,K.Dice(140+Col,-.06,.06)-.05*Row);
            return FKnit{P,Blend(Moss.At(T+.2),Plum.At(T),FMath::SmoothStep(-12.,34.,P.Z))};
        });
    for(int S=0;S<UE_ARRAY_COUNT(Skins);++S)
        K.Loft(Rows,S<2?Open:Shut,Cols,3,S==2,.8,
            [&](int Row,int Col){return Place(S,Row,Col);},
            [&](int Row,int Col,V P)
            {
                const double Sky=FMath::SmoothStep(92.,112.,P.Z);
                const double T=FMason::Tone(P,Lift(Sky),Skins[S].Courses[Row].Shade+K.Dice(40+S*12+Col/3,-.05,.05));
                return FKnit{P,(S%2?Rose:Plum).At(T),.8f};
            });
}

// ---- 3 Night Market. Copper beds, honey sandstone and carnelian.

// Beds that the island folded while they were warm. They all arch over one
// low point in front of the stone: a horseshoe there, then wider and wider
// hoods that run down the flanks, and the last of them closes at the back.
static void Fold(FMason& K)
{
    const FOre Copper(0x40203a,0xa34c3a,0xdd8150,0xf8c390),Honey(0x56304a,0xc4823f,0xeeb965,0xffe6ae);
    const FOre Wine(0x35183a,0x74304a,0xa8525f,0xde957f),Verdigris(0x25444e,0x2f8076,0x6cbca0,0xc9edce);
    const FOre* const Dyes[]={&Verdigris,&Honey,&Wine,&Copper,&Honey,&Copper};
    const FHull Hood=Boulder({{10,6,4},{50,4,1},{84,10,4},{122,7,2},{168,9,2},{215,3,2},{262,6,1},{300,-4,3},{338,5,3},
        {95,79,3},{230,80,1},{340,82,2},{70,42,4},{190,48,3},{290,52,5}});
    const V Eye(0,-6,30),Pole=Ray(78.*Deg)*cos(28.*Deg)-Lift(sin(28.*Deg));
    V X,Y;
    Basis(-Pole,X,Y);
    constexpr int Cols=26,Beds=UE_ARRAY_COUNT(Dyes);
    // Where each bed begins, in degrees around the stone from that low point.
    // The edges wander, so a bed swells on one side and pinches on another.
    auto Edge=[&](int S,int Col)
    {
        static constexpr double Start[]={4,33,52,73,97,125,180};
        const double A=Tau*Col/Cols;
        const double Stray=S%Beds?4.*sin(2.*A+1.7*S)+3.*sin(3.*A-2.3*S)+K.Dice(300+S*30+Col,-1.5,1.5):0.;
        return Start[S]+Stray;
    };
    K.Loft(4*Beds+2,{1,3,5,7,9,11,13,15,17,19,21,23,25},Cols,2,true,.86,
        [&](int Row,int Col)
        {
            // Every bed overlaps the one before it with a thick worn lip.
            constexpr double Along[]={0.,.05,.5,1.},Last[]={0.,.04,.3,.6,.85,1.};
            const int S=FMath::Min(Row/4,Beds-1),Part=Row-4*S;
            const double T=S<Beds-1?Along[Part]:Last[Part],A=Tau*Col/Cols;
            const double Round=FMath::Lerp(Edge(S,Col),Edge(S+1,Col),T)*Deg;
            const double Crack=Part && T<.9 && K.Dice(500+S*30+Col)<.09?5.5:0.;
            const double Proud=Part?(6.+2.*sin(2.*A+S)+K.Dice(40+S*30+Col,-1.,1.))*(1.-T)-Crack:0.;
            const V Way=Pole*cos(Round)+(X*cos(A)+Y*sin(A))*sin(Round);
            return Eye+Way*(Hood.Reach(Eye,Way,18.)+Proud);
        },
        [&](int Row,int Col,V P)
        {
            constexpr double Shade[]={-.26,.17,.02,-.07,0.,0.};
            const int S=FMath::Min(Row/4,Beds-1);
            const double T=FMason::Tone(P,(P-Eye).GetSafeNormal(),Shade[Row-4*S]+K.Dice(820+S*40+Col,-.06,.06));
            return FKnit{P,Dyes[S]->At(T),.84f};
        });
}

// A dull lumpy nodule that somebody sawed through, once and at a slant, to
// see what was in it. The bands run round an eye that is nowhere near the
// middle, and none of them keeps an even width.
static void Carnelian(FMason& K)
{
    const FOre Rind(0x2f1d36,0x684354,0xa06e67,0xd8a582),Fire(0x5c1034,0xbf2c28,0xfa7a2a,0xffdc74,.03f);
    const FOre Milk(0x7c3a38,0xdc9468,0xffdcae,0xfff6e2,.02f);
    const FHull Nut=Boulder({{52,4,6},{96,5,2},{140,3,4},{186,5,5},{232,5,3},{276,5,4},{318,3,5},{352,-2,12},
        {80,80,4},{200,78,5},{310,81,4},{120,45,6},{255,40,6},{165,58,7}});
    const V Eye(0,0,12),Cut=Ray(14.*Deg)*cos(8.*Deg)+Lift(sin(8.*Deg));
    // From the eye to the sawn face, which just clears the cover box.
    const double Deep=(Cut|V(0,0,14))+(Cut.GetAbs()|V(100,85,71))-3.;
    V X,Y;
    Basis(Cut,X,Y);
    auto Toward=[&](double A,double B){return Cut*cos(B)+(X*cos(A)+Y*sin(A))*sin(B);};
    auto Skin=[&](V Way)
    {
        double Out=Nut.Reach(Eye,Way,10.);
        for(int J=0;J<9;++J)
        {
            const V Knob=Ray(Tau*K.Dice(J+10),K.Dice(J+20,-.3,1.2)).GetSafeNormal();
            Out+=K.Dice(J+30,3.,8.)*FMath::SmoothStep(K.Dice(J+40,.7,.88),1.,Way|Knob);
        }
        return Out;
    };
    // The angle from the axis of the cut at which the rind meets the face.
    constexpr int Cols=30;
    double Rim[Cols];
    for(int J=0;J<Cols;++J)
    {
        double Low=0.,High=1.45;
        for(int Try=0;Try<24;++Try)
        {
            const double B=.5*(Low+High);
            (Skin(Toward(Tau*J/Cols,B))*cos(B)>Deep?Low:High)=B;
        }
        Rim[J]=Low;
    }
    K.Loft(11,{0,3,6,8,10},Cols,2,false,.9,
        [&](int Row,int Col)
        {
            constexpr double Along[]={0.,.1,.22,.35,.48,.6,.71,.81,.9,.96,1.};
            const V Way=Toward(Tau*Col/Cols,FMath::Lerp(UE_DOUBLE_PI-.03,Rim[Col],Along[Row]));
            return Eye+Way*Skin(Way);
        },
        [&](int Row,int Col,V P)
        {
            const double Worn=Row>8?.12:0.;
            return FKnit{P,Rind.At(FMason::Tone(P,(P-Eye).GetSafeNormal(),Worn+K.Dice(100+Row*30+Col,-.07,.07))),.9f};
        });
    struct FBand{double Share,Depth,Shade,Milk;};
    static constexpr FBand Bands[]={{1,0,-.05,0},{.95,1.2,-.16,0},{.935,.6,.08,1},{.88,0,.14,1},{.865,.6,0,0},{.76,.2,.2,0},
        {.74,.9,-.1,0},{.62,.4,.02,0},{.605,0,.16,.9},{.55,.2,.1,.9},{.535,.9,.02,0},{.4,.4,.22,0},{.385,1.2,-.08,0},
        {.27,.8,.06,0},{.255,.4,.18,1},{.2,1.5,.08,1},{.17,5,-.12,0},{.08,9,.02,0},{0,10,.14,0}};
    const V Centre=Eye+Cut*Deep,Heart=Centre-X*24.+Y*15.;
    K.Loft(UE_ARRAY_COUNT(Bands),{0,6,18},Cols,2,true,.94,
        [&](int Row,int Col)
        {
            const FBand& Band=Bands[Row];
            const double A=Tau*Col/Cols,Share=Band.Share;
            const V Edge=Eye+Toward(A,Rim[Col])*(Deep/cos(Rim[Col]));
            const double Stray=1.+(1.-Share)*(.13*sin(3.*A+4.*Share)+.09*sin(5.*A-7.*Share));
            return FMath::Lerp(Heart,Centre,Share)+(Edge-Centre)*(Share*Stray)-Cut*Band.Depth;
        },
        [&](int Row,int Col,V P)
        {
            const FBand& Band=Bands[Row];
            const double T=FMason::Tone(P,Cut,Band.Shade+K.Dice(500+Col,-.03,.03));
            return FKnit{P,Blend(Fire.At(T),Milk.At(T),Band.Milk),Row<2?.8f:.28f,.03f};
        });
    if(K.Far)return;
    // What the saw let fall.
    K.Hew(K.Rubble(V(122,-64,-12),V(18,14,25),Pose(.7,.2,.1),20),Rind,{5.,0.,.03},20);
    K.Hew(K.Rubble(V(134,8,-18),V(10,8,24),Pose(-.3,.2,.1),21),Fire,{3.,0.,.12,.14,.3,.03,0.},21);
}

// ---- 4 Sunwash. Banded sandstone, shaped by blown sand.

// One course of banded stone: where it lies, how far it stands out of the
// block, its pigment and shade, and the hard bed it belongs to, if any.
struct FBand
{
    double At,Proud;
    int Dye;
    double Shade;
    int Bed;
};

// An old outcrop, tipped on its side long ago. Hard beds stand proud and soft
// ones have worn back, joints have opened, and one whole block is missing.
static void Mesa(FMason& K)
{
    const FOre Rust(0x5a2f45,0xaa5638,0xda8654,0xf6c08e),Ochre(0x6b3c42,0xcf843e,0xf0b667,0xffe3a8);
    const FOre Chalk(0x7d5560,0xdfb488,0xf7dba9,0xfff5d8),Sand(0xa05a48,0xdd8e4c,0xf2c87f,0xffe9b8);
    const FOre* const Dyes[]={&Rust,&Ochre,&Chalk};
    const FHull Stack=Boulder({{354,9,3},{38,5,2},{80,5,-3},{126,4,0},{171,6,3},{214,8,2},{263,-2,0},{305,6,2},
        {25,78,4},{200,84,6},{110,80,5},{290,79,5},{150,40,7},{325,48,7}});
    // Rings lie in the plane of the beds, strung on a line from the lowest
    // corner to the highest. A convex block holds all of that line inside.
    const V Dip=(Ray(205.*Deg)*.5+Lift(.866)).GetSafeNormal(),Low(86,42,-46),High(-100,-80,98);
    V X,Y;
    Basis(Dip,X,Y);
    static constexpr FBand Bands[]={{.02,4,0,-.1,1},{.12,6,0,0,1},{.2,5,0,.13,1},{.2,-3,1,-.15,0},{.27,-2,1,-.05,0},
        {.27,5,0,-.1,2},{.34,8,0,.04,2},{.42,6,0,.14,2},{.42,-3,2,-.2,0},{.455,-3,2,-.08,0},{.455,3,1,-.06,3},{.51,5.5,1,.04,3},
        {.56,4,1,.14,3},{.56,-3,2,-.2,0},{.61,-2.5,2,-.06,0},{.61,5,0,-.1,4},{.7,8,0,.04,4},{.79,6,0,.14,4},{.79,-2,2,-.16,0},
        {.84,-2,2,-.04,0},{.84,3,1,-.06,5},{.91,5,1,.05,5},{.97,4,1,.1,5},{1,0,1,.1,5}};
    constexpr int Cols=32;
    // Three joints to a bed. They are too narrow for the distance.
    auto Joint=[&K](int Bed,int Col)
    {
        for(int J=0;J<3 && Bed && !K.Far;++J)
            if((Col+Cols)%Cols==int(K.Dice(700+Bed*7+J)*Cols))return true;
        return false;
    };
    K.Loft(UE_ARRAY_COUNT(Bands),{0,2,6,9,11,14,16,19,21,23},Cols,2,true,.86,
        [&](int Row,int Col)
        {
            const FBand& Band=Bands[Row];
            if(Band.At==1.)return High;
            const double Turn=Col+(Joint(Band.Bed,Col+1)?.6:0.)-(Joint(Band.Bed,Col-1)?.6:0.),A=Tau*Turn/Cols;
            const V Way=X*cos(A)+Y*sin(A);
            const V Hub=FMath::Lerp(Low,High,Band.At+.014*sin(2.*A+9.*Band.At)+.009*sin(3.*A-14.*Band.At));
            const bool Gone=Band.Bed==4 && Col>13 && Col<19;
            const double Proud=Gone?-3.5:Joint(Band.Bed,Col)?-7.:Band.Proud+K.Dice(Band.Bed*40+Col,-1.5,1.5);
            V P=Hub+Way*FMath::Max(2.,Stack.Reach(Hub,Way,16.)+Proud);
            // Under the lowest bed the stone goes straight down.
            if(Row==0)P.Z=-50.;
            return P;
        },
        [&](int Row,int Col,V P)
        {
            const FBand& Band=Bands[Row];
            const double T=FMason::Tone(P,(P-V(0,0,24)).GetSafeNormal(),Band.Shade+K.Dice(500+Row*40+Col,-.05,.05)
                -(Joint(Band.Bed,Col)?.14:0.));
            return FKnit{P,Dyes[Band.Dye]->At(T),.9f};
        });
    K.Heap(V(-72,82,-6),V(46,26,22),.4,Sand,1);
}

// The wind has one hand here. All the beds spring from a hinge far behind the
// tail, fan out and sweep up to the prow, and bend through the hollows that
// the sand has turned: one on either side, and one low down under the brow.
static void Prow(FMason& K)
{
    const FOre Rust(0x5a2f45,0xad583e,0xdc8a58,0xf8c696),Ochre(0x6b3c42,0xd08a45,0xf0ba6e,0xffe6b0);
    const FOre Chalk(0x7d5560,0xe0b88e,0xf8deb0,0xfff6dc),Coral(0x683450,0xc56a58,0xeea07c,0xffd9ba);
    const FOre Sand(0xa05a48,0xdd8e4c,0xf2c87f,0xffe9b8);
    const FOre* const Dyes[]={&Rust,&Ochre,&Coral,&Chalk};
    const FHull Keel=Boulder({{354,-4,1},{30,-4,3},{83,8,0},{132,9,1},{178,16,3},{228,11,2},{276,6,0},{326,-3,4},
        {180,83,0},{92,80,4},{262,78,5},{15,70,12}});
    const V Hinge(-230,0,5),Low(30,0,-50),High(-104,0,97);
    // Here a band lies at an angle about the hinge, in degrees.
    static constexpr FBand Bands[]={{-6,4,0,0,0},{2.6,5,0,.13,0},{2.6,-3,1,-.15,0},{4.8,-3,1,-.05,0},{4.8,4,2,-.08,0},{6.7,6,2,.03,0},
        {8.6,5,2,.13,0},{8.6,-3,3,-.2,0},{10.6,-2,3,-.06,0},{10.6,4,0,-.08,0},{12.6,6.5,0,.03,0},{14.6,5,0,.13,0},{14.6,-2,1,-.15,0},
        {17,-2,1,-.04,0},{17,3,3,-.08,0},{19.2,5,3,0,0},{21.5,4,3,.08,0},{21.5,-2,2,-.15,0},{25,-2,2,-.04,0},{25,3,0,-.08,0},
        {27.5,5,0,.03,0},{30,4,0,.12,0},{30,-2,3,-.16,0},{32.5,-1,3,-.04,0},{32.5,3,1,-.06,0},{34.5,3,1,.05,0},{90,0,1,.1,0}};
    constexpr int Cols=32;
    K.Loft(UE_ARRAY_COUNT(Bands),{0,1,5,8,10,13,18,23,26},Cols,2,true,.87,
        [&](int Row,int Col)
        {
            const FBand& Band=Bands[Row];
            if(Band.At>89.)return High;
            const double A=Tau*(Col+K.Dice(Col,-.2,.2))/Cols;
            const double Rise=(Band.At+.9*sin(2.*A+.16*Band.At)+.6*sin(3.*A-.2*Band.At))*Deg;
            // Up the slope of this bed, and where it meets the line inside.
            const V Slope(cos(Rise),0,sin(Rise)),Sky(-sin(Rise),0,cos(Rise));
            const V Hub=Low+(High-Low)*((Sky|(Hinge-Low))/(Sky|(High-Low)));
            const V Way=Slope*cos(A)+V(0,sin(A),0);
            V P=Hub+Way*Keel.Reach(Hub,Way,14.);
            // Beds thin out toward the hinge, and so does their relief.
            const double Proud=Band.Proud*FMath::Clamp((P.X-Hinge.X)/300.,.3,1.1);
            const double Hollow=15.*FMath::SmoothStep(0.,1.,1.-(P-V(6,108,42)).Size()/72.)
                +14.*FMath::SmoothStep(0.,1.,1.-(P-V(40,-104,34)).Size()/62.)
                +12.*FMath::SmoothStep(0.,1.,1.-(P-V(116,-8,28)).Size()/66.);
            P+=Way*(Proud-Hollow);
            if(Row==0)P.Z=-50.;
            return P;
        },
        [&](int Row,int Col,V P)
        {
            const FBand& Band=Bands[Row];
            const double T=FMason::Tone(P,(P-V(0,0,24)).GetSafeNormal(),Band.Shade+K.Dice(200+Row*40+Col,-.04,.04));
            return FKnit{P,Dyes[Band.Dye]->At(T),.9f};
        });
    K.Heap(V(14,100,-7),V(44,20,18),.1,Sand,1);
}

// ---- 5 Windward. Basalt pipes and petrified surf.

// Basalt that cooled unevenly. All the pipes spring from one point deep in the
// ground and fan out as they climb, so hardly one of them is upright. The
// outermost have broken off low, and gold lichen has settled on the rest.
static void Organ(FMason& K)
{
    const FOre Basalt(0x343a58,0x66758c,0xa3b0b2,0xe9e3c2),Lichen(0x545a52,0xa38c48,0xe2ac3a,0xfbe690);
    const FOre Mottled=Basalt.Under(Lichen,.65);
    const FFinish Skin{6.,0.,.12,.1,.84};
    // A pad of lichen is a low dome. Its corners go to the rim, which is all
    // that shows of its shape.
    static constexpr FRung Crust[]={{1.,0.,.04},{.95,-1.1,.07,.85},{0.,-2.4,.14,1.}};
    const V Spring(-40,15,-480);
    // Where a pipe crosses a level 40 cm up, how tall it is, and the height of
    // an old crack through it. Those without a top are not there: they only
    // give the outline its corners.
    struct FPipe{double X,Y,Top=0.,Crack=0.;};
    static constexpr FPipe Pipes[]={{-78,-70,93,57},{-19,-76,104},{33,-68,101},{85,-73,94,48},{-93,-24,99},{-47,-30,115},
        {9,-21,110},{66,-27,105},{114,-22,41},{-73,20,109},{-25,25,117},{35,23,108},{88,21,97,63},{-94,66,91,36},
        {-37,72,106},{18,67,99},{64,71,102},{112,64,46},{8,-111,27},
        {-120,108},{-66,116},{-10,114},{42,115},{92,112},{132,104},{-112,-112},{-50,-117},{8,-135},{62,-114},{110,-116},
        {-134,-66},{-136,-24},{-138,22},{-136,68},{124,-75},{146,-22},{121,20},{142,66}};
    constexpr int Count=UE_ARRAY_COUNT(Pipes);
    // The middle of a pipe at some height, and its slanting top.
    auto Axis=[&](int J,double Z)
    {
        return Spring+(V(Pipes[J].X,Pipes[J].Y,40)-Spring)*((Z-Spring.Z)/(40.-Spring.Z));
    };
    auto Cap=[&](int J)
    {
        const FPipe& Own=Pipes[J];
        if(Own.Top<=0.)return FSaw{Lift(1.),-100.};
        const double Tip=Own.Top<80.?.4:.2;
        const V Out=V(.0012*Own.X+K.Dice(J+40,-Tip,Tip),.0012*Own.Y+K.Dice(J+80,-Tip,Tip),1).GetSafeNormal();
        return FSaw{Out,Out|Axis(J,Own.Top)};
    };
    for(int J=0;J<Count;++J)
    {
        const FPipe& Own=Pipes[J];
        if(Own.Top<=0.)continue;
        const V Seat=Axis(J,40.);
        FHull Pipe(Seat,V::ZeroVector);
        TArray<FSaw,TInlineAllocator<24>> Beyond;
        for(int Other=0;Other<Count;++Other)
        {
            const V Arm=Axis(Other,40.)-Seat,Mid=Seat+Arm*.5;
            if(Other==J || Arm.Size()>96.)continue;
            const V Way=((Lift(1.)^Arm)^(Mid-Spring)).GetSafeNormal();
            Pipe.Slice(Way,Mid-Way*(K.Far?0.:.7));
            Beyond.Add(Cap(Other));
        }
        const int Walls=Beyond.Num();
        Pipe.Slice(Cap(J).Out,Axis(J,Own.Top)).Slice(V(0,0,-1),Lift(-50.));
        auto Dress=[&](const FHull& Block,int Key)
        {
            K.Hew(Block,Basalt,Skin,Key,[&](const FLoop& Loop,V Out,int Side)
            {
                if(Side<Walls)
                {
                    // Only what stands clear of the pipe next door is seen.
                    FLoop Bare=Loop;
                    Trim(Bare,{-Beyond[Side].Out,(K.Far?0.:12.)-Beyond[Side].At},INDEX_NONE);
                    if(Area(Bare,Out)>(K.Far?110.:1.))
                        K.Facet(Bare,Out,Basalt,Skin,Skin.Shift+K.Dice(800+J*24+Side,-.1,.1),.05);
                    return true;
                }
                if(Side>Walls || K.Dice(J+120)<.35)return Out.Z<0.;
                if(K.Far)K.Facet(Loop,Out,Mottled,Skin,Skin.Shift+.05,0.);
                else
                {
                    const V Focus=K.Aim(Loop,Out,J+160,.4);
                    K.Sink(Loop,Out,Focus,Crust,.5,Basalt,Skin,15.,.84*Room(Loop,Focus),&Lichen);
                }
                return true;
            });
        };
        if(K.Far || Own.Crack<=0.)
        {
            Dress(Pipe,J);
            continue;
        }
        // The drum above a crack has crept a little out of line.
        const V Slant=V(K.Dice(J+200,-.3,.3),K.Dice(J+240,-.3,.3),1),Slip=Ray(FMath::Atan2(Own.Y,Own.X))*2.5;
        FHull Lower=Pipe,Upper=Pipe;
        Lower.Slice(Slant,Axis(J,Own.Crack-1.));
        Upper.Slice(-Slant,Axis(J,Own.Crack+1.));
        for(FSaw& Saw:Upper.Saws)Saw.At+=Saw.Out|Slip;
        Dress(Lower,J);
        Dress(Upper,J+40);
    }
}

// A wave that set as it broke. The lip is thrown furthest over one corner,
// draws back into a long bite beside it, and has hardly begun to curl at the
// other end. Its water lines sweep up out of the hollow and over the back.
static void Breaker(FMason& K)
{
    const FOre Brine(0x2c4264,0x5a8d9b,0xa6ccbc,0xfaf3d6),Deep(0x15455f,0x1f8893,0x76d0c2,0xe4fdee);
    const FHull Swell=Boulder({{14,-4,0},{50,-3,5},{96,6,1},{138,7,6},{184,13,3},{226,10,6},{264,3,1},{322,-2,6},
        {220,81,5},{130,86,12},{300,80,3}});
    // The wave runs toward X, and the rows are rings about its crest line.
    const V Eye=Lift(12.),Pole=Ray(108.*Deg);
    V X,Y;
    Basis(-Pole,X,Y);
    // Up the front of the wave, over it and down its back, in degrees. Where
    // it curls the water is carried forward and drops. Then the depth of the
    // water lines, how much of the deep is in the stone, and its shade.
    struct FStep{double Turn,Fore,Fall,Comb,Teal,Shade;};
    static constexpr FStep Steps[]={{-27,0,0,2,.2,-.1},{-14.5,0,0,4,.3,-.04},{-3.6,-2,0,6,.45,0},{5.8,-8,0,7,.7,.02},
        {14.8,-12,-1,7,.9,.04},{22.3,-13,-2,7,1,.02},{28.2,-12,-3,6,1,-.04},{32.3,-4,-3,5,.9,-.1},{35.2,9,1,5,.5,-.02},
        {37.7,17,9,7,.1,.2},{41.5,22,7,8,0,.26},{47.5,24,0,8,0,.2},{55.2,18,-4,8,0,.1},{64.5,10,-4,8,0,.04},
        {76,4,-2,8,0,0},{90,0,0,8,0,0},{105,0,0,8,0,0},{118,0,0,8,0,0},{128,0,0,8,0,.02},{137,0,0,8,0,.04},
        {143.5,0,0,8,0,.05},{150,0,0,8,0,.03},{158,0,0,8,0,0},{166,0,0,7,0,0},{175.5,0,0,7,.1,0},{184.5,0,0,6,.2,0},
        {193.5,0,0,4,.2,-.04},{204,0,0,2,.2,-.1},{226,0,0,0,.2,-.1},{262,0,0,0,.2,-.1},{298,0,0,0,.2,-.1},{318,0,0,0,.2,-.1}};
    // Where the ribs between the water lines run, in degrees from the pole.
    static constexpr double Ribs[]={0,27,49,66,87,118,150,180};
    constexpr int Cols=UE_ARRAY_COUNT(Steps),Lines=UE_ARRAY_COUNT(Ribs)-1;
    auto Along=[&](int Row)
    {
        const int Line=FMath::Min(Row/4,Lines-1);
        return FMath::Lerp(Ribs[Line],Ribs[Line+1],Row/4.-Line);
    };
    K.Loft(4*Lines+1,{0,3,6,9,12,14,17,20,23,26,28},Cols,2,false,.85,
        [&](int Row,int Col)
        {
            const FStep& Step=Steps[Col];
            const double At=Along(Row),Span=sin(At*Deg),A=Step.Turn*Deg,Round=At*Deg+.17*sin(A-.6)*Span;
            const double Curl=(.22+.78*exp(-FMath::Square((At-66.)/34.)))*FMath::SmoothStep(0.,.5,Span);
            const double Bite=22.*FMath::SmoothStep(0.,1.,1.-FMath::Abs(At-104.)/34.)*(1.-FMath::SmoothStep(46.,104.,Step.Turn));
            // The ribs are thrown on into claws, and the lines between lag.
            const double Rib=K.Flute(Row),Fore=Step.Fore<0.?Step.Fore*(.5+.5*Curl)*FMath::Min(1.,2.*Span):Step.Fore*Curl*(.6+.4*Rib);
            const V Way=Pole*cos(Round)+(X*cos(A)+Y*sin(A))*sin(Round);
            const double Out=Swell.Reach(Eye,Way,18.)+2.-Step.Comb*(1.-Rib)*FMath::SmoothStep(.1,.8,Span);
            return Eye+Way*Out+X*(Fore-Bite)-Lift(Step.Fall*Curl);
        },
        [&](int Row,int Col,V P)
        {
            const FStep& Step=Steps[Col];
            const double End=FMath::SmoothStep(.15,.75,sin(Along(Row)*Deg));
            const double T=FMason::Tone(P,(P-Eye).GetSafeNormal(),(Step.Shade+.24*K.Flute(Row)-.1)*End+K.Dice(60+Row*40+Col,-.04,.04));
            return FKnit{P,Blend(Brine.At(T),Deep.At(T),.9*Step.Teal*End),.78f};
        });
    if(K.Far)return;
    // Two claws that have dropped into the bite.
    K.Hew(K.Rubble(V(121,-14,-14),V(15,12,24),Pose(.4,.2,-.1),20),Brine,{4.,0.,.1},20);
    K.Hew(K.Rubble(V(125,24,-18),V(10,8,24),Pose(-.7,-.15,.2),21),Brine,{3.,0.,.14},21);
}

// ---- 6 Saltglass. Chalk from a dried pool, and what grew in it.

// Cubes of salt have shouldered their way out of the chalk, no two of them
// the same way up. The largest grew faster at the rim than in the middle, so
// they have stepped hollows for tops.
static void Halite(FMason& K)
{
    const FOre Chalk(0x46568c,0x8aa0cc,0xc9d7ec,0xfffaf0),Crust(0x7aa9cc,0xc6e3ec,0xfff8ee,0xffffff);
    const FOre Ice(0x2a4f86,0x5fb2d6,0xb9ecf4,0xffffff,.03f),Lilac(0x4a4a9c,0x8e8fe6,0xd2d2ff,0xffffff,.03f);
    static constexpr FRung Hopper[]={{1.,0.,0.},{.84,0.,.16},{.8,2.8,-.14},{.6,2.8,.1},{.56,5.6,-.1},{.3,5.6,.1},{.26,8.,0.},{0.,8.,.14}};
    const FHull Bed=Boulder({{352,5,4},{34,8,0},{80,4,3},{118,5,0},{160,-4,5},{203,9,2},{258,4,3},{296,8,1},{325,3,4},
        {20,78,-40},{200,80,-36},{110,62,-20},{285,58,-16}});
    K.Hew(Bed,Chalk,{9.,6.},1);
    K.Shawl(Bed,Lift(20.),3.5,20,Crust,2,[](double Yaw){return 66.+5.*sin((2.*Yaw+70.)*Deg)+4.*sin((5.*Yaw+20.)*Deg);});
    // Where a cube grew, half its width, and how far it has turned, in
    // degrees, about the line to the nearest corner of the cover box. That
    // is the one turn which cannot take it away from the corner it fills.
    struct FCube{double X,Y,Z,Half,Twist;};
    static constexpr FCube Cubes[]={{-48,-34,44,56,24},{58,42,44,50,-26},{72,-58,64,33,38},{-74,60,66,34,-22},{88,-4,50,24,42},
        {4,74,34,22,-34},{-10,-80,14,19,48},{-102,30,8,18,30},{16,6,93,17,-50},{124,-58,-4,14,25}};
    for(int J=0;J<UE_ARRAY_COUNT(Cubes);++J)
    {
        const FCube& Cube=Cubes[J];
        const V At(Cube.X,Cube.Y,Cube.Z),Corner(Cube.X<0.?-1.:1.,Cube.Y<0.?-1.:1.,1.);
        const FQuat Turn((Corner*V(100,85,97)-At).GetSafeNormal(),Cube.Twist*Deg);
        FHull Block(At,V(1.,K.Dice(J+10,.93,1.04),K.Dice(J+20,.95,1.04))*Cube.Half,Turn);
        // One corner of each has been knocked off, and an edge of some.
        Block.Sides().Cut(V(-Corner.X,Corner.Y,1),-K.Dice(J+30,.08,.2)*Cube.Half);
        if(K.Dice(J+40)<.5)Block.Cut(V(Corner.X,-Corner.Y,.3),-K.Dice(J+50,.1,.24)*Cube.Half);
        const FOre& Salt=J%2?Lilac:Ice;
        const FFinish Clear{4.,0.,K.Dice(J+60,-.04,.08),.2,.26,.06,.8};
        K.Hew(Block,Salt,Clear,10+J,[&](const FLoop& Loop,V Out,int)
        {
            if(Out.Z<.75 || Cube.Half<30.)return false;
            K.Sink(Loop,Out,K.Aim(Loop,Out,J+70,.22),Hopper,.6,Salt,Clear,22.);
            return true;
        },&Bed);
    }
}

// The same chalk, whole on one side and burst open on the other. A sheaf of
// selenite blades has come up through the break: a low rank that leans far
// out, a taller one over it, and a few that stand nearly straight.
static void Spars(FMason& K)
{
    const FOre Chalk(0x46568c,0x8aa0cc,0xc9d7ec,0xfffaf0);
    const FOre Clear(0x4f7fb8,0x9ad3e8,0xe2f8f7,0xffffff,.04f),Lilac(0x5a55ae,0xa3a0ee,0xdedcff,0xffffff,.04f);
    const FHull Bed=Boulder({{8,6,3},{47,3,2},{84,5,2},{129,9,0},{176,-3,6},{219,6,4},{267,7,1},{313,4,3},
        {8,66,-36},{190,81,3},{95,76,4},{275,72,3},{235,50,5}});
    K.Hew(Bed,Chalk,{10.,6.},1);
    // They share one root, deep down. For each its bearing and rise in
    // degrees, how far off its tip is, half its width, and its roll.
    const V Root(-30,10,-40);
    struct FBlade{double Yaw,Rise,Tip,Wide,Roll;};
    static constexpr FBlade Blades[]={{30,42.5,216,30,8},{324,40.5,226,33,-12},{356,47,200,34,5},{52,54,182,26,14},{304,50,192,27,-16},
        {20,31,182,28,-10},{340,30,180,28,12},{310,28,172,24,-14},{6,63,178,30,24},{66,68,170,25,-30},{150,64,158,16,-24}};
    for(int J=0;J<UE_ARRAY_COUNT(Blades);++J)
    {
        const FBlade& Blade=Blades[J];
        const double Long=.5*Blade.Tip,Thin=Blade.Wide*K.Dice(J+10,.46,.62),Hand=J%2?1.:-1.;
        const FQuat Turn=Pose(Blade.Yaw*Deg,-Blade.Rise*Deg,Blade.Roll*Deg);
        FHull Spar(Root+Turn.RotateVector(V(Long,0,0)),V(Long,0,0),Turn);
        // Two broad faces with a low ridge down each, keen sides that draw
        // together toward the tip, and a tip like a chisel.
        Spar.Cut(V(.05,1,.1),Blade.Wide).Cut(V(.05,-1,-.08),.92*Blade.Wide);
        Spar.Cut(V(.03,.34,1),Thin).Cut(V(.03,-.28,1),Thin).Cut(V(.03,.28,-1),Thin).Cut(V(.03,-.34,-1),Thin);
        Spar.Cut(V(1,.8*Hand,.25),0.).Cut(V(1,-1.15*Hand,-.1),-4.).Cut(V(-1,0,0),0.);
        K.Hew(Spar,J%3==1?Lilac:Clear,{4.,0.,K.Dice(J+30,-.05,.08),.2,.2,.06,.6},10+J,[](const FLoop&,V,int){return false;},&Bed);
    }
}

// ---- 7 Moon Steps. Violet lava, and a stone that fell out of the sky.

// Lava that came up under water, lobe over lobe. One of them swelled far past
// the rest, one lies across the top, and the last small toes froze as they
// touched the ground.
static void Pillows(FMason& K)
{
    const FOre Violet(0x1f1a45,0x564a94,0x9a8ad2,0xdccaf6),Marsh(0x17505f,0x2fa0a6,0x79ece0,0xe6fff6,.1f);
    // Where a lobe lies, half its size and its pose. It is rounder the less
    // Full it is. The small toes at the end of the list are not seen from afar.
    struct FLobe{double X,Y,Z,Long,Wide,Tall,Yaw,Dip,Roll,Full;int Cols;};
    static constexpr FLobe Lobes[]={{-34,-22,44,89,86,76,.35,.08,-.06,3.2,24},{54,-46,40,68,60,68,-.5,-.06,-.05,3,16},
        {54,48,38,64,58,72,.3,-.06,.05,3,16},{-58,48,36,60,56,74,-.25,.07,.05,3,16},{8,6,88,56,34,30,.9,.14,0,2.4,16},
        {104,14,4,30,36,26,.2,0,0,2.3,12},{-8,-92,0,38,24,30,.15,0,0,2.3,12},
        {-116,34,-4,24,30,22,.1,0,0,2.3,12},{28,92,2,34,24,32,-.2,0,0,2.3,12}};
    static constexpr double Slopes[]={-.95,-.5,-.15,.2,.55,.9,1.2,UE_DOUBLE_HALF_PI};
    const int Count=UE_ARRAY_COUNT(Lobes)-(K.Far?2:0);
    auto Seat=[&](int J){return V(Lobes[J].X,Lobes[J].Y,Lobes[J].Z);};
    auto Turn=[&](int J){return Pose(Lobes[J].Yaw,Lobes[J].Dip,Lobes[J].Roll);};
    // A point on the skin of a lobe. They sag, so they are widest low down.
    auto Skin=[&](int J,double A,double Slope)
    {
        const FLobe& Lobe=Lobes[J];
        auto Swell=[&](double T){return FMath::Sign(T)*pow(FMath::Abs(T),2./Lobe.Full);};
        const double Up=Swell(sin(Slope)),Girth=Swell(cos(Slope))*(1.-.08*Up)*(1.+.045*sin(2.*A+J)+.03*sin(3.*A+2.*J));
        return Seat(J)+Turn(J).RotateVector(V(Lobe.Long*Girth*Swell(cos(A)),Lobe.Wide*Girth*Swell(sin(A)),Lobe.Tall*Up));
    };
    // How far a point is from being inside any other lobe: one on its skin,
    // and less within.
    auto Clear=[&](int J,V P)
    {
        double Least=9.;
        for(int Other=0;Other<Count;++Other)
        {
            if(Other==J)continue;
            const FLobe& Lobe=Lobes[Other];
            const V In=Turn(Other).UnrotateVector(P-Seat(Other)).GetAbs();
            const double Up=Turn(Other).GetAxisZ()|(P-Seat(Other)),Girth=1.-.08*FMath::Clamp(Up/Lobe.Tall,-1.,1.);
            const double Sum=pow(In.X/(Lobe.Long*Girth),Lobe.Full)+pow(In.Y/(Lobe.Wide*Girth),Lobe.Full)+pow(In.Z/Lobe.Tall,Lobe.Full);
            Least=FMath::Min(Least,pow(Sum,1./Lobe.Full));
        }
        return Least;
    };
    for(int J=0;J<Count;++J)
        K.Loft(UE_ARRAY_COUNT(Slopes),{0,3,5,7},Lobes[J].Cols,2,true,.5,
            [&](int Row,int Col)
            {
                V P=Skin(J,Tau*Col/Lobes[J].Cols,Slopes[Row]);
                if(Row==0 && Lobes[J].Z<60.)P.Z=-50.;
                return P;
            },
            [&](int Row,int Col,V P)
            {
                // It is dark in the creases between them.
                const double Gap=Clear(J,V(P.X,P.Y,FMath::Max(P.Z,-8.))),Crease=1.-FMath::SmoothStep(.95,1.25,Gap);
                const double T=FMason::Tone(P,(P-Seat(J)).GetSafeNormal(),K.Dice(J*200+Row*24+Col,-.06,.06)-.28*Crease);
                return FKnit{P,Violet.At(T),.8f,0.f,Gap<.9};
            });
    if(K.Far)return;
    // Light out of the marsh has got into the crust and stands in its cracks.
    // Each runs from one bearing and slope of its lobe to another.
    struct FVein{int Lobe;double From,To,Low,High;};
    static constexpr FVein Veins[]={{0,3.2,4.4,.05,.8},{0,4.9,4.3,.1,.6},{1,-1.2,.3,.1,.65},{2,.2,1.4,.6,.05},{3,1.8,3.,.2,.75},{4,-.5,.9,.4,.8}};
    constexpr int Kinks=9;
    for(int S=0;S<UE_ARRAY_COUNT(Veins);++S)
    {
        const FVein& Vein=Veins[S];
        V Path[Kinks];
        for(int J=0;J<Kinks;++J)
        {
            const double T=J/(Kinks-1.),Kink=(J%2?1.:-1.)*K.Dice(2000+S*20+J,.3,1.);
            Path[J]=Skin(Vein.Lobe,FMath::Lerp(Vein.From,Vein.To,T)+.11*Kink,FMath::Lerp(Vein.Low,Vein.High,T)-.07*Kink);
        }
        FSheet Bead;
        for(int J=0;J<Kinks;++J)
        {
            // A low bead with its edges sunk in the skin, thin at both ends.
            const double Full=FMath::Sqrt(FMath::Max(0.,sin(UE_DOUBLE_PI*J/(Kinks-1.))));
            const V Out=(Path[J]-Seat(Vein.Lobe)).GetSafeNormal(),Run=Path[FMath::Min(J+1,Kinks-1)]-Path[FMath::Max(J-1,0)];
            const V Right=(Run^Out).GetSafeNormal()*(3.*Full),Edge=Path[J]-Out*1.6;
            const bool Under=Clear(Vein.Lobe,Path[J])<.97;
            Bead.Knots.Add({Edge+Right,Marsh.At(.45),.4f,0.f,Under});
            Bead.Knots.Add({Edge+Out*(2.4*Full),Marsh.At(.85),.4f,0.f,Under});
            Bead.Knots.Add({Edge-Right,Marsh.At(.45),.4f,0.f,Under});
            if(J==0)continue;
            Bead.Quad(3*J-3,3*J,3*J+1,3*J-2);
            Bead.Quad(3*J-2,3*J+1,3*J+2,3*J-1);
        }
        K.Lay(Bead,.2);
    }
}

// A crooked piece of some moon. One great blow scooped out its front, and the
// smaller ones fell where they fell, across each other and over the edges. A
// few of them still hold a little light.
static void Moonfall(FMason& K)
{
    const FOre Pale(0x2a2350,0x7468ac,0xb8abdd,0xf4eaff),Lamp(0x1d5876,0x43adc0,0x94f0e6,0xf0fff8,.09f);
    const FHull Moon=Boulder({{350,-3,8},{28,6,4},{78,4,0},{112,4,1},{149,9,3},{196,3,4},{238,7,3},{277,4,0},{318,5,6},
        {205,80,3},{25,79,5},{115,81,3},{300,77,3},{255,48,8},{60,52,6}});
    const V Eye=Lift(34.),Pole=Ray(200.*Deg)*sin(22.*Deg)+Lift(cos(22.*Deg));
    V X,Y;
    Basis(Pole,X,Y);
    constexpr int Rows=22,Cols=40;
    auto Toward=[&](int Row,int Col)
    {
        const double A=Tau*Col/Cols,Round=130.*Deg*(1.-double(Row)/(Rows-1));
        return Pole*cos(Round)+(X*cos(A)+Y*sin(A))*sin(Round);
    };
    // The knot in the middle of each blow, one that the distant stone keeps
    // too, then how wide it is in degrees, how deep, and how brightly lit.
    struct FBlow{int Row,Col;double Wide,Deep,Lit;};
    static constexpr FBlow Blows[]={{6,10,28,28,0},{9,0,16,11,.9},{12,2,11,7,0},{12,30,19,13,0},{9,28,10,7,.85},
        {9,18,13,9,0},{12,20,9,6,0},{16,20,14,8,0},{16,10,9,6,.9},{6,16,9,5,0}};
    constexpr int Count=UE_ARRAY_COUNT(Blows);
    V Axes[Count];
    for(int J=0;J<Count;++J)Axes[J]=Toward(Blows[J].Row,Blows[J].Col);
    auto Off=[&](int J,V Way){return acos(FMath::Clamp(Way|Axes[J],-1.,1.));};
    // How far the surface has been knocked in, below zero on a raised rim.
    struct FDent{double Deep,Glow;};
    auto Dent=[&](V Way)
    {
        FDent Here{0.,0.};
        double Bank=0.;
        for(int J=0;J<Count;++J)
        {
            const FBlow& Blow=Blows[J];
            const double Share=Off(J,Way)/(Blow.Wide*Deg),Deep=Share<1.?Blow.Deep*(1.-pow(Share,2.4)):0.;
            if(Deep>Here.Deep)Here={Deep,Blow.Lit*(1.-FMath::SmoothStep(.25,.65,Share))};
            Bank=FMath::Max(Bank,(1.5+.06*Blow.Deep)*exp(-FMath::Square((Share-1.)/.18)));
        }
        if(Here.Deep<.3)Here={-Bank,0.};
        return Here;
    };
    K.Loft(Rows,{0,3,6,9,12,16,21},Cols,2,true,.92,
        [&](int Row,int Col)
        {
            V Way=Toward(Row,Col);
            // A knot that falls close to a rim is moved onto it. That keeps
            // the rim keen, and a little crooked.
            for(int J=0;J<Count;++J)
            {
                const double Rim=Blows[J].Wide*Deg;
                if(FMath::Abs(Off(J,Way)-Rim)<.055)
                    Way=Axes[J]*cos(Rim)+(Way-Axes[J]*(Way|Axes[J])).GetSafeNormal()*sin(Rim);
            }
            V P=Eye+Way*(Moon.Reach(Eye,Way,16.)-Dent(Way).Deep);
            if(Row==0)P.Z=-50.;
            return P;
        },
        [&](int Row,int Col,V P)
        {
            const V Way=(P-Eye).GetSafeNormal();
            const FDent Here=Dent(Way);
            const double Shade=Here.Deep>0.?-.14*FMath::Min(1.,Here.Deep/9.):-.03*Here.Deep;
            const double T=FMason::Tone(P,Way,Shade+K.Dice(100+Row*50+Col,-.05,.05));
            return FKnit{P,Blend(Pale.At(T),Lamp.At(.72),Here.Glow),.86f};
        });
    if(K.Far)return;
    // What the great blow threw out.
    K.Hew(K.Rubble(V(131,-34,-16),V(13,11,22),Pose(.5,.2,-.15),20),Pale,{4.,0.,.04},20);
    K.Hew(K.Rubble(V(118,58,-14),V(16,12,24),Pose(-.6,-.1,.2),21),Pale,{4.,0.,.02},21);
}

// Two stones to a region, in the order of ENightRegion.
static void Raise(Reef::FReefMesh& Out,int Region,int Variant,bool Distant)
{
    using FStone=void(*)(FMason&);
    static constexpr FStone Stones[][2]={{Terrace,Cleft},{Fins,Tor},{Whorl,Mantles},{Fold,Carnelian},
        {Mesa,Prow},{Organ,Breaker},{Halite,Spars},{Pillows,Moonfall}};
    if(Region<0 || Region>=UE_ARRAY_COUNT(Stones) || Variant<0 || Variant>1)return;
    FMason Mason(Out,Distant,0x5bd1e995u*uint32(Region*2+Variant+1));
    Stones[Region][Variant](Mason);
}
}

void Crag(Reef::FReefMesh& Out,int Region,int Variant){Cragwork::Raise(Out,Region,Variant,false);}
void CragFar(Reef::FReefMesh& Out,int Region,int Variant){Cragwork::Raise(Out,Region,Variant,true);}
}
