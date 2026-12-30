// What winter does to the high line. NightExpressArt.cpp includes this once, at the end of its
// own namespace.
//
// The express crosses Snowcap Ridge at the highest point of its line. The builders cut the
// bedrock back until it gave each pier a seat, and the weather has had the rest. The wind comes
// from one quarter all winter, so snow lies deep on the far side. The sun only ever reaches one
// face, and what melts there freezes again on its way down. That holds for the whole ridge, and
// one pile of beds runs under every pier on it.
//
// The rock fills the box that has always stopped a fighter at the foot of a pier, where there
// was nothing to see before. Whatever lies outside that box stops nobody. So it is no higher
// than a step, or it leans on the rock and is no higher than a knee.
namespace Frost
{
using Reef::V;
using Reef::C;
using Reef::FPaint;
using Reef::FReefMesh;
using V2=FVector2D;
using FLand=TFunctionRef<double(double,double)>;
constexpr double Tau=UE_DOUBLE_TWO_PI;

// ---- Small tools.

static V Ray(double A){return V(cos(A),sin(A),0.);}
static V Lift(double Z){return V(0.,0.,Z);}
static double Ease(double Lo,double Hi,double X){return FMath::SmoothStep(Lo,Hi,X);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
// How far bearing A lies round from bearing B, the short way.
static double Apart(double A,double B){return FMath::Atan2(sin(A-B),cos(A-B));}
// Noise by index and never by sequence, so one detail more or less cannot move the others.
static double Chance(uint32 Seed,int K)
{
    uint32 H=(uint32(K)*0x9e3779b1u)^Seed;
    H^=H>>15;H*=0x85ebca6bu;
    H^=H>>13;H*=0xc2b2ae35u;
    H^=H>>16;
    return H/4294967296.;
}
static double Chance(uint32 Seed,int K,double Lo,double Hi){return FMath::Lerp(Lo,Hi,Chance(Seed,K));}
// Smooth noise along a line, from -1 to 1, with a new value at every whole X.
static double Roll(uint32 Seed,double X)
{
    const int K=FMath::FloorToInt32(X);
    const double T=X-K;
    return 2.*FMath::Lerp(Chance(Seed,K),Chance(Seed,K+1),T*T*(3.-2.*T))-1.;
}
// The same over a plane.
static double Field(uint32 Seed,double X,double Y)
{
    const int K=FMath::FloorToInt32(Y);
    const double T=Y-K;
    return FMath::Lerp(Roll(Seed+uint32(K)*2654435761u,X),Roll(Seed+uint32(K+1)*2654435761u,X),T*T*(3.-2.*T));
}

// Four pigments, from a damp cleft to a rubbed edge. Alpha is glow in M_Enamel. Rock and snow
// have none, and ice has just enough to look as if light went through it.
struct FHue
{
    C Dusk,Body,Lit,Worn;
    FHue(uint32 Shade,uint32 Mid,uint32 Sun,uint32 Edge,float Glow=0.f)
        :Dusk(Reef::Dye(Shade,0.f)),Body(Reef::Dye(Mid,.5f*Glow)),Lit(Reef::Dye(Sun,Glow)),Worn(Reef::Dye(Edge,Glow)){}
    C At(double T) const
    {
        if(T<.42)return Blend(Dusk,Body,T/.42);
        if(T<.76)return Blend(Body,Lit,(T-.42)/.34);
        return Blend(Lit,Worn,(T-.76)/.24);
    }
};
// Snow is lavender underneath and cream where the sun catches it, as on the pines here.
static const FHue Powder(0x8fa4d6,0xc6d5f0,0xe9f0fc,0xfffaf0);
static const FHue Clear(0x1f5f9f,0x4fa3dc,0xa3dff5,0xf2fcff,.045f);
// Plum schist is most of the ridge. Then slate, a thin pale quartzite, and a soft shale that
// lies so far back that it is always in shadow.
static const FHue Ores[]={
    FHue(0x2a1e38,0x5f4257,0x96717b,0xd6b7ae),FHue(0x202845,0x495a7e,0x8398b4,0xc6d8e3),
    FHue(0x56465f,0xa9929c,0xdac7c1,0xf7ecdf),FHue(0x1b152c,0x382a45,0x604c66,0x97829a)};

// ---- Skins. A welded surface that has not been lit yet.

struct FSkin
{
    TArray<V> Spots;
    TArray<FPaint> Coats;
    TArray<int> Veils,Welds,Faces;

    // Twin is an earlier knot in the same place that wears another coat. The two are lit as
    // one. A face is left out if its three corners have any bit of Veil in common.
    int Knot(const V& At,const FPaint& Coat,int Veil=0,int Twin=INDEX_NONE)
    {
        const int Id=Spots.Add(At),Root=Twin==INDEX_NONE?Id:Welds[Twin];
        Coats.Add(Coat);
        Veils.Add(Veil);
        Welds.Add(Root);
        return Id;
    }
    // The outside is (B-A)^(D-A), so rows climb while columns run from +X to +Y.
    void Tri(int A,int B,int D){Faces.Add(A);Faces.Add(B);Faces.Add(D);}
    // Folded along the shorter diagonal.
    void Quad(int A,int B,int D,int E)
    {
        const double Down=(Spots[A]-Spots[D]).SizeSquared(),Up=(Spots[B]-Spots[E]).SizeSquared();
        if(Down<=Up){Tri(A,B,D);Tri(A,D,E);}
        else{Tri(A,B,E);Tri(B,D,E);}
    }
    // Joins the rows of a grid whose first knot is From. Flip is for columns that run the
    // other way round.
    void Weave(int From,int Rows,int Cols,bool Ring,bool Flip=false)
    {
        for(int R=0;R+1<Rows;++R)for(int J=0;J<(Ring?Cols:Cols-1);++J)
        {
            const int A=From+R*Cols+J,B=From+R*Cols+(J+1)%Cols;
            if(Flip)Quad(B,A,A+Cols,B+Cols);
            else Quad(A,B,B+Cols,A+Cols);
        }
    }
    // One strip of a wall that goes all the way round, from a row of spots to the row above it.
    // It has knots of its own, so a colour ends where its bed does. Seam carries the welds on to
    // the next strip.
    template<class TInk>
    void Strip(TConstArrayView<V> Lower,TConstArrayView<V> Upper,TArray<int>& Seam,TInk Ink)
    {
        const int Count=Lower.Num(),From=Spots.Num();
        for(int R=0;R<Count;++R)Knot(Lower[R],Ink(R,false),0,Seam.IsEmpty()?INDEX_NONE:Seam[R]);
        for(int R=0;R<Count;++R)Knot(Upper[R],Ink(R,true));
        Weave(From,2,Count,true);
        Seam.Reset();
        for(int R=0;R<Count;++R)Seam.Add(From+Count+R);
    }
    // What lies this far below the ground is never drawn. Nothing above Top is asked about.
    void Bury(FLand Ground,double Below,double Top)
    {
        for(int K=0;K<Spots.Num();++K)
            if(Spots[K].Z<Top && Spots[K].Z<Ground(Spots[K].X,Spots[K].Y)-Below)Veils[K]|=8;
    }
    // Bends sharper than Crease, a cosine, keep a hard edge. Anything gentler shades as one
    // curve. A veiled face still counts for the light on its neighbours.
    void Lay(FReefMesh& M,double Crease) const
    {
        const int Count=Faces.Num()/3;
        TArray<V> Broad,Unit;
        TArray<int> First,Around;
        Broad.Reserve(Count);
        Unit.Reserve(Count);
        First.SetNumZeroed(Spots.Num()+1);
        for(int K=0;K<Count;++K)
        {
            const V A=Spots[Faces[3*K]];
            const V Normal=(Spots[Faces[3*K+1]]-A)^(Spots[Faces[3*K+2]]-A);
            Broad.Add(Normal);
            Unit.Add(Normal.SizeSquared()<.04?V::ZeroVector:Normal.GetSafeNormal());
            for(int J=0;J<3;++J)++First[Welds[Faces[3*K+J]]+1];
        }
        for(int K=1;K<First.Num();++K)First[K]+=First[K-1];
        TArray<int> Next=First;
        Around.SetNumZeroed(Faces.Num());
        for(int K=0;K<Faces.Num();++K)Around[Next[Welds[Faces[K]]]++]=K/3;
        TArray<TArray<int,TInlineAllocator<4>>> Twins;
        Twins.SetNum(Spots.Num());
        for(int K=0;K<Count;++K)
        {
            const int Ids[3]={Faces[3*K],Faces[3*K+1],Faces[3*K+2]};
            if(Unit[K].IsZero() || (Veils[Ids[0]]&Veils[Ids[1]]&Veils[Ids[2]])!=0)continue;
            int Corner[3]={};
            for(int J=0;J<3;++J)
            {
                const int Id=Ids[J],Root=Welds[Id];
                V Sum=V::ZeroVector;
                for(int F=First[Root];F<First[Root+1];++F)
                    if((Unit[Around[F]]|Unit[K])>=Crease)Sum+=Broad[Around[F]];
                const V Normal=Sum.GetSafeNormal(1.e-6,Unit[K]);
                int Found=INDEX_NONE;
                for(const int Twin:Twins[Id])if((M.N[Twin]|Normal)>.9995)Found=Twin;
                if(Found==INDEX_NONE)
                {
                    Found=M.P.Num();
                    M.Vertex(Spots[Id],Normal,Coats[Id]);
                    Twins[Id].Add(Found);
                }
                Corner[J]=Found;
            }
            M.Tri(Corner[0],Corner[2],Corner[1]);
        }
    }
};
// A grid stretched over a form.
template<class TAt,class TInk>
static void Loft(FReefMesh& M,int Rows,int Cols,bool Ring,bool Flip,double Crease,TAt At,TInk Ink)
{
    FSkin Skin;
    for(int R=0;R<Rows;++R)for(int J=0;J<Cols;++J)Skin.Knot(At(R,J),Ink(R,J));
    Skin.Weave(0,Rows,Cols,Ring,Flip);
    Skin.Lay(M,Crease);
}

// ---- What the weather leaves, wherever it leaves it.

// One icicle. It hangs plumb from whatever it hangs from, and its root is buried in that.
static void Icicle(FReefMesh& M,V Root,double Long,double Wide,uint32 Seed)
{
    static constexpr double Low[]={1.,.6,.22,0.},Girth[]={0.,.36,.74,1.},Tone[]={.94,.56,.34,.8};
    constexpr int Sides=5;
    const bool Stub=Long<24.;
    const V Sway=Ray(Tau*Chance(Seed,0))*(.05*Long);
    const double Turn=Tau*Chance(Seed,1);
    // A short one does without the ring below its middle.
    const auto Part=[&](int R){return Stub && R>0?R+1:R;};
    Loft(M,Stub?3:4,Sides,true,false,.55,
        [&](int R,int J)
        {
            const int K=Part(R);
            const double Fat=Wide*Girth[K]*Chance(Seed,10+K*Sides+J,.86,1.12);
            return Root+Sway*(Low[K]*Low[K])+Ray(Turn+Tau*J/Sides)*Fat+Lift(K==3?3.:-Low[K]*Long);
        },
        [&](int R,int J)
        {
            const int K=Part(R);
            return FPaint(Clear.At(Tone[K]+(J%2?.1:-.06)),K==3?.34f:.1f,.05f);
        });
}

// A shelf of snow along a run of ledge. Rim follows the edge of the rock and Back whatever
// stands behind it, both of them from +X towards +Y. The wind has rounded an open end. Any
// other butts against the rock beside it. Drip is how readily icicles hang from the lip.
static void Shelf(FReefMesh& M,TConstArrayView<V> Back,TConstArrayView<V> Rim,double Thick,double Over,bool OpenA,bool OpenB,double Drip,uint32 Seed)
{
    static constexpr double Out[]={0.,.62,1.,.92,.52,0.,0.},Up[]={0.,-.3,.06,.46,.82,1.,.84},Tone[]={.05,.2,.5,.72,.9,.84,.6};
    constexpr int Rows=UE_ARRAY_COUNT(Out);
    const int Count=Rim.Num();
    if(Count<2)return;
    // Every corner is cut once, because snow never keeps one.
    TArray<V,TInlineAllocator<48>> Edge,Heel;
    TArray<double,TInlineAllocator<48>> Mile;
    const auto Step=[&](V P,V Q)
    {
        const double Past=Edge.IsEmpty()?0.:Mile.Last()+(P-Edge.Last()).Size();
        Mile.Add(Past);
        Edge.Add(P);
        Heel.Add(Q);
    };
    Step(Rim[0],Back[0]);
    for(int J=0;J+1<Count;++J)for(double T:{.25,.75})
        Step(FMath::Lerp(Rim[J],Rim[J+1],T),FMath::Lerp(Back[J],Back[J+1],T));
    Step(Rim[Count-1],Back[Count-1]);
    const double Long=Mile.Last();
    if(Long<14.)return;
    const double Bow=FMath::Min(.46*Long,1.1*Over+7.);
    const int Cols=FMath::Clamp(FMath::RoundToInt32(Long/17.),4,20)+1;
    const auto Round=[](double In){return FMath::Sqrt(1.-FMath::Square(1.-FMath::Clamp(In,0.,1.)));};
    FSkin Skin;
    for(int R=0;R<Rows;++R)for(int J=0;J<Cols;++J)
    {
        // Columns crowd towards the ends, where there is a curve to draw.
        const double U=double(J)/(Cols-1),At=Long*FMath::Lerp(U,.5-.5*cos(.5*Tau*U),.75);
        int K=0;
        while(K+2<Mile.Num() && Mile[K+1]<At)++K;
        const double T=FMath::Clamp((At-Mile[K])/FMath::Max(.01,Mile[K+1]-Mile[K]),0.,1.);
        const V P=FMath::Lerp(Edge[K],Edge[K+1],T),Q=FMath::Lerp(Heel[K],Heel[K+1],T);
        const V Way=V(P.X-Q.X,P.Y-Q.Y,0.).GetSafeNormal();
        // An open end thins out to nothing. One that meets rock keeps its height, and only its lip
        // draws back.
        const double Full=Round(FMath::Min(OpenA?At:Bow,OpenB?Long-At:Bow)/Bow),Lump=Roll(Seed,At/38.);
        const double Fat=Thick*Full*(.86+.2*Lump),Far=Over*Round(FMath::Min(At,Long-At)/Bow)*(.8+.28*Roll(Seed+7u,At/27.));
        // The first row goes in under the ledge, far enough to close the joints there. The last is
        // tucked into whatever stands behind it.
        const V Spot=(R<5?P+Way*(R==0?-30.:Out[R]*Far):FMath::Lerp(P,Q,R==5?.36:1.)-Way*(R==5?0.:4.))+Lift(2.5*(Full-1.)-(R==0?2.5:0.)+Up[R]*Fat);
        Skin.Knot(Spot,FPaint(Powder.At(Tone[R]+.07*Lump),R<3?.8f:.9f));
    }
    Skin.Weave(0,Rows,Cols,false);
    // The rock that it meets may lie a little behind it, so that end has a face of its own.
    for(int R=1;R+1<Rows;++R)
    {
        const int Low=R*Cols,High=Low+Cols;
        if(!OpenA)Skin.Tri(0,Low,High);
        if(!OpenB)Skin.Tri(Cols-1,High+Cols-1,Low+Cols-1);
    }
    Skin.Lay(M,.25);
    for(int J=1;J+1<Cols;++J)
        if(Chance(Seed,70+J)<Drip)
            Icicle(M,Skin.Spots[Cols+J]+Lift(1.),Chance(Seed,100+J,9.,30.),Chance(Seed,130+J,1.5,2.9),Seed+uint32(J)*97u);
}

// A slab that has come off its bed, or the edge of a bed that has not. Size is half of it
// across and all of it above the ground. It follows the ground, so no end of it can float, and
// Slope is how far its top tilts away from that.
static void Shard(FReefMesh& M,FLand Ground,V2 Seat,V Size,double Yaw,V2 Slope,const FHue& Ore,bool Capped,uint32 Seed)
{
    static constexpr double Reach[]={1.1,1.,.97,.84,0.},Rise[]={-.85,.34,.74,1.,1.03},Tone[]={.2,.42,.7,.62},Gain[]={.14,.12,.17,.05};
    constexpr int Rows=UE_ARRAY_COUNT(Reach),Cols=7;
    TArray<V,TInlineAllocator<8>> Rings[Rows];
    for(int R=0;R<Rows;++R)for(int J=0;J<Cols;++J)
    {
        const double A=Tau*(J+Chance(Seed,J,-.3,.3))/Cols,Far=Reach[R]*Chance(Seed,10+J,.8,1.12);
        const V2 Flat(cos(A)*Far*Size.X,sin(A)*Far*Size.Y);
        const V2 P(Flat.X*cos(Yaw)-Flat.Y*sin(Yaw),Flat.X*sin(Yaw)+Flat.Y*cos(Yaw));
        const double Break=R==1 || R==2?Chance(Seed,20+R*Cols+J,-.09,.09):0.;
        const double Lean=R>0?(Slope|P):0.;
        Rings[R].Add(V(Seat.X+P.X,Seat.Y+P.Y,Ground(Seat.X+P.X,Seat.Y+P.Y)+Size.Z*(Rise[R]+Break)+Lean));
    }
    FSkin Skin;
    TArray<int> Seam;
    for(int R=0;R+1<Rows;++R)
        Skin.Strip(Rings[R],Rings[R+1],Seam,[&](int J,bool Upper)
        {
            if(R+2==Rows && Capped)return FPaint(Powder.At(Upper?.92:.74),.9f);
            return FPaint(Ore.At(Tone[R]+(Upper?Gain[R]:0.)+Chance(Seed,60+R*Cols+J,-.07,.07)),R==2?.86f:.9f);
        });
    Skin.Lay(M,.86);
}

// ---- Bedrock.

// One pile of beds, from the bottom, and then the same again. The soft ones are thin and lie
// back, which leaves a ledge on the hard bed below and a line of snow on that.
struct FBed
{
    double Thick,Out;       // and how far it stands out of the face
    int Ore;
};
static constexpr FBed Pile[]={
    {64,5,0},{17,-9,3},{46,2,0},{24,-3,2},{80,7,1},{14,-10,3},{38,3,0},{54,6,0},
    {20,-8,3},{34,1,1},{70,6,0},{16,-10,3},{44,4,1},{12,-4,2},{58,5,0}};
constexpr int Beds=UE_ARRAY_COUNT(Pile);
// How much the beds climb for every cm of the island's own X and Y. Neither they nor the pile
// are counted from a pier, so a band that goes into the ground at one comes up at the next.
constexpr double DipX=.13,DipY=-.075;
// Half of the rock on its plan. It stays Shy of the box that stops people, 84 by 102, and its
// boldest beds make up for that.
constexpr double PlanX=78.,PlanY=96.,Shy=6.;

// Six ways for a pier to stand. They follow one another along the line, tall and low by turns,
// and no two of the same kind can be seen side by side. The tallest is the one at the station.
struct FForm
{
    double Rise;            // how far the rock stands out of the ground
    double Shoulder,Broad;  // degrees from the ice round to the middle of the highest terrace, and from there to either end of it
    double Step,Drop;       // how much lower the second terrace is, and the third
    int Cut;                // on which side of the ice the builders split the rock off square
    double Ice;             // half the width of the frozen fall, or 0 where there is none
    int Flutes;             // and how many ribs it has
};
static constexpr FForm Forms[]={
    {470,-14,68,96,205,1,42,5},{385,-52,72,118,176,-1,27,3},{240,38,84,56,92,1,0,0},
    {545,12,62,148,275,-1,50,6},{305,30,78,64,130,-1,35,4},{342,46,66,74,188,1,31,4}};
constexpr int Kinds=UE_ARRAY_COUNT(Forms);

// One side of the rock, counted from +X towards +Y.
struct FFace
{
    V Out,Along;
    double Stand,Half;      // from the shaft to the plan of the rock, and half the length of that side
};
// One pier and the ground that it stands on, for everything that has to agree about them.
struct FSite
{
    const FWinter& Winter;
    const FForm& Form;
    FLand Ground;
    uint32 Seed;
    int Sunny=0,Cut=0;      // the side with the ice, and the one that was split off
    double Low=1.e9,High=-1.e9,Mid=0.;  // the ground about the box
    double Rise=0.,Crown=0.;
    double IceMid=0.;       // the middle of the ice along its side
    V2 Dip=V2::ZeroVector;
    TArray<double> Floors;  // of every bed, in the frame of the pier

    FSite(const FWinter& Weather,double Neck,FLand Land)
        :Winter(Weather),Form(Forms[FMath::Abs(Weather.Pier)%Kinds]),Ground(Land),Seed(uint32(Weather.Pier)*7919u+0x5c0a1u)
    {
        for(int J=0;J<9;++J)
        {
            const double Z=Ground((J%3-1)*(PlanX+Shy),(J/3-1)*(PlanY+Shy));
            Low=FMath::Min(Low,Z);
            High=FMath::Max(High,Z);
        }
        Mid=.5*(Low+High);
        // Most of a pier is shaft, however short it is.
        Rise=FMath::Min(Form.Rise*Chance(Seed,900,.9,1.1)*FMath::Lerp(.7,1.,Winter.Cold),.36*(Neck-High));
        Crown=Mid+Rise;

        Sunny=(FMath::RoundToInt32(Winter.Noon/(.25*Tau))%4+4)%4;
        Cut=(Sunny+(Form.Cut>0?1:3))%4;
        // The ice keeps to the end of its side that the drift does not reach.
        const FFace Sun=Face(Sunny);
        const double Lee=Sun.Along|Ray(Winter.Gale);
        IceMid=(Lee>0.?-1.:1.)*Sun.Half*Chance(Seed,901,.04,.22);

        const double X=cos(Winter.Yaw),Y=sin(Winter.Yaw);
        Dip=V2(DipX*X+DipY*Y,DipY*X-DipX*Y);
        double Whole=0.;
        for(const FBed& Bed:Pile)Whole+=Bed.Thick;
        double Start=FMath::Fmod(DipX*Winter.Place.X+DipY*Winter.Place.Y-Winter.Place.Z-(Low-60.),Whole);
        if(Start>0.)Start-=Whole;
        Floors.Add(Start+Low-60.);
        while(Floors.Last()<Crown+200.)
        {
            const double Next=Floors.Last()+Pile[(Floors.Num()-1)%Beds].Thick;
            Floors.Add(Next);
        }
    }
    FFace Face(int Side) const
    {
        const bool Long=Side%2==0;
        return {Ray(.25*Tau*Side),Ray(.25*Tau*(Side+1)),Long?PlanX:PlanY,Long?PlanY:PlanX};
    }
    // The hard bed whose top comes nearest to one height, at one place on the plan. For a ledge
    // there has to be a soft one on top of it.
    int Hard(double Z,V2 P,bool Ledge) const
    {
        int Best=0;
        double Least=1.e9;
        for(int K=0;K+1<Floors.Num();++K)
        {
            const double Miss=FMath::Abs(Floors[K+1]+(Dip|P)-Z);
            if(Pile[K%Beds].Out<=0. || (Ledge && Pile[(K+1)%Beds].Out>=0.) || Miss>=Least)continue;
            Least=Miss;
            Best=K;
        }
        return Best;
    }
    // Rock beside the ice is dark and shines, because melt water runs over it all day.
    double Wet(const V& P) const
    {
        if(Form.Ice<=0.)return 0.;
        const FFace Sun=Face(Sunny);
        return Ease(Sun.Stand-34.,Sun.Stand-12.,P|Sun.Out)*(1.-Ease(Form.Ice+4.,Form.Ice+42.,FMath::Abs((P|Sun.Along)-IceMid)));
    }
};

// One upright on the plan of the rock: an edge of a block, or an open joint between two.
struct FPost
{
    V2 At=V2::ZeroVector,Out=V2::ZeroVector;
    int Block=INDEX_NONE;       // or none in a joint
    int Prior=0,After=0;        // for a joint, the blocks on either side
    int Side=0;                 // as in Face, or 4 on a broken corner
    double Hand=0.;             // -1 on the near edge of a block and 1 on the far one
    double Give=1.;             // how bold the relief is. The sides nearest to the shaft have little
    double Room=0.;             // how far back a brow may lie before the seat of the shaft shows
    int Last=0;                 // the bed that it ends with
    double Shift=0.,Land=0.;    // how far the beds are lifted here, and the ground
};
// What the rest of the work has to know about the rock.
struct FSeat
{
    double Low=0.,High=0.;      // its lowest terrace and its highest
    double Eave=0.;             // the edge that the ice comes over
};

// Half of a drill hole, on a face that was split along it. It is flat, and only lit as if it
// were round.
static void Groove(FReefMesh& M,V Foot,double Tall,const FFace& Face)
{
    const int K=M.P.Num();
    for(int R=0;R<2;++R)for(int N=-1;N<2;++N)
        M.Vertex(Foot+Face.Along*(N*(R?3.4:2.7))+Lift(R*Tall),(Face.Out*.6-Face.Along*N).GetSafeNormal(),FPaint(Ores[0].At(N==0?.06:N<0?.6:.88),.9f));
    for(int N=0;N<2;++N)
    {
        M.Tri(K+N,K+N+4,K+N+1);
        M.Tri(K+N,K+N+3,K+N+4);
    }
}

// The rock. Its plan is the box with the corners broken off, and upright joints divide that
// into blocks. Every block ends on top of a hard bed, so its beds make terraces round the
// shaft, and the snow lies on those.
static FSeat Crag(FReefMesh& M,const FSite& Site)
{
    const uint32 Seed=Site.Seed;
    const FForm& Form=Site.Form;
    TArray<FPost,TInlineAllocator<40>> Posts;
    TArray<int,TInlineAllocator<16>> West,East,Tops;    // the two edges of every block, and its last bed
    int Blocks=0;
    double Nip[4];
    for(int J=0;J<4;++J)Nip[J]=Chance(Seed,J,18.,38.);
    const V2 Corners[]={
        V2(PlanX,Nip[3]-PlanY),V2(PlanX,PlanY-Nip[0]),V2(PlanX-Nip[0],PlanY),V2(Nip[1]-PlanX,PlanY),
        V2(-PlanX,PlanY-Nip[1]),V2(-PlanX,Nip[2]-PlanY),V2(Nip[2]-PlanX,-PlanY),V2(PlanX-Nip[3],-PlanY)};
    for(int E=0;E<8;++E)
    {
        const V2 From=Corners[E],Run=Corners[(E+1)%8]-From;
        const double Long=Run.Size();
        const int Count=E%2>0 || (E%4==2 && Chance(Seed,8+E)<.5)?1:2;
        double Past=0.;
        for(int J=0;J<Count;++J)
        {
            const double To=J+1<Count?.5+Chance(Seed,20+E,-.14,.14):1.;
            const bool Open=Chance(Seed,30+E*2+J)<.5;
            for(int K=0;K<(Open?3:2);++K)
            {
                if(K==0)West.Add(Posts.Num());
                if(K==1)East.Add(Posts.Num());
                FPost& Post=Posts.AddDefaulted_GetRef();
                Post.At=From+Run*(K==0?Past+3./Long:K==1?To-3./Long:To);
                Post.Out=V2(Run.Y,-Run.X)/Long;
                Post.Block=K<2?Blocks:INDEX_NONE;
                Post.Prior=Blocks;
                Post.Side=E%2?4:E/2;
                Post.Hand=K==0?-1.:K==1?1.:0.;
                Post.Give=E%2?1.15:E%4?.85:.55;
                // The seat is 65 out, see Seating, and a lip lies up to 7.2 behind its brow.
                Post.Room=(Post.At|Post.Out)-66.-7.2*FMath::Min(1.,Post.Give);
            }
            ++Blocks;
            Past=To;
        }
    }
    const double Highest=.25*Tau*Site.Sunny+FMath::DegreesToRadians(Form.Shoulder);
    for(int B=0;B<Blocks;++B)
    {
        const V2 Middle=(Posts[West[B]].At+Posts[East[B]].At)*.5;
        const double Off=FMath::RadiansToDegrees(FMath::Abs(Apart(FMath::Atan2(Middle.Y,Middle.X),Highest)));
        const double Down=Off<Form.Broad?0.:Off<Form.Broad+52.?Form.Step:Form.Drop;
        Tops.Add(Site.Hard(FMath::Max(Site.Crown-Down+Chance(Seed,200+B,-9.,9.),Site.High+58.),Middle,false));
    }
    int Peak=0;
    for(FPost& Post:Posts)
    {
        Post.After=(Post.Prior+1)%Blocks;
        Post.Last=Post.Block==INDEX_NONE?FMath::Min(Tops[Post.Prior],Tops[Post.After]):Tops[Post.Block];
        Post.Shift=Site.Dip|Post.At;
        const V2 Toe=Post.At+Post.Out*12.;
        Post.Land=Site.Ground(Toe.X,Toe.Y);
        Peak=FMath::Max(Peak,Post.Last);
    }
    // The rock steps back twice on its way up. Those two ledges are the widest.
    const int Waist[]={Site.Hard(Site.Mid+.34*Site.Rise,V2::ZeroVector,true)+1,Site.Hard(Site.Mid+.68*Site.Rise,V2::ZeroVector,true)+1};

    // How far one bed stands off the plan at one post. A joint lies behind the lower of its two
    // blocks, and the face that was split off is flat.
    const auto Stand=[&](int Block,int K,double Hand)
    {
        const int Key=400+Block*71;
        return Pile[K%Beds].Out+Chance(Seed,Key,-5.,4.)+Chance(Seed,Key+1+K,-3.5,3.5)+Hand*Chance(Seed,Key+70,-4.,4.);
    };
    const auto Set=[&](const FPost& Post,int K)
    {
        const bool Joint=Post.Block==INDEX_NONE;
        if(Post.Side==Site.Cut)return Joint?-5.:-1.;
        double Off=Joint?FMath::Min(Stand(Post.Prior,K,1.),Stand(Post.After,K,-1.))-Chance(Seed,300+Post.Prior,9.,19.):Stand(Post.Block,K,Post.Hand);
        for(const int From:Waist)if(K>=From)Off-=Post.Give>.6?7.:3.;
        return FMath::Clamp(Post.Give*Off,-Post.Room,9.);
    };
    // How much of a bed is rounded off at its brow, and how far out its lip is after that.
    const auto Soft=[](int K){return FMath::Min(9.,.2*Pile[K%Beds].Thick);};
    const auto Lip=[&](const FPost& Post,int K){return Set(Post,K)-(Post.Side==Site.Cut?0.:.8*FMath::Min(1.,Post.Give)*Soft(K));};
    // Everything spreads a little where it goes into the ground.
    const auto Place=[&](const FPost& Post,double Off,double Z)
    {
        const double Low=FMath::Square(1.-FMath::Clamp((Z-Post.Land)/110.,0.,1.));
        const V2 P=Post.At+Post.Out*(Off+(Post.Side==Site.Cut?5.:10.)*Low);
        return V(P.X,P.Y,Z);
    };

    // Rows go up bed by bed: its foot, perhaps a seam, the brow and a rubbed lip. A soft bed has
    // no brow. A block that has ended stays as it is while its neighbours go on.
    enum ERow{OnFoot,OnSeam,OnBrow,OnLip};
    const int Count=Posts.Num();
    const auto Ink=[&](int R,int K,int Kind,bool Upper,const V& P)
    {
        const FPost& Post=Posts[R];
        const bool Joint=Post.Block==INDEX_NONE,Cut=Post.Side==Site.Cut;
        // From the lip of this bed in to the foot of the next, or less than nothing under an
        // overhang. The last one has a whole terrace on top.
        const double Ledge=Cut?0.:K==Post.Last?20.:Lip(Post,K)-Set(Post,K+1)+2.5;
        const double Luck=Chance(Seed,1500+(Joint?40+Post.Prior:Post.Block)*53+K,-.08,.08);
        if(Kind==OnLip && Ledge>1.5)return FPaint(Powder.At((Upper?.46:.8)+Luck),.9f);
        double Tone=Cut?(Upper?.55:.45):Kind==OnBrow?(Upper?.86:.66):Kind==OnLip?.16:Upper?.5:.34;
        Tone=(Tone+Luck-(Joint?.22:0.))*(.7+.3*Ease(-10.,120.,P.Z-Post.Land));
        const double Damp=Site.Wet(P);
        const C Stone=Ores[Pile[K%Beds].Ore].At(Tone-.1*Damp);
        // A little of what lies on a ledge has caught on its edge.
        const double Dust=Kind==OnBrow && Upper && Ledge>1.5?.45+2.*Luck:0.;
        return FPaint(Blend(Stone,Powder.At(.78),Dust),float(FMath::Lerp(.9,.42,Damp)));
    };
    FSkin Skin;
    TArray<V> Lower,Upper,Crest;
    TArray<int> Seam;
    Crest.SetNumZeroed(Count);
    int Under=INDEX_NONE,Below=0;       // the kind of the last row, and its bed
    const auto Climb=[&](int K,int Kind)
    {
        const double Thick=Pile[K%Beds].Thick;
        Upper.Reset();
        for(int R=0;R<Count;++R)
        {
            const FPost& Post=Posts[R];
            if(K>Post.Last)
            {
                Upper.Add(Crest[R]);
                continue;
            }
            const int Key=2600+K*40+(Post.Block==INDEX_NONE?Post.Prior+20:Post.Block);
            const double Rise=Kind==OnFoot?0.:Kind==OnSeam?Thick*Chance(Seed,Key,.4,.62):Kind==OnBrow?Thick-Soft(K):Thick;
            const double In=Post.Side==Site.Cut?0.:Kind==OnFoot?2.5:Kind==OnSeam?Chance(Seed,Key+3000,0.,2.5+2.5*Post.Give):0.;
            const V Spot=Place(Post,(Kind==OnLip?Lip(Post,K):Set(Post,K))-In,Site.Floors[K]+Post.Shift+Rise);
            Upper.Add(Spot);
            if(Kind==OnLip)Crest[R]=Spot;
        }
        if(Under!=INDEX_NONE)
            Skin.Strip(Lower,Upper,Seam,[&](int R,bool Top){return Ink(R,Below,Under,Top,Top?Upper[R]:Lower[R]);});
        Swap(Lower,Upper);
        Under=Kind;
        Below=K;
    };
    for(int K=0;K<=Peak;++K)
    {
        // All of it is under the ground.
        if(Site.Floors[K+1]+40.<Site.Low)continue;
        Climb(K,OnFoot);
        if(Pile[K%Beds].Thick>56.)Climb(K,OnSeam);
        if(Pile[K%Beds].Out>0.)Climb(K,OnBrow);
        Climb(K,OnLip);
    }

    // The terraces go in as far as the shaft. Where one of them ends, the beds of the next show
    // in the side of its last block.
    const auto Inner=[&](int R,double Out)
    {
        const V2 P=Posts[R].At.GetSafeNormal()*Out;
        return V(P.X,P.Y,Crest[R].Z+1.5);
    };
    for(int R=0;R<Count;++R)
    {
        const int Next=(R+1)%Count;
        const double Drop=Crest[R].Z-Crest[Next].Z;
        if(Posts[R].Last==Posts[Next].Last)
        {
            const FPaint Rim(Powder.At(.74),.9f),Shade(Powder.At(.5),.9f);
            const int A=Skin.Knot(Crest[R],Rim),B=Skin.Knot(Crest[Next],Rim),D=Skin.Knot(Inner(Next,48.),Shade),E=Skin.Knot(Inner(R,48.),Shade);
            Skin.Quad(A,B,D,E);
            continue;
        }
        const int Head=Drop>0.?R:Next,Foot=Drop>0.?Next:R;
        double Was=0.;
        for(int K=Posts[Head].Last;K>Posts[Foot].Last;--K)
        {
            const double Floor=Site.Floors[K]+Posts[Head].Shift;
            const double Now=K-1>Posts[Foot].Last?FMath::Clamp((Crest[Head].Z-Floor)/FMath::Max(1.,FMath::Abs(Drop)),Was,1.):1.;
            const FHue& Ore=Ores[Pile[K%Beds].Ore];
            const FPaint Light(Ore.At(.5+Chance(Seed,3900+R*40+K,-.07,.07)),.9f),Dark(Ore.At(.36),.9f);
            const int A=Skin.Knot(FMath::Lerp(Crest[Head],Crest[Foot],Was),Light),B=Skin.Knot(FMath::Lerp(Crest[Head],Crest[Foot],Now),Dark);
            const int D=Skin.Knot(FMath::Lerp(Inner(Head,48.),Inner(Foot,48.),Now),Dark),E=Skin.Knot(FMath::Lerp(Inner(Head,48.),Inner(Foot,48.),Was),Light);
            if(Drop>0.)Skin.Quad(A,B,D,E);
            else Skin.Quad(B,A,E,D);
            Was=Now;
        }
    }
    Skin.Bury(Site.Ground,9.,Site.High+20.);
    Skin.Lay(M,.8);

    // The holes that the rock was split along. They stop short of the ground, where it spreads.
    const FFace Split=Site.Face(Site.Cut);
    for(int B=0;B<Blocks;++B)
    {
        const FPost& A=Posts[West[B]];
        const FPost& D=Posts[East[B]];
        if(A.Side!=Site.Cut)continue;
        const int Holes=FMath::FloorToInt32((D.At-A.At).Size()/25.);
        for(int J=0;J<Holes;++J)
        {
            const double T=(J+.5)/Holes,Top=FMath::Lerp(Crest[West[B]].Z,Crest[East[B]].Z,T)-9.;
            const double Foot=FMath::Max(Top-(Top-A.Land)*Chance(Seed,2400+B*16+J,.45,1.),A.Land+112.);
            const V2 P=FMath::Lerp(A.At,D.At,T);
            // That face lies 1 behind the plan, and the mark a hair in front of it.
            if(Top-Foot>36.)Groove(M,V(P.X,P.Y,Foot)-Split.Out*.4,Top-Foot,Split);
        }
    }

    // One shelf to a terrace. It hangs over the edge above a lower one, and leans on the side of
    // a higher one.
    const double Cold=Site.Winter.Cold;
    const auto Lee=[&](const V& P){return Ray(Site.Winter.Gale)|P.GetSafeNormal2D();};
    const auto Step=[&](int B){return Crest[West[(B+1)%Blocks]].Z-Crest[East[(B+Blocks)%Blocks]].Z;};
    int Start=0;
    for(int B=0;B<Blocks;++B)if(FMath::Abs(Step(B))>14.)Start=(B+1)%Blocks;
    for(int Done=0;Done<Blocks;)
    {
        TArray<V,TInlineAllocator<32>> Rim,Back;
        const int First=(Start+Done)%Blocks;
        int Final=First;
        for(bool More=true;More;)
        {
            Final=(Start+Done)%Blocks;
            for(const int R:{West[Final],East[Final]})
            {
                Rim.Add(Crest[R]);
                Back.Add(Inner(R,57.));
            }
            ++Done;
            More=Done<Blocks && FMath::Abs(Step(Final))<=14.;
        }
        const bool OpenA=Step(First-1)>-14.,OpenB=Step(Final)<14.;
        if(!OpenA)
        {
            const V Off=(Rim[0]-Rim[1]).GetSafeNormal()*9.,P=Rim[0]+Off,Q=Back[0]+Off;
            Rim.Insert(P,0);
            Back.Insert(Q,0);
        }
        if(!OpenB)
        {
            const V Off=(Rim.Last()-Rim.Last(1)).GetSafeNormal()*9.,P=Rim.Last()+Off,Q=Back.Last()+Off;
            Rim.Add(P);
            Back.Add(Q);
        }
        const V Middle=Rim[Rim.Num()/2];
        const uint32 Luck=Seed+uint32(First)*271u+17u;
        Shelf(M,Back,Rim,Cold*(20.+4.*Lee(Middle)+Chance(Luck,900,-3.,4.)),Cold*(14.+5.*Lee(Middle)+Chance(Luck,901,-2.,3.)),OpenA,OpenB,.1+.4*Site.Wet(Middle),Luck);
    }
    // And one on most of the blocks that go on past a wide ledge, but none where the ice is. On
    // low rock both of those can be the same.
    for(int W=0;W<(Waist[0]==Waist[1]?1:2);++W)for(int B=0;B<Blocks;++B)
    {
        const int K=Waist[W]-1;
        const FPost* Pair[]={&Posts[West[B]],&Posts[East[B]]};
        if(K<0 || Pair[0]->Side==Site.Cut || Pair[0]->Last<=K || Chance(Seed,2000+W*20+B)>.66)continue;
        V Rim[2],Back[2];
        double Room=1.e9,Ledge=1.e9;
        for(int J=0;J<2;++J)
        {
            const double Z=Site.Floors[K+1]+Pair[J]->Shift,Brink=Lip(*Pair[J],K),Wall=Set(*Pair[J],K+1)-2.5;
            Rim[J]=Place(*Pair[J],Brink,Z);
            Back[J]=Place(*Pair[J],Wall,Z);
            Room=FMath::Min(Room,Z-Pair[J]->Land);
            Ledge=FMath::Min(Ledge,Brink-Wall);
        }
        const V Middle=(Rim[0]+Rim[1])*.5;
        if(Room<46. || Ledge<3. || Site.Wet(Middle)>.5)continue;
        const uint32 Luck=Seed+uint32(W*40+B)*617u+31u;
        Shelf(M,Back,Rim,Cold*(13.+3.*Lee(Middle)+Chance(Luck,900,-2.,4.)),Cold*(9.+3.*Lee(Middle)+Chance(Luck,901,-1.,4.)),true,true,.08,Luck);
    }

    FSeat Seat;
    Seat.Low=1.e9;
    Seat.High=-1.e9;
    double Eave=1.e9;
    const FFace Sun=Site.Face(Site.Sunny);
    for(int R=0;R<Count;++R)
    {
        Seat.Low=FMath::Min(Seat.Low,Crest[R].Z);
        Seat.High=FMath::Max(Seat.High,Crest[R].Z);
        if(Posts[R].Side==Site.Sunny && FMath::Abs((Crest[R]|Sun.Along)-Site.IceMid)<Form.Ice+12.)Eave=FMath::Min(Eave,Crest[R].Z);
    }
    Seat.Eave=Eave<1.e8?Eave:Seat.Low;
    return Seat;
}

// ---- The shaft.

// It tapers from its footing to the collar and has eight sides, with an edge at 0. This is how
// far out its face is at one height and bearing. See Pylon.
static double Shaft(double Z,double A,double Neck)
{
    constexpr double Side=Tau/8.;
    const double Off=A-Side*FMath::FloorToInt32(A/Side);
    return FMath::Lerp(60.,46.,FMath::Clamp((Z-72.)/(Neck-112.),0.,1.))*cos(.5*Side)/cos(Off-.5*Side);
}
// The seat that it stands in. Courses of cream stone go down behind the lowest terrace, and a
// brass ring closes the top, as on the footing that is buried under all this.
static void Seating(FReefMesh& M,const FSeat& Seat,double Neck)
{
    const V Axis=V::UpVector,Zero=V::ZeroVector;
    const double Low=Seat.Low-20.,Top=Seat.High+34.;
    const int Courses=FMath::Max(1,FMath::RoundToInt32((Top-Low)/44.));
    for(int J=0;J<Courses;++J)
    {
        const double A=FMath::Lerp(Low,Top,double(J)/Courses),B=FMath::Lerp(Low,Top,(J+1.)/Courses);
        const FPaint& Coat=J%2?Brasswork::Ivory:Brasswork::Cream;
        Brasswork::Spin(M,Zero,Axis,{{A,62.6,Coat},{A+2.2,65.,Coat},{B-2.2,65.,Coat},{B,62.6,Coat}},8);
    }
    Brasswork::Spin(M,Zero,Axis,{{Top-.4,62.6,Brasswork::Brass},{Top-.4,64.4,Brasswork::Brass},{Top+5.,64.4,Brasswork::Brass},
        {Top+10.,Shaft(Top+10.,0.,Neck)-1.5,Brasswork::Gilt}},8);
}
// What the wind has plastered on it. This is thickest where the wind strikes and torn off above.
static void Rime(FReefMesh& M,const FSite& Site,double From,double Neck)
{
    static constexpr double Share[]={0.,.04,.26,.52,.8,1.};
    constexpr int Rows=UE_ARRAY_COUNT(Share),Cols=7;
    const uint32 Seed=Site.Seed+941u;
    const double Tall=FMath::Min(Site.Winter.Cold*Chance(Seed,0,170.,430.),.5*(Neck-From));
    Loft(M,Rows,Cols,false,false,.3,
        [&](int R,int J)
        {
            const double U=2.*J/(Cols-1.)-1.,A=Site.Winter.Gale+.5*Tau+1.05*U,T=Share[R];
            const double Z=From+T*Tall*(1.-.6*U*U)*Chance(Seed,10+J,.7,1.1);
            // Every edge of it ends inside the shaft. In between it has to clear the corners.
            const bool Hem=J==0 || J+1==Cols || R==0 || R+1==Rows;
            const double Fat=Hem?-3.:4.6+4.8*(1.-U*U)*(1.-.6*T)*Chance(Seed,20+R*Cols+J,.6,1.25);
            return Ray(A)*(Shaft(Z,A,Neck)+Fat)+Lift(Z);
        },
        [&](int R,int J){return FPaint(Powder.At(.62+.05*R+Chance(Seed,80+R*Cols+J,-.1,.1)),.82f);});
}
// The crosshead drips at both of its ends, just outside the lantern that hangs there. The plate
// on top of it is 235 to a side and the red beam that lies on that is 223, so snow has blown in
// on what is left.
static void Eaves(FReefMesh& M,double Top,double Cold,uint32 Seed)
{
    for(int S=0;S<2;++S)
    {
        const double Hand=S?1.:-1.;
        for(int J=0;J<5;++J)
        {
            const int Key=960+S*50+J*6;
            if(Chance(Seed,Key)>.84*Cold)continue;
            const V Root(9.4*(J-2)+Chance(Seed,Key+1,-2.4,2.4),Hand*Chance(Seed,Key+2,223.,230.),Top-40.);
            Icicle(M,Root,Chance(Seed,Key+3,16.,58.)*(1.-.16*FMath::Abs(J-2)),Chance(Seed,Key+4,1.9,3.5),Seed+uint32(Key)*13u);
        }
        const uint32 Luck=Seed+uint32(S)*409u+77u;
        const double From=Hand*Chance(Luck,902,34.,66.),To=-Hand*Chance(Luck,903,34.,66.);
        const V Rim[]={V(From,Hand*232.4,Top),V(To,Hand*232.4,Top)},Back[]={V(From,Hand*221.,Top),V(To,Hand*221.,Top)};
        Shelf(M,Back,Rim,Cold*Chance(Luck,900,9.,14.),Cold*Chance(Luck,901,3.5,6.5),true,true,.12*Cold,Luck);
    }
}

// ---- Runoff.

// Frozen runnels start narrow at the ledge. They fan out around rough
// blocks and collect on different parts of each successive shelf.
static void Curtain(FReefMesh& M,const FSite& Site,double Half,double Top,double Hem,double Proud,double Above,double Under,uint32 Seed)
{
    static constexpr double Rise[]={.026,0.,.041,.095,.26,.47,.69,.81,.91,.972,1.045};
    static constexpr double Belly[]={0.,.88,1.,1.,.56,.42,.29,.44,.59,.68,0.};
    constexpr int Rows=UE_ARRAY_COUNT(Rise);
    const int Count=Site.Form.Flutes,Cols=Count*4+1;
    const FFace Face=Site.Face(Site.Sunny);
    const double Curl=Chance(Seed,502,-.16,.16),Phase=Chance(Seed,509,0.,Tau);
    // Adjacent tiers share the path of one vein down the rock. The narrow
    // white thread inside that vein fades in and out with pockets of air.
    auto X=[&](int J)
    {
        const double U=J/(2.*Count)-1.;
        return U+.085*(1.-U*U)*Roll(Seed+9,J*.26);
    };
    auto Path=[&](double Z)
    {
        return Site.IceMid+Site.Form.Ice*(.102*sin((Z-Site.Mid)*.032+Phase*.18)+.083*Roll(Site.Seed+219u,.015*Z));
    };
    auto Ridge=[&](int R,int J)
    {
        const double Q=J*.25+.14*Roll(Seed+26u,2.8*Rise[R])+.177*Roll(Seed+15u,J*.18);
        const double Beam=.5-.5*cos(Q*Tau);
        return Beam*Beam*Chance(Seed,150+J,.55,1.);
    };
    auto At=[&](int R,int J)
    {
        const double U=X(J),Y=Rise[R],Middle=1.-U*U;
        const double Fray=FMath::Min(39.,(Top-Hem)*.42);
        const double Low=Hem+Fray*(.55+.41*Roll(Seed+59u,.35*J)+.23*U-.37*Ridge(1,J));
        const double Z=FMath::Lerp(Low,Top,Y);
        const double Shoulder=.78+.22*(1.-Y)+.09*sin(5.*Y+Phase)+.08*Curl;
        const double Aside=Path(Z)+Half*(U*Shoulder+Curl*sin(Y*3.));
        const double Hidden=-34.-FMath::Max(0.,FMath::Abs(Aside)-(Face.Half-38.));
        const double Ripple=5.7*Ridge(R,J)+2.9*Field(Seed+26u,J*.25,Y*5.);
        const double Far=R==0 || R+1==Rows?Hidden:
            FMath::Lerp(Hidden,4.+Proud*(.69+.31*Middle)+Ripple+8.5*Belly[R],Ease(.015,.34,Middle));
        return Face.Out*(Face.Stand+Far-FMath::Lerp(Under,Above,Ease(.05,.82,Y)))+Face.Along*Aside+Lift(Z);
    };
    Loft(M,Rows,Cols,false,false,.29,At,[&](int R,int J)
    {
        const double U=X(J),Y=Rise[R],Rib=Ridge(R,J);
        const double Air=Field(Seed+441u,.31*J,5.7*Y);
        const double Thin=Ease(.64,1.,FMath::Abs(U));
        const double Value=.35+.24*Rib+.18*Air+.07*sin(Y*14.+Phase+U)+.16*Belly[R]+.17*Thin;
        const double Cloud=Ease(.51,1.,Belly[R]+.31*Air);
        const C Glaze=Blend(Clear.At(Value),Powder.At(.84+.1*Rib),.59*Cloud);
        return FPaint(Glaze,float(.08+.22*Cloud+.12*Thin),.055f);
    });
    // Uneven lengths keep open slots where the darker stone shows through.
    for(int J=1;J+1<Cols;J+=2)
    {
        if(Chance(Seed,71+J)<.19)continue;
        const V Root=At(2,J)-Face.Out*1.9+Lift(.6);
        const double Long=FMath::Min(Chance(Seed,102+J,12.,53.),Root.Z-Site.Ground(Root.X,Root.Y)-2.);
        if(Long>9.)Icicle(M,Root,Long,Chance(Seed,209+J,1.5,3.2),Seed+uint32(J)*131u);
    }
}
// Where it comes to the ground it has gone on spreading, one thin skin over another.
static void Spill(FReefMesh& M,const FSite& Site,double Reach)
{
    static constexpr double Out[]={1.,.84,.56,.3,0.},Up[]={-6.,3.5,9.,19.,31.},Tone[]={.92,.62,.3,.5,.72};
    constexpr int Rows=UE_ARRAY_COUNT(Out),Cols=11;
    const FFace Face=Site.Face(Site.Sunny);
    const uint32 Seed=Site.Seed+733u;
    Loft(M,Rows,Cols,false,false,.4,
        [&](int R,int J)
        {
            const double A=(double(J)/(Cols-1)-.5)*.54*Tau,Far=Reach*Out[R]*FMath::Lerp(1.,Chance(Seed,J,.7,1.22),Out[R]);
            const V P=Face.Out*(Face.Stand-4.+cos(A)*Far)+Face.Along*(Site.IceMid+1.3*sin(A)*Far);
            return V(P.X,P.Y,Site.Ground(P.X,P.Y)+Up[R]);
        },
        [&](int R,int J){return FPaint(Clear.At(Tone[R]+Chance(Seed,20+R*Cols+J,-.1,.1)),R==0?.4f:.12f,.06f);});
}
// All of the ice, from under the snow on top to the ground. It steps back with the rock on its
// way up. Every hem hangs clear of the curtain below, which starts behind its fringe.
static void Fall(FReefMesh& M,const FSite& Site,double Eave)
{
    const FFace Face=Site.Face(Site.Sunny);
    double Land=1.e9;
    for(int J=-1;J<2;++J)
    {
        const V Foot=Face.Out*(Face.Stand+14.)+Face.Along*(Site.IceMid+J*Site.Form.Ice);
        Land=FMath::Min(Land,Site.Ground(Foot.X,Foot.Y));
    }
    // Where this side is uphill there may be next to no rock for it to run down.
    if(Eave-Land<120.)return;
    const int Tiers=Eave-Land>350.?3:2;
    // The rock has less room to step back on the two sides that are nearer to the shaft.
    const double Step=(Site.Sunny%2?10.:5.)/(Tiers-1);
    double Top=Eave-1.;
    for(int J=0;J<Tiers;++J)
    {
        const bool Low=J+1==Tiers;
        const double Hem=Low?Land-16.:FMath::Lerp(Eave,Land,(J+1.)/Tiers+Chance(Site.Seed,600+J,-.07,.05));
        Curtain(M,Site,Site.Form.Ice*(.82+.13*J),Top,Hem,6.+3.*J,Step*(Tiers-1-J),Low?0.:Step*(Tiers-2-J)-6.,Site.Seed+uint32(J)*577u+601u);
        Top=Hem+38.;
    }
    Spill(M,Site,1.15*Site.Form.Ice+24.);
}

// ---- The ground.

// The drift. Snow heaps against the lee of the rock and trails off downwind in one long ridge
// that is steeper on one side. Upwind the gusts have dug a moat, and thrown up a low rim beyond
// it. The edge goes under the ground and takes the colour of the snow that lies there.
static void Bank(FReefMesh& M,const FSite& Site)
{
    static constexpr double Fan[]={0,4,8.5,14,21,30,42,57,74,92,110,128,146,163,180};
    static constexpr double Share[]={1.,.9,.72,.52,.32,.15,0.};
    constexpr int Half=UE_ARRAY_COUNT(Fan)-1,Cols=2*Half,Rows=UE_ARRAY_COUNT(Share);
    const double Reach=Site.Winter.Reach,Gale=Site.Winter.Gale;
    const V2 Down(cos(Gale),sin(Gale)),Over(-Down.Y,Down.X);
    // The ridge bends a little on its way, and the grid bends with it.
    const double Bend=Chance(Site.Seed,50,-26.,26.);
    const auto Sweep=[&](V2 P){return Bend*FMath::Square(FMath::Clamp((P|Down)/Reach,0.,1.));};
    const auto Aside=[&](V2 P){return (P|Over)-Sweep(P);};
    const auto Depth=[&](V2 P)
    {
        const double Off=V2(FMath::Max(0.,FMath::Abs(P.X)-PlanX-Shy),FMath::Max(0.,FMath::Abs(P.Y)-PlanY-Shy)).Size();
        const double Ahead=P|Down,Lee=Ahead/FMath::Max(1.,P.Size()),Run=FMath::Clamp(Ahead/Reach,0.,1.);
        const double Heap=20.*Ease(-.3,.7,Lee)*FMath::Exp(-Off/88.);
        const double Side=Aside(P),Girth=FMath::Lerp(112.,34.,Run)*(Side>0.?.72:1.12);
        const double Tail=25.*Ease(0.,70.,Ahead)*(1.-Run*Run)*FMath::Pow(FMath::Max(0.,1.-FMath::Abs(Side)/Girth),1.25);
        const double Rim=17.*Ease(.1,.85,-Lee)*FMath::Exp(-FMath::Square((Off-78.)/36.));
        const double Skirt=7.*FMath::Exp(-Off/30.)*(1.-Ease(0.,.7,-Lee));
        return Site.Winter.Cold*(FMath::Sqrt(Heap*Heap+Tail*Tail)+Rim+Skirt)*(.9+.2*Field(Site.Seed+61u,P.X/95.,P.Y/95.));
    };
    C Soil=Site.Winter.Soil;
    Soil.A=0.f;
    if(.3f*Soil.R+.59f*Soil.G+.11f*Soil.B<.3f)Soil=Powder.At(.6);
    FSkin Skin;
    for(int R=0;R<Rows;++R)for(int J=0;J<Cols;++J)
    {
        const double Off=FMath::DegreesToRadians(J<=Half?Fan[J]:-Fan[Cols-J]),A=Gale+Off,Lean=FMath::Abs(Off);
        const V D=Ray(A);
        const double Box=FMath::Min((PlanX+Shy)/FMath::Max(.001,FMath::Abs(D.X)),(PlanY+Shy)/FMath::Max(.001,FMath::Abs(D.Y)));
        // As far as the tail goes on this bearing, or a good step from the rock. Upwind there has
        // to be room for the far side of the rim.
        const double Exit=Lean<1.3?112./(tan(Lean)+78./Reach)/cos(Lean)+16.:0.;
        const double Clearing=Box+FMath::Lerp(96.,164.,Ease(1.8,2.6,Lean))+26.*Roll(Site.Seed+41u,1.9*A);
        // It starts inside the rock. A soft bed in a broken corner can lie as far in as 83.
        const double Edge=FMath::Min(Reach,FMath::Max(Clearing,Exit)),Far=FMath::Lerp(FMath::Min(Box-22.,78.),Edge,Share[R]);
        const V2 Flat(D.X*Far,D.Y*Far),P=Flat+Over*Sweep(Flat);
        const double High=Depth(P),Steep=Lean<1.2 && Aside(P)>0.?.13:0.;
        const C Snow=Powder.At(.6+.32*FMath::Min(1.,High/26.)-Steep+.06*Field(Site.Seed+67u,P.X/60.,P.Y/60.));
        Skin.Knot(V(P.X,P.Y,Site.Ground(P.X,P.Y)+(R==0?-9.:High-3.5)),FPaint(Blend(Snow,Soil,R==0?1.:R==1?.7:R==2?.25:0.),.9f),R==0 || High<1.5?1:0);
    }
    Skin.Weave(0,Rows,Cols,true);
    Skin.Lay(M,.2);
}
// Broken beds about the foot of the rock. Slabs lean on it, most of them where the wind keeps
// them bare. Further out, the edges of three or four beds come up through the snow, all of them
// along the strike. That is the same rock, going on under the ridge.
static void Scree(FReefMesh& M,const FSite& Site)
{
    // Sides are counted from the one that faces the wind. Aside is a share of that side.
    struct FToe{int Round;double Aside,Out,Long,Broad,Tall,Yaw;};
    static constexpr FToe Toes[]={
        {0,-.74,13,42,28,34,-.24},{0,-.08,19,50,31,25,.1},{0,.66,11,38,27,37,.3},{1,-.8,15,40,26,31,.2},
        {1,.32,11,32,22,22,-.3},{3,.78,15,43,28,33,-.12},{3,-.18,9,31,21,20,.34}};
    struct FEdge{double Aside,Out,Long,Broad,Tall;};
    static constexpr FEdge Edges[]={{-66,66,76,21,18},{52,84,92,25,21},{-14,130,62,19,14},{98,142,80,21,16},{-116,150,68,18,13}};
    const uint32 Seed=Site.Seed+4001u;
    const int Windy=(FMath::RoundToInt32((Site.Winter.Gale+.5*Tau)/(.25*Tau))%4+4)%4;
    // A slab lies along the ground and keeps some of the dip, but never enough to lift one end
    // of it out of a stride.
    const auto Slope=[&](V2 P)
    {
        const V2 Hill(Site.Ground(P.X+40.,P.Y)-Site.Ground(P.X-40.,P.Y),Site.Ground(P.X,P.Y+40.)-Site.Ground(P.X,P.Y-40.));
        const V2 Tilt=(Site.Dip-Hill/80.)*.35;
        return Tilt*FMath::Min(1.,.11/FMath::Max(.001,Tilt.Size()));
    };
    for(int J=0;J<UE_ARRAY_COUNT(Toes);++J)
    {
        const FToe& Toe=Toes[J];
        const int Side=(Windy+Toe.Round)%4,Key=J*8;
        const FFace Face=Site.Face(Side);
        const double Size=Chance(Seed,Key,.82,1.08),Aside=Toe.Aside*Face.Half+Chance(Seed,Key+1,-9.,9.);
        if(Side==Site.Sunny && Site.Form.Ice>0. && FMath::Abs(Aside-Site.IceMid)<Site.Form.Ice+Toe.Long+14.)continue;
        // It is highest where it touches the rock.
        const V2 P(Face.Out*(Face.Stand+Shy+Toe.Out)+Face.Along*Aside);
        Shard(M,Site.Ground,P,V(Toe.Long,Toe.Broad,Toe.Tall)*Size,.25*Tau*(Side+1)+Toe.Yaw+Chance(Seed,Key+2,-.16,.16),
            Slope(P)*.5-V2(Face.Out)*.16,Ores[J%3==1?1:0],Chance(Seed,Key+3)<.4,Seed+uint32(J)*37u);
    }
    const FFace Face=Site.Face(Windy);
    const double Strike=FMath::Atan2(Site.Dip.X,-Site.Dip.Y);
    for(int J=0;J<UE_ARRAY_COUNT(Edges);++J)
    {
        const FEdge& Edge=Edges[J];
        const int Key=80+J*8;
        const V2 P(Face.Out*(Face.Stand+Shy+Edge.Out+Chance(Seed,Key,-10.,10.))+Face.Along*(Edge.Aside+Chance(Seed,Key+1,-14.,14.)));
        if(P.Size()+Edge.Long>Site.Winter.Reach+40.)continue;
        Shard(M,Site.Ground,P,V(Edge.Long,Edge.Broad,Edge.Tall),Strike+Chance(Seed,Key+2,-.1,.1),Slope(P),Ores[J==1?2:J%2],J%2>0,Seed+uint32(J)*53u+900u);
    }
}
}

void Footing(Reef::FReefMesh& M,double Height,const FWinter& Winter,TFunctionRef<double(double,double)> Ground)
{
    using namespace Frost;
    // Pylon builds anything shorter at 440, and then its head is up among the girders.
    if(Height<440.)return;
    const double Neck=Height-300.;
    const FSite Site(Winter,Neck,Ground);
    Eaves(M,Height,Winter.Cold,Site.Seed);
    // One that is only a little taller has no room for the rest.
    if(Site.Rise<140.)return;
    const FSeat Seat=Crag(M,Site);
    Seating(M,Seat,Neck);
    Rime(M,Site,Seat.High+40.,Neck);
    if(Site.Form.Ice>0.)Fall(M,Site,Seat.Eave);
    Scree(M,Site);
    Bank(M,Site);
}

void Snowline(Reef::FReefMesh& M,TConstArrayView<FJoint> Line)
{
    using namespace Frost;
    const int Bays=Line.Num()-1;
    if(Bays<3)return;
    // A spot on one length of girder. T is a share of that length, Y counts across to the right
    // and Z up from the rails. The top of the deck is at -25 and its edge at 216. A gold line
    // runs along the edge from -49 to -63, and a red beam hangs under it down to -109.
    const auto Spot=[&](int Bay,double T,double Y,double Z)
    {
        const FJoint& A=Line[Bay];
        const FJoint& B=Line[Bay+1];
        return FMath::Lerp(A.At,B.At,T)+FMath::Lerp(A.Side,B.Side,T)*Y+FMath::Lerp(A.Up,B.Up,T)*Z;
    };
    const auto Length=[&](int Bay){return Line[Bay+1].Mile-Line[Bay].Mile;};
    // The first length and the last belong to the sectors next door. They are laid out here as
    // well, so that both sides of a seam are lit alike, but never drawn.
    const auto Edge=[&](int Bay,double T){return (Bay==0 || (Bay==1 && T<=0.)?1:0)|(Bay+1==Bays?2:0);};
    constexpr int Bare=4,Sleeper=16;

    // What lies on one side of the deck at one place.
    struct FStation
    {
        int Bay=0;
        double T=0.,Mile=0.;
        double Full=0.;             // 0 on bare deck and 1 under a whole shelf
        double Top=0.,Over=0.,Sag=0.;
    };
    for(double Hand:{-1.,1.})
    {
        const uint32 Salt=Hand>0.?0x51f3u:0x2a9bu;
        const auto Luck=[&](int Bay){return Salt+uint32(Line[Bay].Node)*2654435761u;};
        // Here and there a piece has broken off and gone. This is where, how much of it, and how
        // round the wind has made both ends since.
        struct FGap{bool Open=false;double Mid=0.,Half=0.,Soft=1.;};
        const auto Gap=[&](int Bay)
        {
            const uint32 Key=Luck(Bay);
            FGap Hole;
            Hole.Open=Chance(Key,0)<.36;
            Hole.Mid=Length(Bay)*Chance(Key,1,.28,.72);
            Hole.Half=Chance(Key,2,12.,46.);
            Hole.Soft=Chance(Key,3,9.,34.);
            return Hole;
        };
        const auto Survey=[&](int Bay,double X)
        {
            const FJoint& A=Line[Bay];
            const FJoint& B=Line[Bay+1];
            const FGap Hole=Gap(Bay);
            FStation S;
            S.Bay=Bay;
            S.T=X/Length(Bay);
            S.Mile=A.Mile+X;
            // The lee side carries an unbroken shelf. The other is swept into patches.
            const double Lee=Hand*FMath::Lerp(A.Lee,B.Lee,S.T);
            const double Patch=.62*Roll(Salt+11u,S.Mile/870.)+.3*Roll(Salt+12u,S.Mile/290.);
            S.Full=FMath::Lerp(A.Cold,B.Cold,S.T)*Ease(-.25,.35,Patch+.34+.32*Lee);
            if(Hole.Open)S.Full*=FMath::Sqrt(1.-FMath::Square(1.-FMath::Clamp((FMath::Abs(X-Hole.Mid)-Hole.Half)/Hole.Soft,0.,1.)));
            // Never higher than this. The lowest part of a train passes at 7, and most of it at 19.
            S.Top=-25.+29.*(.74+.2*Roll(Salt+13u,S.Mile/240.)+.06*Roll(Salt+14u,S.Mile/83.));
            S.Over=3.5+(8.5+10.5*FMath::Max(0.,Lee))*(.55+.45*Roll(Salt+15u,S.Mile/180.))+2.2*Roll(Salt+16u,S.Mile/61.);
            S.Sag=.5*S.Over*(.7+.3*Roll(Salt+17u,S.Mile/140.));
            return S;
        };
        // From under the lip, out and over the top to the web of the rail.
        constexpr int Rows=9;
        const auto Section=[&](const FStation& S,int R)
        {
            const V2 Shape[Rows]={
                V2(211.,-29.),V2(217.+.52*S.Over,-31.5-S.Sag),V2(217.+.96*S.Over,-27.-.8*S.Sag),V2(217.+S.Over,-17.-.45*S.Sag),V2(214.+.7*S.Over,S.Top-6.),
                V2(203.+.2*S.Over,S.Top-1.),V2(181.,S.Top),V2(159.,FMath::Min(S.Top-1.5,1.)),V2(146.5,FMath::Min(S.Top-4.,-6.5))};
            // It thins out into the deck, where nobody sees it end.
            return V2(FMath::Lerp(FMath::Min(Shape[R].X,211.),Shape[R].X,S.Full),FMath::Lerp(-28.5,Shape[R].Y,S.Full));
        };

        TArray<FStation> Row;
        for(int Bay=0;Bay<Bays;++Bay)
        {
            constexpr int Steps=6;
            const double Long=Length(Bay);
            const FGap Hole=Gap(Bay);
            TArray<double,TInlineAllocator<16>> Cuts;
            for(int J=0;J<Steps;++J)Cuts.Add(Long*J/Steps);
            if(Hole.Open)for(double Off:{0.,.1,.4,1.})for(double Way:{-1.,1.})Cuts.Add(Hole.Mid+Way*(Hole.Half+Off*Hole.Soft));
            Cuts.Sort();
            double Past=-10.;
            for(const double X:Cuts)
            {
                if(X-Past<1.)continue;
                Row.Add(Survey(Bay,X));
                Past=X;
            }
        }
        static constexpr double Tone[Rows]={.03,.15,.44,.68,.86,.92,.8,.66,.42};
        FSkin Skin;
        for(int R=0;R<Rows;++R)for(const FStation& S:Row)
        {
            const V2 P=Section(S,R);
            Skin.Knot(Spot(S.Bay,S.T,Hand*P.X,P.Y),FPaint(Powder.At(Tone[R]+.05*Roll(Salt+uint32(R),S.Mile/120.)),R<4?.82f:.9f),Edge(S.Bay,S.T)|(S.Full<.02?Bare:0));
        }
        Skin.Weave(0,Rows,Row.Num(),false,Hand>0.);
        Skin.Lay(M,.2);

        // Ice only on what is drawn here.
        for(int Bay=1;Bay+1<Bays;++Bay)
        {
            const FJoint& A=Line[Bay];
            const FJoint& B=Line[Bay+1];
            const uint32 Key=Luck(Bay);
            const double Long=Length(Bay);
            if(FMath::Min(A.Cold,B.Cold)<.6)continue;
            // A few drips off the boldest lips, clear of the gold line.
            for(int Try=0;Try<2;++Try)
            {
                if(Chance(Key,10+Try)>.5)continue;
                const int Count=3+FMath::FloorToInt32(3.99*Chance(Key,12+Try));
                for(int J=0;J<Count;++J)
                {
                    const int Id=20+Try*40+J*4;
                    const double X=Long*Chance(Key,14+Try,.12,.88)+(J-.5*Count)*Chance(Key,16+Try,8.,14.)+Chance(Key,Id,-3.,3.);
                    if(X<4. || X>Long-4.)continue;
                    const FStation S=Survey(Bay,X);
                    if(S.Full<.85 || S.Over<14.)continue;
                    Icicle(M,Spot(Bay,S.T,Hand*(217.+.8*S.Over),-28.-.85*S.Sag),Chance(Key,Id+1,9.,34.),Chance(Key,Id+2,1.5,2.8),Key+uint32(Id));
                }
            }
            // And where the deck drains, one sheet over the gold line and down the red beam. Its
            // ribs run on into the longest icicles of all.
            const double Sun=Hand*.5*(A.Sun+B.Sun),Broad=Chance(Key,101,26.,60.);
            const double Near=(A.Pier?112.:12.)+Broad,Last=Long-(B.Pier?112.:12.)-Broad;
            if(Chance(Key,100)>.17+.13*Sun || Near>=Last)continue;
            // It begins inside the beam and ends inside the deck, so it has no open edge.
            static constexpr double Out[]={206.,224.6,225.2,227.4,226.6,215.5},Up[]={-107.,-110.4,-84.,-61.,-46.6,-36.},Proud[]={0.,1.,1.,.9,.7,0.};
            constexpr int Tall=UE_ARRAY_COUNT(Out);
            const int Flutes=FMath::Clamp(FMath::RoundToInt32(Broad/11.),3,5),Cols=2*Flutes+1;
            const double Middle=FMath::Lerp(Near,Last,Chance(Key,102));
            const auto Belly=[&](int J){return FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(double(J)/Flutes-1.)));};
            const auto Slide=[&](int J,double Narrow){return (Middle+Narrow*Broad*(double(J)/Flutes-1.)+Chance(Key,110+J,-2.,2.))/Long;};
            Loft(M,Tall,Cols,false,Hand>0.,.55,
                [&](int R,int J)
                {
                    const bool Hem=J==0 || J+1==Cols;
                    const double Rib=Hem?-4.:Proud[R]*(J%2?Chance(Key,130+J,2.,4.6):.6);
                    return Spot(Bay,Slide(J,1.-.06*R),Hand*(Out[R]+Rib),Up[R]-(Hem && R==4?4.:0.));
                },
                [&](int R,int J){return FPaint(Clear.At((J%2?.66:.24)+(R>3?.2:0.)+Chance(Key,150+J,-.07,.07)),R>3?.34f:.1f,.06f);});
            for(int J=1;J<Cols;J+=2)
                Icicle(M,Spot(Bay,Slide(J,1.),Hand*219.5,-110.5),(16.+62.*FMath::Square(Belly(J)))*Chance(Key,170+J,.5,1.12),Chance(Key,190+J,2.6,4.2),Key+uint32(J)*31u);
        }
    }

    // Between the rails it lies in the spaces between the sleepers. Some of those are buried for a
    // while, a few at a time, and the rest show through.
    static constexpr double Across[]={-131.,-68.,0.,68.,131.},Swell[]={-2.,1.,1.6,1.,-2.},Tone[]={.42,.68,.76,.68,.42};
    constexpr int Lanes=UE_ARRAY_COUNT(Across);
    struct FRidge{int Bay;double T,Z,Mile;int Veil;};
    TArray<FRidge> Ridges;
    for(int Bay=0;Bay<Bays;++Bay)for(int K=0;K<4;++K)
    {
        const FJoint& A=Line[Bay];
        const FJoint& B=Line[Bay+1];
        const double Long=Length(Bay);
        const auto Heap=[&](double X,double Z,int Veil)
        {
            const double T=X/Long,Cold=FMath::Lerp(A.Cold,B.Cold,T);
            Ridges.Add({Bay,T,FMath::Lerp(-28.5,Z,Cold),A.Mile+X,Veil|Edge(Bay,T)|(Cold<.02?Bare:0)});
        };
        // Sleepers are 36 wide with their tops at -15. The snow is always well clear of that,
        // above it or below, and where they show it ends inside them.
        const double Tie=(.125+.25*K)*Long,Mile=A.Mile+Tie;
        const bool Under=FMath::Min(A.Cold,B.Cold)>.92 && .5*Roll(77u,Mile/610.)+.7*Chance(0x3d1fu,Line[Bay].Node*4+K)>.52;
        Heap(.25*K*Long,-10.+2.2*Roll(78u,(A.Mile+.25*K*Long)/95.),0);
        for(double Way:{-1.,1.})Heap(Tie+16.*Way,Under?-9.6:-20.5,Under?0:Sleeper);
    }
    FSkin Skin;
    for(int R=0;R<Lanes;++R)for(const FRidge& Ridge:Ridges)
    {
        const double Z=Ridge.Z+Swell[R]*((Ridge.Veil&Sleeper)!=0?.4:1.);
        Skin.Knot(Spot(Ridge.Bay,Ridge.T,Across[R],Z),FPaint(Powder.At(Tone[R]+.07*Roll(90u+uint32(R),Ridge.Mile/130.)),.88f),Ridge.Veil);
    }
    Skin.Weave(0,Lanes,Ridges.Num(),false);
    Skin.Lay(M,.2);
}
