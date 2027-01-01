#include "NightTeaHouse.h"
#include "NightStructure.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace TeaHouseArt
{
using Vec=FVector;
using EPart=ENightPart;
using ETrim=FNightArchitecture::ETrim;
using FGlaze=Reef::FPaint;

static FGlaze Shade(FGlaze G,float Light)
{
    G.Color.R*=Light;
    G.Color.G*=Light;
    G.Color.B*=Light;
    return G;
}
static FGlaze Blend(const FGlaze& A,const FGlaze& B,double T)
{
    const float S=float(FMath::Clamp(T,0.,1.));
    return FGlaze(FMath::Lerp(A.Color,B.Color,S),FMath::Lerp(A.Rough,B.Rough,S),FMath::Lerp(A.Metal,B.Metal,S));
}
static FQuat Nod(double A){return FQuat(Vec::RightVector,A);}
static FQuat Swing(double A){return FQuat(Vec::UpVector,A);}
static FQuat Facing(Vec Out){return FQuat::FindBetweenNormals(Vec::UpVector,Out);}
// A point on the curve from A to D. It leaves towards B and arrives from C.
static Vec Curve(Vec A,Vec B,Vec C,Vec D,double T)
{
    const double S=1.-T;
    return A*(S*S*S)+B*(3.*S*S*T)+C*(3.*S*T*T)+D*(T*T*T);
}
// A triangle that shows the side its corners are lit from, so it is right for
// either hand. A patch is two of them.
static void Facet(Reef::FReefMesh& Mesh,int A,int B,int C)
{
    const Vec Face=(Mesh.P[C]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
    if(Face.IsNearlyZero())return;
    const bool Back=(Face|(Mesh.N[A]+Mesh.N[B]+Mesh.N[C]))<0.;
    Mesh.Tri(A,Back?C:B,Back?B:C);
}
static void Patch(Reef::FReefMesh& Mesh,int A,int B,int C,int D)
{
    Facet(Mesh,A,B,C);
    Facet(Mesh,A,C,D);
}

// Each plan is drawn once. A Hand of -1 builds its left-handed sibling,
// reflecting positions, rotations and winding along with the colliders.
struct FJoiner
{
    FNightBuild& Kit;
    double Hand;
    // The smooth pieces are only ever looked at. A dedicated server skips them.
    bool Drawn=FApp::CanEverRender();

    Vec Mirror(Vec P) const {return Vec(P.X,P.Y*Hand,P.Z);}
    FQuat Mirror(FQuat Q) const {return Hand<0.?FQuat(-Q.X,Q.Y,-Q.Z,Q.W):Q;}
    Vec World(Vec P) const {return Kit.At(Mirror(P));}
    void Rest(int Id,std::initializer_list<int> Below) const
    {
        for(int Support:Below)Kit.RestOn(Id,Support);
    }
    void Walk(TArray<Vec> Feet) const
    {
        for(Vec& P:Feet)P=Mirror(P);
        Kit.Walk(MoveTemp(Feet));
    }
    void Box(int Id,Vec At,Vec Half,FGlaze G,FQuat Q=FQuat::Identity) const
    {
        Kit.Box(Id,Mirror(At),Half,G,Mirror(Q));
    }
    void Solid(int Id,Vec At,Vec Half,FGlaze G,FQuat Q=FQuat::Identity) const
    {
        Kit.Solid(Id,Mirror(At),Half,G,Mirror(Q));
    }
    void Block(int Id,Vec At,Vec Half,FQuat Q=FQuat::Identity) const
    {
        Kit.Block(Id,Mirror(At),Half,Mirror(Q));
    }
    void Rod(int Id,Vec A,Vec B,double Radius,FGlaze G,int Sides) const
    {
        Kit.Rod(Id,Mirror(A),Mirror(B),Radius,G,Sides);
    }
    void Turned(int Id,Vec At,double Lo,double Hi,double R0,double R1,FGlaze G,int Sides,FQuat Q=FQuat::Identity) const
    {
        Kit.Art(Id).Lathe(World(At),Lo,Hi,R0,R1,G,Sides,0.,UE_DOUBLE_TWO_PI,Kit.Turn(Mirror(Q)));
    }
    // A squared timber between two points, kept upright.
    void Beam(int Id,Vec A,Vec B,double Wide,double Deep,FGlaze G) const
    {
        const Vec P=Mirror(A),Q=Mirror(B);
        Kit.Box(Id,(P+Q)*.5,Vec((Q-P).Size()*.5,Wide,Deep),G,FRotationMatrix::MakeFromXZ(Q-P,Vec::UpVector).ToQuat());
    }
    // Collision under one straight run of a curved roof. A and B lie on the
    // painted surface. Sink splits the sag between the curve and its chord.
    void Chord(int Id,Vec A,Vec B,double Wide,double Deep,double Sink) const
    {
        const Vec P=Mirror(A),Q=Mirror(B);
        const FQuat R=FRotationMatrix::MakeFromXZ(Q-P,Vec::UpVector).ToQuat();
        Kit.Block(Id,(P+Q)*.5-R.GetAxisZ()*(Deep+Sink),Vec((Q-P).Size()*.5,Wide,Deep),R);
    }
    // Winding follows Out, so callers only describe which side is visible.
    // A and B take the first colour, C and D the second.
    void Face(int Id,Vec A,Vec B,Vec C,Vec D,Vec Out,FGlaze Top,FGlaze Low) const
    {
        A=Mirror(A);B=Mirror(B);C=Mirror(C);D=Mirror(D);
        const bool Flip=(((B-A)^(C-A))|Mirror(Out))<0.;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        if(Flip)Mesh.Quad(Kit.At(D),Kit.At(C),Kit.At(B),Kit.At(A),Top);
        else Mesh.Quad(Kit.At(A),Kit.At(B),Kit.At(C),Kit.At(D),Top);
        const int First=Flip?K:K+2;
        Mesh.Colors[First]=Low.Color;
        Mesh.Colors[First+1]=Low.Color;
    }
    Vec Light(Vec N) const {return Kit.Heading.RotateVector(Mirror(N));}
    // The same with light of its own, High along A and B and Low along C and D.
    // It bends on from one piece to the next, and each is still flat enough for
    // the engraver.
    void Lit(int Id,Vec A,Vec B,Vec C,Vec D,Vec High,Vec Low,FGlaze Top,FGlaze Foot) const
    {
        const bool Flip=((Mirror(B-A)^Mirror(C-A))|Mirror(High+Low))<0.;
        auto& Mesh=Kit.Art(Id);
        const int K=Mesh.P.Num();
        auto Edge=[&](Vec P,Vec Q,Vec N,const FGlaze& G)
        {
            Mesh.Vertex(World(P),Light(N),G);
            Mesh.Vertex(World(Q),Light(N),G);
        };
        if(Flip)Edge(D,C,Low,Foot);
        Edge(Flip?B:A,Flip?A:B,High,Top);
        if(!Flip)Edge(C,D,Low,Foot);
        Mesh.Tri(K,K+2,K+1);
        Mesh.Tri(K,K+3,K+2);
    }
    // A box with every edge rolled over, for rails and trims that people stand
    // next to. It has as many corners as a plain one, and light turns from face
    // to face between them.
    void Rolled(int Id,Vec At,Vec Half,FGlaze G,double Ease,FQuat Q=FQuat::Identity) const
    {
        if(!Drawn)return;
        auto& Mesh=Kit.Art(Id);
        const Vec Middle=World(At),Inner=Half-Vec(FMath::Min(Ease,.7*Half.GetMin()));
        const FQuat R=Kit.Turn(Mirror(Q));
        const int Base=Mesh.P.Num();
        // Three points stand at each corner, one for every face that meets there.
        for(int K=0;K<8;++K)for(int A=0;A<3;++A)
        {
            const Vec Sense(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
            Vec Spot=Inner*Sense,Out=Vec::ZeroVector;
            Spot[A]=Half[A]*Sense[A];
            Out[A]=Sense[A];
            Mesh.Vertex(Middle+R.RotateVector(Spot),R.RotateVector(Out),G);
        }
        auto On=[Base](int K,int A){return Base+K*3+A;};
        for(int A=0;A<3;++A)
        {
            const int B=(A+1)%3,C=(A+2)%3,U=1<<B,W=1<<C;
            for(const int S:{0,1<<A})Patch(Mesh,On(S,A),On(S|U,A),On(S|U|W,A),On(S|W,A));
            for(const int S:{0,U,W,U|W})Patch(Mesh,On(S,B),On(S|(1<<A),B),On(S|(1<<A),C),On(S,C));
        }
        for(int K=0;K<8;++K)Facet(Mesh,On(K,0),On(K,1),On(K,2));
    }
    // A thin board with a face of its own on either side.
    void Sheet(int Id,Vec A,Vec B,Vec C,Vec D,FGlaze Top,FGlaze Low) const
    {
        const Vec N=((B-A)^(C-A)).GetSafeNormal(),E=N*.5;
        Face(Id,A+E,B+E,C+E,D+E,N,Top,Low);
        Face(Id,A-E,B-E,C-E,D-E,-N,Top,Low);
    }
    // A painted inlay on an axis-aligned face.
    void Decal(int Id,Vec At,Vec Half,Vec Out,FGlaze G) const
    {
        const Vec U=FMath::Abs(Out.X)>.5?Vec(0,Half.Y,0):Vec(Half.X,0,0);
        const Vec W=FMath::Abs(Out.Z)>.5?Vec(0,Half.Y,0):Vec(0,0,Half.Z);
        Face(Id,At-U+W,At+U+W,At+U-W,At-U-W,Out,G,G);
    }
};

// One ring of a turned piece: how far it is from the axis, how high, and its glaze.
struct FRim
{
    double Reach,Rise;
    FGlaze Coat;
};
// 0 where ring K of an outline runs on into the next one. A ring that is listed
// twice is a hard edge, which is 1, or only the edge of a glaze if its two coats
// differ, which is 2.
static int Seam(const FRim* Rims,int Count,int K)
{
    if(K<0 || K+1>=Count || Rims[K].Reach!=Rims[K+1].Reach || Rims[K].Rise!=Rims[K+1].Rise)return 0;
    return Rims[K].Coat.Color==Rims[K+1].Coat.Color?1:2;
}
// The way an outline looks at ring K. X is away from the axis and Y is up.
static FVector2D Slant(const FRim* Rims,int Count,int K)
{
    static constexpr int Hop[]={1,0,2};
    const FRim& Prior=Rims[FMath::Max(0,K-Hop[Seam(Rims,Count,K-1)])];
    const FRim& After=Rims[FMath::Min(Count-1,K+Hop[Seam(Rims,Count,K)])];
    return FVector2D(After.Rise-Prior.Rise,Prior.Reach-After.Reach).GetSafeNormal();
}
// A turned piece with a curved outline, listed from its foot to its head. Rings
// share their corners, so light bends over a belly or a lip. With a flute every
// other spoke falls back by that share and lies in a little shade. The engraver
// lays grain and weave around plain pairs of rings, which Turned still makes.
static void Spun(const FJoiner& J,int Id,Vec At,std::initializer_list<FRim> Outline,int Sides,
                 FQuat Q=FQuat::Identity,double Flute=0.)
{
    if(!J.Drawn)return;
    auto& Mesh=J.Kit.Art(Id);
    const FRim* Rims=Outline.begin();
    const int Count=int(Outline.size());
    const Vec Middle=J.World(At);
    const FQuat R=J.Kit.Turn(J.Mirror(Q));
    const Vec Up=R.GetAxisZ();
    int Last=0;
    for(int K=0;K<Count;++K)
    {
        const FVector2D Look=Slant(Rims,Count,K);
        const bool Joined=K>0 && !Seam(Rims,Count,K-1);
        const bool Tip=Rims[K].Reach<=0.,Shut=Joined && Rims[K-1].Reach<=0.;
        const int First=Mesh.P.Num();
        for(int I=0;I<(Tip?1:Sides);++I)
        {
            const double A=I*UE_DOUBLE_TWO_PI/Sides,Fold=I%2?Flute:0.;
            const Vec Spoke=R.RotateVector(Vec(FMath::Cos(A),FMath::Sin(A),0));
            const Vec Out=Tip?Up*(Look.Y<0.?-1.:1.):Spoke*Look.X+Up*Look.Y;
            Mesh.Vertex(Middle+Spoke*(Rims[K].Reach*(1.-Fold))+Up*Rims[K].Rise,Out,Shade(Rims[K].Coat,float(1.-2.5*Fold)));
        }
        for(int I=0;Joined && I<Sides;++I)
        {
            const int Next=(I+1)%Sides;
            if(!Shut)Mesh.Tri(Last+I,Tip?First:First+Next,Last+Next);
            if(!Tip)Mesh.Tri(Shut?Last:Last+I,First+I,First+Next);
        }
        Last=First;
    }
}

// A sheet over the unit square, for a shape that has a formula. The light comes
// from that and not from the facets. Dye gives the glaze of each corner. Toward
// is on the side that it is lit for. The lacquer shows a skin from both sides, so
// silk and paper need no back of their own.
template<class FForm,class FDye>
static void Drape(const FJoiner& J,int Id,int Rows,int Columns,FForm Form,FDye Dye,Vec Toward)
{
    if(!J.Drawn)return;
    auto& Mesh=J.Kit.Art(Id);
    auto Look=[&](double U,double W)
    {
        constexpr double Tiny=.004;
        U=FMath::Clamp(U,Tiny,1.-Tiny);
        W=FMath::Clamp(W,Tiny,1.-Tiny);
        return ((Form(U+Tiny,W)-Form(U-Tiny,W))^(Form(U,W+Tiny)-Form(U,W-Tiny))).GetSafeNormal();
    };
    const double Sense=(Look(.5,.5)|Toward)<0.?-1.:1.;
    const int Base=Mesh.P.Num();
    for(int R=0;R<=Rows;++R)for(int I=0;I<=Columns;++I)
    {
        const double U=double(R)/Rows,W=double(I)/Columns;
        Mesh.Vertex(J.World(Form(U,W)),J.Light(Look(U,W)*Sense),Dye(U,W));
        const int P=Base+R*(Columns+1)+I;
        if(R && I)Patch(Mesh,P,P-1,P-Columns-2,P-Columns-1);
    }
}

// A closed skin of rings that share their corners. Form gives corner I of ring R
// and the light is taken from its neighbours.
template<class FForm,class FDye>
static void Hull(const FJoiner& J,int Id,int Rings,int Sides,FForm Form,FDye Dye)
{
    if(!J.Drawn)return;
    auto& Mesh=J.Kit.Art(Id);
    auto Look=[&](int R,int I)
    {
        const Vec Along=Form(FMath::Min(R+1,Rings-1),I)-Form(FMath::Max(R-1,0),I);
        return ((Form(R,(I+1)%Sides)-Form(R,(I+Sides-1)%Sides))^Along).GetSafeNormal();
    };
    // Halfway along, away from the far side is out.
    const double Sense=(Look(Rings/2,0)|(Form(Rings/2,0)-Form(Rings/2,Sides/2)))<0.?-1.:1.;
    const int Base=Mesh.P.Num();
    for(int R=0;R<Rings;++R)for(int I=0;I<Sides;++I)
        Mesh.Vertex(J.World(Form(R,I)),J.Light(Look(R,I)*Sense),Dye(R,I));
    for(int R=1;R<Rings;++R)for(int I=0;I<Sides;++I)
    {
        const int A=Base+(R-1)*Sides+I,B=Base+(R-1)*Sides+(I+1)%Sides;
        Patch(Mesh,A,B,B+Sides,A+Sides);
    }
}
// A round limb along a path. It thins from R0 to R1 and is closed at that end.
// The other one is open, because it always starts inside something.
static void Limb(const FJoiner& J,int Id,TConstArrayView<Vec> Path,double R0,double R1,int Sides,FGlaze Low,FGlaze High)
{
    if(!J.Drawn)return;
    const int Last=Path.Num()-1;
    TArray<Vec,TInlineAllocator<96>> Spots;
    Vec Way=(Path[1]-Path[0]).GetSafeNormal(),Side=FMath::Abs(Way.Z)<.9?Vec::UpVector:Vec::ForwardVector;
    for(int K=0;K<=Last+1;++K)
    {
        const bool Tip=K>Last;
        if(!Tip)Way=(Path[FMath::Min(K+1,Last)]-Path[FMath::Max(K-1,0)]).GetSafeNormal();
        Side=(Side-Way*(Side|Way)).GetSafeNormal();
        const Vec Over=Way^Side,Mid=Tip?Path[Last]+Way*(.6*R1):Path[K];
        const double R=Tip?.2*R1:FMath::Lerp(R0,R1,double(K)/Last);
        for(int I=0;I<Sides;++I)
        {
            const double A=I*UE_DOUBLE_TWO_PI/Sides;
            Spots.Add(Mid+(Side*FMath::Cos(A)+Over*FMath::Sin(A))*R);
        }
    }
    Hull(J,Id,Last+2,Sides,[&](int R,int I){return Spots[R*Sides+I];},
         [&](int R,int){return Blend(Low,High,double(R)/Last);});
}
// One mark along a wrought bar: its middle, half its breadth across the bend, half its depth
// within it, and its glaze.
struct FGirth
{
    Vec Spot;
    double Wide,Deep;
    FGlaze Coat;
};
// A spout, a handle or a frame, bent in one plane that Side is square to. A limb only thins
// from end to end. This has a girth of its own at every mark, so it can spread where it is
// joined on and swell where a hand closes round it. Both ends are open and belong inside
// something.
static void Wrought(const FJoiner& J,int Id,TConstArrayView<FGirth> Marks,Vec Side,int Sides)
{
    const int Last=Marks.Num()-1;
    Hull(J,Id,Last+1,Sides,[&](int R,int I)
    {
        const FGirth& Here=Marks[R];
        const Vec Run=(Marks[FMath::Min(R+1,Last)].Spot-Marks[FMath::Max(R-1,0)].Spot).GetSafeNormal();
        const double A=I*UE_DOUBLE_TWO_PI/Sides;
        return Here.Spot+Side*(Here.Wide*FMath::Cos(A))+(Run^Side)*(Here.Deep*FMath::Sin(A));
    },[&](int R,int){return Marks[R].Coat;});
}
// A leaf with a raised midrib, from its stalk to its point. Broad reaches from the
// rib to one hem, and Out is the way it looks.
static void Blade(const FJoiner& J,int Id,Vec Stalk,Vec Point,Vec Broad,Vec Out,double Swell,FGlaze Low,FGlaze High,
                  int Rows,int Columns)
{
    Drape(J,Id,Rows,Columns,[&](double U,double W)
    {
        const double S=2.*W-1.,Wide=FMath::Pow(FMath::Sin(UE_DOUBLE_PI*FMath::Pow(U,.82)),.85);
        return Stalk+(Point-Stalk)*U+Broad*(S*Wide)+Out*(Swell*Wide*(1.-FMath::Abs(S)));
    },[&](double U,double W){return Shade(Blend(Low,High,U*1.2),float(1.1-.24*FMath::Abs(2.*W-1.)));},Out);
}
// A fish seen from above, in one slow bend, with its back just out of the water. Along
// points to its head.
static void Koi(const FJoiner& J,int Id,Vec At,Vec Along,FGlaze Body,FGlaze Mark)
{
    if(!J.Drawn)return;
    // From the nose to the tail: how far along each row lies, half its breadth, and how
    // high the back stands there.
    static constexpr double Row[][3]={{27.,1.4,.3},{24.,4.2,1.2},{19.,6.1,1.9},{12.,7.5,2.4},{4.,7.9,2.5},{-4.,7.1,2.3},{-11.,5.5,1.8},{-18.,3.5,1.3},{-25.,2.7,.9},
        {-30.,5.4,.6},{-37.,9.6,.3}};
    constexpr int Rows=int(UE_ARRAY_COUNT(Row));
    const Vec Beside(-Along.Y,Along.X,0);
    auto Bend=[](double Far){return 3.4*FMath::Sin(.085*Far);};
    auto& Mesh=J.Kit.Art(Id);
    const int Base=Mesh.P.Num();
    for(int K=0;K<Rows;++K)for(int I=0;I<5;++I)
    {
        const double S=.5*I-1.,Round=1.-S*S,Tall=Row[K][2];
        // The tail is notched in the middle.
        const double Far=Row[K][0]+(K+1==Rows?5.6*Round:0.);
        const auto& Prior=Row[FMath::Max(K-1,0)];
        const auto& After=Row[FMath::Min(K+1,Rows-1)];
        const double Climb=(Prior[2]-After[2])/(Prior[0]-After[0]);
        const Vec Out=Vec::UpVector-Along*(Climb*Round)+Beside*(2.6*S*Tall/FMath::Max(Row[K][1],3.));
        // One patch lies over the head and the other on the far side of the back.
        const bool Dyed=(K==2 || K==3)?I<4:(K==6 || K==7) && I>0;
        Mesh.Vertex(J.World(At+Along*Far+Beside*(S*Row[K][1]+Bend(Far))+Vec(0,0,Tall*Round)),J.Light(Out.GetSafeNormal()),
                    Shade(Dyed?Mark:Body,float(.84+.2*Round)));
        const int P=Base+K*5+I;
        if(K && I)Patch(Mesh,P,P-1,P-6,P-5);
    }
    // A pair of fins, spread flat.
    static constexpr double Fin[][2]={{14.,6.6},{6.,7.2},{3.,14.6},{8.6,15.2}};
    for(double S:{-1.,1.})
    {
        const int First=Mesh.P.Num();
        for(const auto& P:Fin)
            Mesh.Vertex(J.World(At+Along*P[0]+Beside*(S*P[1]+Bend(P[0]))+Vec(0,0,.3)),J.Light(Vec::UpVector),Shade(Body,P[1]>10.?1.06f:.8f));
        Patch(Mesh,First,First+1,First+2,First+3);
    }
}

// A moulding that runs round a box in one piece, with turned corners instead of mitres.
// It is listed like a turned piece, from the outside over the top and down within, but
// Reach counts from the side of the box. A lid closes it with one flat face, on which
// the engraver still lays the grain of the wood.
static void Kerb(const FJoiner& J,int Id,Vec At,FVector2D Half,double Turn,std::initializer_list<FRim> Outline,
                 bool Lid=false,FQuat Q=FQuat::Identity)
{
    if(!J.Drawn)return;
    constexpr int Steps=3,Sides=4*Steps;
    auto& Mesh=J.Kit.Art(Id);
    const FRim* Rims=Outline.begin();
    const int Count=int(Outline.size());
    int Last=0;
    for(int K=0;K<Count+(Lid?1:0);++K)
    {
        // The lid has corners of its own over those of the last ring.
        const bool Flat=K==Count;
        const FRim& Rim=Rims[Flat?K-1:K];
        const FVector2D Look=Flat?FVector2D(0.,1.):Slant(Rims,Count,K);
        const double R=FMath::Max(Turn+Rim.Reach,.4),X=Half.X+Rim.Reach-R,Y=Half.Y+Rim.Reach-R;
        const int First=Mesh.P.Num();
        for(int I=0;I<Sides;++I)
        {
            const int Corner=I/Steps;
            const double A=(Corner+.5*(I%Steps))*UE_DOUBLE_HALF_PI;
            const Vec Spoke(FMath::Cos(A),FMath::Sin(A),0);
            const Vec Spot=Vec(Corner%3?-X:X,Corner<2?Y:-Y,Rim.Rise)+Spoke*R;
            Mesh.Vertex(J.World(At+Q.RotateVector(Spot)),J.Light(Q.RotateVector(Spoke*Look.X+Vec(0,0,Look.Y))),Rim.Coat);
            if(Flat && I>1)Facet(Mesh,First,First+I-1,First+I);
        }
        for(int I=0;K>0 && !Flat && !Seam(Rims,Count,K-1) && I<Sides;++I)
            Patch(Mesh,Last+I,Last+(I+1)%Sides,First+(I+1)%Sides,First+I);
        Last=First;
    }
}
// A floor cushion: a stuffed square with thin corners, a cord in its seam and a button.
static void Cushion(const FJoiner& J,int Id,Vec At,Vec Half,FGlaze Dye)
{
    // How far out each ring lies, how high, and how much light it gets. Nobody sees the
    // underside.
    static constexpr double Ring[][3]={{.7,-.9,.5},{.97,-.3,.62},{1.,0.,1.22},{.96,.28,.82},{.82,.76,1.},{.44,1.,1.06},{.03,.66,.7}};
    // One quarter of the outline: the ends of two sides, and the corner between them.
    static constexpr double Plan[][2]={{.985,.56},{.955,.955},{.56,.985}};
    Dye.Rough=.84f;
    Dye.Metal=0.f;
    Hull(J,Id,int(UE_ARRAY_COUNT(Ring)),12,[&](int R,int I)
    {
        const double Out=Ring[R][0],A=I/3*UE_DOUBLE_HALF_PI,C=FMath::Cos(A),S=FMath::Sin(A),X=Plan[I%3][0],Y=Plan[I%3][1];
        const double Thick=I%3==1?1.-.44*Out*Out:1.;
        return At+Vec((C*X-S*Y)*Out*Half.X,(S*X+C*Y)*Out*Half.Y,Ring[R][1]*Thick*Half.Z);
    },[&](int R,int){return Shade(Dye,float(Ring[R][2]));});
    Spun(J,Id,At+Vec(0,0,.66*Half.Z),{{2.8,-.8,Shade(Dye,.7f)},{2.4,1.,Shade(Dye,1.2f)},{0.,1.8,Shade(Dye,1.3f)}},7);
}
// A drawer or a small door on a side that looks along Y. Wide and Tall are half sizes.
// Its bevelled panel keeps the grain, and the pull is turned.
static void Front(const FJoiner& J,int Id,Vec At,double Wide,double Tall,double Look,FGlaze Wood,FGlaze Metal)
{
    if(!J.Drawn)return;
    const Vec Out(0,Look,0);
    // Corner I of the panel, on the carcass or on the face that stands out from it.
    auto On=[&](int I,bool Proud)
    {
        const double In=Proud?2.6:0.;
        return At+Vec(I%3?Wide-In:In-Wide,0,I<2?In-Tall:Tall-In)+Out*(Proud?1.8:0.);
    };
    auto& Mesh=J.Kit.Art(Id);
    const int First=Mesh.P.Num();
    for(int Proud=0;Proud<2;++Proud)for(int I=0;I<4;++I)
    {
        const Vec Side(I%3?1.:-1.,0,I<2?-1.:1.);
        Mesh.Vertex(J.World(On(I,Proud>0)),J.Light((Out+Side*(Proud?.12:.6)).GetSafeNormal()),Shade(Wood,Proud?1.08f:.64f));
    }
    for(int I=0;I<4;++I)Patch(Mesh,First+I,First+(I+1)%4,First+4+(I+1)%4,First+4+I);
    J.Face(Id,On(0,true),On(1,true),On(2,true),On(3,true),Out,Wood,Wood);
    Spun(J,Id,At+Out*1.5,{{1.7,0.,Shade(Metal,.7f)},{3.6,2.8,Metal},{2.9,4.6,Shade(Metal,1.12f)},{0.,5.2,Shade(Metal,1.2f)}},7,Facing(Out));
}

// A squared timber between two points, with its edges rolled over. Side and Over reach from its
// axis to two of its faces. Each of the four is a piece of its own and keeps its grain, and the
// light turns from one to the next on the edge between them. Ends is 1 if the end at A can be
// seen, 2 for the one at B and 3 for both. Those are rolled over as well and closed.
static void Planed(const FJoiner& J,int Id,Vec A,Vec B,Vec Side,Vec Over,double Ease,FGlaze G,int Ends=0)
{
    if(!J.Drawn)return;
    auto& Mesh=J.Kit.Art(Id);
    const Vec Run=(B-A).GetSafeNormal(),U=Side.GetSafeNormal(),W=Over.GetSafeNormal();
    const Vec Ways[]={U,W,-U,-W};
    const double Reach[]={Side.Size(),Over.Size(),Side.Size(),Over.Size()};
    const Vec Stop[]={A+Run*(Ends&1?Ease:0.),B-Run*(Ends&2?Ease:0.)};
    // Corner K of the section, two to a face. In draws the face itself back.
    auto Corner=[&](int K,double In)
    {
        const int Here=K/2,Next=(Here+1)%4;
        return Ways[Here]*(Reach[Here]-In)+Ways[Next]*((K%2?1.:-1.)*(Reach[Next]-Ease));
    };
    // The edges are worn a little paler, and all of them are one skin. Its list starts between
    // two faces, or the engraver would take it for something turned.
    const int First=Mesh.P.Num();
    for(int End=0;End<2;++End)for(int K=1;K<=8;++K)
        Mesh.Vertex(J.World(Stop[End]+Corner(K%8,0.)),J.Light(Ways[K%8/2]),Shade(G,1.22f));
    auto On=[First](int End,int K){return First+8*End+(K+7)%8;};
    for(int K=1;K<8;K+=2)Patch(Mesh,On(0,K),On(0,(K+1)%8),On(1,(K+1)%8),On(1,K));
    for(int End=0;End<2;++End)
    {
        if(!(Ends&(End+1)))continue;
        const int Lid=Mesh.P.Num();
        for(int K=0;K<4;++K)Mesh.Vertex(J.World((End?B:A)+Corner(2*K+1,Ease)),J.Light(Run*(End?1.:-1.)),Shade(G,1.08f));
        for(int K=0;K<4;++K)
        {
            Patch(Mesh,On(End,2*K),On(End,2*K+1),Lid+K,Lid+(K+3)%4);
            Facet(Mesh,On(End,2*K+1),On(End,(2*K+2)%8),Lid+K);
        }
        Patch(Mesh,Lid,Lid+1,Lid+2,Lid+3);
    }
    for(int K=0;K<4;++K)
        J.Face(Id,Stop[0]+Corner(2*K,0.),Stop[0]+Corner(2*K+1,0.),Stop[1]+Corner(2*K+1,0.),Stop[1]+Corner(2*K,0.),Ways[K],G,G);
}
// The same in place of a box that lies square to the house. Its ends lie on its longest axis.
static void Dressed(const FJoiner& J,int Id,Vec At,Vec Half,double Ease,FGlaze G,int Ends=0)
{
    const int L=Half.X>=Half.Y && Half.X>=Half.Z?0:Half.Y>=Half.Z?1:2,M=(L+1)%3,N=(L+2)%3;
    Vec Far=Vec::ZeroVector,Side=Vec::ZeroVector,Over=Vec::ZeroVector;
    Far[L]=Half[L];
    Side[M]=Half[M];
    Over[N]=Half[N];
    Planed(J,Id,At-Far,At+Far,Side,Over,Ease,G,Ends);
}
// One that stops shots. Its body is the whole box.
static void Strut(const FJoiner& J,int Id,Vec At,Vec Half,double Ease,FGlaze G,int Ends=0)
{
    J.Block(Id,At,Half);
    Dressed(J,Id,At,Half,Ease,G,Ends);
}
// One that may lean. Like a beam it is kept upright.
static void Spar(const FJoiner& J,int Id,Vec A,Vec B,double Wide,double Deep,double Ease,FGlaze G,int Ends=0)
{
    const Vec Run=(B-A).GetSafeNormal(),Side=(Vec::UpVector^Run).GetSafeNormal();
    Planed(J,Id,A,B,Side*Wide,(Run^Side)*Deep,Ease,G,Ends);
}
// A bar across a pane. It reaches Half to either side on the glass and half that in front, High
// above it, and the light rolls over it. Its ends belong inside the frame.
static void Slat(const FJoiner& J,int Id,Vec A,Vec B,Vec Out,double Half,double High,FGlaze G)
{
    if(!J.Drawn)return;
    auto& Mesh=J.Kit.Art(Id);
    const Vec Side=((B-A)^Out).GetSafeNormal();
    const int First=Mesh.P.Num();
    for(int I=0;I<8;++I)
    {
        const bool Front=I%4==1 || I%4==2;
        const double S=I%4<2?-1.:1.;
        Mesh.Vertex(J.World((I<4?A:B)+Side*(S*Half*(Front?.5:1.))+Out*(Front?High:0.)),J.Light(Front?Out:Side*S),Shade(G,Front?1.2f:.7f));
    }
    for(int I=0;I<3;++I)Patch(Mesh,First+I,First+I+1,First+I+5,First+I+4);
}
// A mitred frame round a pane, on one side of whatever carries it. At is the middle of that, Run
// goes along the pane and Out leaves it. Each line of the section lies so far outside the pane,
// and so far out from At. The faces between them are flat and keep their grain. In a Soft one
// every second face is an edge, and light rolls over that from one neighbour to the other.
static void Casing(const FJoiner& J,int Id,Vec At,Vec Run,Vec Out,double Half,double Tall,std::initializer_list<FVector2D> Section,
                   FGlaze G,bool Soft)
{
    if(!J.Drawn)return;
    const FVector2D* Line=Section.begin();
    const int Last=int(Section.size())-1;
    const Vec Beyond[]={-Vec::UpVector,Run,Vec::UpVector,-Run};
    for(int I=0;I<Last;++I)for(int K=0;K<4;++K)
    {
        // Corner N of line L, counted round the pane from below.
        auto Corner=[&](int L,int N)
        {
            const double Past=Line[L].X;
            return At+Run*((N%4==1 || N%4==2?1.:-1.)*(Half+Past))+Vec(0,0,(N%4>1?1.:-1.)*(Tall+Past))+Out*Line[L].Y;
        };
        auto Look=[&](int L){return (Beyond[K]*(Line[L+1].Y-Line[L].Y)+Out*(Line[L].X-Line[L+1].X)).GetSafeNormal();};
        // The last face goes down to the pane and lies in shade.
        const bool Edge=Soft && I%2>0;
        const FGlaze Coat=Shade(G,Edge?1.3f:I+1==Last?.78f:1.f);
        J.Lit(Id,Corner(I,K),Corner(I,K+1),Corner(I+1,K+1),Corner(I+1,K),Look(Edge?I-1:I),Look(Edge?I+1:I),Coat,Coat);
    }
}

// A sash on either side of its wall, so it reads correctly from both rooms. The wall goes on
// behind it. A mitred frame stands out from that, and the lit pane lies back in the frame.
static void Window(const FJoiner& J,int Id,Vec At,bool AlongX,double Half,double Tall,double Depth,int Bars,FGlaze Wood,FGlaze Pane)
{
    if(!J.Drawn)return;
    const Vec Run=AlongX?Vec::ForwardVector:Vec::RightVector,Across=AlongX?Vec::RightVector:Vec::ForwardVector;
    const double Bed=Depth-1.5;
    // A cool transom over a warm paper screen. Offset the pool of light per
    // window, keeping both faces in register without adding a light or actor.
    const Vec Center=J.World(At);
    const double Wick=.46*Half*FMath::Sin(.015*Center.X+.021*Center.Y);
    const FGlaze Sky=Blend(Pane,FGlaze(0x92b4d5,.8f,0.f,.12f),.62);
    // The fixed backing reads as paper in daylight. A warm inner skin
    // sits behind the bars at dusk, sharing one switch across both faces.
    const FGlaze Amber(0xeaa965,.78f,0.f,.35f);
    const FGlaze Paper=Blend(Pane,FGlaze(0x918ba0,.86f,0.f,.06f),.74);
    for(double S:{-1.,1.})
    {
        const Vec Out=Across*S;
        auto Spot=[&](double Along,double High,double Proud){return At+Run*Along+Vec(0,0,High)+Out*Proud;};
        Casing(J,Id,At,Run,Out,Half,Tall,{{9.,11.},{9.,Depth+2.},{7.6,Depth+3.4},{1.5,Depth+3.4},{.1,Depth+2.},{-.7,Bed-.1}},Wood,true);
        const double Rail=Tall*.24;
        J.Kit.Hang(Id,ETrim::Screen,J.Mirror(Spot(0.,(Rail-Tall)*.5,Bed+.47)),J.Mirror(Out),Half,(Tall+Rail)*.5);
        J.Face(Id,Spot(-Half-.7,Tall+.7,Bed),Spot(Half+.7,Tall+.7,Bed),Spot(Half+.7,Rail,Bed),Spot(-Half-.7,Rail,Bed),Out,
               Sky,Pane);
        for(int K=0;K<=Bars;++K)
        {
            const double X=Half*(2.*K/(Bars+1.)-1.),Y=Half*(2.*(K+1)/(Bars+1.)-1.);
            const double Near=1.-FMath::SmoothStep(0.,Half,FMath::Abs(.5*(X+Y)-Wick));
            const double A=K==0?X-.7:X,B=K==Bars?Y+.7:Y;
            J.Face(Id,Spot(A,Rail,Bed),Spot(B,Rail,Bed),Spot(B,-Tall-.7,Bed),Spot(A,-Tall-.7,Bed),Out,
                   Blend(Paper,Amber,.16+.27*Near),Shade(Paper,float(.76+.24*Near)));
        }
        // The upright bars stand a little in front of the level one, and all of them run on into
        // the frame.
        Slat(J,Id,Spot(-Half-2.,Rail,Bed-.2),Spot(Half+2.,Rail,Bed-.2),Out,2.6,3.1,Wood);
        for(int K=1;K<=Bars;++K)
        {
            const double Shift=Half*(2.*K/(Bars+1.)-1.);
            Slat(J,Id,Spot(Shift,-Tall-2.,Bed-.2),Spot(Shift,Tall+2.,Bed-.2),Out,2.6,3.9,Wood);
        }
    }
}

// Cord reaches up to the timber that carries the lantern. Without one it stands on a post,
// and a knob closes the lid. Sunk is how far the cord goes up inside that timber, and a turned
// cup closes the hole there. Below zero there is no cup.
static void Lamp(const FJoiner& J,int Id,Vec At,double R,double Cord,FGlaze Skin,FGlaze Cap,double Sunk=-1.)
{
    J.Kit.Kindle(Id,J.World(At),R);
    // Paper on hoops, on a turned foot and below a lid with a soft brim. Every other row is
    // a hoop, which shows as a dim line. The paper between two of them lets more light
    // through, and most of all just below the middle, where the wick is.
    const int Rows=R<19.?6:10,Sides=R<19.?16:20;
    Hull(J,Id,Rows+1,Sides,[&](int K,int I)
    {
        const double Rise=UE_DOUBLE_PI*(double(K)/Rows-.5)*2./3.,A=I*UE_DOUBLE_TWO_PI/Sides;
        return At+Vec(FMath::Cos(A)*FMath::Cos(Rise),FMath::Sin(A)*FMath::Cos(Rise),1.235*FMath::Sin(Rise))*R;
    },[&](int K,int){return Shade(Skin,float((K%2?1.09:.82)-.48*FMath::Square(double(K)/Rows-.4)));});
    Spun(J,Id,At,{{.5*R,1.*R,Shade(Cap,.7f)},{.76*R,1.02*R,Cap},{.68*R,1.13*R,Shade(Cap,1.35f)},{.14*R,1.36*R,Cap}},Sides);
    if(Cord<=0.)
    {
        Spun(J,Id,At,{{0.,-1.22*R,Shade(Cap,1.2f)},{.42*R,-1.16*R,Cap},{.62*R,-1.04*R,Shade(Cap,1.35f)},{.53*R,-1.*R,Shade(Cap,.7f)}},Sides);
        Spun(J,Id,At,{{.13*R,1.33*R,Shade(Cap,.8f)},{.2*R,1.43*R,Shade(Cap,1.25f)},{0.,1.54*R,Shade(Cap,1.35f)}},8);
        return;
    }
    // People look up at one that hangs, so its foot is only a ring. The floor inside that is lit
    // paper as well, and a turned drop hangs from the middle of it.
    Spun(J,Id,At,{{0.,-1.16*R,Shade(Skin,.98f)},{.46*R,-1.12*R,Shade(Skin,.78f)}},Sides);
    Spun(J,Id,At,{{.42*R,-1.12*R,Shade(Cap,.6f)},{.49*R,-1.2*R,Cap},{.645*R,-1.08*R,Shade(Cap,1.35f)},{.54*R,-.97*R,Shade(Cap,.7f)}},Sides);
    Spun(J,Id,At,{{0.,-1.3*R,Shade(Cap,1.35f)},{.075*R,-1.25*R,Shade(Cap,1.35f)},{.1*R,-1.14*R,Cap}},7);
    J.Turned(Id,At,R*1.25,R*1.25+Cord,1.4,1.4,Cap,6);
    if(Sunk>=0.)
        Spun(J,Id,At+Vec(0,0,R*1.25+Cord-Sunk),{{1.4,-3.2,Shade(Cap,.6f)},{3.,-2.6,Shade(Cap,1.35f)},{3.7,1.9,Cap}},8);
}

// A sagging roof line with exact grades at both ends. D is horizontal
// distance from the upper edge, Way is the direction of descent along Y.
struct FSag
{
    double Y,Z,Run,Steep,Flat,Way;
    Vec At(double X,double D,double Lift=0.) const
    {
        return Vec(X,Y+Way*D,Z-Steep*D+(Steep-Flat)*D*D/(2.*Run)+Lift);
    }
    Vec Normal(double D) const
    {
        return Vec(0,Way*(Steep-(Steep-Flat)*D/Run),1).GetSafeNormal();
    }
};

// Broad pans with one round cover over every joint. The dark upper edge of
// each course stands in for the contact shadow of the course above it.
static void Tiles(const FJoiner& J,int Id,const FSag& S,double From,double To,int Courses,int Lanes,
                  FVector2D Half,double Kick,FGlaze Tone,FRandomStream& Dice,bool Eave=false)
{
    auto On=[&](double D,double U,double Lift)
    {
        return S.At(U*FMath::Lerp(Half.X,Half.Y,D/S.Run),D,Lift+Kick*FMath::Abs(U*U*U));
    };
    constexpr double Fold=.025;
    constexpr int Arc=4;
    const FGlaze Cover=Shade(Tone,1.17f);
    for(int Row=0;Row<Courses;++Row)
    {
        const double A=FMath::Max(0.,FMath::Lerp(From,To,double(Row)/Courses)-3.),B=FMath::Lerp(From,To,(Row+1.)/Courses);
        const Vec High=S.Normal(A),Low=S.Normal(B);
        for(int Lane=0;Lane<Lanes;++Lane)
        {
            const double U=2.*Lane/Lanes-1.,W=U+2./Lanes;
            const FGlaze Pan=Shade(Tone,(Row%2?.95f:1.04f)*Dice.FRandRange(.87f,1.12f));
            J.Lit(Id,On(A,U,1.),On(A,W,1.),On(B,W,5.),On(B,U,5.),High,Low,Shade(Pan,.62f),Pan);
            if(!Lane || !J.Drawn)continue;
            // The corners of a cover come in pairs that are lit alike. That is how the
            // engraver knows a turned surface.
            auto& Mesh=J.Kit.Art(Id);
            const int Base=Mesh.P.Num();
            for(int I=0;I<=Arc;++I)
            {
                const double C=FMath::Cos(UE_DOUBLE_PI*I/Arc),N=FMath::Sin(UE_DOUBLE_PI*I/Arc);
                const Vec Out=J.Light((Vec(C,0,0)+(High+Low)*(.5*N)).GetSafeNormal());
                Mesh.Vertex(J.World(On(A,U+Fold*C,1.+10.*N)),Out,Shade(Cover,.78f));
                Mesh.Vertex(J.World(On(B,U+Fold*C,4.+10.*N)),Out,Cover);
                if(I)Patch(Mesh,Base+I*2-2,Base+I*2-1,Base+I*2+1,Base+I*2);
            }
            // Without a gutter in front of them the last ones show their round ends.
            if(!Eave || Row+1<Courses)continue;
            const int End=Mesh.P.Num();
            const Vec Out=J.Light(Vec(0,S.Way*Low.Z,-FMath::Abs(Low.Y)));
            for(int I=0;I<=Arc;++I)
            {
                const double C=FMath::Cos(UE_DOUBLE_PI*I/Arc),N=FMath::Sin(UE_DOUBLE_PI*I/Arc);
                Mesh.Vertex(J.World(On(B,U+Fold*C,4.+10.*N)),Out,Shade(Cover,.84f));
                if(I>1)Facet(Mesh,End,End+I-1,End+I);
            }
        }
    }
}

// Bargeboards draw the true curve along both edges of a roof.
static void Verge(const FJoiner& J,int Id,const FSag& S,double From,double To,int Steps,
                  FVector2D Half,double Kick,double Rise,double Drop,FGlaze Board,FGlaze Cap)
{
    constexpr double Thick=13.;
    for(double Edge:{-1.,1.})
    {
        auto On=[&](double D,double Over,double Lift)
        {
            return S.At(Edge*(FMath::Lerp(Half.X,Half.Y,D/S.Run)+Over),D,Lift+Kick);
        };
        const Vec Out(Edge,0,0);
        for(int K=0;K<Steps;++K)
        {
            const double A=FMath::Lerp(From,To,double(K)/Steps),B=FMath::Lerp(From,To,(K+1.)/Steps);
            J.Face(Id,On(A,Thick,Rise),On(B,Thick,Rise),On(B,Thick,-Drop),On(A,Thick,-Drop),Out,Board,Board);
            J.Face(Id,On(A,0.,Rise),On(B,0.,Rise),On(B,0.,-Drop),On(A,0.,-Drop),-Out,Board,Board);
            J.Lit(Id,On(A,0.,-Drop),On(A,Thick,-Drop),On(B,Thick,-Drop),On(B,0.,-Drop),-S.Normal(A),-S.Normal(B),Board,Board);
        }
        J.Face(Id,On(To,0.,Rise),On(To,Thick,Rise),On(To,Thick,-Drop),On(To,0.,-Drop),Vec(0,S.Way,0),Cap,Board);
        if(!J.Drawn)continue;
        // The cap runs along the board in one piece and is rolled over both of its edges.
        static constexpr double Place[][3]={{-.8,-1.5,-.9},{2.6,2.4,-.3},{Thick-2.6,2.4,.3},{Thick+.8,-1.5,.9}};
        auto& Mesh=J.Kit.Art(Id);
        const int Base=Mesh.P.Num();
        for(int K=0;K<=Steps;++K)for(int I=0;I<4;++I)
        {
            const double D=FMath::Lerp(From,To,double(K)/Steps),Lean=Place[I][2];
            Mesh.Vertex(J.World(On(D,Place[I][0],Rise+Place[I][1])),
                        J.Light(Out*Lean+S.Normal(D)*FMath::Sqrt(1.-Lean*Lean)),Cap);
            const int P=Base+K*4+I;
            if(K && I)Patch(Mesh,P,P-1,P-5,P-4);
        }
    }
}

// Clipped tea, planted along Y. The shears left it round over the crown and at both ends. Its
// leaves hang over one another in three courses, round a dark heart. Those of the highest one
// reach across the ridge from either side in turn, so there is no parting along it.
static void Hedge(const FJoiner& J,int Id,Vec A,double Length,double Half,double Tall,FGlaze Low,FGlaze Top)
{
    if(!J.Drawn)return;
    struct FPerch {Vec Spot,Fall,Aside;};
    // Nine leaves go along either side and four round each end.
    constexpr double Flank=9.,Bend=4.,Lap=Flank+Bend;
    // A place on the skin and the way it falls there. Turn counts leaves round the hedge. Down
    // goes from the ridge, at 0, to the foot, at 1. Wave is how much it swells along the row.
    auto On=[&](double Turn,double Down,double Wave)
    {
        const double T=FMath::Fmod(Turn+2.*Lap,2.*Lap),Way=T<Lap?1.:-1.,K=T<Lap?T:T-Lap;
        const double Veer=UE_DOUBLE_PI*FMath::Max(0.,K-Flank)/Bend,Y=Way*(Length-2.1*Half)*(FMath::Min(K,Flank)/Flank-.5);
        const Vec Ray=Vec(FMath::Cos(Veer),FMath::Sin(Veer),0)*Way;
        auto Rim=[&](double U)
        {
            const double Q=UE_DOUBLE_HALF_PI*FMath::Pow(FMath::Max(0.,1.-U),1.5),C=FMath::Cos(Q);
            return Ray*(1.05*Half*FMath::Sign(C)*FMath::Pow(FMath::Abs(C),.6))+Vec(0,0,Tall*FMath::Pow(FMath::Sin(Q),.7));
        };
        return FPerch{A+Vec(0,.5*Length+Y,0)+Rim(Down)*(1.+Wave*FMath::Sin(.07*Y+A.X)),
            (Rim(Down+.02)-Rim(Down-.02)).GetSafeNormal(),Vec::UpVector^Ray};
    };
    auto& Mesh=J.Kit.Art(Id);
    // The heart lies just within the leaves and fills the gaps between them with shade.
    static constexpr double Stop[]={0.,4.5,9.,10.33,11.67},Tier[]={0.,.2,.55,1.};
    constexpr int Round=10,Tiers=int(UE_ARRAY_COUNT(Tier));
    const int Base=Mesh.P.Num();
    for(int R=0;R<Tiers;++R)for(int I=0;I<Round;++I)
    {
        const FPerch Here=On(Stop[I%5]+Lap*(I/5),Tier[R],0.);
        const Vec Out=Here.Fall^Here.Aside;
        FGlaze Dye=Shade(Blend(Low,Top,.7-1.6*Tier[R]),float(.7-.3*Tier[R]));
        Dye.Rough=.95f;
        Mesh.Vertex(J.World(Here.Spot-Out*3.5),J.Light(Out),Dye);
    }
    for(int K=0;K<Round*(Tiers-1);++K)
    {
        const int Next=K%Round==Round-1?K+1-Round:K+1;
        Patch(Mesh,Base+K,Base+Next,Base+Next+Round,Base+K+Round);
    }
    // One leaf: its middle, and then round it from the stalk. How far along, how far to the side
    // by shares of its place in the course, how proud it stands and how much light it gets.
    static constexpr double Leaf[][4]={{.42,0.,1.,.96},{0.,0.,-1.4,.5},{.32,-.5,-.3,.78},{.7,-.32,.7,1.},{1.,0.,1.6,1.16},{.7,.32,.7,1.},{.32,.5,-.3,.78}};
    for(int Row=0;Row<3;++Row)for(int I=0;I<26;++I)
    {
        // Nobody sees the lowest ones on the side of the roof.
        if(Row==2 && I%13<9 && (I<13)==(A.X<0.))continue;
        // No two of them grow quite alike. The highest lie open to the light, stalk and all.
        const double Luck=FMath::Sin(2.4*I+1.7*Row+A.X),Fresh=FMath::Sin(5.1*I+2.9*Row+A.Y);
        const double Tip=FMath::Min(1.,(Row+1)/3.+.03*Fresh),Stalk=FMath::Max(Tip-.5,-.04);
        const int First=Mesh.P.Num();
        for(const auto& P:Leaf)
        {
            const FPerch Here=On(I+.25+.5*(Row%2)+.12*Luck+P[1]+.22*Luck*P[0]*P[0],FMath::Lerp(Stalk,Tip,P[0]),.035);
            const Vec Out=Here.Fall^Here.Aside;
            const double High=(Here.Spot.Z-A.Z)/Tall,Sun=FMath::Lerp(P[3],1.,Row?0.:.6)*FMath::Min(1.,.72+.9*High);
            FGlaze Dye=Shade(Blend(Low,Top,(High-.5)/.42+.16*Fresh),float(Sun*(.95+.08*Luck)));
            Dye.Rough=.6f;
            // Each is a little arched in the light, from edge to edge and towards the tip.
            Mesh.Vertex(J.World(Here.Spot+Out*P[2]),J.Light((Out+Here.Aside*(.9*P[1])+Here.Fall*(.4*P[0]-.18)).GetSafeNormal()),Dye);
        }
        for(int K=1;K<7;++K)Facet(Mesh,First,First+K,First+K%6+1);
    }
}

// A flat woven tray, laid on any slope. The hem is rolled as thick as a thumb and the
// leaf is heaped up in the middle.
static void Tray(const FJoiner& J,int Id,Vec At,FQuat Q,double R,FGlaze Weave,FGlaze Leaf)
{
    constexpr int Sides=20;
    J.Turned(Id,At,0.,9.,R*.92,R,Weave,Sides,Q);
    Spun(J,Id,At,{{R-.5,7.6,Shade(Weave,.84f)},{R+1.2,9.6,Shade(Weave,1.1f)},{R-.6,11.4,Shade(Weave,1.16f)},{.94*R,6.8,Shade(Weave,.62f)}},Sides,Q);
    Spun(J,Id,At,{{.96*R,6.6,Shade(Leaf,.62f)},{.68*R,9.4,Leaf},{0.,11.4,Shade(Leaf,1.14f)}},Sides,Q);
}

// An oak saddle let down over the ridge, with a copper rim, for whatever stands up there. The
// ridge runs into it on both sides, and its skirt ends below the tiles. It needs a lid where
// what stands on it leaves some of the top bare.
static void Seat(const FJoiner& J,int Id,Vec At,FVector2D Half,FGlaze Oak,FGlaze Copper,bool Lid)
{
    Kerb(J,Id,At,Half,.3*Half.Y,{{8.2,-52.,Shade(Oak,.6f)},{2.8,-30.,Shade(Oak,.9f)},{0.,-9.,Shade(Oak,1.2f)},{0.,-9.,Shade(Copper,.74f)},
        {1.8,-5.2,Shade(Copper,1.06f)},{1.2,-1.8,Shade(Copper,1.14f)},{-3.,0.,Shade(Copper,.9f)}},Lid);
}
// The sign of the house, a kettle raised from sheet copper. All of it is measured from the
// middle of its belly, and it pours along X.
static void RoofKettle(const FJoiner& J,int Id,Vec At,FGlaze Copper,FGlaze Brass,FGlaze Oak)
{
    if(!J.Drawn)return;
    // Everybody looks up at it, so it has a bottom. That is folded into a rolled seam, and the
    // shoulder runs in under the lid.
    Spun(J,Id,At,{{0.,-22.6,Shade(Copper,.42f)},{26.4,-23.4,Shade(Copper,.5f)},{30.2,-20.8,Shade(Copper,1.1f)},{28.8,-18.2,Shade(Copper,.74f)},
        {36.,-11.4,Shade(Copper,.9f)},{39.8,-1.4,Copper},{38.4,8.,Shade(Copper,1.05f)},{32.,16.,Shade(Copper,1.1f)},{24.6,20.2,Copper}},18);
    // The lid has a rolled brim, and its knob a waist for two fingers.
    Spun(J,Id,At,{{25.4,19.2,Shade(Brass,.56f)},{27.4,21.2,Shade(Brass,1.1f)},{24.4,23.2,Shade(Brass,.84f)},{17.6,27.4,Brass},{5.2,30.2,Shade(Brass,.94f)}},16);
    Spun(J,Id,At,{{5.,29.6,Shade(Brass,.8f)},{3.2,32.2,Shade(Brass,.72f)},{5.9,35.4,Shade(Brass,1.06f)},{4.4,38.6,Shade(Brass,1.14f)},
        {0.,40.2,Shade(Brass,1.18f)}},8);
    TArray<FGirth,TInlineAllocator<16>> Spout,Handle;
    // The spout spreads into the belly behind a collar. It ends above the neck, or the kettle
    // could never be filled, in a lip round a dark mouth.
    static constexpr double Bore[]={10.6,8.5,7.1,6.2,5.5,4.9,4.4,4.1};
    for(int K=0;K<8;++K)
        Spout.Add(FGirth{At+Curve(Vec(28,0,-9),Vec(54,0,-8),Vec(55,0,14),Vec(74,0,26),K/7.),Bore[K],Bore[K],Shade(Copper,float(.82+.04*K))});
    Wrought(J,Id,Spout,Vec::RightVector,9);
    J.Kit.Vent(Id,J.Mirror(At+Vec(76,0,28)),.49f);
    Spun(J,Id,At+Vec(37.6,0,-7.6),{{8.6,-1.6,Shade(Copper,.74f)},{10.7,.2,Shade(Copper,1.04f)},{10.5,1.8,Shade(Copper,1.14f)},{7.7,3.2,Shade(Copper,.86f)}},10,
         Facing(Vec::ForwardVector));
    Spun(J,Id,At+Vec(74,0,26),{{4.,-1.4,Copper},{5.3,.6,Shade(Copper,1.12f)},{4.8,2.2,Shade(Copper,1.18f)},{3.5,1.5,Shade(Copper,.3f)},{0.,1.3,Shade(Copper,.2f)}},8,
         Facing(Vec(19,0,12).GetSafeNormal()));
    // The handle hangs in two studs on the shoulder, clear of the lid. Its arms are copper, and
    // a grip of oak keeps their heat from a hand. How far round each mark lies, by shares of the
    // half turn, and how thick it is.
    for(double S:{-1.,1.})
        Spun(J,Id,At+Vec(32.*S,0,14.5),{{6.2,-6.5,Shade(Copper,.7f)},{4.8,1.4,Copper},{2.7,4.4,Shade(Copper,.8f)},{3.9,7.2,Shade(Copper,1.08f)},
            {0.,10.,Shade(Copper,1.18f)}},7);
    static constexpr double Arm[][2]={{0.,2.4},{.09,2.1},{.18,2.},{.255,2.2},{.27,3.},{.35,3.4},{.425,3.6},{.5,3.7},{.575,3.6},{.65,3.4},{.73,3.},{.745,2.2},
        {.82,2.},{.91,2.1},{1.,2.4}};
    for(const auto& Mark:Arm)
    {
        const double A=UE_DOUBLE_PI*Mark[0];
        Handle.Add(FGirth{At+Vec(-32.*FMath::Cos(A),0,21.5+38.5*FMath::Sin(A)),1.12*Mark[1],Mark[1],
            FMath::Abs(Mark[0]-.5)<.24?Oak:Shade(Copper,1.04f)});
    }
    Wrought(J,Id,Handle,Vec::RightVector,5);
}
// The other sign, two tea leaves and a bud. The leaves are set in copper frames, and all three
// grow from one turned stalk. At is where they part.
static void Sprig(const FJoiner& J,int Id,Vec At,FGlaze Copper,FGlaze Leaf)
{
    if(!J.Drawn)return;
    // The stalk opens into a cup, and the bud stands in that with its young leaves still folded.
    Spun(J,Id,At,{{12.6,-27.8,Shade(Copper,.7f)},{10.8,-24.4,Shade(Copper,1.1f)},{4.6,-18.,Shade(Copper,.86f)},{4.,-6.,Copper},{10.6,6.4,Shade(Copper,1.04f)},
        {11.,9.8,Shade(Copper,1.16f)},{8.,9.,Shade(Copper,.55f)}},9);
    Spun(J,Id,At,{{7.6,6.,Shade(Leaf,.62f)},{14.8,20.,Shade(Leaf,.84f)},{17.4,37.,Shade(Leaf,.96f)},{14.,57.,Leaf},{6.6,77.,Shade(Leaf,1.06f)},
        {0.,91.,Shade(Leaf,1.14f)}},10,FQuat::Identity,.07);
    constexpr double Swell=4.;
    // Half the breadth of a leaf at U, the way that Blade cuts it.
    auto Breadth=[](double U){return FMath::Pow(FMath::Max(0.,FMath::Sin(UE_DOUBLE_PI*FMath::Pow(U,.82))),.85);};
    for(double S:{-1.,1.})
    {
        const Vec Tip(80.*S,0,53.),Broad(-12.*S,0,18.),Out=Vec::RightVector;
        Blade(J,Id,At,At+Tip,Broad,Out,Swell,Shade(Leaf,.78f),Leaf,6,2);
        // The frame goes out along one hem and back along the other, and has a mark at every
        // row of the leaf. The rib lies along the fold and ends in the tip of the frame.
        TArray<FGirth,TInlineAllocator<16>> Frame,Rib;
        for(int K=0;K<=12;++K)
        {
            const double U=1.-FMath::Abs(K-6)/6.;
            Frame.Add(FGirth{At+Tip*U+Broad*((K<6?1.:-1.)*Breadth(U)),1.5,1.4,Shade(Copper,1.06f)});
        }
        for(int K=0;K<=4;++K)
            Rib.Add(FGirth{At+Tip*(.25*K)+Out*(Swell*Breadth(.25*K)),1.8-.24*K,1.8-.24*K,Shade(Copper,1.1f)});
        Wrought(J,Id,Frame,Out,3);
        Wrought(J,Id,Rib,Broad.GetSafeNormal(),3);
    }
}

// The working floor opens front and back below a small tea loft. One long
// roof runs out over stone tea terraces to the yard. It is the family's
// drying floor and a second way up, with a grade that never exceeds .74.
static void TeaMill(FNightBuild& Kit,FRandomStream& Dice)
{
    static constexpr uint32 Teals[]={0x1f7f7c,0x248b72,0x1c6f88,0x2e9588};
    static constexpr uint32 Trims[]={0xf0a03e,0xe56a4b,0xd8b552};
    const FJoiner J{Kit,Dice.FRand()<.5f?-1.:1.};
    const FGlaze Roof(Teals[Dice.RandHelper(4)],.44f,.1f),Trim(Trims[Dice.RandHelper(3)],.52f);
    const bool Kettle=Dice.FRand()<.55f,Canvas=Dice.FRand()<.5f,RackBehind=Dice.FRand()<.4f;
    const double Phase=Dice.FRandRange(-.2f,.2f);
    const FGlaze Lime(0xf7dfb4,.93f),Oak(0x4a2b3e,.76f),Cedar(0x9c5b47,.8f),Slate(0x696779,.9f);
    const FGlaze Honey(0xffb954,.34f,.5f,.14f),Glow(0xffbd62,.4f,0.f,.72f),Washi(0xfff0d4,.94f,0.f,.12f);
    const FGlaze Straw(0xdfae5c,.88f),Tea(0x6f9138,.95f),Tips(0x9ccc4e,.92f),Bush(0x2c7a50,.95f);
    const FGlaze Ember(0xff8a3c,.5f,0.f,1.05f);
    const Vec Up=Vec::UpVector;
    const FSag Left{95.,800.,565.,.72,.12,-1.},Right{95.,800.,335.,1.,.42,1.},Slide{-322.,310.,642.,.74,.2,-1.};
    auto Ridge=[&](double Y){return Y<95.?Left.At(0.,95.-Y).Z:Right.At(0.,Y-95.).Z;};

    // Paving has no collider. Play always rests on the terrain.
    const int Yard=Kit.Paving();
    for(int K=0;K<6;++K)
    {
        const double X=K<4?448.+K*121.:-452.-(K-4)*124.;
        J.Decal(Yard,Vec(0,-248.3+K*99.3,2.6),Vec(348,49.4,0),Up,Shade(Cedar,K%2?1.08f:.92f));
        J.Box(Yard,Vec(X,-90.+17.*FMath::Sin(K*2.2),1.),Vec(47,61-K*3,4),Shade(Slate,K%2?1.24f:1.14f),Swing(.12*FMath::Sin(K*3.1)));
    }
    J.Decal(Yard,Vec(-20,392,3.4),Vec(315,38,0),Up,FGlaze(0x2fb9a8,.12f,.2f,.1f));
    for(double Y:{348.,436.})J.Box(Yard,Vec(-20,Y,3),Vec(322,9,7),Slate);

    // Ground walls. Both doorways are 200 wide with 246 of headroom.
    int Jamb[2],Bay[2],Frame[2];
    for(int End=0;End<2;++End)
    {
        const double X=End?-360.:360.;
        const int Pier=Kit.Panel(EPart::Masonry),Wide=Kit.Panel(EPart::Masonry);
        Jamb[End]=Pier;
        Bay[End]=Wide;
        J.Solid(Pier,Vec(X,-256,129),Vec(12,66,159),Lime);
        Dressed(J,Pier,Vec(X,-309,129),Vec(17,15,159),2.2,Oak,2);
        Dressed(J,Pier,Vec(X,-199,123),Vec(18,9,123),2.,Oak,2);
        J.Box(Pier,Vec(X,-258,14),Vec(20,68,25),Slate);
        J.Solid(Wide,Vec(X,166,129),Vec(12,156,159),Lime);
        Strut(J,Wide,Vec(X,-90,267),Vec(15,106,21),2.4,Oak,3);
        Dressed(J,Wide,Vec(X,309,129),Vec(17,15,159),2.2,Oak,2);
        Dressed(J,Wide,Vec(X,19,123),Vec(18,9,123),2.,Oak,2);
        J.Box(Wide,Vec(X,168,14),Vec(20,158,25),Slate);
        Window(J,Wide,Vec(X,163,158),false,88.,62.,17.,3,Oak,Glow);
        if(!End)
        {
            J.Rod(Pier,Vec(365,-258,258),Vec(496,-258,258),4.,Oak,8);
            J.Rod(Pier,Vec(374,-258,222),Vec(420,-258,258),3.4,Oak,8);
            Kit.Hang(Pier,ETrim::Sign,J.Mirror(Vec(452,-258,258)),J.Mirror(Vec::RightVector));
        }
    }
    const int Cheek=Kit.Panel(EPart::Masonry),Mill=Kit.Panel(EPart::Timber);
    for(int Id:{Cheek,Mill})
    {
        const double Y=Id==Cheek?-310.:310.;
        J.Solid(Id,Vec(0,Y,129),Vec(348,12,159),Id==Cheek?Lime:Shade(Lime,.94f));
        Dressed(J,Id,Vec(0,Y,280),Vec(347,17,8),1.8,Oak);
        J.Box(Id,Vec(0,Y,14),Vec(347,19,25),Slate);
        for(double X:{-172.,172.})Dressed(J,Id,Vec(X,Y,129),Vec(9,16,158),1.6,Oak);
    }

    // The loft floor leaves the whole stair open to the roof.
    const int Deck=Kit.Panel(EPart::Floor),Landing=Kit.Panel(EPart::Floor),Nook=Kit.Panel(EPart::Floor);
    J.Solid(Deck,Vec(0,-105,299),Vec(374,217,11),Oak);
    J.Solid(Landing,Vec(-297,215,299),Vec(77,103,11),Oak);
    J.Solid(Nook,Vec(285,215,299),Vec(89,103,11),Oak);
    J.Rest(Deck,{Jamb[0],Bay[0],Jamb[1],Bay[1],Cheek});
    J.Rest(Landing,{Bay[1],Mill});
    J.Rest(Nook,{Bay[0],Mill});
    for(int K=0;K<4;++K)
        J.Decal(Deck,Vec(0,-250.5+K*103.,311.2),Vec(348,51.2,0),Up,Shade(Cedar,K%2?1.12f:1.f));
    J.Decal(Landing,Vec(-285,207,311.2),Vec(64,93,0),Up,Cedar);
    J.Decal(Nook,Vec(273,207,311.2),Vec(76,93,0),Up,Cedar);
    for(double X:{-185.,185.})Dressed(J,Deck,Vec(X,-94,281),Vec(10,204,8),1.8,Oak,2);
    Kit.Stairs(J.Mirror(Vec(195,205,0)),UE_DOUBLE_PI,415.,310.,176.,Cedar,Oak);

    // Panoramic frames. The sills are cover, everything above them is open.
    for(int End=0;End<2;++End)
    {
        const double S=End?-1.:1.,X=360.*S;
        const int F=Frame[End]=Kit.Panel(EPart::Timber);
        J.Rest(F,{Deck,End?Landing:Nook});
        J.Solid(F,Vec(X,0,356),Vec(10,320,46),Lime);
        J.Rolled(F,Vec(X,0,406),Vec(17,324,5),Trim,3.2);
        Strut(J,F,Vec(X,-308,484),Vec(13,13,82),2.,Oak);
        Strut(J,F,Vec(X,308,490),Vec(13,13,88),2.,Oak);
        Strut(J,F,Vec(X,0,569),Vec(13,322,13),2.,Oak,3);
        Strut(J,F,Vec(X,95,590),Vec(14,11,188),2.,Oak);
        J.Block(F,Vec(X,65,616),Vec(8,165,34));
        static constexpr double Studs[]={-265.,-175.,-85.,5.,95.,165.,235.,304.};
        for(int K=0;K<7;++K)for(double Skin:{-1.,1.})
        {
            const double A=Studs[K],B=Studs[K+1],Plane=X+Skin*8.;
            J.Face(F,Vec(Plane,A,Ridge(A)-20.),Vec(Plane,B,Ridge(B)-20.),Vec(Plane,B,580),Vec(Plane,A,580),
                   Vec(Skin,0,0),Lime,Shade(Lime,.9f));
        }
        // Two tea leaves open from the king post on the street face.
        for(double Side:{-1.,1.})
            Blade(J,F,Vec(X+S*9.6,95.+Side*17.,600),Vec(X+S*9.6,95.+Side*89.,664),Vec(0,-15.*Side,17.),Vec(S,0,0),4.,
                  Shade(Roof,.76f),Shade(Roof,1.08f),6,4);
        // Reed blinds, rolled up. Two cords hold each of them below the beam.
        for(int K=0;K<2;++K)
        {
            const double Long=K?88.:92.;
            const Vec Roll(X-S*17.,K?203.:-115.,541);
            Spun(J,F,Roll,{{0.,1.-Long,Shade(Straw,.42f)},{7.4,-.6-Long,Shade(Straw,1.06f)},{8.8,1.4-Long,Straw},{8.8,Long-1.4,Straw},
                {7.4,Long+.6,Shade(Straw,1.06f)},{0.,Long-1.,Shade(Straw,.42f)}},12,Facing(Vec::RightVector),.05);
            for(double Tie:{-.62,.62})J.Turned(F,Roll+Vec(S*5.5,Long*Tie,4.),0.,12.,1.3,1.3,Oak,4);
        }
    }
    const int Flank=Kit.Panel(EPart::Timber),Gate=Kit.Panel(EPart::Timber);
    J.Rest(Flank,{Mill,Landing,Nook});
    J.Solid(Flank,Vec(0,312,345),Vec(347,10,57),Lime);
    J.Rolled(Flank,Vec(0,312,406),Vec(343,16,5),Trim,3.2);
    Strut(J,Flank,Vec(0,312,490),Vec(13,10,88),1.8,Oak);
    Strut(J,Flank,Vec(0,312,588),Vec(347,11,12),1.8,Oak);
    J.Rest(Gate,{Deck});
    // Keep a 1.72 m footway between the posts. Even the narrow buggy
    // now catches the entry sill before its chase camera meets the roof.
    J.Solid(Gate,Vec(-7,105,352),Vec(203,6,42),Cedar);
    J.Rolled(Gate,Vec(-7,105,396),Vec(207,10,4),Trim,2.8);
    for(double S:{-1.,1.})
    {
        J.Solid(Gate,Vec(217.*S,-312,356),Vec(131,10,46),Lime);
        J.Rolled(Gate,Vec(218.*S,-312,406),Vec(125,16,5),Trim,3.2);
        Dressed(J,Gate,Vec(92.*S,-312,364),Vec(9,13,54),1.8,Oak,2);
    }

    // The upper roof is a pair of sagging slopes on a shared ridge.
    const int Brow=Kit.Panel(EPart::Roof),Lee=Kit.Panel(EPart::Roof);
    J.Rest(Brow,{Frame[0],Frame[1]});
    J.Rest(Lee,{Frame[0],Frame[1],Flank});
    auto Canopy=[&](int Id,const FSag& S,int Courses,double Sink)
    {
        for(int K=0;K<2;++K)
        {
            const double A=S.Run*.5*K,B=A+S.Run*.5;
            J.Chord(Id,S.At(0.,A),S.At(0.,B),440.,12.,Sink);
            J.Face(Id,S.At(-438.,A,-25.),S.At(438.,A,-25.),S.At(438.,B,-25.),S.At(-438.,B,-25.),-Up,Cedar,Cedar);
            // The two lengths of a rafter lap where the roof bends, so no gap opens below. The lower
            // one shows its end under the eave.
            const Vec Lap=(S.At(0.,B)-S.At(0.,A)).GetSafeNormal()*1.4;
            for(double X:{-230.,0.,230.})
                Spar(J,Id,S.At(X,A,-33.)-Lap,S.At(X,B,-33.)+(K?Vec::ZeroVector:Lap),7.,9.,1.8,Oak,K?2:0);
        }
        Tiles(J,Id,S,0.,S.Run,Courses,11,FVector2D(440.,440.),10.,Roof,Dice);
        Verge(J,Id,S,0.,S.Run,Courses,FVector2D(438.,438.),10.,14.,30.,Oak,Honey);
        J.Rod(Id,S.At(-446.,S.Run,3.),S.At(446.,S.Run,3.),11.,Trim,10);
        // A turned knob ends the eave roll over either gable.
        for(double End:{-1.,1.})
            Spun(J,Id,S.At(446.*End,S.Run,3.),{{11.4,-2.,Shade(Trim,.78f)},{12.9,1.2,Trim},{9.4,5.6,Shade(Trim,1.14f)},{0.,7.6,Shade(Trim,1.2f)}},10,
                 Facing(Vec(End,0,0)));
    };
    Canopy(Brow,Left,5,5.3);
    Canopy(Lee,Right,4,3.);
    J.Box(Brow,Vec(0,95,806),Vec(454,15,11),Oak);
    J.Rolled(Brow,Vec(0,95,819),Vec(458,8,4),Honey,2.6);
    for(double S:{-1.,1.})
    {
        // The ridge sweeps up into a horn at either end.
        Vec Horn[7];
        for(int K=0;K<7;++K)
            Horn[K]=Curve(Vec(430.*S,95,806),Vec(478.*S,95,804),Vec(508.*S,95,820),Vec(521.*S,95,854),K/6.);
        Limb(J,Brow,Horn,12.,6.,8,Trim,Shade(Trim,1.12f));
    }
    // Either sign stands in a saddle that closes over the brass of the ridge. The kettle covers
    // the top of its own.
    const FGlaze Copper(0xd98148,.3f,.58f,.08f);
    Seat(J,Brow,Vec(0,95,825.4),Kettle?FVector2D(24,19):FVector2D(16,17),Oak,Copper,!Kettle);
    if(Kettle)RoofKettle(J,Brow,Vec(0,95,849),Copper,Honey,Oak);
    else Sprig(J,Brow,Vec(0,95,853),Copper,Tips);

    // Three breakable lengths of roof over stone tea terraces.
    int Fall[3];
    for(int K=0;K<3;++K)
    {
        const double A=214.*K,B=A+214.;
        const int Id=Fall[K]=Kit.Panel(EPart::Roof,K==2?200:240);
        J.Chord(Id,Slide.At(0.,A),Slide.At(0.,B),338.-28.*K,12.,2.4);
        Tiles(J,Id,Slide,A,B,2,8,FVector2D(352.,268.),0.,Roof,Dice,K==2);
        Verge(J,Id,Slide,A,B,2,FVector2D(350.,266.),0.,12.,28.,Oak,Honey);
        for(int Q=0;Q<3;++Q)
        {
            const double D=A+36.+71.*Q;
            Spar(J,Id,Slide.At(-88.,D,6.),Slide.At(88.,D,6.),8.,5.,1.6,Cedar,3);
        }
    }
    J.Solid(Fall[0],Vec(0,-430,51),Vec(390,104,71),Slate);
    J.Box(Fall[0],Vec(0,-430,126),Vec(395,107,5),Shade(Slate,1.28f));
    J.Solid(Fall[1],Vec(0,-644,8),Vec(352,104,28),Slate);
    J.Box(Fall[1],Vec(0,-644,37),Vec(357,107,3),Shade(Slate,1.28f));
    for(double S:{-1.,1.})
    {
        Hedge(J,Fall[0],Vec(368.*S,-529,130),194.,21.,50.,Bush,Tips);
        Hedge(J,Fall[1],Vec(330.*S,-742,39),195.,19.,42.,Bush,Tips);
        // Each tray lies across the covers of two joints.
        Tray(J,Fall[1],Slide.At(198.*S,332.,11.),Facing(Slide.Normal(332.)),47.,Straw,S>0.?Tea:Tips);
        Tray(J,Fall[2],Slide.At(180.*S,528.,11.),Facing(Slide.Normal(528.)),43.,Straw,S>0.?Tips:Tea);
        // A square plate on the post seats the round foot of the lantern.
        Dressed(J,Fall[2],Vec(300.*S,-930,62.2),Vec(6,6,68.2),1.6,Oak);
        J.Rolled(Fall[2],Vec(300.*S,-930,131.2),Vec(9.4,9.4,2.6),Shade(Oak,1.2f),1.4);
        Lamp(J,Fall[2],Vec(300.*S,-930,156),20.,0.,Ember,Oak);
    }

    // The retired mill wheel. Each bucket now carries a hanging tea basket.
    const int Wheel=Kit.Panel(EPart::Timber,200);
    const Vec Axle(-20,392,205);
    const FQuat Edge=Facing(Vec::RightVector);
    J.Rest(Wheel,{Mill});
    // Two boarded faces, set back between the rims. The side towards the yard also
    // shows the inside of its rim.
    constexpr int Cogs=36;
    Spun(J,Wheel,Axle,{{0.,-19.,Cedar},{151.,-19.,Cedar}},Cogs,Edge);
    Spun(J,Wheel,Axle,{{151.,19.,Cedar},{0.,19.,Cedar}},Cogs,Edge);
    J.Turned(Wheel,Axle,32.,19.,149.,149.,Oak,Cogs,Edge);
    Spun(J,Wheel,Axle,{{180.,32.,Oak},{149.,32.,Oak}},Cogs,Edge);
    Spun(J,Wheel,Axle,{{149.,-32.,Oak},{180.,-32.,Oak}},Cogs,Edge);
    J.Turned(Wheel,Axle,-32.,32.,180.,180.,Oak,Cogs,Edge);
    Spun(J,Wheel,Axle,{{27.,-42.,Shade(Honey,.7f)},{27.,37.,Honey},{23.,43.,Shade(Honey,1.1f)},{0.,46.5,Honey}},18,Edge);
    J.Rod(Wheel,Vec(-20,321,205),Vec(-20,356,205),12.,Oak,10);
    for(int K=0;K<8;++K)
    {
        const FQuat Spoke=Nod(Phase+K*UE_DOUBLE_PI*.25);
        const Vec Dir=Spoke.GetAxisX(),Pan=Axle+Dir*156.+Vec(0,51,-34);
        if(K<2)J.Block(Wheel,Axle,Vec(148,38,148),Spoke);
        if(K<4)J.Box(Wheel,Axle,Vec(168,27,8),Oak,Spoke);
        J.Rolled(Wheel,Axle+Dir*190.,Vec(19,38,6),Trim,1.8,Spoke);
        const FGlaze Leaf=K%3?Tea:Tips;
        J.Turned(Wheel,Pan,0.,17.,21.,28.,Straw,10);
        Spun(J,Wheel,Pan,{{0.,0.,Shade(Straw,.6f)},{21.,0.,Shade(Straw,.7f)}},10);
        // One skin from the rolled rim to the crown of the heap.
        Spun(J,Wheel,Pan,{{27.6,15.2,Shade(Straw,.78f)},{29.4,17.,Shade(Straw,1.14f)},{26.4,16.,Shade(Leaf,.54f)},{16.6,18.2,Leaf},{0.,20.4,Shade(Leaf,1.14f)}},10);
        // It hangs by a bent withy from a peg in the rim of the wheel.
        const Vec Peg=Axle+Dir*156.,Hook[]={Peg+Vec(0,30,.4),Peg+Vec(0,56,1.8)};
        Vec Withy[6];
        for(int I=0;I<6;++I)
            Withy[I]=Pan+Vec(-26.4*FMath::Cos(I*UE_DOUBLE_PI/5.),0,16.+23.*FMath::Sin(I*UE_DOUBLE_PI/5.));
        Limb(J,Wheel,Hook,2.1,1.9,4,Oak,Oak);
        Limb(J,Wheel,Withy,1.5,1.5,3,Shade(Straw,.72f),Shade(Straw,.72f));
    }

    // Furniture stands against walls, clear of the lane between both doors.
    const int Vat=Kit.Panel(EPart::Prop,110),Drawers=Kit.Panel(EPart::Prop),Rolls=Kit.Panel(EPart::Prop);
    J.Solid(Vat,Vec(-255,-243,37),Vec(80,45,39),Cedar);
    J.Box(Vat,Vec(-255,-243,58),Vec(82,47,5),Honey);
    J.Decal(Vat,Vec(-255,-243,77.2),Vec(72.6,37.6,0),Up,FGlaze(0xf6ecd6,.2f,0.f,.06f));
    // A rolled rim keeps the pulp in. The mould lies across it with a wet sheet.
    Kerb(J,Vat,Vec(-255,-243,76),FVector2D(80,45),5.,{{.6,-5.,Shade(Cedar,.8f)},{1.8,-.6,Cedar},{1.,3.6,Shade(Cedar,1.14f)},
        {-2.4,4.6,Shade(Cedar,1.16f)},{-7.,4.,Cedar},{-8.6,0.,Shade(Cedar,.55f)}});
    Kerb(J,Vat,Vec(-222,-243,83.6),FVector2D(28,42),1.6,{{-.4,-3.,Shade(Oak,.7f)},{0.,2.,Shade(Oak,1.2f)},{-1.2,3.,Shade(Oak,1.4f)},
        {-3.8,3.,Shade(Oak,1.3f)},{-5.,.6,Shade(Oak,.7f)}});
    J.Decal(Vat,Vec(-222,-243,84.6),Vec(23.4,37.4,0),Up,Washi);
    J.Solid(Drawers,Vec(-135,207,78),Vec(75,82,80),Oak);
    for(int K=0;K<9;++K)
    {
        const Vec Pull(-135.+(K%3-1)*48.,124.6,30.+(K/3)*49.);
        Front(J,Drawers,Pull,21.,21.,-1.,Shade(Cedar,1.f+.09f*((K*5)%3)),Honey);
    }
    J.Decal(Drawers,Vec(-58.8,207,78),Vec(0,70,66),Vec::ForwardVector,Cedar);
    J.Solid(Rolls,Vec(240,-262,93),Vec(92,30,95),Oak);
    for(int K=0;K<12;++K)
    {
        const double Z=34.+(K/4)*56.;
        if(K%4==0)J.Decal(Rolls,Vec(240,-230.8,Z),Vec(85,0,23),Vec::RightVector,Shade(Oak,.42f));
        const FGlaze Paper=K%5==2?Trim:Washi;
        // Each roll stands out of its rack a little, soft at the edge and hollow at the core.
        Spun(J,Rolls,Vec(180.+(K%4)*40.,-229.4,Z-5.),{{15.9,-.6,Shade(Paper,.72f)},{14.6,3.,Paper},{4.8,2.,Shade(Paper,.86f)},{0.,-.2,Shade(Paper,.3f)}},12,
             Facing(Vec::RightVector));
    }
    const int Table=Kit.Panel(EPart::Prop);
    const Vec Setting(-235,-200,310);
    J.Rest(Table,{Deck});
    Kit.Pavilion(Deck,J.Mirror(Slide.At(0.,642.)),J.Mirror(Slide.At(0.,0.)),
                 {Frame[0],Frame[1],Flank,Gate,Brow,Lee,Wheel,Table},{Fall[0],Fall[1],Fall[2]});
    J.Solid(Table,Setting+Vec(0,0,21),Vec(46,46,21),Oak);
    // Its board has round corners and a soft edge.
    Kerb(J,Table,Setting+Vec(0,0,45),FVector2D(54,54),8.,{{-3.4,-4.,Shade(Cedar,.52f)},{-.4,-2.8,Shade(Cedar,.78f)},{0.,.4,Cedar},
        {-.6,2.8,Shade(Cedar,1.12f)},{-2.4,4.,Cedar}},true);
    // A glazed pot with a melon belly, and two cups.
    const Vec Brew=Setting+Vec(-8,0,49);
    Spun(J,Table,Brew,{{11.,0.,Shade(Roof,.62f)},{16.8,4.,Roof},{17.2,8.6,Shade(Roof,1.12f)},{12.6,14.6,Roof},{8.,16.6,Shade(Roof,.86f)}},
         14,FQuat::Identity,.05);
    Spun(J,Table,Brew,{{9.,16.,Shade(Roof,.66f)},{7.4,18.4,Shade(Roof,1.3f)},{2.2,20.2,Shade(Roof,1.15f)},{3.2,22.6,Shade(Roof,1.35f)},
        {0.,24.4,Shade(Roof,1.2f)}},10);
    Vec Spout[6],Grip[7];
    for(int K=0;K<6;++K)Spout[K]=Brew+Curve(Vec(12,0,5),Vec(23,0,5),Vec(22,0,13),Vec(32,0,17),K/5.);
    for(int K=0;K<7;++K)Grip[K]=Brew+Curve(Vec(-12,0,13),Vec(-31,0,20),Vec(-31,0,0),Vec(-14,0,4),K/6.);
    Limb(J,Table,Spout,3.8,1.9,8,Roof,Shade(Roof,1.2f));
    Limb(J,Table,Grip,1.7,1.5,6,Roof,Roof);
    // The spout ends in a lip round a dark mouth.
    Spun(J,Table,Spout[5],{{1.8,-1.,Shade(Roof,1.1f)},{2.8,.8,Shade(Roof,1.3f)},{2.1,1.9,Shade(Roof,1.1f)},{1.6,1.5,Shade(Roof,.3f)},{0.,1.5,Shade(Roof,.2f)}},8,
         Facing(Vec(10,0,4).GetSafeNormal()));
    // The cups have a wall and a soft lip, and the tea in them lies level.
    const FGlaze Brewed(Tea.Color,.26f);
    for(double S:{-1.,1.})
        Spun(J,Table,Setting+Vec(24,24.*S,49),{{4.6,0.,Shade(Washi,.66f)},{7.,3.6,Shade(Washi,.94f)},{8.1,8.2,Washi},{7.7,9.2,Shade(Washi,1.04f)},
            {7.,8.5,Shade(Washi,.92f)},{6.2,6.6,Shade(Washi,.74f)},{6.2,6.6,Brewed},{0.,6.7,Shade(Brewed,1.12f)}},12);
    Cushion(J,Table,Vec(-235,-122,315.6),Vec(26,26,6.6),Trim);
    Cushion(J,Table,Vec(-152,-200,315.6),Vec(26,26,6.6),Shade(Roof,1.1f));

    // Fresh paper dries on a light rack. It hides you, then tears away.
    const double RackX=RackBehind?-625.:625.;
    const int Rack=Kit.Panel(EPart::Timber,75);
    J.Block(Rack,Vec(RackX,250,88),Vec(8,116,94));
    for(double Y:{138.,362.})Dressed(J,Rack,Vec(RackX,Y,88),Vec(7,6,96),1.6,Oak,2);
    for(double Z:{16.,178.})Dressed(J,Rack,Vec(RackX,250,Z),Vec(9,122,Z<99.?16.:6.),1.6,Cedar,3);
    for(int K=-1;K<=1;++K)
    {
        // Each page hangs straight from the rail. Below that it bellies out, its sides fall
        // back and its foot curls a little.
        const double Y=250.+K*72.,Bow=RackX+K*4.;
        Drape(J,Rack,6,4,[&](double U,double W)
        {
            const double Beside=2.*W-1.,Loose=U*(2.-U);
            const double Curl=6.*FMath::Sin(UE_DOUBLE_PI*U)-3.4*Loose*Beside*Beside-5.2*U*U*U*Beside;
            return Vec(FMath::Lerp(Bow,RackX,U)+Curl,Y+33.*Beside,172.-140.*U);
        },[&](double U,double W){return Shade(Washi,float(1.02-.13*U-.07*FMath::Square(2.*W-1.)));},Vec::ForwardVector);
    }

    // Front hood, brackets and lanterns belong to the wall that holds them.
    const FQuat Pitch=Nod(.36);
    J.Block(Bay[0],Vec(421,-90,283),Vec(54,126,6),Pitch);
    for(int K=-2;K<=2;++K)
    {
        const Vec Strip(421,-90.+K*50.4,283);
        if(!Canvas)
        {
            J.Rolled(Bay[0],Strip,Vec(54,25.2,K%2?4.5:7.),Shade(Roof,K%2?.88f:1.1f),1.8,Pitch);
            continue;
        }
        // A stripe of canvas sags from the wall to the rail and fills between its seams.
        Drape(J,Bay[0],4,4,[&](double U,double W)
        {
            const double Lift=3.-9.*U*(1.-U)+3.8*FMath::Sin(UE_DOUBLE_PI*U)*FMath::Sin(UE_DOUBLE_PI*W);
            return Strip+Pitch.RotateVector(Vec(54.*(2.*U-1.),25.2*(2.*W-1.),Lift));
        },[&](double U,double W){return Shade(K%2?Washi:Trim,float(.8+.12*U+.18*FMath::Sin(UE_DOUBLE_PI*W)));},Up);
    }
    J.Rolled(Bay[0],Vec(472,-90,262),Vec(4,129,6),Honey,2.4);
    for(double Y:{-208.,28.})
    {
        // The arm goes from inside the wall into the rail of the hood.
        Spar(J,Bay[0],Vec(370,Y,230.7),Vec(470,Y,261.6),5.,5.,1.4,Oak);
        Lamp(J,Bay[0],Vec(440,Y,212),20.,17.,Ember,Oak,6.9);
    }
    Spar(J,Bay[1],Vec(-370,28,258),Vec(-419,28,258),4.,4.,1.2,Oak,2);
    Lamp(J,Bay[1],Vec(-410,28,222),17.,12.,Ember,Oak,1.25);
    Lamp(J,Deck,Vec(-150,15,246),17.,21.,Ember,Oak,.25);
    Lamp(J,Brow,Vec(40,60,640),27.,80.,Ember,Oak);
    for(int K=0;K<4;++K)
    {
        // Sprays of tea hung up to dry. Their folds are the leaves.
        const Vec Bunch(-316.+K*42.,-268,236.-5.*(K%2));
        const FGlaze Leaf=K%2?Tea:Shade(Tea,.76f);
        Spun(J,Deck,Bunch,{{0.,0.,Shade(Leaf,.5f)},{11.,1.6,Shade(Leaf,.7f)},{13.6,11.,Leaf},{8.6,32.,Shade(Leaf,1.1f)},{3.,54.,Leaf}},
             10,FQuat::Identity,.16);
    }

    // Everyday things on walls that were bare. They are only seen and belong to the wall that
    // holds them. Nothing here rolls the dice: the choices made above decide what differs.
    {
        const FQuat Out=Facing(Vec::RightVector);
        const int Turn=int(Kettle)+2*int(Canvas);
        // A scroll of the mill's own paper hangs over the chest: one ring from a full brush,
        // and the seal of the house below it.
        const Vec Scroll(-40,-296.6,196);
        J.Decal(Cheek,Scroll,Vec(23,0,62),Vec::RightVector,Washi);
        for(double Z:{-1.,1.})J.Decal(Cheek,Scroll+Vec(0,.3,54.*Z),Vec(23,0,8),Vec::RightVector,Z>0.?Trim:Shade(Trim,.84f));
        for(double Z:{-64.,64.})J.Box(Cheek,Scroll+Vec(0,1.4,Z),Vec(27,2,2),Oak);
        Spun(J,Cheek,Scroll+Vec(0,.5,4),{{15.,0.,Kettle?Shade(Roof,.7f):Oak},{10.6,0.,Kettle?Roof:Shade(Oak,1.3f)}},12,Out);
        J.Decal(Cheek,Scroll+Vec(14,.5,-34),Vec(3.4,0,3.4),Vec::RightVector,Shade(Trim,1.1f));
        // The pickers' hats hang beside it, each with a band of its own.
        for(int K=0;K<2;++K)
        {
            const FGlaze Band=K?Trim:Shade(Roof,1.2f);
            Spun(J,Cheek,Vec(-134.+40.*K,-297.6,(K?168.:206.)+30.*Phase),{{25.6,.4,Shade(Straw,.64f)},{14.,6.4,Shade(Straw,1.1f)},{14.,6.4,Band},
                {11.6,7.5,Band},{11.6,7.5,Straw},{0.,12.6,Shade(Straw,1.16f)}},12,Out);
        }
        // On the other side a shelf of caddies, in an order of its own, under a withering sieve.
        const FGlaze* Tins[]={&Roof,&Honey,&Trim,&Copper};
        J.Rolled(Cheek,Vec(82,-289,150),Vec(52,9,2.4),Cedar,1.2);
        for(double X:{40.,124.})J.Box(Cheek,Vec(X,-291,143),Vec(2.2,7,5),Oak);
        for(int K=0;K<4;++K)
        {
            const FGlaze& Tin=*Tins[(K+Turn)%4];
            const double R=6.6+1.4*((K+Turn)%2),H=13.+4.*((K*3+Turn)%3);
            Spun(J,Cheek,Vec(46.+24.*K,-289,152.4),{{R,0.,Shade(Tin,.7f)},{R,H,Tin},{R,H,Shade(Tin,1.3f)},{0.,H+3.2,Shade(Tin,1.3f)}},8);
        }
        Spun(J,Cheek,Vec(82,-298,222.+30.*Phase),{{27.,0.,Shade(Straw,.7f)},{28.4,3.,Straw},{26.2,4.4,Shade(Straw,1.14f)},{24.6,2.,Shade(Straw,.5f)},
            {0.,2.,Shade(Straw,.7f)}},14,Out);
        // By the street door the picking basket hangs on its strap, with the morning's leaves
        // still in it. It stays 40 cm clear of the doorway.
        const Vec Pick(374,-252,112),Strap[]={Pick+Vec(2,-17,45),Pick+Vec(1,0,86),Pick+Vec(2,17,45)};
        const FGlaze Leaf=Kettle?Tea:Tips;
        Spun(J,Jamb[0],Pick,{{12.6,0.,Shade(Straw,.6f)},{18.,44.,Straw},{19.2,46.,Shade(Straw,1.14f)},{17.,46.6,Shade(Straw,.8f)},
            {17.,46.6,Shade(Leaf,.6f)},{9.,49.6,Leaf},{0.,51.4,Shade(Leaf,1.14f)}},10,FQuat::Identity,.05);
        Limb(J,Jamb[0],Strap,1.3,1.3,4,Oak,Oak);
        J.Box(Jamb[0],Pick+Vec(1,0,87),Vec(5,1.8,1.8),Oak);
    }

    Kit.Chest(J.Mirror(Vec(-40,-232,0)),J.Hand*UE_DOUBLE_HALF_PI);
    Kit.Chest(J.Mirror(Vec(280,-100,310)),UE_DOUBLE_PI,Deck);
    J.Walk({Vec(-1180,-90,0),Vec(-360,-90,0),Vec(-40,-90,0)});
    // In by the street door, up the stair, then down and back up the roof.
    J.Walk({Vec(1180,-90,0),Vec(360,-90,0),Vec(270,-60,0),Vec(270,205,0),Vec(195,205,0),
            Vec(-220,205,310),Vec(-284,205,310),Vec(-284,-20,310),Vec(0,-150,310),Vec(0,-322,310),
            Slide.At(0.,214.),Slide.At(0.,428.),Slide.At(0.,642.),Vec(0,-1150,0),
            Slide.At(0.,642.),Slide.At(0.,428.),Slide.At(0.,214.),
            Vec(0,-322,310),Vec(0,-150,310),Vec(140,-100,310)});
}

// An elliptical barrel. Angle zero is the eave on +Y and PI the one on -Y.
struct FVault
{
    double Wide,Tall,Base;
    Vec At(double X,double A,double Out=0.) const
    {
        return Vec(X,(Wide+Out)*FMath::Cos(A),Base+(Tall+Out)*FMath::Sin(A));
    }
    Vec Normal(double A) const
    {
        return Vec(0,FMath::Cos(A)/Wide,FMath::Sin(A)/Tall).GetSafeNormal();
    }
    double Over(double Y,double Out) const
    {
        return Base+(Tall+Out)*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Y/(Wide+Out))));
    }
};

// A coloured patch, measured along the ridge and around the back.
struct FBlaze
{
    double X,Round,Long,Broad;
};

// One bay is five staggered columns. Colour depends only on position, so
// the two halves of a scale agree where neighbouring panels meet.
static void Scales(const FJoiner& J,int Id,const FVault& Arch,double X0,bool Far,const FBlaze (&Marks)[3],FGlaze Silver,FGlaze Coral)
{
    // Tip, right shoulder, covered head and left shoulder of one scale. Its hem is
    // round, and lit as if it curled away at the rim.
    static constexpr double Across[]={0.,.25,.44,.5,.5,-.5,-.5,-.44,-.25};
    static constexpr double Along[]={0.,.08,.32,.66,1.66,1.66,.66,.32,.08};
    static constexpr double Raise[]={10.,9.6,8.3,6.2,1.,1.,6.2,8.3,9.6};
    static constexpr float Light[]={1.2f,1.16f,1.04f,.88f,.45f,.45f,.88f,1.04f,1.16f};
    constexpr int Points=int(UE_ARRAY_COUNT(Across));
    constexpr int Rows=8,Columns=5;
    constexpr double Width=106.,Step=UE_DOUBLE_HALF_PI/Rows;
    if(!J.Drawn)return;
    auto& Mesh=J.Kit.Art(Id);
    const bool Flip=Far!=(J.Hand>0.);
    for(int Row=0;Row<Rows;++Row)for(int Col=0;Col<Columns+Row%2;++Col)
    {
        const double Middle=X0+(Col+.5-.5*(Row%2))*Width;
        const double Round=(Rows-Row-.5)*81.*(Far?-1.:1.);
        bool Marked=false;
        for(const FBlaze& M:Marks)
            Marked|=FMath::Square((Middle-M.X)/M.Long)+FMath::Square((Round-M.Round)/M.Broad)<1.;
        const double Grain=FMath::Abs(FMath::Sin(Middle*.1731+Round*.0917));
        const FGlaze Tone=Shade(Marked?Coral:Silver,float(.87+.2*Grain));
        const int K=Mesh.P.Num();
        for(int I=0;I<Points;++I)
        {
            const double Up=FMath::Min(UE_DOUBLE_HALF_PI,(Row+Along[I])*Step-.03),A=Far?UE_DOUBLE_PI-Up:Up;
            const double X=FMath::Clamp(Middle+Across[I]*Width,X0,X0+Columns*Width);
            const Vec N=Arch.Normal(A),Down=Vec(0,N.Z,-N.Y)*(Far?-1.:1.);
            const Vec Out=(N+Vec(.28*Across[I],0,0)+Down*(.15*FMath::Max(0.,1.-1.5*Along[I]))).GetSafeNormal();
            Mesh.Vertex(J.World(Arch.At(X,A,Raise[I])),J.Light(Out),Shade(Tone,Light[I]));
        }
        for(int I=1;I+1<Points;++I)
        {
            if(Flip)Mesh.Tri(K,K+I,K+I+1);
            else Mesh.Tri(K,K+I+1,K+I);
        }
    }
}

// A closed rib following the arch, for bargeboards, bands and rafters. The light
// bends on along all of it. Metal runs in one strip. Timber keeps a polygon to
// every step, because the engraver lays its grain along those. Over and Under
// leave out a side that lies against something.
static void Band(const FJoiner& J,int Id,const FVault& Arch,double X0,double X1,double In,double Out,
                 double From,double To,int Steps,FGlaze G,FGlaze Rim,bool Over=true,bool Under=true)
{
    if(!J.Drawn)return;
    // One side, between two lines that follow the arch. Up is how much of its light
    // comes from there, and Flank the rest.
    auto Side=[&](double XA,double LiftA,double XB,double LiftB,double Up,double Flank,const FGlaze& Coat)
    {
        auto Turn=[&](int K){return FMath::Lerp(From,To,double(K)/Steps);};
        auto Look=[&](double A){return Arch.Normal(A)*Up+Vec(Flank,0,0);};
        auto& Mesh=J.Kit.Art(Id);
        const int Base=Mesh.P.Num();
        for(int K=0;K<=Steps;++K)
        {
            const double A=Turn(K);
            if(Coat.Metal<.2f)
            {
                if(!K)continue;
                const double B=Turn(K-1);
                J.Lit(Id,Arch.At(XA,B,LiftA),Arch.At(XB,B,LiftB),Arch.At(XB,A,LiftB),Arch.At(XA,A,LiftA),Look(B),Look(A),Coat,Coat);
                continue;
            }
            Mesh.Vertex(J.World(Arch.At(XA,A,LiftA)),J.Light(Look(A)),Coat);
            Mesh.Vertex(J.World(Arch.At(XB,A,LiftB)),J.Light(Look(A)),Coat);
            if(K)Patch(Mesh,Base+K*2,Base+K*2+1,Base+K*2-1,Base+K*2-2);
        }
    };
    if(Over)Side(X0,Out,X1,Out,1.,0.,Rim);
    if(Under)Side(X0,In,X1,In,-1.,0.,G);
    Side(X0,Out,X0,In,0.,-1.,G);
    Side(X1,Out,X1,In,0.,1.,G);
}

// One smooth line through a few marks, which are listed in order either way. X is held
// between the first of them and the last.
template<int Count>
static double Through(const double (&Mark)[Count][2],double X)
{
    constexpr int Last=Count-1;
    const double Way=Mark[Last][0]<Mark[0][0]?-1.:1.;
    int K=0;
    while(K<Last-1 && (X-Mark[K+1][0])*Way>0.)++K;
    auto Lean=[&](int I)
    {
        const int P=FMath::Max(I-1,0),Q=FMath::Min(I+1,Last);
        return (Mark[Q][1]-Mark[P][1])/(Mark[Q][0]-Mark[P][0]);
    };
    const double Run=Mark[K+1][0]-Mark[K][0],Gain=Mark[K+1][1]-Mark[K][1],T=FMath::Clamp((X-Mark[K][0])/Run,0.,1.);
    const double M=Lean(K)*Run,N=Lean(K+1)*Run;
    return Mark[K][1]+T*(M+T*(3.*Gain-2.*M-N+T*(M+N-2.*Gain)));
}

// The height of the sail on the ridge. It runs on from the front half of the roof to
// the rear one.
static double Crest(double X)
{
    static constexpr double Mark[][2]={{250.,5.},{150.,44.},{55.,58.},{-40.,54.},{-170.,42.},{-300.,25.},{-430.,5.}};
    return Through(Mark,X);
}

// A sewn silk carp caught in one slow bend. Its mouth faces local +X. If there is a Pin it
// flies from that, on a bridle of three cords.
static void Carp(const FJoiner& J,int Id,Vec Mouth,FQuat Q,double R,FGlaze Silk,FGlaze Belly,FGlaze Fin,const Vec* Pin=nullptr)
{
    if(!J.Drawn)return;
    constexpr double Tiny=.004;
    // Silk has a sheen. Only the first corners of a piece stay as dull as paper, and by those
    // the engraver knows that it has to leave the rest of it smooth.
    FGlaze Satin=Belly;
    Satin.Rough=.55f;
    Silk.Rough=.55f;
    // How stout it is from the cheeks to the root of the tail. The outer marks only lend
    // the line its slope.
    static constexpr double Stout[][2]={{-.04,.6},{.02,.735},{.1,.915},{.2,1.},{.27,.994},{.335,.978},{.4,.945},{.5,.842},{.6,.7},{.7,.557},{.8,.42},
        {.9,.295},{1.,.19},{1.1,.1}};
    auto Spine=[&](double U){return Vec(-6.2*U,.55*FMath::Sin(U*4.6),.34*FMath::Sin(U*3.4)-.3*U);};
    auto On=[&](Vec P){return Mouth+Q.RotateVector(P*R);};
    // The skin at U along the body and at an angle that goes from one flank over the back
    // to the other. It is pressed flat towards the tail.
    auto Skin=[&](double U,double A)
    {
        const double Press=FMath::Clamp((U-.7)/.3,0.,1.);
        return Spine(U)+Vec(0,(.8-.42*Press*Press)*FMath::Cos(A),FMath::Sin(A))*Through(Stout,U);
    };
    auto Across=[&](double U,double A){return (Skin(U,A+Tiny)-Skin(U,A-Tiny)).GetSafeNormal();};
    auto Look=[&](double U,double A){return ((Skin(U+Tiny,A)-Skin(U-Tiny,A))^Across(U,A)).GetSafeNormal();};

    // Stuffed lips, from the throat round to a root within the cheeks: how far along, how
    // stout, and how much light they get. Lips and cheeks sink into each other, and that
    // leaves a crease between them without a gap.
    static constexpr double Lip[][3]={{.06,.53,.3},{-.0266,.625,1.},{-.0323,.69,1.06},{-.0266,.757,1.04},{.006,.79,1.},{.08,.66,.5}};
    constexpr int Stuffed=16;
    Hull(J,Id,int(UE_ARRAY_COUNT(Lip)),Stuffed,[&](int K,int I)
    {
        const double A=I*UE_DOUBLE_TWO_PI/Stuffed;
        return On(Spine(Lip[K][0])+Vec(0,.8*FMath::Cos(A),FMath::Sin(A))*Lip[K][1]);
    },[&](int K,int){return Shade(K?Satin:Belly,float(Lip[K][2]));});
    // The gullet is dark, and nobody looks through it into the lining.
    Spun(J,Id,On(Spine(.1)),{{.62*R,0.,Shade(Belly,.14f)},{0.,-.08*R,Shade(Belly,.08f)}},14,Facing(Q.GetAxisX()));

    // The body behind them, up to the point that closes the root of the tail. On either
    // flank a welt covers the seam where the belly is sewn on. That is three columns wide,
    // and between the two there are seven even steps over the back and as many below.
    static constexpr double Ring[]={.02,.06,.12,.2,.3,.4,.5,.6,.7,.8,.9,1.,1.012};
    constexpr int Rings=int(UE_ARRAY_COUNT(Ring)),Sides=18;
    auto Welt=[&](double U){return .055/Through(Stout,U);};
    auto Bearing=[](int I,double W)
    {
        if(I<3)return I*W;
        if(I<9)return FMath::Lerp(2.*W,UE_DOUBLE_PI-2.*W,(I-2)/7.);
        return I<12?UE_DOUBLE_PI+(I-11)*W:UE_DOUBLE_PI*(1.+(I-11)/7.);
    };
    // The seam behind the cheeks is cut in a curve.
    auto Gill=[](double A){return .2+.03*FMath::Max(0.,FMath::Sin(A));};
    // What is sewn in behind ring K and after column I: 0 is white, 1 is dyed and 2 is a
    // welt. The head is white all round.
    auto Cloth=[](int K,int I){return I<2 || I==9 || I==10?2:I>10 || K<3?0:1;};
    // Every cloth has corners of its own where it meets another, so a dye ends in a clean
    // line, but the light runs on across it. The engraver takes them all for one shape,
    // because they are laid before the first triangle.
    auto& Mesh=J.Kit.Art(Id);
    int Spot[Rings][Sides][3]={};
    for(int K=0;K<Rings;++K)for(int I=0;I<Sides;++I)
    {
        const bool Tip=K+1==Rings,Edged=I%9<3;
        const double Thick=Through(Stout,Ring[K]),A=Bearing(I,Welt(Ring[K])),U=K==3?Gill(A):Ring[K];
        const Vec Out=Tip?Vec(-1,0,0):Look(U,A);
        Vec Place=Tip?Spine(U):Skin(U,A);
        // The welt is as round as a cord, so its light turns over from one side to the other.
        // It rises where it leaves the lips. The back lies a little deeper below the scales.
        const double Lean=Edged?I%9-1.:0.;
        if(Edged && Lean==0. && K && !Tip)Place+=Out*(.028*FMath::Min(1.,2.5*Thick));
        if(!Edged && I<9 && K>3 && K<9)Place-=Out*.035;
        const Vec Cord=Tip?Out:(Out+Across(U,A)*(.9*Lean)).GetSafeNormal();
        const int Before=(I+Sides-1)%Sides;
        for(int Which=0;Which<3;++Which)
        {
            const bool Behind=!Tip && (Cloth(K,I)==Which || Cloth(K,Before)==Which);
            const bool Ahead=K>0 && (Cloth(K-1,I)==Which || Cloth(K-1,Before)==Which);
            if(!Behind && !Ahead)continue;
            // The back is in the shade of the scales, and comes out of that behind the last of them.
            FGlaze Dye=Shade(K?Satin:Belly,K?float(1.-.17*FMath::Square(FMath::Min(0.,FMath::Sin(A)))):.66f);
            if(Which==2)Dye=Shade(Silk,Lean==0.?.86f:.5f);
            else if(Which==1)Dye=Shade(Silk,K<9?.46f:K<10?.7f:I==5 || I==6?1.1f:1.f);
            Spot[K][I][Which]=Mesh.P.Num();
            Mesh.Vertex(J.World(On(Place)),J.Light(Q.RotateVector(Which==2?Cord:Out)),Dye);
        }
    }
    for(int K=1;K<Rings;++K)for(int I=0;I<Sides;++I)
    {
        const int Next=(I+1)%Sides,Which=Cloth(K-1,I);
        Patch(Mesh,Spot[K-1][I][Which],Spot[K-1][Next][Which],Spot[K][Next][Which],Spot[K][I][Which]);
    }
    // Another welt goes over the seam behind the cheeks, from flank to flank.
    Drape(J,Id,8,2,[&](double U,double W)
    {
        const double A=UE_DOUBLE_PI*FMath::Lerp(.02,.98,U),Far=Gill(A)+.022*(W-.5);
        const double Round=FMath::Min(1.,8.*FMath::Min(U,1.-U))*(1.-FMath::Square(2.*W-1.));
        return On(Skin(Far,A)+Look(Far,A)*(.056*Round-.02));
    },[&](double,double W){return Shade(Silk,W==.5?.86f:.5f);},Vec::UpVector);

    // Scales of padded silk, after the pattern of those on the roof. The hem of each lies over
    // the roots of the next course and fades to white. They are laid in halves, because every
    // other course begins and ends with half a scale, which goes in below a welt.
    static constexpr double Course[]={.315,.4,.48,.555,.625,.69,.75,.8};
    // The middle of a scale, then its hem from the tip to the shoulder, and its root: how far to
    // the side and how far up, by shares of its breadth and of the course, how proud it lies, how
    // much light it gets, and how much white there is in it, or below zero how much of the dye.
    static constexpr double Cut[][5]={{0.,.66,.022,.98,0.},{0.,0.,.03,1.1,.34},{.25,.08,.029,1.08,.32},{.44,.32,.025,1.,.22},
        {.5,.66,.017,.84,.08},{.5,1.66,-.012,.46,-.35},{0.,1.66,-.012,.46,-.35}};
    constexpr int Ranks=8;
    for(int Row=0;Row<int(UE_ARRAY_COUNT(Course));++Row)for(int Cell=0;Cell<Ranks;++Cell)
    {
        const double Deep=Row?Course[Row]-Course[Row-1]:.085;
        const int Mid=Cell+(Cell+Row+1)%2,First=Mesh.P.Num();
        // A white saddle on the back only reaches down one side.
        const bool Pale=FMath::Square((Course[Row]-.5*Deep-.5)/.11)+FMath::Square((double(Mid)/Ranks-.15)/.45)<1.;
        for(const auto& P:Cut)
        {
            const double Side=Mid>Cell?-1.:1.,Share=(Mid+2.*Side*P[0])/Ranks,Far=Course[Row]-P[1]*Deep;
            const double A=FMath::Lerp(Welt(Far),UE_DOUBLE_PI-Welt(Far),Share),U=FMath::Max(Far,Gill(A));
            const Vec Out=Look(U,A),Bent=Out+Across(U,A)*(.6*Side*P[0])-Vec(.24*FMath::Max(0.,1.-1.5*P[1]),0,0);
            const FGlaze Dye=Shade(Blend(Pale?Satin:Silk,P[4]<0.?Silk:Satin,FMath::Abs(P[4])),float(P[3]));
            Mesh.Vertex(J.World(On(Skin(U,A)+Out*(P[2]*(Share<.01 || Share>.99?.5:1.)))),J.Light(Q.RotateVector(Bent.GetSafeNormal())),Dye);
        }
        for(int K=1;K<6;++K)Facet(Mesh,First,First+K,First+K+1);
    }

    // Every fin hangs from a rough hem, which tells the engraver that it is yarn. Soft pleats
    // run out from there. They are only in the light, as those of the sail on the roof are.
    auto Sewn=[&](double U)
    {
        FGlaze Dye=Blend(Silk,Fin,U);
        if(U<=0.)Dye.Rough=.95f;
        return Dye;
    };
    const Vec End=Spine(1.),Flank=Spine(.28);
    for(double S:{-1.,1.})
    {
        // One lobe of the tail, from the notch out to its long edge.
        Drape(J,Id,5,4,[&](double U,double W)
        {
            const Vec Notch(-1.3*U,.2*U,.12*S*U);
            const Vec Edge=Curve(Vec(0,0,.2*S),Vec(-.6,.06,.26*S),Vec(-1.3,.2,.8*S),Vec(-2.15,.4,1.28*S),U);
            return On(End+FMath::Lerp(Notch,Edge,W)+Vec(.3*U*U,.14*U,0)*FMath::Sin(UE_DOUBLE_PI*W)+
                      Vec(0,.018*U*FMath::Sin(4.*UE_DOUBLE_PI*W),0));
        },[&](double U,double){return Sewn(U);},Vec::RightVector);
        // The fin on this flank droops, and narrows to a round tip.
        Drape(J,Id,4,3,[&](double U,double W)
        {
            const double Slim=.5+(W-.5)*(1.-.5*U*U*U);
            const Vec Hem=FMath::Lerp(Vec(.2,.66*S,-.3),Vec(-.7,.64*S,-.4),Slim);
            const Vec Tip=FMath::Lerp(Vec(-.5,1.52*S,-.92),Vec(-1.2,1.46*S,-1.),Slim);
            return On(Flank+FMath::Lerp(Hem,Tip,U)+Vec(0,0,U*(.16*FMath::Sin(UE_DOUBLE_PI*W)+.014*FMath::Sin(3.*UE_DOUBLE_PI*W))));
        },[&](double U,double){return Sewn(U);},Vec::UpVector);
        // An eye lies flat on either cheek. The dark of it starts in a clean line on the white.
        const FGlaze Iris(0x35223a,.3f);
        const double Brow=S>0.?.34:UE_DOUBLE_PI-.34;
        const Vec Cheek=On(Skin(.1,Brow)),Stare=Q.RotateVector(Look(.1,Brow)),Rise=(Vec::UpVector-Stare*Stare.Z).GetSafeNormal();
        Spun(J,Id,Cheek,{{.3*R,-.09*R,Shade(Belly,.72f)},{.26*R,.027*R,Belly},{.17*R,.067*R,Belly},{.17*R,.067*R,Iris},{0.,.112*R,Iris}},14,
             Facing(Stare));
        // A glint sits high in it, as in the eyes of the roof.
        Spun(J,Id,Cheek+Stare*(.1*R)+Rise*(.07*R),{{.045*R,-.02*R,Belly},{.036*R,.008*R,Belly},{0.,.014*R,Belly}},6,Facing(Stare));
    }
    // The fin on the back. Its rows stand closer together in front, where it rises.
    Drape(J,Id,7,2,[&](double U,double W)
    {
        const double Far=FMath::Pow(U,1.5),Tall=.72*FMath::Sin(UE_DOUBLE_PI*FMath::Pow(.94*Far+.03,.6));
        return On(Spine(.17+.42*Far)+Vec(-.34*Far*W,.03*W*FMath::Sqrt(U)*FMath::Sin(7.*UE_DOUBLE_PI*U),FMath::Lerp(.94,.6,Far)-.06*(1.-W)+W*Tall));
    },[&](double,double W){return Sewn(W);},Vec::RightVector);
    // The cords of the bridle go in through the crest of the lips.
    for(int K=0;Pin && K<3;++K)
    {
        const double A=UE_DOUBLE_HALF_PI+K*UE_DOUBLE_TWO_PI/3.;
        const Vec Cord=On(Spine(-.027)+Vec(0,.8*FMath::Cos(A),FMath::Sin(A))*.69)-*Pin;
        J.Turned(Id,*Pin,0.,Cord.Size(),1.,1.,Shade(Belly,.7f),4,Facing(Cord.GetSafeNormal()));
    }
}

// A workshop for festival carp. The roof is the maker's best sign. From the
// air it reads as one silver carp, marked in coral, resting by its pond.
// The upstairs dye samples hang from the last two roof ribs. Each set
// shares the room's silk palette, but the folds, cut and stitching change.
// All non-solid decoration belongs to the support that would carry it away.
static void DyeLoft(const FJoiner& J,int Loft,int Hood,int Bolt,bool Reversed,FGlaze Main,FGlaze Accent,
                    FGlaze Washi,FGlaze Oak,FGlaze Copper)
{
    if(!J.Drawn)return;
    const FGlaze Edge(0xffdf93,.54f,.11f,.13f),Ink(0x242744,.79f),Rose(0xff937e,.67f,0.f,.09f);
    const FGlaze Dark=Blend(Ink,Main,.28),Thread=Blend(Washi,Main,.57);
    const Vec Inside(0,-1,0),Up=Vec::UpVector;
    const double Sign=Reversed?-1.:1.;
    const double Rail=466.-Bolt*4.;
    const auto Toward=Facing(Inside);
    const int Count=Bolt%2==0?3:2;
    const double Width=185./Count;
    const Vec Axis=Vec::ForwardVector;

    J.Rod(Hood,Vec(-469,304,Rail),Vec(-232,304,Rail),3.1,Oak,10);
    for(double S:{-1.,1.})
    {
        const Vec Pin(-350+105*S,304,Rail);
        J.Rod(Hood,Pin,Pin-Inside*26.,2.8,Oak,8);
        Spun(J,Hood,Pin+Axis*S*8.,{{3.,-3.,Copper},{5.,-2.,Edge},{5.4,1.,Copper},{4.,4.,Copper},
            {0.,6.,Edge}},10,Facing(Axis*S));
    }
    for(int I=0;I<Count;++I)
    {
        const double X=-350.+Width*(I-(Count-1)*.5);
        const bool Middle=I==1 && Count==3;
        const double Drop=Count==2?(I==(Reversed?1:0)?123.:101.):Middle?130.:91.;
        const FGlaze Paint=Middle || (Count==2 && I==0)?Main:Accent;
        const FGlaze Hem=Blend(Dark,Paint,.31);
        const double Phase=.71*I+Bolt*.95;
        // A rolled top, two shallow pleats and either clipped or forked tails.
        auto Silk=[&](double U,double W)
        {
            const double Delta=2.*U-1.;
            const double Wave=FMath::Sin(3.*UE_DOUBLE_PI*U+Phase+.48*W);
            const double Cut=FMath::Pow(W,5.)*FMath::Abs(Delta)*(Middle?-18.:8.);
            const double Depth=FMath::Sin(UE_DOUBLE_PI*W);
            return Vec(X+Delta*(Width*.5-2.)+W*Sign*1.6,
                306.-Depth*(3.6+2.1*Wave)-W*Wave*1.6,Rail-2.-W*Drop+Cut+2.2*Depth*Wave);
        };
        Drape(J,Hood,12,10,Silk,[&](double U,double W)
        {
            const double S=FMath::Min(U,1.-U);
            const double Lit=FMath::Sin(U*UE_DOUBLE_PI*3.+Phase);
            return S<.03 || W<.04 || W>.95?Hem:Shade(Paint,float(.92+.15*Lit));
        },Inside);
        // Waxed edges and two lines of gold thread follow the cloth itself.
        auto Stitch=[&](double A,double B,FGlaze Color)
        {
            Drape(J,Hood,12,1,[&](double U,double W)
            {
                return Silk(U,FMath::Lerp(A,B,W))+.53*Inside;
            },[&](double,double){return Color;},Inside);
        };
        Stitch(.07,.088,Edge);
        Stitch(.83,.85,Thread);
        Stitch(.88,.91,Edge);
        for(double S:{.13,.87})
        {
            const Vec Peg=Silk(S,0.);
            J.Box(Hood,Peg+Inside*1.9,Vec(2.9,2.65,5.7),Hem);
            const Vec Tip=Silk(S,1.);
            J.Rod(Hood,Tip,Tip-Up*5.,.68,Edge,5);
            Spun(J,Hood,Tip-Up*5.,{{1.,1.,Copper},{2.1,-.6,Edge},{1.6,-2.,Copper},
                 {2.4,-8.,Paint},{.2,-9.,Hem}},7);
        }
        // Stamped brass rosettes. The dyesmith, tide and moon motifs use
        // different outlines so the loft is recognisable from the stairs.
        const Vec Origin=Silk(.5,.435)+Inside*4.;
        const double R=Width*(Count==2?.23:.285);
        const int Petals=5+((Bolt+I)%4);
        Spun(J,Hood,Origin,{{R,-4.,Hem},{R,0.,Copper},{R*.945,1.,Edge},
             {R*.88,1.1,Edge},{R*.83,.6,Dark},{0.,.65,Dark}},24,Toward);
        if((Bolt+I)%3==1)
        {
            // The crescent is cut into an arc, so it reads at oblique angles.
            Drape(J,Hood,19,2,[&](double U,double W)
            {
                const double A=UE_DOUBLE_PI*U;
                const double Bend=FMath::Lerp(.16,.8,W);
                return Origin+Inside*1.28+R*(Axis*FMath::Cos(A)*.73-Up*FMath::Sin(A)*Bend);
            },[&](double,double W){return W<.5?Washi:Edge;},Inside);
            Spun(J,Hood,Origin+Up*(.32*R),{{R*.27,1.,Rose},{R*.25,1.6,Edge},{0.,1.75,Edge}},14,Toward);
        }
        else
        {
            for(int N=0;N<Petals;++N)
            {
                const double A=UE_DOUBLE_TWO_PI*N/Petals+Phase;
                const Vec Out=FMath::Cos(A)*Axis+FMath::Sin(A)*Up;
                const Vec Cross=(Out^Inside)*Sign;
                Drape(J,Hood,4,2,[&](double U,double W)
                {
                    const double Full=FMath::Sin(U*UE_DOUBLE_PI)*.92+.08;
                    return Origin+Inside*(1.2+Full*.87)+R*(Out*(.09+.64*U)+
                           Cross*(Full*(W-.5)*.34+.11*U*U));
                },[&](double U,double W){return U<.32?Rose:W<.6?Edge:Washi;},Inside);
            }
            Spun(J,Hood,Origin,{{R*.19,1.1,Copper},{R*.165,2.2,Edge},{0.,3.,Rose}},10,Toward);
        }
    }

    // Two reversible woven runners. Adjacent bands share an edge, with
    // no coincident faces and no new step or obstruction in the walk lane.
    const double Centre=-285.+Sign*9.;
    const double Half=65.+Bolt*3.;
    auto Cloth=[&](double L,double H,double A,double B,FGlaze Dye)
    {
        J.Decal(Loft,Vec(Centre+(L+H)*.5,(A+B)*.5,302.38),Vec((H-L)*.5,(B-A)*.5,0),Up,Dye);
    };
    const FGlaze Ground=Blend(Dark,Main,.52);
    Cloth(-Half,Half,-134.,138.,Ground);
    for(double S:{-1.,1.})
    {
        auto Stripe=[&](double A,double B,FGlaze Dye)
        {
            Cloth(S<0?-B:A,S<0?-A:B,-134.,138.,Dye);
        };
        Stripe(Half,Half+2.,Thread);
        Stripe(Half+2.,Half+7.,Dark);
        Stripe(Half+7.,Half+12.,Accent);
        Stripe(Half+12.,Half+13.,Thread);
        Stripe(Half+13.,Half+16.,Dark);
        for(int N=0;N<13;++N)
        {
            const Vec Knot(Centre+(Half+9.5)*S,-120.+N*20,302.62);
            J.Face(Loft,Knot+Vec(0,-5,0),Knot+Vec(2.25,0,0),Knot+Vec(0,5,0),Knot-Vec(2.25,0,0),
                Up,Washi,Thread);
        }
    }
    for(int End=0;End<2;++End)
    {
        const double Y=End?138.:-134.;
        for(int K=0;K<17;++K)
        {
            const double U=FMath::Lerp(-Half-10.,Half+10.,K/16.);
            const double Reach=5.+(K*7+Bolt)%5;
            Cloth(U-1.1,U+1.1,End?Y:Y-Reach,End?Y+Reach:Y,K%3?Thread:Washi);
        }
    }
}

static void CarpHouse(FNightBuild& Kit,FRandomStream& Dice)
{
    static constexpr uint32 Silvers[]={0xb4c6d3,0xc3c2da,0xa9c8c8,0xd0cbd2};
    static constexpr uint32 Corals[]={0xe9553c,0xf07c45,0xdc4a6c};
    static constexpr uint32 Silks[]={0x2f8fa6,0xe45a86,0xf2b441,0x5d6fc4};
    const FJoiner J{Kit,Dice.FRand()<.5f?-1.:1.};
    const FGlaze Silver(Silvers[Dice.RandHelper(4)],.36f,.34f);
    const int CoralHue=Dice.RandHelper(3);
    const FGlaze Coral(Corals[CoralHue],.46f,.08f);
    const int Bolt=Dice.RandHelper(4);
    const bool Swapped=Dice.FRand()<.5f,Pier=Dice.FRand()<.6f;
    const double Saddle=Dice.FRandRange(20.f,170.f),Rump=Dice.FRandRange(-440.f,-330.f);
    const double Turn=Dice.FRand()<.5f?-1.:1.,Breeze=Dice.FRandRange(-.5f,.2f),Sail=Dice.FRandRange(.75f,1.2f);
    const FGlaze Drift(0xa18b87,.88f),Oak(0x46293c,.76f),Cedar(0xa3685a,.82f),Slate(0x6b6c80,.9f);
    const FGlaze Paper(0xffe0ae,.8f,0.f,.48f),Washi(0xfff1dc,.94f,0.f,.1f),Copper(0xd98a50,.32f,.55f,.08f);
    const FGlaze Water(0x2b9fb0,.1f,.25f,.06f),Ember(0xff8f5a,.5f,0.f,1.f),Petal(0xf59ab8,.9f,0.f,.06f),Leaf(0x4f9d5b,.92f);
    const FGlaze SilkA(Silks[Bolt],.74f),SilkB(Silks[(Bolt+1)%4],.74f);
    const Vec Up=Vec::UpVector,Street=Vec::ForwardVector;
    const FVault Arch{400.,430.,292.};
    const FBlaze Marks[3]={{398.,0.,92.,100.},{Saddle,105.*Turn,150.,170.},{Rump,-95.*Turn,118.,150.}};
    static constexpr double Bays[]={-316.,-225.,-115.,0.,115.,225.,316.};

    // Floor, engawa boards, stepping stones and pond lie flush, no collider.
    const int Yard=Kit.Paving();
    for(int K=0;K<5;++K)
        J.Decal(Yard,Vec(-35,-230.4+K*115.2,2.6),Vec(432,57.4,0),Up,Shade(Cedar,K%2?1.06f:.92f));
    for(int K=0;K<4;++K)
    {
        J.Box(Yard,Vec(-20,336.+K*39.,2),Vec(290,18.6,3),Shade(Drift,K%2?1.12f:.98f));
        J.Box(Yard,Vec(486.+K*122.,15.*FMath::Sin(K*2.3),1),Vec(46,58-K*3,4),Shade(Slate,K%2?1.3f:1.18f),Swing(.13*FMath::Sin(K*3.)));
        if(K)J.Box(Yard,Vec(60.+12.*FMath::Sin(K*2.),424.+K*116.,1),Vec(56,44,4),Shade(Slate,1.24f),Swing(.1*K));
    }
    const Vec Pond(-250,690,0);
    // The water darkens towards the middle.
    Spun(J,Yard,Pond,{{188.,3.2,Shade(Water,1.12f)},{140.,3.5,Water},{84.,3.8,Shade(Water,.76f)},{0.,4.,Shade(Water,.62f)}},26);
    for(int K=0;K<8;++K)
    {
        const double A=K*UE_DOUBLE_PI*.25+.2;
        const Vec Ray(FMath::Cos(A),FMath::Sin(A),0);
        J.Box(Yard,Pond+Ray*197.+Vec(0,0,1),Vec(19+3*(K%3),64+7*(K%2),9),Shade(Slate,.95f+.13f*(K%3)),Swing(A));
        if(K%3)continue;
        const Vec Head=Pond+Ray*(62.+K*7.)+Vec(0,0,5.6),Along(-Ray.Y,Ray.X,0);
        Koi(J,Yard,Head,Along,K?Washi:Coral,K?Coral:Washi);
        if(!J.Drawn)continue;
        // A lily pad with a notch towards the bank. Its lobes are round there, and its rim
        // curls up.
        auto& Mesh=Kit.Art(Yard);
        const int First=Mesh.P.Num();
        const Vec Pad=Pond+Ray*(138.-K*3.)+Vec(0,0,5);
        Mesh.Vertex(J.World(Pad+Ray*5.),J.Light(Up),Shade(Leaf,1.24f));
        for(int I=0;I<=16;++I)
        {
            const double Bearing=A+.3+I*(UE_DOUBLE_TWO_PI-.6)/16.,Lobe=1.-.14*FMath::Pow(FMath::Abs(I/8.-1.),6.);
            const Vec Spoke(FMath::Cos(Bearing),FMath::Sin(Bearing),0);
            Mesh.Vertex(J.World(Pad+Spoke*(20.4*Lobe)),J.Light((Up-Spoke*.16).GetSafeNormal()),Shade(Leaf,I%2?.86f:.98f));
            Mesh.Vertex(J.World(Pad+Spoke*(23.6*Lobe)+Vec(0,0,1.5)),J.Light((Up-Spoke*.7).GetSafeNormal()),Shade(Leaf,1.14f));
            if(!I)continue;
            const int P=First+1+2*I;
            Facet(Mesh,First,P-2,P);
            Patch(Mesh,P-2,P-1,P+1,P);
        }
    }
    // This board sits above the path. Both bollards and the board break
    // together, leaving the pond and its surface painting intact.
    const int Dock=Pier?Kit.Panel(EPart::Prop,120):INDEX_NONE;
    for(int K=0;K<3;++K)
    {
        if(Pier)Strut(J,Dock,Vec(-250.+(K-1)*46.,K==1?572.:648.,K==1?9.:20.),K==1?Vec(40,100,4):Vec(6,6,32),1.6,K==1?Drift:Oak,3);
        else J.Box(Yard,Pond+Vec(18.*FMath::Sin(K*2.),(K-1)*108.,3),Vec(37,34,7),Shade(Slate,1.3f),Swing(K*.5));
    }

    // Timber sides. The pond side is one long, easily broken paper screen,
    // then a 200 wide opening. The stair climbs along the opposite wall.
    int Side[2][2],Jamb[2],Shell[2][2];
    for(int Rear=0;Rear<2;++Rear)for(int Far=0;Far<2;++Far)
    {
        const bool Shoji=Rear && !Far,Door=!Rear && !Far;
        const double Y=Far?-300.:300.,H=Rear?214.:Door?119.:219.,X=Rear?-254.:Door?279.:179.;
        const int W=Side[Rear][Far]=Kit.Panel(EPart::Timber,Shoji?110:0);
        J.Solid(W,Vec(X,Y,124),Vec(H,12,154),Shoji?Paper:Drift);
        Dressed(J,W,Vec(X,Y,285),Vec(H,19,7),1.8,Oak,3);
        J.Box(W,Vec(X,Y,12),Vec(H,18,24),Slate);
        // Both posts go up into the plate.
        for(double E:{-1.,1.})Dressed(J,W,Vec(X+E*(H-9.),Y,125),Vec(9,17,154),1.8,Oak);
        if(Shoji)
        {
            for(int K=-1;K<=1;++K)Dressed(J,W,Vec(X+K*107.,Y,157),Vec(4,15.5,121),1.1,Oak);
            for(double Z:{118.,204.})Dressed(J,W,Vec(X,Y,Z),Vec(H,14.5,3),1.,Oak);
        }
        else Window(J,W,Vec(Rear?-300.:288.,Y,154),true,Door?64.:74.,56.,16.,Door?2:3,Oak,Paper);
    }
    // Fasten the short drying rack to one solid bay. It leaves with
    // that bay and never crosses the open staircase or the entrance.
    const int Rack=Side[0][1];
    for(double X:{-6.,376.})
        J.Rod(Rack,Vec(X,-311,270),Vec(X,-411,270),3.5,Oak,8);
    Kit.Hang(Rack,ETrim::Laundry,J.Mirror(Vec(185,-405,270)),J.Mirror(-Vec::RightVector));
    J.Block(Side[0][0],Vec(60,300,262),Vec(104,15,16));
    J.Rolled(Side[0][0],Vec(60,300,262),Vec(104,15,16),Coral,2.2);
    for(int Far=0;Far<2;++Far)
    {
        const double S=Far?-1.:1.;
        const int W=Jamb[Far]=Kit.Panel(EPart::Timber);
        J.Solid(W,Vec(410,216.*S,124),Vec(12,96,154),Drift);
        J.Box(W,Vec(410,216.*S,12),Vec(18,97,24),Slate);
        Dressed(J,W,Vec(410,304.*S,124),Vec(17,11,154),2.2,Oak,2);
        J.Rolled(W,Vec(410,128.*S,122),Vec(19,9,124),Coral,2.2);
        Window(J,W,Vec(410,216.*S,156),false,44.,62.,16.,1,Oak,Paper);
        Kit.Hang(W,ETrim::Blossom,J.Mirror(Vec(432,216.*S,0)),Street,79.);
    }

    // Street gable. A moon arch sits inside a real 240 by 246 opening.
    const int Gable=Kit.Panel(EPart::Timber);
    J.Rest(Gable,{Jamb[0],Jamb[1]});
    J.Block(Gable,Vec(410,0,358),Vec(12,312,112));
    J.Block(Gable,Vec(410,0,547),Vec(12,235,77));
    for(int K=0;K<6;++K)for(double Skin:{-1.,1.})
        J.Face(Gable,Vec(410.+Skin*13.,Bays[K],Arch.Over(Bays[K],-18.)),Vec(410.+Skin*13.,Bays[K+1],Arch.Over(Bays[K+1],-18.)),
               Vec(410.+Skin*13.,Bays[K+1],246),Vec(410.+Skin*13.,Bays[K],246),Vec(Skin,0,0),Shade(Drift,.84f),Shade(Drift,1.06f));
    J.Rolled(Gable,Vec(410,0,259),Vec(21,138,13),Coral,2.4);
    Kit.Art(Gable).Hoop(J.World(Vec(410,0,116)),124.,7.,Coral,30,8,Kit.Turn(J.Mirror(Facing(Street))),
                       UE_DOUBLE_PI-1.95,UE_DOUBLE_PI+1.95);
    J.Turned(Gable,Vec(410,0,404),-18.,18.,73.,73.,Oak,30,Facing(Street));
    for(double S:{-1.,1.})
    {
        // A soft frame on either face, with the lit paper just behind it.
        const FQuat Look=Facing(Street*S);
        Spun(J,Gable,Vec(410,0,404),{{73.,17.5,Shade(Oak,.9f)},{67.,21.,Shade(Oak,1.3f)},{60.,19.,Shade(Oak,.8f)}},30,Look);
        Spun(J,Gable,Vec(410,0,404),{{60.8,18.4,Shade(Paper,.8f)},{0.,19.4,Paper}},30,Look);
    }
    // The crossed bars go through to both faces, and their ends lie under the frames.
    Planed(J,Gable,Vec(410,0,338),Vec(410,0,470),Vec(20.5,0,0),Vec(0,3,0),1.1,Oak);
    Planed(J,Gable,Vec(410,-66,404),Vec(410,66,404),Vec(20.4,0,0),Vec(0,0,3),1.1,Oak);
    for(double S:{-1.,1.})
    {
        // The lips of the moon arch end in a turned bead beside either post.
        Spun(J,Gable,Vec(410,115.2*S,70.1),{{7.,-1.,Shade(Coral,.8f)},{8.6,1.4,Coral},{8.2,4.6,Shade(Coral,1.1f)},{4.8,7.4,Shade(Coral,1.16f)},
            {0.,8.4,Shade(Coral,1.2f)}},10,Facing(Vec(0,-.37*S,-.929)));
        // A pair of curling whiskers carries the door lanterns.
        Vec Curl[11];
        for(int K=0;K<11;++K)
            Curl[K]=Curve(Vec(419,140.*S,314),Vec(455,158.*S,352),Vec(506,203.*S,348),Vec(506,232.*S,286),K/10.);
        Limb(J,Gable,Curl,6.6,3.,8,Shade(Copper,.9f),Shade(Copper,1.12f));
        // The cord comes out of a copper bead on the tip of each.
        Spun(J,Gable,Vec(506,232.6*S,284.4),{{1.4,-4.2,Shade(Copper,.7f)},{3.7,-1.4,Copper},{4.1,1.,Shade(Copper,1.16f)},{3.,3.6,Copper}},9);
        Lamp(J,Gable,Vec(506,232.*S,242),21.,22.,Ember,Oak);
    }

    // A solid back wall carries the roof. Only paper closes the loft above.
    const int Back=Kit.Panel(EPart::Timber,190);
    J.Solid(Back,Vec(-480,0,124),Vec(12,312,154),Drift);
    J.Box(Back,Vec(-480,0,12),Vec(18,314,24),Slate);
    for(double S:{-1.,1.})Strut(J,Back,Vec(-480,236.*S,440),Vec(13,12,165),2.,Oak);
    Window(J,Back,Vec(-480,-150,154),false,74.,56.,16.,3,Oak,Paper);
    const int Loft=Kit.Panel(EPart::Floor),Screen=Kit.Panel(EPart::Timber,80);
    J.Rest(Loft,{Side[1][0],Side[1][1],Back});
    J.Solid(Loft,Vec(-299,0,289),Vec(169,312,11),Oak);
    for(int K=0;K<3;++K)
        J.Decal(Loft,Vec(-250.+(K-1)*110.-49.,0,301.2),Vec(54.6,310,0),Up,Shade(Cedar,K%2?1.12f:1.f));
    J.Solid(Loft,Vec(-137,94,344),Vec(6,194,44),Drift);
    J.Rolled(Loft,Vec(-137,94,390),Vec(10,197,4),Copper,2.8);
    // This beam is let into the wall at either end.
    Dressed(J,Loft,Vec(-140,0,270),Vec(9,290,8),1.8,Oak);
    for(int K=0;K<2;++K)
    {
        // Stuffed silk balls, sewn from eight gores. Each hangs from the rail by a cord.
        const FGlaze Dye=K?SilkB:SilkA;
        const Vec Ball(-122,-20.+K*190.,352.-K*16.),Knot=Ball+Vec(-.4,0,14.),Rail(-130.5,Ball.Y,389.5);
        Spun(J,Loft,Ball,{{0.,-15.,Shade(Dye,.66f)},{7.6,-13.,Shade(Dye,.76f)},{13.1,-7.5,Shade(Dye,.9f)},{15.,0.,Dye},{13.1,7.5,Shade(Dye,1.05f)},
            {7.6,13.,Shade(Dye,1.12f)},{0.,15.,Shade(Dye,1.16f)}},16,FQuat::Identity,.045);
        J.Turned(Loft,Knot,0.,(Rail-Knot).Size(),1.1,1.1,Oak,5,Facing((Rail-Knot).GetSafeNormal()));
    }
    J.Rest(Screen,{Back,Loft});
    J.Block(Screen,Vec(-480,0,374),Vec(8,312,96));
    J.Block(Screen,Vec(-480,0,537),Vec(8,222,67));
    for(int K=0;K<6;++K)
    {
        const double L=Bays[K],R=Bays[K+1];
        for(double Skin:{-1.,1.})
            J.Face(Screen,Vec(-480.+Skin*8.,L,Arch.Over(L,-18.)),Vec(-480.+Skin*8.,R,Arch.Over(R,-18.)),
                   Vec(-480.+Skin*8.,R,278),Vec(-480.+Skin*8.,L,278),Vec(Skin,0,0),Paper,Paper);
        if(K%2)continue;
        const double Post=(K-2)*59.,Tall=(Arch.Over(Post,-24.)-278.)*.5;
        Dressed(J,Screen,Vec(-480,Post,278.+Tall),Vec(10,4,Tall),1.1,Oak);
    }
    for(double Z:{376.,474.})Dressed(J,Screen,Vec(-480,0,Z),Vec(10,300,3),1.,Oak,3);
    Kit.Stairs(J.Mirror(Vec(275,-196,0)),UE_DOUBLE_PI,405.,300.,176.,Cedar,Oak);

    // Four breakable quarters of the barrel, matched along the seam.
    static constexpr double Bend[]={0.,.4712,1.0123,UE_DOUBLE_HALF_PI};
    for(int Rear=0;Rear<2;++Rear)for(int Far=0;Far<2;++Far)
    {
        const double S=Far?-1.:1.,X0=Rear?-570.:-40.,X1=X0+530.,Mid=X0+265.;
        auto Round=[&](double A){return Far?UE_DOUBLE_PI-A:A;};
        const int Id=Shell[Rear][Far]=Kit.Panel(EPart::Roof);
        J.Rest(Id,{Side[Rear][Far],Rear?Back:Gable});
        for(int K=0;K<3;++K)
            J.Chord(Id,Arch.At(Mid,Round(Bend[K])),Arch.At(Mid,Round(Bend[K+1])),265.,12.,-7.);
        Scales(J,Id,Arch,X0,Far>0,Marks,Silver,Coral);
        // The ceiling, one wash from the eaves up. The rafters bend where it does,
        // so there is nothing to see between them.
        constexpr int Bents=6;
        for(int K=0;K<Bents;++K)
        {
            const double A=Round(K*UE_DOUBLE_HALF_PI/Bents),B=Round((K+1)*UE_DOUBLE_HALF_PI/Bents);
            J.Lit(Id,Arch.At(X0,A,-26.),Arch.At(X1,A,-26.),Arch.At(X1,B,-26.),Arch.At(X0,B,-26.),-Arch.Normal(A),-Arch.Normal(B),
                  Shade(Cedar,.8f+.25f*K/Bents),Shade(Cedar,.8f+.25f*(K+1)/Bents));
        }
        for(double Rib:{115.,325.})
            Band(J,Id,Arch,X0+Rib-8.,X0+Rib+8.,-42.,-26.,Round(UE_DOUBLE_HALF_PI/Bents),Round(UE_DOUBLE_HALF_PI),Bents-1,Oak,Oak,false);
        J.Sheet(Id,Vec(X0,S*310.,286),Vec(X1,S*310.,286),Vec(X1,S*398.,291),Vec(X0,S*398.,291),Oak,Oak);
        Dressed(J,Id,Vec(Mid,S*400.,284),Vec(265,8,10),1.8,Oak,3);
        // The bargeboard is the outline of the whole house, so it bends in short steps.
        Band(J,Id,Arch,Rear?X0-14.:X1-2.,Rear?X0+2.:X1+14.,-30.,15.,Round(-.02),Round(UE_DOUBLE_HALF_PI),12,Oak,Copper);
        if(Rear)
        {
            // Pleated tail boards spread behind the ridge.
            static constexpr double Root[][2]={{4.,738.},{30.,733.},{60.,725.},{92.,713.}};
            static constexpr double Tip[][3]={{-770.,34.,806.},{-838.,112.,818.},{-812.,186.,772.},{-738.,212.,712.}};
            auto Base=[&](int K){return Vec(-560,S*Root[K][0],Root[K][1]);};
            auto Fan=[&](int K){return Vec(Tip[K][0],S*Tip[K][1],Tip[K][2]);};
            for(int K=0;K<3;++K)
            {
                // The board between two ribs dips a little, and its hem swells out past them.
                Drape(J,Id,4,2,[&](double U,double W)
                {
                    const double Loose=U*FMath::Sin(UE_DOUBLE_PI*W);
                    return FMath::Lerp(FMath::Lerp(Base(K),Base(K+1),W),FMath::Lerp(Fan(K),Fan(K+1),W),U)-Vec(26.*U,0,9.)*Loose;
                },[&](double U,double){return Blend(Shade(Silver,.68f),K==1?Coral:Silver,1.2*U);},Up);
                J.Beam(Id,Base(K),Fan(K),4.,4.,Oak);
            }
        }
        else
        {
            // A copper gill seam, and a round skylight for an eye.
            Band(J,Id,Arch,290.,306.,2.,18.,Round(.1),Round(UE_DOUBLE_HALF_PI),12,Copper,Copper,true,false);
            const Vec N=Arch.Normal(Round(.72)),Eye=Arch.At(398.,Round(.72),8.);
            const FGlaze Iris(0x2b2038,.18f,.2f);
            Spun(J,Id,Eye,{{54.,-15.,Shade(Copper,.68f)},{55.,6.,Copper},{52.6,12.8,Shade(Copper,1.1f)},{47.8,15.6,Shade(Copper,1.2f)},
                {42.6,13.,Shade(Copper,.8f)}},22,Facing(N));
            // The paper swells up to the iris, which lightens towards its rim.
            Spun(J,Id,Eye,{{43.6,13.,Shade(Ember,.74f)},{37.,18.2,Shade(Ember,.94f)},{28.8,21.6,Ember},{28.8,21.6,Shade(Iris,1.9f)},{15.,24.4,Iris},
                {0.,25.2,Shade(Iris,.8f)}},22,Facing(N));
            // A glint sits high on the side of the street.
            const Vec Rise=(Up-N*N.Z).GetSafeNormal();
            Spun(J,Id,Eye+N*24.2+Rise*9.+Street*8.,{{4.8,-.8,Washi},{3.6,.9,Washi},{0.,1.5,Washi}},8,Facing(N));
        }
        if(Far)continue;
        J.Box(Id,Vec(Mid,0,732),Vec(265,11,8),Oak);
        // A pleat for every ray of the sail.
        const double Fore=Rear?-40.:250.,Aft=Rear?-430.:-40.;
        const int Rays=Rear?9:7;
        Drape(J,Id,Rays,2,[&](double U,double W)
        {
            const double X=FMath::Lerp(Fore,Aft,U);
            return Vec(X,2.*W*FMath::Sin(UE_DOUBLE_PI*Rays*U),FMath::Lerp(736.,739.+Sail*Crest(X),W));
        },[&](double U,double W)
        {
            return Shade(Coral,float(FMath::Lerp(.6,FMath::RoundToInt32(U*Rays)%2?.92:1.06,W)));
        },Vec::RightVector);
        const double Mast=Rear?-170.:55.;
        J.Box(Id,Vec(Mast,0,768),Vec(3,3,34.*Sail),Copper);
    }

    // Finished silk hangs from the front rafters above the open workshop.
    for(int K=0;K<2;++K)
    {
        const Vec Mouth(K?256.:352.,K?172.:88.,K?404.:474.);
        const double Lid=Arch.Over(Mouth.Y,-26.),Tie=Mouth.Z+24.;
        Carp(J,Shell[0][0],Mouth,Swing(K?-.1:.12),31.,K?SilkB:SilkA,Washi,K?Coral:Petal);
        // The cord starts inside the head and ends above the ceiling.
        J.Turned(Shell[0][0],Vec(Mouth.X-24.,Mouth.Y+3.,Tie),0.,Lid-Tie,1.3,1.3,Oak,5);
    }

    const int Tub=Kit.Panel(EPart::Prop,110),Cupboard=Kit.Panel(EPart::Prop),Bench=Kit.Panel(EPart::Prop),Bolts=Kit.Panel(EPart::Prop);
    const Vec Basin(318,212,0);
    J.Block(Tub,Basin+Vec(0,0,29),Vec(54,54,31));
    J.Turned(Tub,Basin,-2.,60.,54.,60.,Cedar,26);
    // The rim is as thick as a hand, and rolled on both sides.
    Spun(J,Tub,Basin,{{59.7,58.6,Shade(Cedar,.9f)},{61.2,60.6,Shade(Cedar,1.12f)},{58.8,62.2,Shade(Cedar,1.18f)},{56.4,61.,Shade(Cedar,1.04f)},
        {55.6,51.,Shade(Cedar,.58f)}},26);
    Spun(J,Tub,Basin,{{58.6,39.6,Shade(Copper,.7f)},{61.1,44.,Shade(Copper,1.1f)},{59.4,48.4,Shade(Copper,.86f)}},26);
    Spun(J,Tub,Basin,{{57.,53.,Shade(Water,1.16f)},{34.,52.8,Shade(Water,.96f)},{0.,53.,Shade(Water,.78f)}},26);
    // Two fish chase each other round it.
    for(double S:{-1.,1.})
        Koi(J,Tub,Basin+Vec(0,22.*S,54.2),Vec(-.9*S,0,0),S>0.?Coral:Washi,S>0.?Washi:Coral);
    J.Solid(Cupboard,Vec(-45,-198,72),Vec(75,82,74),Oak);
    for(int K=0;K<6;++K)
    {
        const Vec Pull(-45.+(K%3-1)*48.,-115.6,40.+(K/3)*62.);
        Front(J,Cupboard,Pull,21.,27.,1.,Shade(Drift,.9f+.1f*(K%2)),Copper);
    }
    J.Solid(Bench,Vec(-320,-238,37),Vec(100,42,39),Drift);
    Kerb(J,Bench,Vec(-320,-238,79),FVector2D(106,47),4.,{{-2.4,-4.,Shade(Cedar,.55f)},{0.,-2.4,Shade(Cedar,.84f)},{0.,1.8,Shade(Cedar,1.06f)},
        {-1.8,4.,Cedar}},true);
    // A bolt of silk that shows its layers, and a length of it shaken out on the board.
    Kerb(J,Bench,Vec(-366,-238,92),FVector2D(15,9),7.,{{-8.,-30.4,Shade(SilkB,.5f)},{0.,-28.4,Shade(SilkB,.9f)},{0.,28.4,SilkB},{-2.2,30.4,Shade(SilkB,1.1f)},
        {-5.,29.6,Shade(Washi,.84f)},{-8.2,30.2,Shade(SilkB,.6f)}},false,Swing(.2)*Facing(Vec::RightVector));
    Drape(J,Bench,6,5,[&](double U,double W)
    {
        const double X=42.*(2.*U-1.),Y=30.*(2.*W-1.),Edge=FMath::Min(1.,6.*FMath::Min(FMath::Min(U,1.-U),FMath::Min(W,1.-W)));
        return Vec(-290,-242,83.2)+Swing(-.1).RotateVector(Vec(X,Y,Edge*(2.6+1.1*FMath::Sin(.13*X+.09*Y)+.8*FMath::Sin(.21*Y-.07*X))));
    },[&](double U,double W){return Shade(SilkA,float(.92+.12*FMath::Sin(7.*U+4.*W)));},Up);
    J.Rest(Bolts,{Loft});
    J.Solid(Bolts,Vec(-432,-60,343),Vec(26,92,43),Oak);
    for(int K=0;K<4;++K)
    {
        // Only the front of each bolt bulges out of the cupboard.
        const FGlaze Dye=K%3==0?SilkA:K==1?SilkB:Washi;
        Kerb(J,Bolts,Vec(-420,-126.+K*44.,346),FVector2D(17,17),9.,{{-2.8,-31.,Shade(Dye,.66f)},{0.,-28.4,Shade(Dye,.9f)},{0.,28.4,Dye},{-2.8,31.,Shade(Dye,1.12f)}});
    }

    // Garden pieces frame the door without entering its lane.
    const double Gate=Swapped?-1.:1.;
    const int Lantern=Kit.Panel(EPart::Prop,140),Pot=Kit.Panel(EPart::Prop),Mast=Kit.Panel(EPart::Timber,120);
    const Vec Stone(552,-272.*Gate,0),Bowl(552,272.*Gate,0);
    J.Block(Lantern,Stone+Vec(0,0,60),Vec(24,24,66));
    // Four blocks, each with the edges that show struck off and worn round: how low and how high
    // it goes, half its breadth, and how much of the edge has gone.
    static constexpr double Course[][4]={{-7.,19.,31.,3.4},{18.,70.,16.,3.2},{69.,81.,29.,2.6},{80.,113.,20.,2.4}};
    for(int K=0;K<4;++K)
        Planed(J,Lantern,Stone+Vec(0,0,Course[K][0]),Stone+Vec(0,0,Course[K][1]),Vec(Course[K][2],0,0),Vec(0,Course[K][2],0),Course[K][3],
               Shade(Slate,K%2?1.15f:1.f),K?K==2?3:0:2);
    // A cut frame goes round the light on each side, with the paper set back in it.
    for(const Vec& Way:{Street,-Street,Vec::RightVector,-Vec::RightVector})
    {
        const Vec Run(-Way.Y,Way.X,0),Heart=Stone+Vec(0,0,97),Wide=Run*12.3,Tall(0,0,10.3),Pane=Heart+Way*20.6;
        Casing(J,Lantern,Heart,Run,Way,12.,10.,{{4.4,19.6},{3.2,22.4},{1.2,22.4},{0.,20.4}},Shade(Slate,1.2f),false);
        J.Face(Lantern,Pane-Wide+Tall,Pane+Wide+Tall,Pane+Wide-Tall,Pane-Wide-Tall,Way,Ember,Shade(Ember,.84f));
    }
    // The cap slopes in one hollow curve from a soft brim up to its knob.
    Spun(J,Lantern,Stone,{{18.,113.,Shade(Slate,.7f)},{44.,111.,Shade(Slate,.86f)},{46.5,114.,Shade(Slate,1.3f)},{35.,120.,Shade(Slate,1.3f)},
        {18.,130.,Shade(Slate,1.22f)},{8.,140.,Shade(Slate,1.3f)},{0.,143.,Shade(Slate,1.36f)}},20);
    J.Block(Pot,Bowl+Vec(0,0,28),Vec(35,35,32));
    Spun(J,Pot,Bowl,{{29.,-2.,Shade(Coral,.66f)},{38.,22.,Shade(Coral,.94f)},{41.,46.,Coral},{44.6,52.,Shade(Coral,1.12f)},
        {43.6,58.,Shade(Coral,1.1f)},{39.,55.,Shade(Coral,.62f)}},20);
    Spun(J,Pot,Bowl,{{41.,52.,Shade(Oak,.6f)},{0.,54.,Shade(Oak,.8f)}},12);
    Vec Trunk[6];
    for(int K=0;K<6;++K)
        Trunk[K]=Bowl+Curve(Vec(0,0,48),Vec(-22,26,84),Vec(-6,10,104),Vec(10,-7,140),K/5.);
    Limb(J,Pot,Trunk,7.5,4.,7,Oak,Oak);
    static constexpr double Bloom[][4]={{-22.,32.,112.,34.},{12.,-10.,150.,42.},{25.,24.,126.,27.},{-24.,-22.,136.,28.}};
    for(const auto& P:Bloom)
    {
        // Clouds of blossom. No two of them billow alike, and every swelling is a spray.
        const FGlaze Tint=Shade(Petal,float(.92+.004*P[0]));
        const double R=P[3];
        auto Bearing=[](int K,int I){return FVector2D(I*UE_DOUBLE_TWO_PI/12.,.97*UE_DOUBLE_PI*(K/6.-.5));};
        auto Swell=[&](const FVector2D& A){return .09*FMath::Sin(3.*A.X+R+2.6*A.Y)+.07*FMath::Sin(5.*A.X-2.*R+2.*A.Y);};
        Hull(J,Pot,7,12,[&](int K,int I)
        {
            const FVector2D A=Bearing(K,I);
            const double Full=R*(1.+Swell(A)),Wide=Full*FMath::Cos(A.Y);
            return Bowl+Vec(P[0]+Wide*FMath::Cos(A.X),P[1]+Wide*FMath::Sin(A.X),P[2]+.6*Full*FMath::Sin(A.Y));
        },[&](int K,int I)
        {
            const FVector2D A=Bearing(K,I);
            return Shade(Tint,float(.88+.2*FMath::Sin(A.Y)+1.2*Swell(A)));
        });
    }
    Strut(J,Mast,Vec(-455,560,310),Vec(8,8,320),2.2,Oak);
    J.Rolled(Mast,Vec(-455,560,637),Vec(13,13,8),Copper,3.6);
    J.Rod(Mast,Vec(-455,560,638),Vec(-455,560,739),3.,Copper,8);
    Kit.Hang(Mast,ETrim::Pennant,J.Mirror(Vec(-455,560,716)),Street);
    for(int K=0;K<2;++K)
    {
        // Each carp flies clear of the mast, from a copper knob on its lee side.
        const Vec Knob(-463,560,K?486.:592.),Pin=Knob-Street*6.;
        const FQuat Wind=Swing(Breeze-.12*K);
        const double R=K?29.:36.;
        Spun(J,Mast,Knob,{{4.6,-.6,Shade(Copper,.6f)},{4.2,1.4,Copper},{2.1,3.,Shade(Copper,.7f)},{3.4,6.,Shade(Copper,1.1f)},{0.,8.4,Shade(Copper,1.2f)}},7,
             Facing(-Street));
        Carp(J,Mast,Pin-Wind.GetAxisX()*(.95*R),Wind,R,K?SilkB:SilkA,Washi,K?Petal:Coral,&Pin);
    }

    // Reuse the fish fins' accent as a secondary dye choice. Neighbouring
    // workshops using the same bolt can weave two very different rugs.
    const int Weave=(Bolt+CoralHue*3)%4;
    DyeLoft(J,Loft,Shell[1][0],Weave,Swapped,FGlaze(Silks[Weave],.74f),
            FGlaze(Silks[(Weave+(CoralHue==1?3:1))%4],.74f),Washi,Oak,Copper);
    Lamp(J,Loft,Vec(-300,-20,236),17.,21.,Ember,Oak,.25);
    Lamp(J,Shell[1][0],Vec(-300,40,560),23.,106.,Ember,Oak);
    Spar(J,Side[0][0],Vec(170,310,250),Vec(170,359,250),4.,4.,1.2,Oak,2);
    Lamp(J,Side[0][0],Vec(170,351,214),17.,13.,Ember,Oak,2.25);

    Kit.Chest(J.Mirror(Vec(-400,90,0)),0.);
    Kit.Chest(J.Mirror(Vec(-330,215,300)),-J.Hand*UE_DOUBLE_HALF_PI,Loft);
    J.Walk({Vec(60,1180,0),Vec(60,300,0),Vec(60,150,0),Vec(-260,90,0)});
    J.Walk({Vec(1180,0,0),Vec(410,0,0),Vec(336,-20,0),Vec(336,-196,0),Vec(275,-196,0),
            Vec(-130,-196,300),Vec(-215,-196,300),Vec(-330,75,300)});
}
}

void TeaHouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    // The seed is scrambled so neighbouring editions do not look related.
    FNightBuild Kit(Site,Origin,Yaw);
    FRandomStream Dice(int32(uint32(Edition)*2654435761u^(Second?0x51ed27u:0x9e13u)));
    if(Second)TeaHouseArt::CarpHouse(Kit,Dice);
    else TeaHouseArt::TeaMill(Kit,Dice);
}
}
