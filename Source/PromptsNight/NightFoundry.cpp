#include "NightFoundry.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
// An eight-sided shop hall wears one enormous bell. Lengths are centimetres
// from the middle of the kiln, +X is the front, and bays are numbered from
// the front door towards +Y.
//
//      0   yard, shop hall and the fire chamber of the kiln
//    330   packing gallery in the skirt of the bell
//    680   tuning loft, a ring gallery under its crown
//
// Hall walls carry the gallery, the skirt stands on both, and the loft and the
// crown stand on the skirt. The kiln never touches a floor. It carries its own
// chimney, so felling one leaves the other.
namespace FoundryArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Eighth=Pi*.25;
constexpr double HalfSide=.41421356237309505;      // of an octagon, for each cm from centre to face
constexpr double ToCorner=1.0823922002923940;      // from centre to corner, likewise
constexpr double GalleryZ=330.,LoftZ=680.;

const Paint Verdigris(0x2f9f8f,.46f,.28f),VerdigrisDeep(0x17696b,.5f,.3f),VerdigrisPale(0x8fe0c4,.52f,.16f);
const Paint Copper(0xe08549,.36f,.5f,.05f),CopperShade(0x8d3c2e,.48f,.4f);
const Paint Gilt(0xffbf4b,.33f,.55f,.16f),GiltPale(0xffe08a,.32f,.3f,.42f),GoldLining(0xdfa45e,.8f,0.f,.13f);
const Paint KilnRed(0xdb3c27,.4f,.04f,.07f),KilnShade(0x8a1d2b,.5f,.04f),KilnFire(0xd24a24,.7f,0.f,.3f);
const Paint Ember(0xff6f2a,.5f,0.f,.8f),Blaze(0xffc65c,.45f,0.f,1.f);
const Paint Cream(0xffe4ba,.9f,0.f,.05f),CreamShade(0xe9ad74,.9f),Limewash(0xffdcaa,.9f,0.f,.15f);
const Paint Timber(0x4a2a35,.78f),Oak(0xb87a4b,.8f),OakPale(0xe0a868,.8f),Brick(0xa8523c,.88f);
const Paint Vermilion(0xe4472c,.56f),Lagoon(0x1d7478,.7f),LagoonPale(0x7fd0bd,.7f);
const Paint NightGlass(0x352c6b,.28f,.1f,.24f),Amber(0xffc654,.35f,.08f,.85f),Coral(0xff7350,.35f,.08f,.7f),Jade(0x86f2cc,.35f,.08f,.6f);
const Paint PaperRed(0xf0502f,.7f,0.f,.12f),PaperCream(0xffecc4,.7f,0.f,.12f),PaperJade(0x55c7a4,.7f,0.f,.1f);
const Paint ChimeGold(0xffb743,.5f,0.f,.24f),BellMouth(0x3b1f2c,.8f);

// A line round the bell: centre to face, and height.
struct FRing
{
    double A,Z;
};
constexpr FRing Lip{826.,316.},Brow{686.,397.};
constexpr FRing Hem{698.,306.},Waist{664.,656.},Shoulder{618.,950.},Bow{508.,1088.},Cap{338.,1182.},Throat{150.,1222.};

static V Up(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static FQuat Spin(double A){return FQuat(V::UpVector,A);}
// Turns the axis of a lathe outward. Angle zero then lies along the face.
static FQuat Axle(){return FQuat(.5,.5,.5,.5);}
static double Slant(FRing Low,FRing High){return FVector2D(High.A-Low.A,High.Z-Low.Z).Size();}
// The corner between bay K and the next.
static V Corner(int K,FRing R){return Compass((K+.5)*Eighth)*(R.A*ToCorner)+Up(R.Z);}
static Paint Mix(Paint A,const Paint& B,float T)
{
    A.Color=FMath::Lerp(A.Color,B.Color,T);
    return A;
}

// A place to work. X comes out of the face, Y runs along it and Z goes up it.
struct FEasel
{
    V Base;
    FQuat Turn;
    V At(V P) const {return Base+Turn.RotateVector(P);}
    FEasel On(V P,FQuat Lean=FQuat::Identity) const {return {At(P),Turn*Lean};}
};
static FEasel Plan(double Z=0.){return {Up(Z),FQuat::Identity};}
static FEasel Bay(int K,double Out,double Z=0.){return {Compass(K*Eighth)*Out+Up(Z),Spin(K*Eighth)};}
static FEasel Room(int K,double Out,double Z=0.){return {Compass(K*Eighth)*Out+Up(Z),Spin(K*Eighth+Pi)};}
// One of the eight leaning faces between two rings, from the foot of its outer side.
static FEasel Stave(int K,FRing Low,FRing High)
{
    const double Lean=atan2(Low.A-High.A,High.Z-Low.Z);
    return {Compass(K*Eighth)*Low.A+Up(Low.Z),Spin(K*Eighth)*FQuat(V::RightVector,-Lean)};
}

// Outer side from its lower to its upper edge, inner side and sawn edges. A board can
// be lit like the curve it stands in for. Bulge turns the light aside for every cm
// from the middle of a face. Under and Over turn it up at the lower and upper edge.
struct FSkin
{
    Paint Low,High,Inner,Edge;
    double Bulge=0.,Under=0.,Over=0.;
    // Beaten metal. Its outer side stands off the board by up to Swell cm, in the middle of the
    // whole face that it is cut from. That face is Long high and Half0 and Half1 wide to either
    // side of its middle, and Curl0 and Curl1 are its own turns at the foot and the head. Soot
    // darkens it, and Bay tells one face from the next.
    double Swell=0.,Long=0.,Half0=0.,Half1=0.,Curl0=0.,Curl1=0.,Soot=0.;
    int Bay=0;
};
struct FGap
{
    double L,R,Lo,Hi;
};

// How far the wall between two rings leans back, and the same paint in other light.
static double Pitch(FRing Low,FRing High){return atan2(Low.A-High.A,High.Z-Low.Z);}
static Paint Shade(Paint Tone,double Light)
{
    const float Lamp=Tone.Color.A;
    Tone.Color*=float(Light);
    Tone.Color.A=Lamp;
    return Tone;
}
// A sheet between two rings is drawn a little fuller than the flat board that stops a shot, so
// that a tier is no longer ruled with a straight edge. S runs from its foot to its head and the
// turns are those of FSkin. It is never behind the board, and at most a hand in front of it.
static double Entasis(double Long,double Under,double Over,double S)
{
    return FMath::Max(0.,.3*Long*S*(1.-S)*(S*tan(Over)-(1.-S)*tan(Under)));
}
// How far beaten metal stands off its board at a place on the whole face. It is level with it
// along both sides, where the next face begins.
static double Billow(const FSkin& Skin,double Y,double Z)
{
    if(Skin.Swell<=0. || Skin.Long<=0.)return 0.;
    const double S=FMath::Clamp(Z/Skin.Long,0.,1.),Half=FMath::Max(1.,FMath::Lerp(Skin.Half0,Skin.Half1,S));
    const double U=FMath::Clamp(Y/Half,-1.,1.);
    return Entasis(Skin.Long,Skin.Curl0,Skin.Curl1,S)+Skin.Swell*(1.-U*U)*sin(Pi*S);
}
// A smooth way through some marks. T counts them.
static V Through(TConstArrayView<V> Marks,double T)
{
    const int Last=Marks.Num()-1,K=FMath::Clamp(int(T),0,Last-1);
    const double S=T-K;
    const V A=Marks[FMath::Max(K-1,0)],B=Marks[K],D=Marks[K+1],F=Marks[FMath::Min(K+2,Last)];
    return (B*2.+(D-A)*S+(A*2.-B*5.+D*4.-F)*(S*S)+(B*3.-A-D*3.+F)*(S*S*S))*.5;
}
// A triangle that shows the side its corners are lit from, and a patch of two.
static void Facet(Reef::FReefMesh& M,int A,int B,int D)
{
    const V Face=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
    if(Face.IsNearlyZero())return;
    const bool Back=(Face|(M.N[A]+M.N[B]+M.N[D]))<0.;
    M.Tri(A,Back?D:B,Back?B:D);
}
static void Patch(Reef::FReefMesh& M,int A,int B,int D,int F)
{
    Facet(M,A,B,D);
    Facet(M,A,D,F);
}
// A flat piece between four places in the world, listed round its edge. It shows on the side
// that Out points to, whichever way they were listed.
static void Pane(Reef::FReefMesh& M,V A,V B,V D,V F,V Out,const Paint& Tone)
{
    V Normal=((B-A)^(F-A)).GetSafeNormal();
    if(Normal.IsNearlyZero())Normal=((D-A)^(F-A)).GetSafeNormal();
    if(Normal.IsNearlyZero())return;
    if((Normal|Out)<0.)Normal=-Normal;
    const int I=M.P.Num();
    M.Vertex(A,Normal,Tone);
    M.Vertex(B,Normal,Tone);
    M.Vertex(D,Normal,Tone);
    M.Vertex(F,Normal,Tone);
    Patch(M,I,I+1,I+2,I+3);
}

/** One ring of a casting: how far it is from the axis, how high, and its paint. */
struct FRim
{
    double Reach,Rise;
    Paint Tone;
};
// 0 where ring J of an outline runs on into the next one. A ring that is listed twice
// is a hard edge, which is 1, or only the edge of a paint if its two tones differ,
// which is 2.
static int Crease(const FRim* Rims,int Count,int J)
{
    if(J<0 || J+1>=Count || Rims[J].Reach!=Rims[J+1].Reach || Rims[J].Rise!=Rims[J+1].Rise)return 0;
    return Rims[J].Tone.Color==Rims[J+1].Tone.Color?1:2;
}
// The way an outline looks at ring J. X is away from the axis and Y is up.
static FVector2D Bearing(const FRim* Rims,int Count,int J)
{
    static constexpr int Hop[]={1,0,2};
    const FRim& Prior=Rims[FMath::Max(0,J-Hop[Crease(Rims,Count,J-1)])];
    const FRim& After=Rims[FMath::Min(Count-1,J+Hop[Crease(Rims,Count,J)])];
    return FVector2D(After.Rise-Prior.Rise,Prior.Reach-After.Reach).GetSafeNormal();
}
// A turned casting, listed from its foot to its head. The rings share their corners,
// so light bends over a lip or a shoulder, and it takes fewer than a stack of cones.
static void Pour(Reef::FReefMesh& M,V Foot,FQuat Q,const FRim* Rims,int Count,int Sides)
{
    const V Axis=Q.GetAxisZ();
    int Last=0;
    for(int J=0;J<Count;++J)
    {
        const FVector2D Look=Bearing(Rims,Count,J);
        const bool Joined=J>0 && !Crease(Rims,Count,J-1);
        const bool Tip=Rims[J].Reach<=0.,Shut=Joined && Rims[J-1].Reach<=0.;
        const int First=M.P.Num();
        for(int K=0;K<(Tip?1:Sides);++K)
        {
            const V Spoke=Q.RotateVector(Compass(K*2.*Pi/Sides));
            const V Out=Tip?Axis*(Look.Y<0.?-1.:1.):Spoke*Look.X+Axis*Look.Y;
            M.Vertex(Foot+Spoke*Rims[J].Reach+Axis*Rims[J].Rise,Out,Rims[J].Tone);
        }
        for(int K=0;Joined && K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            if(!Shut)M.Tri(Last+K,Tip?First:First+Next,Last+Next);
            if(!Tip)M.Tri(Shut?Last:Last+K,First+K,First+Next);
        }
        Last=First;
    }
}
// A ball or an egg, lit by its own true curve and closed in a point at either pole. The
// paint runs from Low at its foot over Middle round the waist to High at its crown.
static void Orb(Reef::FReefMesh& M,V Heart,V Size,FQuat Q,int Sides,const Paint& Low,const Paint& Middle,const Paint& High)
{
    const int Rows=Sides/2,Base=M.P.Num();
    auto Put=[&](double Around,double Rise)
    {
        const V D(cos(Around)*cos(Rise),sin(Around)*cos(Rise),sin(Rise));
        M.Vertex(Heart+Q.RotateVector(D*Size),Q.RotateVector((D/Size).GetSafeNormal()),Mix(Middle,D.Z<0.?Low:High,float(FMath::Abs(D.Z))));
    };
    Put(0.,-Pi*.5);
    for(int J=1;J<Rows;++J)for(int K=0;K<Sides;++K)Put(K*2.*Pi/Sides,Pi*(double(J)/Rows-.5));
    Put(0.,Pi*.5);
    const int Pole=M.P.Num()-1;
    for(int K=0;K<Sides;++K)
    {
        const int Next=(K+1)%Sides;
        M.Tri(Base,Base+1+K,Base+1+Next);
        for(int J=1;J<Rows-1;++J)
        {
            const int Under=Base+1+(J-1)*Sides,Over=Under+Sides;
            M.Tri(Under+K,Over+Next,Under+Next);
            M.Tri(Under+K,Over+K,Over+Next);
        }
        M.Tri(Pole-Sides+K,Pole,Pole-Sides+Next);
    }
}

struct FFoundry
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    // The panels at the two ends of a bay, which are often the same one.
    int Hall[8][2]={},Skirt[8][2]={};
    int Belfry[8]={},Column[3]={};
    int Deck[4]={},Ring[4]={};      // front, +Y, rear and -Y quarter of the two floors

    FFoundry(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // Structure ------------------------------------------------------------

    void Mass(int Id,const FEasel& E,V From,V To,const Paint& Tone)
    {
        Kit.Solid(Id,E.At((From+To)*.5),((To-From)*.5).GetAbs(),Tone,E.Turn);
    }
    // A flat board with a level foot and head. Its ends may slant to meet the
    // next face of the bell, which a box can't do, so the collider takes the
    // middle width. The corner ribs are wider than what that is out by.
    void Board(int Id,const FEasel& E,FVector2D Foot,FVector2D Head,double Lo,double Hi,double Thick,const FSkin& Skin,int Cuts=1)
    {
        const double Step=(Hi-Lo)/Cuts;
        for(int J=0;J<Cuts;++J)
        {
            const FVector2D Span=FMath::Lerp(Foot,Head,(J+.5)/Cuts);
            Kit.Block(Id,E.At(V(-Thick*.5,(Span.X+Span.Y)*.5,Lo+(J+.5)*Step)),V(Thick*.5,(Span.Y-Span.X)*.5,Step*.5),E.Turn);
        }
        if(!Ornate)return;
        if(Skin.Swell>0.)
        {
            // Without a face of its own, the board is the whole face.
            FSkin Whole=Skin;
            if(Whole.Long<=0.)
            {
                Whole.Long=FMath::Max(1.,Hi-Lo);
                Whole.Half0=.5*(Foot.Y-Foot.X);
                Whole.Half1=.5*(Head.Y-Head.X);
                Whole.Curl0=Skin.Under;
                Whole.Curl1=Skin.Over;
            }
            Beaten(Id,E,Foot,Head,Lo,Hi,Thick,Whole);
            return;
        }
        const V A=E.At(V(0,Foot.X,Lo)),B=E.At(V(0,Foot.Y,Lo)),D=E.At(V(0,Head.Y,Hi)),F=E.At(V(0,Head.X,Hi));
        const V In=E.Turn.GetAxisX()*-Thick;
        auto& M=Kit.Art(Id);
        const int First=M.P.Num();
        Leaf(Id,A,B,D,F,Skin.Low,Skin.High);
        Leaf(Id,B+In,A+In,F+In,D+In,Skin.Inner,Skin.Inner);
        if(Skin.Bulge!=0. || Skin.Under!=0. || Skin.Over!=0.)
        {
            // The lining lists the same four corners the other way round.
            const double Aside[]={Foot.X,Foot.Y,Head.Y,Head.X};
            for(int J=0;J<4;++J)
            {
                const V Out=E.Turn.RotateVector(V(1.,Skin.Bulge*Aside[J],tan(J<2?Skin.Under:Skin.Over)).GetSafeNormal());
                M.N[First+J]=Kit.Heading.RotateVector(Out);
                M.N[First+4+(J^1)]=-M.N[First+J];
            }
        }
        Leaf(Id,B,B+In,D+In,D,Skin.Edge,Skin.Edge);
        Leaf(Id,A+In,A,F,F+In,Skin.Edge,Skin.Edge);
        Leaf(Id,F+In,F,D,D+In,Skin.Edge,Skin.Edge);
        Leaf(Id,B+In,B,A,A+In,Skin.Edge,Skin.Edge);
    }
    // The art of a board of beaten metal. Its outer side is one sheet with a row of points every
    // hand or two, so light runs over it without the crease of a quad that is lit four ways, and
    // it swells as Billow says. The lining is laid the same way and stays flat. Weather has run
    // down the sheet in streaks, on each face in its own way, and has gathered along its edges.
    void Beaten(int Id,const FEasel& E,FVector2D Foot,FVector2D Head,double Lo,double Hi,double Thick,const FSkin& Skin)
    {
        auto& M=Kit.Art(Id);
        const int Cols=FMath::Clamp(FMath::RoundToInt32(FMath::Max(Foot.Y-Foot.X,Head.Y-Head.X)/44.),1,14);
        const int Rows=FMath::Clamp(FMath::RoundToInt32((Hi-Lo)/40.),1,10),Next=Cols+1;
        // How much wider a face gets for every cm that it and the next one come out. Less on a
        // face that leans back.
        const double Mitre=HalfSide*E.Turn.GetAxisX().Size2D();
        // A corner of the grid on the back of the board, and the same on the sheet. At a mitre
        // the sheet reaches on to the next face, which has come out as far.
        auto Flat=[&](int J,int K)
        {
            const double T=double(J)/Rows;
            return V(-Thick,FMath::Lerp(FMath::Lerp(Foot.X,Head.X,T),FMath::Lerp(Foot.Y,Head.Y,T),double(K)/Cols),FMath::Lerp(Lo,Hi,T));
        };
        auto Proud=[&](int J,int K)
        {
            V Spot=Flat(J,K);
            Spot.X=Billow(Skin,Spot.Y,Spot.Z);
            const double Half=FMath::Lerp(Skin.Half0,Skin.Half1,FMath::Clamp(Spot.Z/Skin.Long,0.,1.));
            if(FMath::Abs(Spot.Y)>Half-.5)Spot.Y+=FMath::Sign(Spot.Y)*Spot.X*Mitre;
            return Spot;
        };
        for(int Side=0;Side<2;++Side)
        {
            const int First=M.P.Num();
            for(int J=0;J<=Rows;++J)for(int K=0;K<=Cols;++K)
            {
                const double T=double(J)/Rows;
                const V Level=Flat(J,K);
                const V Out=Kit.Heading.RotateVector(E.Turn.RotateVector(V(1.,Skin.Bulge*Level.Y,tan(FMath::Lerp(Skin.Under,Skin.Over,T))).GetSafeNormal()));
                if(Side)M.Vertex(Kit.At(E.At(Level)),-Out,Skin.Inner);
                else
                {
                    const double S=FMath::Clamp(Level.Z/Skin.Long,0.,1.),U=Level.Y/FMath::Max(1.,FMath::Lerp(Skin.Half0,Skin.Half1,S));
                    const double Run=sin(Level.Y*.043+Skin.Bay*2.4+1.7*sin(Level.Z*.013+Skin.Bay*.9));
                    const double Fringe=FMath::Max(U*U*U*U,FMath::Pow(FMath::Abs(2.*S-1.),6.));
                    const double Smoke=Skin.Soot*(.6+.4*sin(Level.Y*.021+Level.Z*.017+Skin.Bay));
                    const Paint Tone=Mix(Mix(Skin.Low,Skin.High,float(T)),VerdigrisDeep,float(.6*Smoke));
                    M.Vertex(Kit.At(E.At(Proud(J,K))),Out,Shade(Tone,(1.+.07*Run-.1*Fringe)*(1.-.36*Smoke)));
                }
                if(J && K)Patch(M,First+(J-1)*Next+K-1,First+(J-1)*Next+K,First+J*Next+K,First+J*Next+K-1);
            }
        }
        // Its sawn edges follow the swell.
        const V Along=Kit.Heading.RotateVector(E.Turn.GetAxisY()),Rise=Kit.Heading.RotateVector(E.Turn.GetAxisZ());
        auto Sawn=[&](int J0,int K0,int J1,int K1,V Out)
        {
            Pane(M,Kit.At(E.At(Proud(J0,K0))),Kit.At(E.At(Proud(J1,K1))),Kit.At(E.At(Flat(J1,K1))),Kit.At(E.At(Flat(J0,K0))),Out,Skin.Edge);
        };
        for(int K=0;K<Cols;++K)
        {
            Sawn(0,K,0,K+1,-Rise);
            Sawn(Rows,K,Rows,K+1,Rise);
        }
        for(int J=0;J<Rows;++J)
        {
            Sawn(J,0,J+1,0,-Along);
            Sawn(J,Cols,J+1,Cols,Along);
        }
    }
    // Four crossed boxes fill an upright octagon exactly. Two crossed squares are
    // enough for a bell or a chimney that nobody walks around.
    void Core(int Id,V Foot,double A,double Lo,double Hi)
    {
        for(int K=0;K<4;++K)Kit.Block(Id,Foot+Up((Lo+Hi)*.5),V(A,A*HalfSide,(Hi-Lo)*.5),Spin(K*Eighth));
    }
    void Round(int Id,V Foot,double Half,double Lo,double Hi)
    {
        for(int K=0;K<2;++K)Kit.Block(Id,Foot+Up((Lo+Hi)*.5),V(Half,Half,(Hi-Lo)*.5),Spin(K*Eighth));
    }
    // One whole face of the bell with an optional opening. The two piers may be
    // different panels. Colour runs over the full height, so the pieces match.
    void Face(const int (&Ends)[2],int Beam,const FEasel& E,FRing Low,FRing High,double Thick,const FGap* Gap,const FSkin& Skin)
    {
        const double Long=Slant(Low,High),Foot=Low.A*HalfSide,Head=High.A*HalfSide;
        auto Piece=[&](int Id,FVector2D From,FVector2D To,double Lo,double Hi)
        {
            FSkin Tint=Skin;
            Tint.Low=Mix(Skin.Low,Skin.High,float(Lo/Long));
            Tint.High=Mix(Skin.Low,Skin.High,float(Hi/Long));
            Tint.Under=FMath::Lerp(Skin.Under,Skin.Over,Lo/Long);
            Tint.Over=FMath::Lerp(Skin.Under,Skin.Over,Hi/Long);
            Board(Id,E,From,To,Lo,Hi,Thick,Tint);
        };
        if(!Gap)
        {
            Piece(Beam,{-Foot,Foot},{-Head,Head},0.,Long);
            return;
        }
        Piece(Ends[0],{-Foot,Gap->L},{-Head,Gap->L},0.,Long);
        Piece(Ends[1],{Gap->R,Foot},{Gap->R,Head},0.,Long);
        Piece(Beam,{Gap->L,Gap->R},{Gap->L,Gap->R},Gap->Hi,Long);
        if(Gap->Lo>0.)Piece(Beam,{Gap->L,Gap->R},{Gap->L,Gap->R},0.,Gap->Lo);
        // A copper casing shows on both sides, 1 cm proud of the reveal. Outside it stands
        // 3 cm clear of the sheet, wherever that swells most along the opening.
        double Proud=5.;
        for(double Y:{Gap->L,.5*(Gap->L+Gap->R),Gap->R})
            for(double Z:{Gap->Lo,.5*(Gap->Lo+Gap->Hi),Gap->Hi})Proud=FMath::Max(Proud,Billow(Skin,Y,Z)+3.);
        const double Back=-Thick-4.;
        Eased(Ends[0],E,V(Back,Gap->L-10.,Gap->Lo),V(Proud,Gap->L+1.,Gap->Hi),Copper);
        Eased(Ends[1],E,V(Back,Gap->R-1.,Gap->Lo),V(Proud,Gap->R+10.,Gap->Hi),Copper);
        Eased(Beam,E,V(Back,Gap->L-10.,Gap->Hi-1.),V(Proud,Gap->R+10.,Gap->Hi+10.),Copper);
        if(Gap->Lo>0.)Eased(Beam,E,V(Back-3.,Gap->L-14.,Gap->Lo-8.),V(Proud+6.,Gap->R+14.,Gap->Lo+1.),Gilt,2.4);
    }
    // Waist-high boarding under a gilded rail. It looks solid because it is.
    void Rail(int Id,const FEasel& E,double From,double To)
    {
        constexpr double Tall=88.;
        Mass(Id,E,V(-5,From,0),V(5,To,Tall),Lagoon);
        if(!Ornate)return;
        Eased(Id,E,V(-8,From,Tall-6.),V(8,To,Tall+1.),Gilt,2.6);
        Dress(Id,E,V(-7,From,0),V(7,To,8),Timber);
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/62.));
        for(int J=0;J<Count;++J)
        {
            const double Y=From+(To-From)*(J+.5)/Count;
            Flame(Id,E.On(V(5.8,Y,14)),30,60,LagoonPale);
            Flame(Id,E.On(V(-5.8,Y,14),Spin(Pi)),30,60,LagoonPale);
        }
    }
    // Every flight climbs towards -X. The banister is on its open side and a
    // skirting closes the crack against the wall.
    void Banister(int Id,V Start,double Run,double Rise,double From,double To,double Wall)
    {
        const double Long=FMath::Sqrt(Run*Run+Rise*Rise);
        const FEasel E{Start,Spin(Pi)*FQuat(V::RightVector,-atan2(Rise,Run))};
        Mass(Id,E,V(Long*From,-105,-14),V(Long*To,-95,72),Lagoon);
        Eased(Id,E,V(Long*From,-108,66),V(Long*To,-92,73),Gilt,2.6);
        if(Wall>95.)Dress(Id,E,V(0,94,-16),V(Long,Wall,5),Vermilion);
    }

    // Ornament -------------------------------------------------------------

    // A band or a strap of metal is rolled over at every edge. Timber, plaster and paint keep
    // their square ones, which the engraver needs.
    void Dress(int Id,const FEasel& E,V From,V To,const Paint& Tone)
    {
        if(!Ornate)return;
        if(Tone.Metal>.2f)Eased(Id,E,From,To,Tone,1.6);
        else Kit.Box(Id,E.At((From+To)*.5),((To-From)*.5).GetAbs(),Tone,E.Turn);
    }
    // A box with every edge rolled over, for metal that people brush past. It has as many
    // corners as a plain one, and light turns from face to face between them.
    void Eased(int Id,const FEasel& E,V From,V To,const Paint& Tone,double Ease=1.8)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        const V Half=((To-From)*.5).GetAbs(),Middle=Kit.At(E.At((From+To)*.5));
        const V Inner=Half-V(FMath::Min(Ease,.7*Half.GetMin()));
        const FQuat Q=Kit.Turn(E.Turn);
        const int Base=M.P.Num();
        // Three points stand at each corner, one for every face that meets there.
        for(int K=0;K<8;++K)for(int A=0;A<3;++A)
        {
            const V Sense(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
            V Spot=Inner*Sense,Out=V::ZeroVector;
            Spot[A]=Half[A]*Sense[A];
            Out[A]=Sense[A];
            M.Vertex(Middle+Q.RotateVector(Spot),Q.RotateVector(Out),Tone);
        }
        auto On=[Base](int K,int A){return Base+K*3+A;};
        for(int A=0;A<3;++A)
        {
            const int B=(A+1)%3,D=(A+2)%3,U=1<<B,W=1<<D;
            for(const int S:{0,1<<A})Patch(M,On(S,A),On(S|U,A),On(S|U|W,A),On(S|W,A));
            for(const int S:{0,U,W,U|W})Patch(M,On(S,B),On(S|(1<<A),B),On(S|(1<<A),D),On(S,D));
        }
        for(int K=0;K<8;++K)Facet(M,On(K,0),On(K,1),On(K,2));
    }
    // A bar of metal is lit all round in one piece. Timber keeps the plain pairs that the
    // engraver needs for its grain.
    void Spar(int Id,V From,V To,double R,const Paint& Tone,int Steps=6)
    {
        if(!Ornate)return;
        if(Tone.Metal<.2f)
        {
            Kit.Rod(Id,From,To,R,Tone,R>15.?FMath::Max(Steps,18):R>4.4?FMath::Max(Steps,9):Steps);
            return;
        }
        const V Path[]={From,To};
        Tube(Id,Path,R,R,R>10.?12:R>4.4?10:7,Tone);
    }
    // The same along any path, from one radius to another. Both ends are closed.
    void Tube(int Id,TConstArrayView<V> Path,double R0,double R1,int Sides,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        const int Last=Path.Num()-1,Base=M.P.Num();
        V Way=(Path[1]-Path[0]).GetSafeNormal(),Side=FMath::Abs(Way.Z)<.9?V::UpVector:V::ForwardVector;
        for(int J=0;J<=Last;++J)
        {
            Way=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
            Side=(Side-Way*(Side|Way)).GetSafeNormal();
            const V Over=Way^Side;
            const double R=FMath::Lerp(R0,R1,double(J)/Last);
            for(int K=0;K<Sides;++K)
            {
                const V Out=Side*cos(K*2.*Pi/Sides)+Over*sin(K*2.*Pi/Sides);
                M.Vertex(Kit.At(Path[J]+Out*R),Kit.Heading.RotateVector(Out),Tone);
                if(!J)continue;
                const int A=Base+(J-1)*Sides+K,B=Base+(J-1)*Sides+(K+1)%Sides;
                M.Tri(A,B+Sides,B);
                M.Tri(A,A+Sides,B+Sides);
            }
        }
        for(int End:{0,Last})
        {
            const V Out=(End?Path[Last]-Path[Last-1]:Path[0]-Path[1]).GetSafeNormal();
            const int Tip=M.P.Num(),Rim=Base+End*Sides;
            M.Vertex(Kit.At(Path[End]+Out*(.35*(End?R1:R0))),Kit.Heading.RotateVector(Out),Tone);
            for(int K=0;K<Sides;++K)M.Tri(Tip,Rim+(End?(K+1)%Sides:K),Rim+(End?K:(K+1)%Sides));
        }
    }
    // Turned metal and glaze at a place to work.
    void Spun(int Id,const FEasel& E,std::initializer_list<FRim> Outline,int Sides)
    {
        if(Ornate)Pour(Kit.Art(Id),Kit.At(E.Base),Kit.Turn(E.Turn),Outline.begin(),int(Outline.size()),Sides);
    }
    // An octagon with round corners, for glazed and cast work. Rings From to To of an outline
    // are drawn here, so two panels can share one curve. Distances are to a face. The prisms
    // that make it solid stay as they are.
    void Vase(int Id,V Foot,const FRim* Rims,int Count,int From,int To,double Ease=.08)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        int Last=0;
        for(int J=From;J<=To;++J)
        {
            const FVector2D Look=Bearing(Rims,Count,J);
            const double A=Rims[J].Reach,Flat=A*(HalfSide-Ease);
            const int First=M.P.Num();
            for(int K=0;K<24;++K)
            {
                // Each corner has the end of one face, its own middle and the start of the next.
                const int Slot=(K+22)%24,Bend=Slot%3;
                const double Angle=(Slot/3+Bend*.5)*Eighth;
                const V Out=Compass(Angle),Aside=Compass(Angle+Pi*.5);
                const V Spot=Bend==1?Out*(A*(ToCorner-.2*Ease)):Out*A+Aside*(Bend?-Flat:Flat);
                M.Vertex(Kit.At(Foot+Spot+Up(Rims[J].Rise)),Kit.Heading.RotateVector(Out*Look.X+Up(Look.Y)),Rims[J].Tone);
            }
            if(J>From && !Crease(Rims,Count,J-1))
                for(int K=0;K<24;++K)Patch(M,Last+K,Last+(K+1)%24,First+(K+1)%24,First+K);
            Last=First;
        }
    }
    void Vase(int Id,V Foot,std::initializer_list<FRim> Outline,double Ease=.08)
    {
        Vase(Id,Foot,Outline.begin(),int(Outline.size()),0,int(Outline.size())-1,Ease);
    }
    // A moulding along bay K of an octagon, listed upwards. It is mitred where it meets the
    // next one, unless it is cut short before that, and a cut has a flat end. Stop closes the
    // mitre at its far end too, for when nothing goes on from there.
    void Wire(int Id,int K,std::initializer_list<FRim> Outline,double From=-1.e4,double To=1.e4,bool Stop=false)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        const FRim* Rims=Outline.begin();
        const int Count=int(Outline.size()),Base=M.P.Num();
        const V Out=Compass(K*Eighth),Aside=Compass(K*Eighth+Pi*.5);
        for(int J=0;J<Count;++J)
        {
            const FVector2D Look=Bearing(Rims,Count,J);
            const double Half=Rims[J].Reach*HalfSide;
            const V Middle=Out*Rims[J].Reach+Up(Rims[J].Rise),Normal=Kit.Heading.RotateVector(Out*Look.X+Up(Look.Y));
            M.Vertex(Kit.At(Middle+Aside*FMath::Max(From,-Half)),Normal,Rims[J].Tone);
            M.Vertex(Kit.At(Middle+Aside*FMath::Min(To,Half)),Normal,Rims[J].Tone);
            if(J)Patch(M,Base+J*2,Base+J*2+1,Base+J*2-1,Base+J*2-2);
        }
        for(int End:{0,1})
        {
            const double Half=Rims[0].Reach*HalfSide;
            const bool Cut=End?To<Half:From>-Half;
            if(!Cut && !(Stop && End))continue;
            const V Way=Kit.Heading.RotateVector(Cut?Aside*(End?1.:-1.):Compass((K+.5)*Eighth+Pi*.5));
            const int First=M.P.Num();
            for(int J=0;J<Count;++J)
            {
                const V Spot=M.P[Base+J*2+End];
                M.Vertex(Spot,Way,Rims[0].Tone);
                if(J>1)Facet(M,First,First+J-1,First+J);
            }
        }
    }
    // A square band along bay K, for timber that keeps its edges and its grain.
    void Band(int Id,int K,double In,double Out,double Lo,double Hi,const Paint& Tone,double From=-1.e4,double To=1.e4)
    {
        Wire(Id,K,{{In,Lo,Tone},{Out,Lo,Tone},{Out,Lo,Tone},{Out,Hi,Tone},{Out,Hi,Tone},{In,Hi,Tone}},From,To);
    }
    // A rib down corner K of the bell. Prior and Next are the rings before and after this
    // length, so two lengths meet in one clean bend even if they are different panels. At
    // the end of a whole rib they repeat its own ring.
    void Rib(int Id,int K,FRing Prior,FRing Low,FRing High,FRing Next,double R0,double R1)
    {
        if(!Ornate)return;
        constexpr int Sides=12;
        auto& M=Kit.Art(Id);
        const V Out=Compass((K+.5)*Eighth),Aside=Compass((K+.5)*Eighth+Pi*.5);
        const int Base=M.P.Num();
        const double Here=Pitch(Low,High),Long=Slant(Low,High);
        auto Beyond=[Here](FRing A,FRing B){return A.Z==B.Z?Here:Pitch(A,B);};
        const double Before=Beyond(Prior,Low),After=Beyond(High,Next);
        // It is drawn as full as the sheets on either side of it, in a length for every two feet.
        const int Steps=FMath::Clamp(FMath::RoundToInt32(Long/60.),1,6);
        // Where two faces have come out by a cm, their corner has gone this way.
        const V Square=Out*(ToCorner*cos(Here))+Up(sin(Here));
        for(int Step=0;Step<=Steps;++Step)
        {
            const double S=double(Step)/Steps,R=FMath::Lerp(R0,R1,S);
            const double Lean=Step==0?.5*(Here+Before):Step==Steps?.5*(Here+After):Here;
            const V Back=Out*cos(Lean)+Up(sin(Lean));
            const V Middle=FMath::Lerp(Corner(K,Low),Corner(K,High),S)+Square*Entasis(Long,.5*(Before-Here),.5*(After-Here),S);
            for(int J=0;J<Sides;++J)
            {
                const double A=J*2.*Pi/Sides;
                M.Vertex(Kit.At(Middle+Aside*(R*cos(A))+Back*(R*sin(A)/cos(Lean-Here))),
                    Kit.Heading.RotateVector(Aside*cos(A)+Back*sin(A)),Shade(Copper,.92+.12*sin(A)));
            }
            const int Upper=Base+Step*Sides,Lower=Upper-Sides;
            for(int J=0;Step && J<Sides;++J)Patch(M,Lower+J,Lower+(J+1)%Sides,Upper+(J+1)%Sides,Upper+J);
        }
    }
    // Counter-clockwise from the visible side. The last two corners take Far.
    void Leaf(int Id,V A,V B,V D,V F,const Paint& Near,const Paint& Far)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        const int K=M.P.Num();
        M.Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(F),Near);
        M.Colors[K+2]=M.Colors[K+3]=Far.Color;
    }
    void Turned(int Id,const FEasel& E,double Lo,double Hi,double R0,double R1,const Paint& Tone,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(E.Base),Lo,Hi,R0,R1,Tone,Steps,0.,2.*Pi,Kit.Turn(E.Turn));
    }
    // A level octagon, seen from above or from below.
    void Lid(int Id,V Middle,double A,const Paint& Tone,bool Below=false)
    {
        if(!Ornate)return;
        const double R=A*ToCorner;
        Kit.Art(Id).Lathe(Kit.At(Middle),0.,0.,Below?0.:R,Below?R:0.,Tone,8,Eighth*.5,Eighth*8.5,Kit.Turn());
    }
    // Round an upright octagon, standing off its faces. The band is forged with a round back.
    void Hoop(int Id,V Foot,FRing At,double Tall,double Proud,const Paint& Tone)
    {
        Vase(Id,Foot,{{At.A-4.,At.Z,Shade(Tone,.72)},{At.A+Proud,At.Z+.24*Tall,Tone},{At.A+Proud,At.Z+.76*Tall,Shade(Tone,1.1)},
            {At.A-4.,At.Z+Tall,Tone}});
    }
    // A rivet with a low round head, on something that faces Out.
    void Stud(int Id,V At,V Out,double R,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        const V Side=(Out^(FMath::Abs(Out.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal(),Over=Out^Side;
        const int First=M.P.Num();
        M.Vertex(Kit.At(At+Out*(.6*R)),Kit.Heading.RotateVector(Out),Shade(Tone,1.12));
        for(int K=0;K<6;++K)
        {
            const V Ray=Side*cos(K*Pi/3.)+Over*sin(K*Pi/3.);
            M.Vertex(Kit.At(At+Ray*R-Out*.5),Kit.Heading.RotateVector((Ray+Out*.45).GetSafeNormal()),Shade(Tone,.78));
        }
        for(int K=0;K<6;++K)Facet(M,First,First+1+K,First+1+(K+1)%6);
    }
    // A standing seam up a beaten face, where two sheets are folded over each other. U is its
    // place between the middle of the whole face and its edge. Both ends are closed.
    void Seam(int Id,const FEasel& E,const FSkin& Skin,double U,double Lo,double Hi)
    {
        if(!Ornate || Skin.Long<=0.)return;
        // Across, proud, and how the light leans over it.
        static constexpr double Fold[][3]={{-1.,-.3,-1.1},{-.55,1.,-.4},{.55,1.,.4},{1.,-.3,1.1}};
        const int Steps=FMath::Clamp(FMath::RoundToInt32((Hi-Lo)/40.),2,10);
        auto& M=Kit.Art(Id);
        const int First=M.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const double Z=FMath::Lerp(Lo,Hi,double(J)/Steps),S=FMath::Clamp(Z/Skin.Long,0.,1.),Y=U*FMath::Lerp(Skin.Half0,Skin.Half1,S);
            const double Lift=Billow(Skin,Y,Z);
            const Paint Tone=Mix(Skin.Low,Skin.High,float(S));
            for(int K=0;K<4;++K)
            {
                M.Vertex(Kit.At(E.At(V(Lift+2.6*Fold[K][1],Y+3.*Fold[K][0],Z))),
                    Kit.Heading.RotateVector(E.Turn.RotateVector(V(1.,Fold[K][2],0.).GetSafeNormal())),Shade(Tone,K%3?1.14:.7));
                if(J && K)Patch(M,First+(J-1)*4+K-1,First+(J-1)*4+K,First+J*4+K,First+J*4+K-1);
            }
        }
        const V Rise=Kit.Heading.RotateVector(E.Turn.GetAxisZ());
        const int Last=First+Steps*4;
        Pane(M,M.P[First],M.P[First+1],M.P[First+2],M.P[First+3],-Rise,Shade(Skin.Low,.7));
        Pane(M,M.P[Last],M.P[Last+1],M.P[Last+2],M.P[Last+3],Rise,Shade(Skin.High,.7));
    }
    // Rivets up one side of a beaten face, where the rib of that corner holds the sheet down.
    void Rivets(int Id,const FEasel& E,const FSkin& Skin,double Way,double Lo,double Hi)
    {
        if(!Ornate || Skin.Long<=0.)return;
        const int Count=FMath::Max(1,FMath::RoundToInt32((Hi-Lo)/34.));
        for(int J=0;J<Count;++J)
        {
            const double Z=FMath::Lerp(Lo,Hi,(J+.5)/Count),Y=Way*(FMath::Lerp(Skin.Half0,Skin.Half1,Z/Skin.Long)-21.);
            Stud(Id,E.At(V(Billow(Skin,Y,Z),Y,Z)),E.Turn.GetAxisX(),2.3,Copper);
        }
    }
    // A course of pearls along a beaten face, as founders set beside a moulding wire. Where a
    // face is built of several panels, each takes the pearls From one place To another.
    void Pearls(int Id,const FEasel& E,const FSkin& Skin,double Z,const Paint& Tone,double From=-1.e4,double To=1.e4)
    {
        if(!Ornate || Skin.Long<=0.)return;
        const double Half=FMath::Lerp(Skin.Half0,Skin.Half1,Z/Skin.Long)-32.;
        const int Count=FMath::Max(1,FMath::RoundToInt32(Half/16.));
        for(int J=-Count;J<=Count;++J)
        {
            const double Y=Half*J/Count;
            if(Y>=From && Y<To)Stud(Id,E.At(V(Billow(Skin,Y,Z),Y,Z)),E.Turn.GetAxisX(),3.2,Tone);
        }
    }
    // A flame in the round, for a finial that is seen from every side. It swells out of a narrow
    // foot, leans over and curls back to a point, and its oval section winds up it.
    void Tongue(int Id,const FEasel& E,double Wide,double Tall,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Rings=9,Sides=10;
        auto Spot=[&](double T,double A)
        {
            const double Girth=.7*Wide*FMath::Pow(FMath::Max(0.,1.-T),1.15)*(.34+1.5*FMath::Pow(FMath::Max(0.,T),.6))*(1.+.16*cos(2.*A));
            return V(Girth*cos(A+1.3*T),Wide*(.2*sin(3.4*T)-.34*T*T)+Girth*sin(A+1.3*T),T*Tall);
        };
        auto& M=Kit.Art(Id);
        const FQuat Q=Kit.Turn(E.Turn);
        const int First=M.P.Num();
        for(int J=0;J<Rings;++J)for(int K=0;K<Sides;++K)
        {
            const double T=double(J)/Rings,A=K*2.*Pi/Sides;
            const V Sweep=Spot(T,A+.06)-Spot(T,A-.06),Climb=Spot(FMath::Min(T+.03,.97),A)-Spot(FMath::Max(T-.03,0.),A);
            M.Vertex(Kit.At(E.At(Spot(T,A))),Q.RotateVector((Sweep^Climb).GetSafeNormal()),Shade(Tone,(.74+.36*T)*(1.+.08*cos(2.*A))));
        }
        const int Tip=M.P.Num(),Last=Tip-Sides;
        M.Vertex(Kit.At(E.At(Spot(1.,0.))),Q.RotateVector(V(0.,-1.34*Wide,Tall).GetSafeNormal()),Shade(Tone,1.12));
        for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            for(int J=1;J<Rings;++J)Patch(M,First+(J-1)*Sides+K,First+(J-1)*Sides+Next,First+J*Sides+Next,First+J*Sides+K);
            Facet(M,Last+K,Last+Next,Tip);
        }
    }
    // A glazed tile that stands out of a wall with bevelled edges. X of its two corners is where
    // it meets the wall and where its own face is.
    void Tile(int Id,const FEasel& E,V From,V To,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        const double Bevel=FMath::Min(2.4,.2*FMath::Min(To.Y-From.Y,To.Z-From.Z));
        const V Out=Kit.Heading.RotateVector(E.Turn.GetAxisX());
        // Corners go round from the lower left. The face is drawn in by the bevel.
        auto Spot=[&](int K,bool Raised)
        {
            const double Inset=Raised?Bevel:0.;
            return Kit.At(E.At(V(Raised?To.X:From.X,K==0 || K==3?From.Y+Inset:To.Y-Inset,K<2?From.Z+Inset:To.Z-Inset)));
        };
        Pane(M,Spot(0,true),Spot(1,true),Spot(2,true),Spot(3,true),Out,Tone);
        // The bevel under it is in shade and the one over it catches the sky.
        static constexpr double Light[]={.74,.92,1.14,.9};
        for(int K=0;K<4;++K)Pane(M,Spot(K,false),Spot((K+1)%4,false),Spot((K+1)%4,true),Spot(K,true),Out,Shade(Tone,Light[K]));
    }
    // A curved knee of timber that carries the brim from a corner post. X is out from the post
    // and Z is up. It arches from Foot on the post to its Tip, and both sides are flat for the grain.
    void Brace(int Id,const FEasel& E,double From,double Reach,double Foot,double Top,double Tip,double Half)
    {
        if(!Ornate)return;
        constexpr int Cuts=8;
        auto& M=Kit.Art(Id);
        const V Out=Kit.Heading.RotateVector(E.Turn.GetAxisX()),Aside=Kit.Heading.RotateVector(E.Turn.GetAxisY());
        const V High=Kit.Heading.RotateVector(E.Turn.GetAxisZ());
        const double Arch=Tip-10.-Foot;
        // Along its length: the upper edge, or the arch of the underside.
        auto Spot=[&](int J,bool Under,double Y)
        {
            const double T=double(J)/Cuts;
            return Kit.At(E.At(V(From+Reach*T,Y,Under?Tip-10.-Arch*(1.-T)*(1.-T):FMath::Lerp(Top,Tip,T))));
        };
        for(double S:{-1.,1.})
        {
            const int First=M.P.Num();
            for(int J=0;J<=Cuts;++J)
            {
                M.Vertex(Spot(J,false,S*Half),Aside*S,Timber);
                M.Vertex(Spot(J,true,S*Half),Aside*S,Timber);
                if(J)Patch(M,First+J*2-2,First+J*2,First+J*2+1,First+J*2-1);
            }
        }
        for(int Under=0;Under<2;++Under)
        {
            const int First=M.P.Num();
            for(int J=0;J<=Cuts;++J)
            {
                const double T=double(J)/Cuts,Slope=Under?2.*Arch*(1.-T)/Reach:(Tip-Top)/Reach;
                const V Normal=(Under?Out*Slope-High:High-Out*Slope).GetSafeNormal();
                M.Vertex(Spot(J,Under!=0,-Half),Normal,Shade(Timber,Under?.8:1.1));
                M.Vertex(Spot(J,Under!=0,Half),Normal,Shade(Timber,Under?.8:1.1));
                if(J)Patch(M,First+J*2-2,First+J*2,First+J*2+1,First+J*2-1);
            }
        }
        Pane(M,Spot(Cuts,false,-Half),Spot(Cuts,false,Half),Spot(Cuts,true,Half),Spot(Cuts,true,-Half),Out,Timber);
    }

    // Three signs repeat all over the guild: a flame, a burst and a bell.
    // The flame is one leaf with a full curve to it, lit as if it stood out in the middle.
    // Small ones, which are many, make do with fewer points. One on a keg is wrapped round
    // it, and Girth is then how far its middle is from the axis. One on beaten metal is laid in
    // rings round its heart, each of which follows the swell of that Bed. Lies is then where
    // the foot of the flame is on the whole face.
    void Flame(int Id,const FEasel& E,double Wide,double Tall,const Paint& Tone,double Girth=0.,const FSkin* Bed=nullptr,FVector2D Lies=FVector2D::ZeroVector)
    {
        if(!Ornate)return;
        static constexpr double Full[][2]={{0.,0.},{.24,.03},{.41,.12},{.5,.27},{.46,.44},{.35,.61},{.21,.79},{.07,1.},
            {-.05,.82},{-.21,.68},{-.38,.54},{-.49,.39},{-.5,.25},{-.4,.11},{-.23,.03}};
        static constexpr double Few[][2]={{0.,0.},{.38,.09},{.5,.29},{.38,.57},{.07,1.},{-.2,.72},{-.44,.5},{-.5,.26},{-.36,.08}};
        const bool Small=Tall<70.;
        const int Points=Small?int(UE_ARRAY_COUNT(Few)):int(UE_ARRAY_COUNT(Full)),Rings=Bed?4:1;
        auto& M=Kit.Art(Id);
        const int First=M.P.Num();
        auto Put=[&](double Y,double Z,V Out,const Paint& Coat)
        {
            V Spot(0,Y*Wide,Z*Tall);
            if(Girth>0.)
            {
                Spot.X=FMath::Sqrt(Girth*Girth-Spot.Y*Spot.Y)-Girth;
                Out=(Out+V(0,Spot.Y/Girth,0)).GetSafeNormal();
            }
            if(Bed)Spot.X+=Billow(*Bed,Lies.X+Spot.Y,Lies.Y+Spot.Z);
            M.Vertex(Kit.At(E.At(Spot)),Kit.Heading.RotateVector(E.Turn.RotateVector(Out)),Coat);
        };
        const Paint Heart=Shade(Tone,1.07);
        Put(.01,.34,V::ForwardVector,Heart);
        for(int K=0;K<Points;++K)
        {
            const double Y=Small?Few[K][0]:Full[K][0],Z=Small?Few[K][1]:Full[K][1];
            const V Out=V(1.,.62*(Y-.01),.42*(Z-.34)).GetSafeNormal();
            for(int J=1;J<=Rings;++J)
            {
                const double R=double(J)/Rings;
                Put(FMath::Lerp(.01,Y,R),FMath::Lerp(.34,Z,R),FMath::Lerp(V::ForwardVector,Out,R).GetSafeNormal(),Mix(Heart,Shade(Tone,.8+.24*Z),float(R)));
            }
        }
        // Ring J of spoke K. A plain flame has one ring, which is its outline.
        auto On=[First,Rings](int K,int J){return First+K*Rings+J;};
        for(int K=0;K<Points;++K)
        {
            const int Next=(K+1)%Points;
            M.Tri(First,On(Next,1),On(K,1));
            for(int J=1;J<Rings;++J)
            {
                M.Tri(On(K,J),On(Next,J),On(Next,J+1));
                M.Tri(On(K,J),On(Next,J+1),On(K,J+1));
            }
        }
    }
    void Fire(int Id,const FEasel& E,double Wide,double Tall)
    {
        Flame(Id,E,Wide,Tall,Gilt);
        Flame(Id,E.On(V(1.2,0,Tall*.07)),Wide*.76,Tall*.78,Ember);
        Flame(Id,E.On(V(2.4,0,Tall*.13)),Wide*.42,Tall*.5,Blaze);
    }
    // As a window it is a firework caught in glass. Cast in metal, it is a mark. The frame
    // goes Back into whatever it is fixed to.
    void Burst(int Id,const FEasel& E,double R,const Paint& Field,const Paint& Major,const Paint& Minor,double Back=6.)
    {
        if(!Ornate)return;
        // One turned piece: the field, a rolled frame round it and a boss where the rays meet.
        // People stand right in front of them, so the frame has to pass for a true circle.
        const FEasel Face=E.On(V(2,0,0),Axle());
        const int Sides=BurstSides(R);
        Spun(Id,Face,{{R,0.,Shade(Field,.8)},{0.,0.,Shade(Field,1.12)}},Sides);
        Spun(Id,Face,{{R+9.,-Back,Shade(Gilt,.68)},{R+6.4,5.6,Gilt},{R+.2,5.6,Shade(Gilt,1.08)},{R-3.,.2,Shade(Gilt,.7)}},Sides);
        auto Ray=[&](double A,double Root,double Broad,double Tip,double Half,const Paint& Tone)
        {
            auto Spot=[&](double Far,double Angle){return E.At(V(3.2,Far*R*cos(Angle),Far*R*sin(Angle)));};
            Leaf(Id,Spot(Root,A),Spot(Broad,A-Half),Spot(Tip,A),Spot(Broad,A+Half),Tone,Tone);
        };
        for(int K=0;K<8;++K)
        {
            const double A=K*Eighth,Next=A+Eighth*.5;
            Ray(A,.16,.6,.95,.17,Major);
            Ray(Next,.16,.42,.68,.17,Minor);
            // Sparks have already flown on beyond the short rays.
            Ray(Next,.77,.84,.92,.06,Major);
        }
        Spun(Id,Face,{{.18*R,1.,Shade(Gilt,.7)},{.13*R,1.8+.06*R,Gilt},{0.,2.2+.09*R,Shade(Gilt,1.1)}},R<30.?10:14);
    }
    // Always a multiple of four, so that half a frame ends on a corner.
    static int BurstSides(double R){return R<30.?20:R<60.?28:32;}
    // Rim is the middle of the mouth. The wall is poured in one sweep from a turned lip over
    // a raised wire to the crown, and it is dark inside. A small one has fewer turns, and a
    // bell that stands on the ground needs no inside.
    static void PourBell(Reef::FReefMesh& M,V Rim,double R,const Paint& Body,const Paint& Trim,int Steps,FQuat Q,bool Hollow=true)
    {
        auto At=[R](double Reach,double Rise,const Paint& Tone){return FRim{Reach*R,Rise*R,Tone};};
        if(R<16.)
        {
            const FRim Wall[]={At(.93,.02,Shade(Trim,.7)),At(1.01,.05,Trim),At(.86,.22,Trim),At(.72,.64,Body),At(.64,1.08,Shade(Body,1.08)),
                At(.48,1.38,Body),At(.18,1.54,Shade(Body,.9)),At(.13,1.78,Shade(Body,.8)),At(0.,1.86,Body)};
            Pour(M,Rim,Q,Wall,int(UE_ARRAY_COUNT(Wall)),Steps);
        }
        else
        {
            const FRim Wall[]={At(.9,.035,Shade(Trim,.6)),At(.975,0.,Shade(Trim,.84)),At(1.015,.05,Trim),At(.985,.12,Shade(Trim,1.1)),
                At(.9,.2,Shade(Trim,.9)),At(.9,.2,Shade(Body,.84)),At(.81,.38,Body),At(.735,.64,Body),At(.69,.88,Body),
                At(.655,1.05,Shade(Body,.88)),At(.655,1.05,Shade(Trim,.84)),At(.655,1.11,Trim),At(.6,1.22,Shade(Trim,1.1)),
                At(.5,1.36,Trim),At(.5,1.36,Shade(Body,.9)),At(.35,1.465,Body),At(.17,1.535,Shade(Body,1.06)),At(0.,1.56,Body)};
            Pour(M,Rim,Q,Wall,int(UE_ARRAY_COUNT(Wall)),Steps);
        }
        if(!Hollow)return;
        // Listed from the top, so it is lit from within.
        const FRim Inside[]={At(0.,1.1,Shade(BellMouth,.4)),At(.5,.92,Shade(BellMouth,.5)),At(.68,.46,Shade(BellMouth,.8)),At(.92,.03,Shade(Trim,.5))};
        Pour(M,Rim,Q,Inside,int(UE_ARRAY_COUNT(Inside)),Steps);
    }

    // A star with a thick heart, so that it is never seen as a line.
    void Spark(int Id,V Heart,FQuat Facing,double R,const Paint& Tips,const Paint& Middle)
    {
        if(!Ornate)return;
        auto& M=Kit.Art(Id);
        V Rim[8];
        for(int K=0;K<8;++K)
        {
            const double Far=K%2?.4*R:R;
            Rim[K]=Kit.At(Heart+Facing.RotateVector(V(0,Far*cos(K*Eighth),Far*sin(K*Eighth))));
        }
        for(double S:{1.,-1.})
        {
            const V Peak=Kit.At(Heart+Facing.RotateVector(V(S*.36*R,0,0)));
            for(int K=0;K<8;++K)
            {
                const V A=Rim[K],B=Rim[(K+1)%8],Normal=((A-Peak)^(B-Peak)).GetSafeNormal()*S;
                const int I=M.P.Num();
                M.Vertex(Peak,Normal,Middle);
                M.Vertex(A,Normal,Tips);
                M.Vertex(B,Normal,Tips);
                if(S>0.)M.Tri(I,I+2,I+1);
                else M.Tri(I,I+1,I+2);
            }
        }
    }
    // A gilded spar of diamond section that bends outward from the axis at
    // Foot. Each ring is a distance from that axis and a height above it.
    void Flare(int Id,V Foot,double Angle,FRing Root,FRing Knee,FRing Tip,double Wide,double Star)
    {
        if(!Ornate)return;
        // It gets a step for every eight degrees or so that it turns. The small ones round a
        // lamp or a staff make do with a few less, and one that is nearly straight has four.
        const FVector2D Rise(Knee.A-Root.A,Knee.Z-Root.Z),Fall(Tip.A-Knee.A,Tip.Z-Knee.Z);
        const double Turn=FMath::Acos(FMath::Clamp(Rise.GetSafeNormal()|Fall.GetSafeNormal(),-1.,1.));
        const int Bends=FMath::Clamp(FMath::RoundToInt32(Turn*(Wide>10.?7.:5.)),4,11);
        const V Out=Compass(Angle),Aside=Compass(Angle+Pi*.5);
        auto Curve=[&](double T)
        {
            const double A=(1.-T)*(1.-T),B=2.*T*(1.-T),D=T*T;
            return FVector2D(A*Root.A+B*Knee.A+D*Tip.A,A*Root.Z+B*Knee.Z+D*Tip.Z);
        };
        auto Edge=[&](int Bend,int K)
        {
            const double T=double(Bend)/Bends,Size=Wide*(1.-.7*T);
            const FVector2D P=Curve(T),Run=(Curve(FMath::Min(1.,T+.05))-Curve(FMath::Max(0.,T-.05))).GetSafeNormal();
            const double Flank=K==0?Size:K==2?-Size:0.,Lift=K==1?.62*Size:K==3?-.62*Size:0.;
            return Foot+Out*(P.X-Run.Y*Lift)+Aside*Flank+Up(P.Y+Run.X*Lift);
        };
        // Each of its four sides is one strip. The arrises stay crisp and the light bends
        // along them.
        auto& M=Kit.Art(Id);
        for(int K=0;K<4;++K)
        {
            const int First=M.P.Num();
            for(int Bend=0;Bend<=Bends;++Bend)
            {
                const V A=Edge(Bend,K),B=Edge(Bend,(K+1)%4),Along=Edge(FMath::Min(Bend+1,Bends),K)-Edge(FMath::Max(Bend-1,0),K);
                const V Normal=Kit.Heading.RotateVector(((B-A)^Along).GetSafeNormal());
                const Paint Tone=Mix(Copper,GiltPale,float(Bend)/Bends);
                M.Vertex(Kit.At(A),Normal,Tone);
                M.Vertex(Kit.At(B),Normal,Tone);
                const int I=First+Bend*2;
                if(Bend)Patch(M,I-2,I-1,I+1,I);
            }
        }
        Spark(Id,Foot+Out*Tip.A+Up(Tip.Z),Spin(Angle),Star,Gilt,Blaze);
    }
    // The heart of the crest. A glowing egg stands in a gilded cup, and eight straps run up
    // over it into a cap that holds the staff. Every strap is in line with one of the tall
    // flares, so from above they read as the start of its rays. All of the metal is slender,
    // because the glass has to stay the brightest thing on the roof from there.
    void Beacon(int Id,V Middle)
    {
        if(!Ornate)return;
        const V Size(56,56,74);
        auto& M=Kit.Art(Id);
        Orb(M,Kit.At(Middle),Size,Kit.Turn(),24,Mix(Blaze,Ember,.75f),Blaze,Shade(Blaze,1.15));
        // Across a strap: its half widths, how proud it is of the glass, how the light leans
        // and how strong that is. Both of its edges are let into the glass.
        static constexpr double Lines[][4]={{-1.,-1.1,-1.2,.72},{-.6,1.8,-.35,1.},{.6,1.8,.35,1.06},{1.,-1.1,1.2,.8}};
        constexpr int Steps=8;
        for(int K=0;K<8;++K)
        {
            const V Out=Compass(K*Eighth),Aside=Compass(K*Eighth+Pi*.5);
            const int First=M.P.Num();
            for(int J=0;J<=Steps;++J)
            {
                const double T=double(J)/Steps,Rise=FMath::Lerp(-.72,1.25,T),Half=FMath::Lerp(3.9,2.2,T);
                const V D=Out*cos(Rise)+Up(sin(Rise)),Look=(D/Size).GetSafeNormal();
                for(const auto& Line:Lines)
                    M.Vertex(Kit.At(Middle+D*Size+Look*Line[1]+Aside*(Half*Line[0])),
                        Kit.Heading.RotateVector((Look+Aside*Line[2]).GetSafeNormal()),Shade(Gilt,Line[3]));
                for(int L=0;J && L<3;++L)
                {
                    const int Low=First+(J-1)*4+L;
                    Patch(M,Low,Low+1,Low+5,Low+4);
                }
            }
        }
        const FEasel E=Plan().On(Middle);
        Spun(Id,E,{{40.,-78.,Shade(Gilt,.6)},{50.,-68.,Shade(Gilt,.74)},{55.6,-54.,Shade(Gilt,.9)},{58.8,-39.,Gilt},{59.8,-33.,Shade(Gilt,1.1)},
            {58.,-28.6,Shade(Gilt,1.12)},{50.4,-31.,Shade(Gilt,.7)}},24);
        Spun(Id,E,{{19.,66.4,Shade(Gilt,.7)},{21.4,71.,Gilt},{19.4,75.4,Shade(Gilt,1.1)},{13.4,79.6,Gilt},{10.8,88.,Shade(Gilt,.86)},{12.4,93.,Shade(Gilt,1.1)},
            {8.6,98.,Shade(Gilt,.9)}},18);
    }
    // Barley-sugar copper. Ridges and hollows are real, and so is their shade.
    void Fluted(int Id,FRing Low,FRing High,double From,double To)
    {
        if(!Ornate)return;
        // Nine rows to a length, so that a ridge winds round the pipe without a kink.
        constexpr int Ribs=12,Rows=9,Around=4*Ribs;
        auto& M=Kit.Art(Id);
        // The skin is one wave round the pipe and a twist up it. Four points to a rib are a
        // ridge, a hollow and the two flanks that turn the light between them.
        auto Spot=[&](double T,double J)
        {
            const double A=J*2.*Pi/Around;
            return Compass(FMath::Lerp(From,To,T)+A)*(FMath::Lerp(Low.A,High.A,T)*(.92+.08*cos(Ribs*A)))+Up(FMath::Lerp(Low.Z,High.Z,T));
        };
        const int First=M.P.Num();
        for(int Row=0;Row<=Rows;++Row)for(int J=0;J<Around;++J)
        {
            const double T=double(Row)/Rows;
            const V Normal=((Spot(T,J+.1)-Spot(T,J-.1))^(Spot(T+.02,J)-Spot(T-.02,J))).GetSafeNormal();
            M.Vertex(Kit.At(Spot(T,J)),Kit.Heading.RotateVector(Normal),Mix(Copper,CopperShade,float(.5-.5*cos(J*Pi*.5))));
            if(!Row)continue;
            const int A=First+(Row-1)*Around+J,B=First+(Row-1)*Around+(J+1)%Around;
            M.Tri(A,B+Around,B);
            M.Tri(A,A+Around,B+Around);
        }
    }
    // A paper lantern on a short cord. It reaches four radii below the hook.
    void Lamp(int Id,V Hook,double R,uint32 Hue=0xff6b29)
    {
        if(!Ornate)return;
        Kit.Rod(Id,Hook,Hook-Up(R*.95),1.6,Timber,4);
        Wick(Id,Hook-Up(R*2.1),R,Hue);
    }
    // The lantern of every town in the same place, colours and light, but turned in smooth
    // pieces. It takes fewer corners than the shared one with its stacked drums.
    void Wick(int Id,V Middle,double R,uint32 Hue)
    {
        const Reef::C Red=Reef::Dye(Hue,.62f);
        const Paint Skin(Red),Warm(FMath::Lerp(Red,Reef::Dye(0xffb840,1.f),.66f)),Pale(FMath::Lerp(Red,Reef::Dye(0xffce6a,1.f),.43f));
        const Paint Gold(0xfbd67d,.26f,.58f,1.f),Frame(0x552837,.44f,.49f);
        const FEasel E=Plan().On(Middle);
        const int Sides=R<20.?12:14;
        Spun(Id,E,{{.54*R,-1.18*R,Skin},{.92*R,-.84*R,Mix(Skin,Warm,.5f)},{R,-.2*R,Warm},{.97*R,.42*R,Pale},{.86*R,.76*R,Mix(Skin,Pale,.5f)},
            {.49*R,1.13*R,Skin}},Sides);
        // Both caps are listed upwards, so the lower one starts at its middle.
        Spun(Id,E,{{0.,-1.24*R,Frame},{.6*R,-1.2*R,Frame},{.6*R,-1.06*R,Shade(Frame,1.3)}},Sides);
        Spun(Id,E,{{.61*R,1.06*R,Shade(Frame,.8)},{.6*R,1.2*R,Shade(Frame,1.3)},{0.,1.25*R,Frame}},Sides);
        for(double S:{-1.,1.})
            Spun(Id,E,{{.88*R,(.86*S-.05)*R,Gold},{.97*R,.86*S*R,Gold},{.86*R,(.86*S+.05)*R,Gold}},Sides);
        Spun(Id,E,{{0.,-1.84*R,Gold},{.13*R,-1.74*R,Gold},{.09*R,-1.24*R,Gold}},6);
        Kit.Kindle(Id,Kit.At(Middle),R,Hue);
    }
    // Folded paper on the wind. Breeze moves a corner by its UV.X, which has to
    // start at whatever the pin moves by and grow along the strip.
    void Tail(int Id,V Pin,V Across,V Drop,int Folds,const Paint& One,const Paint& Two,double Give,double Start=0.)
    {
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        const double Long=Drop.Size();
        for(int J=0;J<Folds;++J)
        {
            const double T0=double(J)/Folds,T1=(J+1.)/Folds;
            const V Shift=Pin+Across*(J%2?.3:-.3);
            const int K=Silk.P.Num();
            Silk.Quad(Kit.At(Shift+Drop*T1-Across),Kit.At(Shift+Drop*T1+Across),Kit.At(Shift+Drop*T0+Across),
                Kit.At(Shift+Drop*T0-Across),J%2?Two:One);
            Silk.UV[K].X=Silk.UV[K+1].X=Start+Give*Long*T1;
            Silk.UV[K+2].X=Silk.UV[K+3].X=Start+Give*Long*T0;
        }
    }
    // A small bell that swings from its hook and is rung by a paper tail.
    void Chime(int Id,V Hook,V Across,double R,const Paint& Paper)
    {
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        const int First=Silk.P.Num();
        const V Rim=Hook-Up(R*2.3),Clapper=Rim-Up(R*.7);
        PourBell(Silk,Kit.At(Rim),R,ChimeGold,ChimeGold,10,Kit.Turn());
        Silk.Rod(Kit.At(Clapper),Kit.At(Hook),1.1,Timber,3);
        const FRim Bead[]={{0.,-.26*R,ChimeGold},{.24*R,0.,ChimeGold},{0.,.3*R,ChimeGold}};
        Pour(Silk,Kit.At(Clapper),Kit.Turn(),Bead,3,7);
        const double Pin=Kit.At(Hook).Z,Give=.007;
        for(int K=First;K<Silk.P.Num();++K)Silk.UV[K].X=Give*FMath::Max(0.,Pin-Silk.P[K].Z);
        Tail(Id,Clapper,Across*(R*.42),Up(-R*2.3),2,Paper,PaperCream,Give,Give*R*3.);
    }

    // Wares ----------------------------------------------------------------

    // Points along Z of its easel. There are some twenty, so each has the sides that its
    // girth asks for.
    void Rocket(int Id,const FEasel& E,double R,double Tall,const Paint& Body,const Paint& Nose)
    {
        const int Steps=R<7.?10:R<10.?12:14;
        Spun(Id,E,{{0.,.06*R,CopperShade},{R,0.,CopperShade}},Steps);
        Spun(Id,E,{{R,0.,Shade(Body,.84)},{R,Tall,Body}},Steps);
        Spun(Id,E,{{.98*R,Tall*.22,Shade(Gilt,.7)},{1.09*R,Tall*.3,Gilt},{.98*R,Tall*.38,Shade(Gilt,.86)}},Steps);
        // The nose is one full curve over a gilded collar.
        Spun(Id,E,{{.98*R,Tall-.12*R,Shade(Gilt,.7)},{1.28*R,Tall+.12*R,Gilt},{1.28*R,Tall+.12*R,Shade(Nose,.84)},{1.02*R,Tall+R,Nose},
            {.52*R,Tall+1.9*R,Shade(Nose,1.08)},{0.,Tall+2.6*R,Nose}},Steps);
    }
    // A star shell, sewn round the middle, with its fuse.
    void Shell(int Id,V Middle,double R,const Paint& Tone)
    {
        if(!Ornate)return;
        const int Sides=R<13.?12:14;
        Orb(Kit.Art(Id),Kit.At(Middle),V(R),Kit.Turn(),Sides,Shade(Tone,.66),Tone,Shade(Tone,1.16));
        Spun(Id,Plan().On(Middle),{{.93*R,-.18*R,Shade(Gilt,.7)},{1.07*R,0.,Gilt},{.93*R,.18*R,Shade(Gilt,.9)}},Sides);
        Spar(Id,Middle+Up(R*.9),Middle+V(R*.2,0,R*1.5),R*.09,OakPale,3);
    }
    // A swept fin of sheet metal. X runs out from the middle of a rocket and Z along it, from
    // the edge that trails to the one that leads. The leading edge is a full curve. Both
    // sides swell a little between the edges and meet in them, so it is thin but never open.
    void Fin(int Id,const FEasel& E,double Root,double Reach,double Foot,double Head,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr int Spans=5,Chords=4;
        auto& M=Kit.Art(Id);
        for(double S:{-1.,1.})
        {
            const int First=M.P.Num();
            for(int J=0;J<=Spans;++J)for(int K=0;K<=Chords;++K)
            {
                // Rows stand closer together toward the tip, where the outline turns.
                const double U=sin(.5*Pi*J/Spans),W=double(K)/Chords,Lead=FMath::Lerp(Head,Foot+10.,FMath::Pow(U,1.8));
                const double Thick=2.1*FMath::Sqrt(FMath::Max(0.,1.-U*U))*FMath::Sqrt(FMath::Max(0.,sin(Pi*W)));
                const V Out(.4*U*U,S,-.55*cos(Pi*W));
                M.Vertex(Kit.At(E.At(V(FMath::Lerp(Root,Reach,U),S*Thick,FMath::Lerp(Foot-2.*U,Lead,W)))),
                    Kit.Heading.RotateVector(E.Turn.RotateVector(Out.GetSafeNormal())),Shade(Tone,.78+.3*U+.08*W));
                if(!J || !K)continue;
                const int Here=First+J*(Chords+1)+K,Under=Here-Chords-1;
                Patch(M,Under-1,Under,Here,Here-1);
            }
        }
    }
    void Pinwheel(int Id,V Hook,const FEasel& E,double R,const Paint& One,const Paint& Two)
    {
        if(!Ornate)return;
        auto& Silk=Kit.Ribbon(Id);
        const int First=Silk.P.Num();
        const V Hub=Hook-Up(R*1.5);
        auto Spot=[&](double Far,double A){return Kit.At(Hub+E.Turn.RotateVector(V(3.*Far,Far*R*cos(A),Far*R*sin(A))));};
        Silk.Rod(Kit.At(Hub),Kit.At(Hook),1.,Timber,3);
        for(int K=0;K<6;++K)
        {
            const double A=K*Pi/3.;
            Silk.Quad(Spot(.12,A),Spot(.86,A+.06),Spot(1.,A+.66),Spot(.5,A+.62),K%2?Two:One);
        }
        for(int K=First;K<Silk.P.Num();++K)Silk.UV[K].X=.14;
    }
    void Keg(int Id,V Foot,double R,double Tall,const Paint& Tone)
    {
        Kit.Block(Id,Foot+Up(Tall*.5),V(R*.86,R*.86,Tall*.5));
        // Three lengths of staves, with a hoop over each of the two joints between them.
        const FEasel E=Plan().On(Foot);
        constexpr int Steps=28;
        Turned(Id,E,0.,Tall*.235,R*.84,R*.97,Tone,Steps);
        Turned(Id,E,Tall*.235,Tall*.775,R*.97,R*.97,Tone,Steps);
        Turned(Id,E,Tall*.775,Tall,R*.97,R*.84,Tone,Steps);
        Spun(Id,E,{{R*.84,Tall*.97,OakPale},{0.,Tall*.97,OakPale}},Steps);
        for(double Z:{.235,.775})
            Spun(Id,E,{{R*.95,Tall*(Z-.04),Shade(Timber,.8)},{R*1.01,Tall*Z,Shade(Timber,1.3)},{R*.95,Tall*(Z+.04),Timber}},Steps);
        for(int K=0;K<2;++K)Flame(Id,E.On(V(0.),Spin(K*Pi+.6)).On(V(R*1.01,0,Tall*.33)),R*.8,Tall*.36,Gilt,R*1.01);
    }
    void Crate(int Id,const FEasel& E,V Half,const Paint& Tone)
    {
        Mass(Id,E,V(-Half.X,-Half.Y,0),V(Half.X,Half.Y,Half.Z*2.),Tone);
        for(double S:{-1.,1.})Dress(Id,E,V(-Half.X-2.,S*Half.Y*.62-5.,0),V(Half.X+2.,S*Half.Y*.62+5.,Half.Z*2.+1.5),Gilt);
        for(double S:{0.,Pi})Flame(Id,E.On(V(0.),Spin(S)).On(V(Half.X+1.,0,Half.Z*.4)),Half.Y*.7,Half.Z*1.2,Cream);
    }

    // Ground ---------------------------------------------------------------

    // The plaza is a firework too, and the first thing seen from a glider. It
    // is flat paint on the terrain, so it can't trip or stop anyone.
    void Plaza()
    {
        const int Id=Kit.Paving();
        if(!Ornate)return;
        const Paint Sand(0xdba968,.93f),Terra(0xb95a3a,.9f),Pale(0xf6d8a2,.9f),Plum(0x7d4347,.9f);
        const Paint TileA(0xc78c5a,.88f),TileB(0xb1744a,.88f),Hot(0xa5341f,.8f,0.f,.3f),Soot(0x6f3f3c,.94f);
        auto& M=Kit.Art(Id);
        auto Kite=[&](V Middle,double A,double Root,double Broad,double Tip,double Half,double Z,const Paint& Tone)
        {
            auto Spot=[&](double Far,double Angle){return Middle+Compass(Angle)*Far+Up(Z);};
            Leaf(Id,Spot(Root,A),Spot(Broad,A-Half),Spot(Tip,A),Spot(Broad,A+Half),Tone,Tone);
        };
        const V Heart=V::ZeroVector;
        // Its rim is seen whole from a glider, so it has a corner for every 80 cm.
        M.Lathe(Kit.Origin,.9,.9,1240.,0.,Sand,96);
        for(double R:{1240.,874.})M.Lathe(Kit.Origin,2.6,2.6,R,R-16.,Plum,96);
        for(int K=0;K<16;++K)
        {
            const double A=K*Pi/8.;
            Kite(Heart,A,1100.,1214.,K%2?1440.:1655.,K%2?.05:.08,1.7,K%2?Pale:Terra);
            if(K%2==0)Kite(Heart,A,1668.,1690.,1714.,.009,1.7,Pale);
            else Kite(Heart,A,892.,980.,1088.,.07,1.7,Terra);
        }
        auto Flag=[&](double X0,double X1,double Half,double Z,const Paint& Tone)
        {
            Leaf(Id,V(X0,-Half,Z),V(X1,-Half,Z),V(X1,Half,Z),V(X0,Half,Z),Tone,Tone);
        };
        for(int J=0;J<5;++J)Flag(708.+J*105.,805.+J*105.,100.,3.4,J%2?Pale:Cream);
        for(int J=0;J<4;++J)Flag(-805.-J*105.,-708.-J*105.,100.,3.4,J%2?Pale:Cream);
        for(double X:{650.,-698.})Flag(X,X+48.,118.,3.4,Timber);
        for(int K=0;K<8;++K)
        {
            const FRing In{262.,1.7},Out{652.,1.7};
            Leaf(Id,Corner(K-1,In),Corner(K-1,Out),Corner(K,Out),Corner(K,In),K%2?TileB:TileA,K%2?TileB:TileA);
            Kite(Heart,K*Eighth,292.,392.,630.,.07,2.6,Pale);
            Kite(Heart,(K+.5)*Eighth,16.,96.,206.,.22,2.6,Blaze);
            // Where the mortars are tested.
            Kite(V(90,-1296,0),K*Eighth+.2,12.,46.,K%2?88.:140.,.24,3.4,Soot);
        }
        Lid(Id,Up(1.7),262.,Hot);
    }

    // Hall -----------------------------------------------------------------

    // Teal dado with a pale check under a gilded rail, and a dark head beam.
    void Cladding(int Id,const FEasel& E,double From,double To,bool Beam=true)
    {
        if(!Ornate)return;
        Dress(Id,E,V(-2,From,-6),V(5,To,64),Lagoon);
        // The rail is rolled over, and laps a little over the head of the dado.
        Eased(Id,E,V(-2,From,63.4),V(8.6,To,71.6),Gilt,2.4);
        if(Beam)Dress(Id,E,V(-2,From,282),V(9,To,306),Timber);
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/26.));
        const double Step=(To-From)/Count;
        for(int J=0;J<Count;++J)
        {
            // The pale half of the check is glazed tile, let into the boards and bevelled.
            const double Y=From+J*Step,Z=J%2?34.:8.;
            Tile(Id,E,V(4.6,Y,Z),V(7.2,Y+Step,Z+26.),LagoonPale);
        }
    }
    void Wainscot(int Id,const FEasel& E,double From,double To)
    {
        Dress(Id,E,V(-2,From,0),V(3,To,60),Timber);
        Dress(Id,E,V(-2,From,60),V(6,To,67),OakPale);
    }

    // A shop window. The sill is a solid counter. Above it one can see, shoot
    // or dive right through the hall.
    void Display(int K,const FSkin& Plaster)
    {
        const int Id=Hall[K][0]=Hall[K][1]=Kit.Panel(Part::Timber,220);
        const FEasel E=Bay(K,690.);
        constexpr double End=690.*HalfSide,Open=205.;
        Board(Id,E,{-End,-Open},{-End,-Open},-40.,306.,40.,Plaster);
        Board(Id,E,{Open,End},{Open,End},-40.,306.,40.,Plaster);
        Board(Id,E,{-Open,Open},{-Open,Open},244.,306.,40.,Plaster);
        Mass(Id,E,V(-40,-Open,-40),V(40,Open,96),Timber);

        // Propped out under the brim and 261 clear of the street.
        const int Shutter=Kit.Panel(Part::Timber,90);
        const FEasel Flap=Bay(K,694.,264.).On(V(0.),FQuat(V::RightVector,-.167));
        Mass(Shutter,Flap,V(0,-202,-3),V(144,202,3),Vermilion);
        Kit.RestOn(Shutter,Id);
        if(!Ornate)return;

        for(int J=-2;J<=2;++J)Dress(Shutter,Flap,V(5,J*80.-20.,-4.4),V(137,J*80.+20.,-2.),Cream);
        Eased(Shutter,Flap,V(137,-205,-7),V(146,205,6),Gilt,2.4);
        for(double S:{-1.,1.})
        {
            // Each cord runs over a wheel that is fixed to the wall above.
            const V Wheel=Bay(K,0.).At(V(716,S*186,342));
            Spar(Shutter,Flap.At(V(139,S*186,3)),Wheel,1.5,OakPale,4);
            Spar(Shutter,Wheel,Bay(K,0.).At(V(688,S*186,342)),2.6,Timber,4);
            // The groove for the cord is turned into it.
            Spun(Shutter,FEasel{Wheel,E.Turn*FQuat(V::ForwardVector,Pi*.5)},{{0.,-3.4,Gilt},{9.4,-3.2,Shade(Gilt,.8)},{10.6,-2.2,Gilt},
                {7.8,0.,Shade(Gilt,.6)},{10.6,2.2,Gilt},{9.4,3.2,Shade(Gilt,.8)},{0.,3.4,Gilt}},12);
        }
        Cladding(Id,E,-End,-Open);
        Cladding(Id,E,Open,End);
        Cladding(Id,E.On(V(40,0,0)),-Open,Open,false);
        Dress(Id,E,V(-2,-Open,282),V(9,Open,306),Timber);
        Dress(Id,E,V(-44,-Open-4.,87),V(49,Open+4.,97),OakPale);
        for(double S:{-1.,1.})Dress(Id,E,V(-43,S*(Open-1.),97),V(6,S*(Open+11.),244),Timber);

        // Finished work stays below the elbow and leaves the sightline open.
        const FEasel Counter=Bay(K,706.,97.);
        Dress(Id,Counter,V(-20,-190,0),V(17,-58,4),Gilt);
        for(int J=0;J<4;++J)Rocket(Id,Counter.On(V(0,-174+J*33,4)),6.5,19,J%2?PaperCream:PaperRed,J%2?Vermilion:Gilt);
        for(int J=0;J<3;++J)Shell(Id,Counter.At(V(-2,-22+J*34,13)),13,J==1?Vermilion:J?Verdigris:NightGlass);
        for(int J=0;J<3;++J)
        {
            // Fountains: a paper cone in a gilded band, with a dark mouth.
            const FEasel Cone=Counter.On(V(0,102+J*36,0));
            const Paint& Tone=J%2?PaperJade:PaperRed;
            Spun(Id,Cone,{{13.,0.,Shade(Tone,.8)},{3.4,27.,Tone},{3.4,27.,BellMouth},{0.,26.,BellMouth}},12);
            Spun(Id,Cone,{{10.4,7.6,Shade(Gilt,.72)},{10.2,11.,Gilt},{7.8,14.6,Shade(Gilt,.9)}},12);
        }
        for(int J=-1;J<=1;++J)Pinwheel(Id,E.At(V(-14,J*128,244)),E,21,J?PaperRed:PaperJade,PaperCream);
    }

    void HallWalls()
    {
        const FSkin Plaster{Cream,CreamShade,Limewash,Timber};
        constexpr double End=690.*HalfSide,Door=120.;
        for(int K=0;K<8;++K)
        {
            const FEasel E=Bay(K,690.),Inside=Room(K,650.);
            if(K==1 || K==7)Display(K,Plaster);
            else if(K%4)
            {
                const int Id=Hall[K][0]=Hall[K][1]=Kit.Panel(Part::Masonry);
                Board(Id,E,{-End,End},{-End,End},-40.,306.,40.,Plaster);
                Cladding(Id,E,-End,End);
                Wainscot(Id,Inside,-268.,268.);
                if(K!=2)
                {
                    // The stair runs across the inner side of bay 6.
                    Burst(Id,E.On(V(0,0,176)),52,NightGlass,Amber,K==5?Jade:Coral);
                    if(K!=6)Burst(Id,Inside.On(V(0,0,176)),52,NightGlass,Amber,K==5?Jade:Coral);
                }
            }
            else
            {
                // The front and the loading door are 240 wide and 262 high.
                for(int S:{0,1})
                {
                    const double Way=S?1.:-1.;
                    const int Id=Hall[K][S]=Kit.Panel(Part::Masonry);
                    const FVector2D Span=S?FVector2D(Door,End):FVector2D(-End,-Door);
                    Board(Id,E,Span,Span,-40.,306.,40.,Plaster);
                    Cladding(Id,E,Span.X,Span.Y);
                    Wainscot(Id,Inside,-Way*Door,-Way*268.);
                    Dress(Id,E,V(-44,Way*(Door-1.),0),V(10,Way*(Door+15.),262),Timber);
                }
                const int Head=Kit.Panel(Part::Timber);
                Mass(Head,E,V(-40,-Door,262),V(0,Door,306),Timber);
                for(int S:{0,1})Kit.RestOn(Head,Hall[K][S]);
                // The red lintel stands proud of the rail and beam on either side.
                Dress(Head,E,V(-2,-Door-15.,264),V(10.5,Door+15.,305),Vermilion);
                Dress(Head,E,V(-43,-Door-15.,264),V(-38,Door+15.,305),Vermilion);
                for(int J=-4;J<=4;++J)
                {
                    Flame(Head,E.On(V(11.5,J*28,267)),24,J%2?25:34,Gilt);
                    Flame(Head,Inside.On(V(4,J*28,267)),24,J%2?25:34,Gilt);
                }
            }
            // A dark post turns the corner. It belongs to the bay before it.
            const FEasel Turn{Corner(K,{690.,0.}),Spin((K+.5)*Eighth)};
            Dress(Hall[K][1],Turn,V(-16,-13,-10),V(9,13,306),Timber);
            // It stands on a brick foot and wears a gilded band, and a knee carries the brim
            // from it, 236 clear of the street. The outside stair climbs past the second corner,
            // which has none.
            Dress(Hall[K][1],Turn,V(-18,-16,-10),V(12,16,22),Brick);
            Eased(Hall[K][1],Turn,V(-17.5,-15,254),V(11,15,262),Gilt,2.2);
            if(K!=1)Brace(Hall[K][1],Turn,8.,95.,236.,300.,322.,8.);
        }
        if(Ornate)
        {
            // Rolls and shells stored above the chest on the blind wall.
            const int Id=Hall[2][0];
            const FEasel Shelf=Room(2,650.);
            for(int Row=0;Row<2;++Row)
            {
                const double Z=158.+Row*62.;
                Dress(Id,Shelf,V(-2,-214,Z),V(27,214,Z+5.),OakPale);
                for(double Y:{-150.,150.})Dress(Id,Shelf,V(-2,Y-4.,Z-22.),V(18,Y+4.,Z),Timber);
                for(int J=0;J<6;++J)
                {
                    const V Spot=Shelf.At(V(13,-180+J*72,Z+5.));
                    if((J+Row)%2)Shell(Id,Spot+Up(12.),12,J%3?Vermilion:NightGlass);
                    else Rocket(Id,Plan().On(Spot),7,18,J%4?PaperCream:PaperJade,Vermilion);
                }
            }
        }

        // Three columns share the gallery with the walls. The rear corner has
        // none, because the casting pit is there.
        for(int J=0;J<3;++J)
        {
            const int K=J==2?7:J*2+1;
            const FEasel Foot=Bay(K,404.);
            const int Id=Column[J]=Kit.Panel(Part::Timber);
            Mass(Id,Foot,V(-13,-13,-20),V(13,13,306),Timber);
            Dress(Id,Foot,V(-19,-19,-4),V(19,19,18),Brick);
            Dress(Id,Foot,V(-16,-16,244),V(16,16,252),Gilt);
            Dress(Id,Foot,V(-20,-20,290),V(20,20,306),OakPale);
            for(double S:{-1.,1.})Spar(Id,Foot.At(V(S*9,0,250)),Foot.At(V(S*56,0,304)),7,Timber);
        }
    }

    // Kiln -----------------------------------------------------------------

    void Kiln()
    {
        // The chamber is 450 across. Its mouth is 186 wide and faces the door.
        constexpr double Wall=265.,End=Wall*HalfSide,Mouth=93.;
        // The faces are flat, but the glaze on them catches the light as if they swelled.
        // They are laid as sheets of points like the copper of the bell, so that the bend runs
        // smoothly from corner to corner. They swell by so little that every flame stays proud.
        FSkin Glaze{KilnShade,KilnRed,KilnFire,KilnShade,.24/End};
        Glaze.Swell=.6;
        int Hearth[3];
        for(int& Id:Hearth)Id=Kit.Panel(Part::Masonry,300);
        for(int K=1;K<8;++K)
        {
            const int Id=Hearth[K<3?0:K>5?1:2];
            const FEasel E=Bay(K,Wall),Inside=Room(K,225.);
            const FVector2D Span(K==1?-Mouth:-End,K==7?Mouth:End);
            FSkin Own=Glaze;
            Own.Bay=K;
            Board(Id,E,Span,Span,-40.,306.,40.,Own);
            // Its belts go round the corners in one piece and stop at the piers of the mouth.
            const double From=K==1?-Mouth:-1.e4,To=K==7?Mouth:1.e4;
            Band(Id,K,Wall-2.,Wall+8.,-6.,22.,Timber,From,To);
            Wire(Id,K,{{Wall-2.,214.,Shade(Gilt,.66)},{Wall+4.6,215.6,Shade(Gilt,.86)},{Wall+6.,220.,Gilt},{Wall+4.6,224.4,Shade(Gilt,1.1)},
                {Wall-2.,226.,Shade(Gilt,.9)}},From,To);
            // The upper one laps over the top of the brickwork, up to the foot of the vessel.
            Band(Id,K,Wall-4.,Wall+9.,288.,306.6,Timber,From,To);
            Fire(Id,E.On(V(1.5,0,46)),92,146);
            if(K==1 || K==7)continue;
            // Painted fire all round the chest.
            Flame(Id,Inside.On(V(1.5,0,2)),158,214,Ember);
            Flame(Id,Inside.On(V(3,0,2)),96,136,Blaze);
        }
        const FEasel Front=Bay(0,Wall);
        for(int S:{0,1})
        {
            const double Way=S?-1.:1.;
            Mass(Hearth[S],Front,V(-40,Way*Mouth,-40),V(0,Way*122,306),KilnShade);
            Eased(Hearth[S],Front,V(-3,Way*(Mouth-1.),0),V(6,Way*(Mouth+11.),262),Gilt,2.6);
        }
        const int Mantel=Kit.Panel(Part::Masonry,200);
        Mass(Mantel,Front,V(-40,-Mouth,262),V(0,Mouth,306),KilnRed);
        for(int S:{0,1})Kit.RestOn(Mantel,Hearth[S]);
        Eased(Mantel,Front,V(-3,-Mouth-11.,261),V(6,Mouth+11.,269),Gilt,2.6);
        for(int J=-2;J<=2;++J)Flame(Mantel,Front.On(V(1.5,J*36,271)),30,J?25:33,J%2?Gilt:Blaze);

        // The vessel swells past the gallery, draws in at the shoulder and goes
        // up through the loft as a neck. Prisms follow it to within 13 cm.
        // Glazed and coppered, so it breaks like tile and not like brick.
        const int Vessel=Kit.Panel(Part::Roof,340);
        for(int Id:Hearth)Kit.RestOn(Vessel,Id);
        Core(Vessel,V(0.),254.,306.,566.);
        Core(Vessel,V(0.),233.,566.,616.);
        Core(Vessel,V(0.),206.,616.,666.);
        Core(Vessel,V(0.),179.,666.,716.);
        const int Neck=Kit.Panel(Part::Roof,240);
        Kit.RestOn(Neck,Vessel);
        Core(Neck,V(0.),154.,716.,788.);
        Core(Neck,V(0.),131.,788.,860.);
        Core(Neck,V(0.),113.,860.,1236.);

        const int Lower=Kit.Panel(Part::Roof,190),Upper=Kit.Panel(Part::Roof),Crest=Kit.Panel(Part::Roof,110);
        Kit.RestOn(Lower,Neck);
        Kit.RestOn(Upper,Lower);
        Kit.RestOn(Crest,Upper);
        Round(Lower,V(0.),88.,1236.,1650.);
        Round(Lower,V(0.),125.,1212.,1240.);
        Round(Upper,V(0.),78.,1650.,2094.);
        Kit.Block(Crest,Up(2212),V(38,38,118));
        if(!Ornate)return;

        // One outline for both. It is straight between the belts, and the rings in between
        // keep the bend of the light close to them. The glaze gives way to copper at 860.
        const FRim Glass[]={{262.,306.,KilnShade},{254.4,430.,Mix(KilnShade,KilnRed,.6f)},{246.,566.,KilnRed},{206.5,640.,Mix(KilnRed,Copper,.2f)},
            {166.,716.,Mix(KilnRed,Copper,.45f)},{143.,788.,Mix(KilnRed,Copper,.7f)},{120.,860.,Mix(KilnRed,Copper,.96f)},{120.,860.,Copper},
            {113.,1048.,Mix(Copper,CopperShade,.5f)},{106.,1236.,CopperShade}};
        constexpr int Rings=int(UE_ARRAY_COUNT(Glass)),Draw=4;
        Vase(Vessel,V(0.),Glass,Rings,0,Draw);
        Lid(Vessel,Up(304.),226.,Ember,true);
        Hoop(Vessel,V(0.),{260.,322.},16.,5.,Timber);
        Hoop(Vessel,V(0.),{249.4,520.},10.,5.,Gilt);
        Hoop(Vessel,V(0.),{246.,560.},12.,6.,Timber);
        Vase(Neck,V(0.),Glass,Rings,Draw,Rings-1);
        Hoop(Neck,V(0.),{166.,708.},14.,6.,Gilt);
        Hoop(Neck,V(0.),{120.,856.},12.,6.,Gilt);
        Hoop(Neck,V(0.),{112.,1064.},12.,5.,Gilt);
        for(int K=0;K<8;++K)
        {
            // Spyholes show the fire on every floor.
            Fire(Vessel,Stave(K,{262.,306.},{246.,566.}).On(V(1.5,0,62)),78,142);
            if(K%2==0)Fire(Neck,Stave(K,{166.,716.},{120.,860.}).On(V(1.5,0,34)),46,88);
        }

        // Chimney. A flange laps over the open throat of the bell and closes under the pipe.
        Vase(Lower,V(0.),{{178.,1210.,Shade(Copper,.8)},{174.,1217.,Copper},{148.,1236.,Mix(Copper,CopperShade,.4f)},{128.,1262.,CopperShade},
            {94.,1264.,Shade(CopperShade,.8)}});
        Fluted(Lower,{122.,1240.},{109.,1650.},0.,1.);
        Fluted(Upper,{109.,1650.},{97.,2050.},1.,2.);
        // Belts hold the pipe, each with a round back. They reach in past its hollows.
        auto Belt=[&](int Id,double Z,double R,double Half)
        {
            Spun(Id,Plan(Z),{{R-34.,-Half,Shade(Gilt,.66)},{R,.55*-Half,Gilt},{R,.55*Half,Shade(Gilt,1.08)},{R-34.,Half,Gilt}},48);
        };
        Belt(Upper,1650.,123.,16.);
        Belt(Upper,1850.,111.,8.);
        Belt(Lower,1444.,123.,8.);
        // The mouth opens like a flower and has a rolled rim. There is fire in it.
        // Gliders look straight down on it, and it stands against the sky from the street.
        constexpr int Petals=36;
        Spun(Upper,Plan(),{{94.,2042.,CopperShade},{101.,2053.,Mix(Copper,CopperShade,.4f)},{122.,2074.,Copper},{140.,2092.,Copper}},Petals);
        Spun(Upper,Plan(),{{140.,2089.,Shade(Gilt,.7)},{148.6,2091.6,Shade(Gilt,.9)},{151.,2097.,Gilt},{146.,2102.,Shade(Gilt,1.1)},{137.,2100.,Gilt},
            {129.,2084.,Ember}},Petals);
        Spun(Upper,Plan(),{{130.,2085.,Ember},{0.,2088.,Blaze}},Petals);
        // Whatever is shot off the top, there is fire under it.
        Lid(Vessel,Up(713.),164.,Ember);
        Lid(Neck,Up(1233.),104.,Ember);
        Lid(Lower,Up(1645.),93.,Ember);

        // The burst. Three tiers of gilded flares part from a glowing heart.
        Beacon(Crest,Up(2158));
        const V Wind=Kit.Heading.UnrotateVector(Compass(.52));
        for(int K=0;K<8;++K)
        {
            const double A=K*Eighth,Next=A+Eighth*.5;
            Flare(Crest,V(0.),A,{62.,2088.},{150.,2560.},{395.,2545.},17.,37.);
            Flare(Crest,V(0.),Next,{78.,2086.},{250.,2400.},{440.,2286.},14.,27.);
            if(K%2)Flare(Crest,V(0.),Next,{38.,2090.},{62.,2430.},{168.,2690.},16.,33.);
            Tail(Crest,Compass(Next)*438.+Up(2264),Compass(Next+Pi*.5)*9.,Wind*96.+Up(-226),6,K%2?PaperJade:PaperRed,PaperCream,.0046);
        }
        // The staff tapers from the cap of the heart up to its star.
        const V Staff[]={Up(2230),Up(2690)};
        Tube(Crest,Staff,9.,6.4,12,Gilt);
        for(double Turn:{0.,Pi*.5})Spark(Crest,Up(2698),Spin(Turn),43,Gilt,Blaze);
    }

    // Floors ---------------------------------------------------------------

    // Boxes that overlap in one floor have the same paint, and the brushwork is
    // in world space, so no seam or flicker can show where they cross.
    void Sector(int Id,int K,double Z,double Near,double Far,double From,double To)
    {
        Mass(Id,Bay(K,0.,Z),V(Near,From,-24),V(Far,To,0),Oak);
    }
    void Plot(int Id,double Z,double X0,double X1,double Y0,double Y1)
    {
        Mass(Id,Plan(Z),V(X0,Y0,-24),V(X1,Y1,0),Oak);
    }
    void Joist(int Id,int K,double Z,double Near,double Far)
    {
        Dress(Id,Bay(K,0.,Z),V(Near,-7,-42),V(Far,7,-24),Timber);
    }
    void Border(int Id,int K,double Z,double Far)
    {
        const FRing In{Far-14.,Z+1.},Out{Far,Z+1.};
        Leaf(Id,Corner(K-1,In),Corner(K-1,Out),Corner(K,Out),Corner(K,In),Lagoon,Lagoon);
    }

    // The gallery leaves an open well in front of the kiln, 168 by 222, and one
    // over the stair. Between that and the kiln is the narrowest lane, of 177.
    void GalleryFloor()
    {
        constexpr double Far=662.,Half=Far*HalfSide,Z=GalleryZ;
        for(int& Id:Deck)Id=Kit.Panel(Part::Floor);
        Sector(Deck[0],0,Z,430,Far,-Half,Half);
        Plot(Deck[0],Z,111,430,111,Half);
        Sector(Deck[1],2,Z,268,Far,-Half,Half);
        Plot(Deck[1],Z,-Half,-111,111,Half);
        Sector(Deck[2],4,Z,268,Far,-Half,Half);
        Plot(Deck[2],Z,-Half,-111,-Half,-111);
        Plot(Deck[3],Z,-Half,Half,-450,-268);
        Plot(Deck[3],Z,111,430,-Half,-111);
        for(int J=0;J<4;++J)
        {
            // Next to the stair the corner stops at the edge of the well.
            const int K=J*2+1;
            Sector(Deck[J],K,Z,387,530,-143,143);
            Sector(Deck[J],K,Z,530,Far,K==7?-211.8:-Half,K==5?211.8:Half);
            Border(Deck[J],K,Z,612.);
            if(J<3)Border(Deck[J],K-1,Z,612.);
            Joist(Deck[J],K,Z,424,654);
        }
        // Landings of the inner stair. The first laps 4 cm over its top step.
        Plot(Deck[2],Z,-320,-221,-655,-450);
        Plot(Deck[3],Z,225,320,-655,-450);
        Joist(Deck[0],0,Z,440,654);
        Joist(Deck[1],2,Z,282,654);
        Joist(Deck[2],4,Z,282,654);
        for(int J=0;J<4;++J)
            for(int K:{J*2,J*2+1})
                for(int S:{0,1})Kit.RestOn(Deck[J],Hall[K][S]);
        Kit.RestOn(Deck[0],Column[0]);
        Kit.RestOn(Deck[1],Column[1]);
        Kit.RestOn(Deck[3],Column[2]);

        const int Well=Kit.Panel(Part::Timber,100),Short=Kit.Panel(Part::Timber,90),Stair=Kit.Panel(Part::Timber,100);
        Rail(Well,Plan(Z).On(V(436,0,0)),-122,122);
        Rail(Well,Plan(Z).On(V(349.5,117,0),Spin(Pi*.5)),-81.5,81.5);
        Kit.RestOn(Well,Deck[0]);
        Rail(Short,Plan(Z).On(V(349.5,-117,0),Spin(-Pi*.5)),-81.5,81.5);
        Kit.RestOn(Short,Deck[3]);
        // On the edge of the floor, so that it takes no headroom from the stair.
        Rail(Stair,Plan(Z).On(V(0,-444,0),Spin(-Pi*.5)),-225,130);
        Kit.RestOn(Stair,Deck[3]);

        // Lanterns hang from the floor they would fall with. Their tassels end
        // at 242, clear of every head.
        for(double S:{-1.,1.})Lamp(Deck[0],V(505,S*176,306),16);
        Lamp(Deck[1],V(120,470,306),16);
        Lamp(Deck[2],V(-470,0,306),16);
    }

    // The loft keeps 300 all round an open well. One can drop past the neck of
    // the kiln to the gallery, or look down two storeys from the rail.
    void LoftFloor()
    {
        constexpr double Far=630.,Half=Far*HalfSide,Near=300.,Rim=Near*HalfSide,Z=LoftZ;
        for(int& Id:Ring)Id=Kit.Panel(Part::Floor);
        for(int J=0;J<4;++J)
        {
            const int K=J*2+1;
            if(J<3)
            {
                Sector(Ring[J],K-1,Z,Near,Far,-Half,Half);
                Border(Ring[J],K-1,Z,574.);
                Joist(Ring[J],K-1,Z,312,636);
            }
            Sector(Ring[J],K,Z,Near,490,-Rim,Rim);
            Sector(Ring[J],K,Z,490,Far,K==7?-171.8:-Half,K==5?184.5:Half);
            Border(Ring[J],K,Z,574.);
            Joist(Ring[J],K,Z,312,636);
            for(int B:{J*2,J*2+1})
                for(int S:{0,1})Kit.RestOn(Ring[J],Skirt[B][S]);
        }
        Plot(Ring[2],Z,-300,-212,-630,-450);
        Plot(Ring[3],Z,225,300,-630,-460);

        for(int J=0;J<4;++J)
        {
            const int Id=Kit.Panel(Part::Timber,100);
            for(int K:{J*2,J*2+1})if(K!=6)Rail(Id,Bay(K,305.5,Z),-128,128);
            Kit.RestOn(Id,Ring[J]);
            // The stair well needs rails too. A gap stays open by the top step.
            if(J==2)Rail(Id,Bay(5,0.,Z).On(V(0,118,0),Spin(Pi*.5)),-440,-311);
            if(J==3)
            {
                Rail(Id,Bay(7,0.,Z).On(V(0,-118,0),Spin(-Pi*.5)),311,490);
                Rail(Id,Plan(Z).On(V(231,0,0),Spin(Pi)),440,618);
            }
        }

        Lamp(Ring[1],V(-70,440,656),18);
        Lamp(Ring[2],V(-450,60,656),18);
        Lamp(Ring[3],V(420,-420,656),18);
        if(!Ornate)return;
        // A small burst of brass hangs over the front well.
        const V Heart(356,0,568);
        Spar(Ring[0],Heart+Up(24),V(356,0,656),2.4,Timber);
        Wick(Ring[0],Heart,23,0xffa23a);
        for(int K=0;K<8;++K)Flare(Ring[0],Heart,K*Eighth,{16.,24.},{40.,40.},{74.,K%2?-14.:12.},5.,K%2?9.:12.);
    }

    // Bell -----------------------------------------------------------------

    void Brim(int Id,int K,double From,double To)
    {
        const double Long=Slant(Lip,Brow),Foot=Lip.A*HalfSide,Head=Brow.A*HalfSide;
        FSkin Skin{VerdigrisPale,VerdigrisDeep,Paint(0xcf7443,.76f,0.f,.12f),Copper,.15/Foot};
        // The sheet swells by a finger's breadth and no more, because one walks and slides on it.
        Skin.Swell=1.4;
        Skin.Long=Long;
        Skin.Half0=Foot;
        Skin.Half1=Head;
        Skin.Bay=K+8;
        const FEasel E=Stave(K,Lip,Brow);
        const FVector2D Low(FMath::Max(From,-Foot),FMath::Min(To,Foot)),High(FMath::Max(From,-Head),FMath::Min(To,Head));
        Board(Id,E,Low,High,0.,Long,14.,Skin,To-From>600.?2:1);
        // A whole bay is laid in three sheets. Their seams start under the roll of the lip.
        if(To-From>600.)for(double U:{-.62,.62})Seam(Id,E,Skin,U,3.,Long-2.);
        // The lip is rolled over the edge of the sheet, and runs out into it above. Bay 1 ends
        // over the outside stair, where nothing meets it.
        Wire(Id,K,{{812.,308.6,Shade(Gilt,.6)},{820.,301.8,Shade(Gilt,.7)},{828.,302.2,Shade(Gilt,.86)},{834.,307.,Gilt},{834.6,313.,Gilt},
            {830.4,318.6,Shade(Gilt,1.1)},{822.,321.4,Shade(Gilt,1.06)},{812.,324.6,Shade(Gilt,.8)}},From,To,K==1);
        if(To<Foot)return;
        // A gilded flame stands on every corner of the lip. It is cast in the round on a turned
        // foot, and all eight lean the same way round the bell.
        const FEasel Horn{Corner(K,{820.,320.}),Spin((K+.5)*Eighth)};
        Spun(Id,Horn,{{12.,-5.,Shade(Gilt,.6)},{14.6,-1.,Shade(Gilt,.8)},{13.,3.4,Gilt},{8.6,6.4,Shade(Gilt,1.1)}},10);
        Tongue(Id,Horn.On(V(0,0,2)),42,76,Gilt);
    }

    // The boards of the bell are flat between two rings, and light bends over their sheets as it
    // would over one casting. Half of every bend is on either side of a ring.
    static FSkin Sheet(const Paint& Low,const Paint& High,FRing Prior,FRing Foot,FRing Head,FRing Next)
    {
        const double Here=Pitch(Foot,Head);
        FSkin Skin{Low,High,GoldLining,Copper,.17/(Foot.A*HalfSide)};
        if(Prior.Z!=Foot.Z)Skin.Under=.5*(Pitch(Prior,Foot)-Here);
        if(Next.Z!=Head.Z)Skin.Over=.5*(Pitch(Head,Next)-Here);
        // It is beaten copper. Every face swells between its ribs and is drawn as full as the
        // bend of the light makes it out to be, within what Entasis allows.
        Skin.Swell=2.2;
        Skin.Long=Slant(Foot,Head);
        Skin.Half0=Foot.A*HalfSide;
        Skin.Half1=Head.A*HalfSide;
        Skin.Curl0=Skin.Under;
        Skin.Curl1=Skin.Over;
        return Skin;
    }
    // One flame is drawn round the front opening and the loft window over it. It starts on the
    // piers, crosses the beam of the great bell and closes in the belfry. T counts its marks.
    static V Halo(double Way,double T)
    {
        const FEasel Low=Stave(0,Hem,Waist),High=Stave(0,Waist,Shoulder);
        const double Long=Slant(Hem,Waist),Top=(604.-Hem.Z)*Long/(Waist.Z-Hem.Z);
        const V Marks[]={Low.At(V(3,Way*146,26)),Low.At(V(3,Way*150,Top*.62)),Low.At(V(3,Way*140,Top+6.)),
            Low.At(V(3,Way*112,Long)),High.At(V(4.5,Way*58,40)),High.At(V(6.5,Way*17,88))};
        return Through(Marks,T);
    }
    void Halo(int Id,double Way,double From,double To,int Steps,double R0,double R1)
    {
        TArray<V,TInlineAllocator<16>> Line;
        for(int J=0;J<=Steps;++J)Line.Add(Halo(Way,FMath::Lerp(From,To,double(J)/Steps)));
        Tube(Id,Line,R0,R1,10,Gilt);
    }

    void SkirtWalls()
    {
        const FSkin Skin=Sheet(VerdigrisDeep,Verdigris,Hem,Hem,Waist,Shoulder);
        const double Long=Slant(Hem,Waist),Scale=Long/(Waist.Z-Hem.Z);
        const double Top=(604.-Hem.Z)*Scale,Sill=(410.-Hem.Z)*Scale;
        // Doors have 274 of headroom. An 80 sill can be jumped, out to the brim.
        const FGap Balcony{-130.,130.,0.,Top},Porch{45.,235.,0.,Top},Hatch{-100.,100.,0.,Top},Casement{-110.,110.,Sill,Top};
        for(int K=0;K<8;++K)
        {
            const FGap* Gap=K==0?&Balcony:K==2?&Porch:K==4?&Hatch:K==3 || K==5?&Casement:nullptr;
            const FEasel E=Stave(K,Hem,Waist);
            Skirt[K][0]=Kit.Panel(Part::Roof,210);
            Skirt[K][1]=K==0 || K==2?Kit.Panel(Part::Roof,210):Skirt[K][0];
            const int Beam=K==0?Kit.Panel(Part::Roof):Skirt[K][1];
            // Weather has marked every face in its own way.
            FSkin Own=Skin;
            Own.Bay=K;
            Face(Skirt[K],Beam,E,Hem,Waist,36.,Gap,Own);
            for(int S:{0,1})
            {
                Kit.RestOn(Skirt[K][S],Hall[K][S]);
                Kit.RestOn(Skirt[K][S],Deck[K/2]);
                if(Beam!=Skirt[K][S])Kit.RestOn(Beam,Skirt[K][S]);
            }
            // Ribs start on the brim. Beside the outside stair there is none, and that one has
            // a gilded foot, because one climbs right past it.
            const FRing Stand=K==1?Hem:FRing{691.,384.};
            Rib(Skirt[K][1],K,Stand,Stand,Waist,Shoulder,12.,12.);
            if(K==1)
                Spun(Skirt[K][1],Plan().On(Corner(K,Hem)),{{0.,-8.,Shade(Gilt,.6)},{8.,-6.4,Shade(Gilt,.7)},{13.6,-1.,Shade(Gilt,.86)},{15.,5.,Gilt},
                    {13.4,9.,Shade(Gilt,1.1)},{10.4,11.,Shade(Gilt,.8)}},14);
            if(!Gap)
            {
                const double Z=(522.-Hem.Z)*Scale;
                const Paint& Second=K==7?Jade:Coral;
                // The window stands on the swell of the sheet, and its frame goes back into it.
                Burst(Beam,E.On(V(Billow(Own,0.,Z),0,Z)),90,NightGlass,Amber,Second,9.);
                if(K!=6)Burst(Beam,E.On(V(-36,0,Z),Spin(Pi)),90,NightGlass,Amber,Second);
            }
            // A face is laid in three sheets, and the rib of each corner is riveted down on it
            // from the brim up. The porch has taken the place of one seam.
            for(double Way:{-1.,1.})
            {
                const int Pier=Skirt[K][Way>0.?1:0];
                if(K!=2 || Way<0.)Seam(Pier,E,Own,.62*Way,0.,Long);
                Rivets(Pier,E,Own,Way,104.,Long-16.);
            }
            // Pearls run under the upper wire, over every door and window. Each belongs to
            // the pier or the beam that it is on.
            Pearls(Skirt[K][0],E,Own,Long-19.,Gilt,-1.e4,Gap?Gap->L:1.e4);
            if(Gap)
            {
                Pearls(Beam,E,Own,Long-19.,Gilt,Gap->L,Gap->R);
                Pearls(Skirt[K][1],E,Own,Long-19.,Gilt,Gap->R,1.e4);
            }
            if(K)continue;
            for(int S:{0,1})
            {
                Halo(Skirt[0][S],S?1.:-1.,0.,2.,8,8.,8.);
                Halo(Beam,S?1.:-1.,1.98,3.,4,8.,8.);
            }
        }

        // The lip is a roof over the street, a ledge below the windows and a
        // slide to the ground. It is held by the bell and the wall under it.
        for(int K:{1,3,5,6,7})
        {
            const int Id=Kit.Panel(Part::Roof,140);
            Brim(Id,K,-400.,400.);
            Kit.RestOn(Id,Skirt[K][0]);
            Kit.RestOn(Id,Hall[K][0]);
            if(!Ornate)continue;
            const FEasel E=Stave(K,Lip,Brow);
            const double Depth=Slant(Lip,Brow);
            // Over a shop window the open shutter is in the way, so chimes hang only beside it.
            const bool Shop=K==1 || K==7;
            for(int J=-1;J<=1;++J)
            {
                Dress(Id,E,V(-27,J*170-6,10),V(-13,J*170+6,Depth-4.),Timber);
                if(Shop && !J)continue;
                Chime(Id,E.At(V(Shop?-13:-17,J*(Shop?262:170),13)),Bay(K,0.).Turn.GetAxisY(),11,J%2?PaperRed:PaperJade);
            }
            // Lighter rafters lie between the three that carry the chimes, clear of every cord.
            for(double Y:{-245.,-85.,85.,245.})Dress(Id,E,V(-23,Y-4.,14),V(-13,Y+4.,Depth-8.),Timber);
        }
    }

    // Ways out of the gallery: a balcony over the front door, a loading stage
    // over the rear one and the landing of the outside stair. Their slabs run
    // through the wall as thresholds and rest on the hall.
    void Ledges()
    {
        const int Balcony=Kit.Panel(Part::Floor);
        Plot(Balcony,GalleryZ,660,696,-130,130);
        Plot(Balcony,GalleryZ,694,862,-236,236);
        Brim(Balcony,0,236.,400.);
        Brim(Balcony,0,-400.,-236.);
        const int Parapet=Kit.Panel(Part::Timber,130);
        const FEasel Ledge=Plan(GalleryZ);
        Rail(Parapet,Ledge.On(V(857,0,0)),-236,236);
        for(double S:{-1.,1.})Rail(Parapet,Ledge.On(V(775,S*231,0),Spin(S*Pi*.5)),-77,77);
        Kit.RestOn(Parapet,Balcony);

        const int Stage=Kit.Panel(Part::Floor);
        const FEasel Rear=Bay(4,0.,GalleryZ);
        Mass(Stage,Rear,V(660,-100,-24),V(696,100,0),Oak);
        Mass(Stage,Rear,V(694,-160,-24),V(830,160,0),Oak);
        Brim(Stage,4,160.,400.);
        Brim(Stage,4,-400.,-160.);
        for(int S:{0,1})
        {
            Kit.RestOn(Balcony,Hall[0][S]);
            Kit.RestOn(Stage,Hall[4][S]);
        }

        const int Trestle=Kit.Panel(Part::Timber);
        for(double X:{-230.,-67.})Mass(Trestle,Plan(),V(X-11.,864,-20),V(X+11.,886,306),Timber);
        const int Landing=Kit.Panel(Part::Floor);
        Plot(Landing,GalleryZ,-235,-45,660,696);
        Plot(Landing,GalleryZ,-246,-51,694,897);
        Brim(Landing,2,258.,400.);
        Kit.RestOn(Landing,Trestle);
        Kit.RestOn(Landing,Hall[2][0]);
        const int Porch=Kit.Panel(Part::Timber,90);
        Rail(Porch,Ledge.On(V(-141,892,0),Spin(Pi*.5)),-90,105);
        Rail(Porch,Ledge.On(V(-241,793,0),Spin(Pi)),-94,94);
        Kit.RestOn(Porch,Landing);
        if(!Ornate)return;

        // The guild's mark: a bell in front of a burst.
        Burst(Parapet,Ledge.On(V(866,0,43)),52,CopperShade,Gilt,Copper);
        PourBell(Kit.Art(Parapet),Kit.At(Ledge.At(V(870,0,22))),23,Gilt,GiltPale,18,Kit.Turn());
        for(double S:{-1.,1.})
        {
            Spar(Balcony,V(688,S*186,214),V(834,S*186,304),8,Timber);
            Spar(Balcony,V(688,S*186,214),V(688,S*186,306),8,Timber);
            Lamp(Balcony,V(800,S*170,306),17);
            Dress(Stage,Rear,V(690,S*132-8.,-52),V(806,S*132+8.,-24),Timber);
            Spar(Trestle,V(-141+S*80,875,150),V(-141+S*20,875,302),6,Timber);
        }
        Eased(Balcony,Ledge,V(858,-240,-28),V(867,240,-4),Gilt,2.6);
        Eased(Stage,Rear,V(827,-160,-27),V(836,160,-3),Gilt,2.6);
        Eased(Landing,Ledge,V(-246,893,-27),V(-51,901,-3),Gilt,2.6);
    }

    void BelfryWalls()
    {
        const FSkin Skin=Sheet(Verdigris,VerdigrisPale,Hem,Waist,Shoulder,Bow);
        const double Long=Slant(Waist,Shoulder),Scale=Long/(Shoulder.Z-Waist.Z);
        // Four openings face each other across the loft, over a 92 sill.
        const FGap Arch{-105.,105.,(772.-Waist.Z)*Scale,(905.-Waist.Z)*Scale};
        for(int K=0;K<8;++K)
        {
            const FEasel E=Stave(K,Waist,Shoulder);
            const int Id=Belfry[K]=Kit.Panel(Part::Roof,190);
            const int Both[2]={Id,Id};
            FSkin Own=Skin;
            Own.Bay=K+16;
            Face(Both,Id,E,Waist,Shoulder,34.,K%2?nullptr:&Arch,Own);
            for(int S:{0,1})Kit.RestOn(Id,Skirt[K][S]);
            Kit.RestOn(Id,Ring[K/2]);

            // Moulding wires, as on any cast bell, and a rib down each corner.
            for(const FRing At:{Waist,Shoulder})
                Wire(Id,K,{{At.A-6.,At.Z-11.,Shade(Gilt,.62)},{At.A+7.,At.Z-9.,Shade(Gilt,.78)},{At.A+12.,At.Z-2.,Gilt},{At.A+10.,At.Z+5.,Shade(Gilt,1.1)},
                    {At.A+2.,At.Z+9.6,Gilt},{At.A-10.,At.Z+11.,Shade(Gilt,.84)}});
            Rib(Id,K,Hem,Waist,Shoulder,Bow,12.,12.);
            if(K%2)
            {
                const double Z=(808.-Waist.Z)*Scale;
                const Paint& Second=K==1 || K==5?Jade:Coral;
                Burst(Id,E.On(V(Billow(Own,0.,Z),0,Z)),82,NightGlass,Amber,Second,9.);
                Burst(Id,E.On(V(-34,0,Z),Spin(Pi)),82,NightGlass,Amber,Second);
            }
            // Three sheets to a face, riveted under both ribs. A course of pearls runs over the
            // lower wire and another under the upper one, clear of every sill and arch.
            for(double Way:{-1.,1.})
            {
                Seam(Id,E,Own,.62*Way,0.,Long);
                Rivets(Id,E,Own,Way,14.,Long-14.);
            }
            for(double Z:{19.,Long-19.})Pearls(Id,E,Own,Z,Gilt);
        }
        // The tip of the flame round the front openings.
        for(double S:{-1.,1.})Halo(Belfry[0],S,2.98,5.,9,8.,5.);
    }

    // A wire that lies round the crown over a bend in its sheets, and a gilded boss where the
    // rib of the same corner crosses it. Lean is halfway between the two sheets.
    void Collar(int Id,int K,FRing At,double Lean,const Paint& Tone)
    {
        auto Rim=[&](double Turn,double Light)
        {
            return FRim{At.A+8.*cos(Lean+Turn),At.Z+8.*sin(Lean+Turn),Shade(Tone,Light)};
        };
        Wire(Id,K,{Rim(-Pi*.5,.66),Rim(-Pi*.28,.84),Rim(0.,1.),Rim(Pi*.28,1.1),Rim(Pi*.5,.9)});
        const FEasel E{Corner(K,At),Spin((K+.5)*Eighth)*FQuat(V::RightVector,-Lean)*Axle()};
        Spun(Id,E,{{12.,-4.,Shade(Gilt,.5)},{18.6,2.,Shade(Gilt,.76)},{18.,9.,Gilt},{11.,16.,Shade(Gilt,1.08)},{0.,18.6,Shade(Gilt,1.12)}},12);
    }

    void CrownRoof()
    {
        constexpr FRing Rings[]={Shoulder,Bow,Cap,Throat};
        const Paint Dusk=Mix(Verdigris,VerdigrisDeep,.45f);
        const FSkin Skins[]={Sheet(VerdigrisPale,Verdigris,Waist,Shoulder,Bow,Cap),Sheet(Verdigris,Dusk,Shoulder,Bow,Cap,Throat),
            Sheet(Dusk,VerdigrisDeep,Bow,Cap,Throat,Throat)};
        // The kiln has smoked for years, and the wind lays its soot on the lee of the crown,
        // most of it close to the throat.
        const V Wind=Kit.Heading.UnrotateVector(Compass(.52));
        static constexpr double Sooty[]={.14,.3,.55};
        for(int J=0;J<4;++J)
        {
            const int Id=Kit.Panel(Part::Roof,190);
            for(int K:{J*2,J*2+1})
            {
                const double Lee=FMath::Square(FMath::Max(0.,Compass(K*Eighth)|Wind));
                FSkin Petal=Skins[0];
                for(int S=0;S<3;++S)
                {
                    const FRing Low=Rings[S],High=Rings[S+1];
                    const double Foot=Low.A*HalfSide,Head=High.A*HalfSide;
                    FSkin Own=Skins[S];
                    Own.Bay=K+24+8*S;
                    Own.Soot=Lee*Sooty[S];
                    // One can stand on the two upper tiers, which swell by half as much.
                    if(S)Own.Swell=1.2;
                    if(!S)Petal=Own;
                    const FEasel Lie=Stave(K,Low,High);
                    Board(Id,Lie,{-Foot,Foot},{-Head,Head},0.,Slant(Low,High),18.,Own,S?2:1);
                    Rib(Id,K,S?Rings[S-1]:Waist,Low,High,Rings[FMath::Min(S+2,3)],12.,S<2?12.:9.);
                    if(S)Collar(Id,K,Low,.5*(Pitch(Rings[S-1],Low)+Pitch(Low,High)),S==1?Gilt:Copper);
                    // Three sheets to a face here too, and their seams run on from tier to tier.
                    for(double Way:{-1.,1.})
                    {
                        Seam(Id,Lie,Own,.62*Way,0.,Own.Long);
                        Rivets(Id,Lie,Own,Way,14.,Own.Long-12.);
                    }
                }
                Kit.RestOn(Id,Belfry[K]);
                // Eight dark petals open under the chimney. They lie on the swell of their sheet.
                const FEasel E=Stave(K,Shoulder,Bow);
                Flame(Id,E.On(V(1.2,0,16)),206,152,VerdigrisDeep,0.,&Petal,FVector2D(0.,16.));
                Flame(Id,E.On(V(2.4,0,24)),120,96,Copper,0.,&Petal,FVector2D(0.,24.));
            }
            // Under the bow the shell is 1130 high. The lamp ends 233 above the loft.
            const V Hook=Compass((J*2+.5)*Eighth)*430.;
            Spar(Id,Hook+Up(1134),Hook+Up(1000),1.6,Timber,4);
            Lamp(Id,Hook+Up(1001),22);
        }
    }

    // Stairs ---------------------------------------------------------------

    // Pale treads between vermilion strings mark every way up. The loft flight
    // is directly over the first one and keeps 330 above it.
    void Flights()
    {
        // Each floor laps 4 cm over its flight. The top tread stays 8 mm below it,
        // so that the two never flicker.
        constexpr double ToGallery=GalleryZ-.8,ToLoft=LoftZ-GalleryZ-.8;
        // The outside flight keeps 250 under the eave of the next bay.
        const V First(225,-545,0),Second(264,-545,GalleryZ),Outside(395,800,0);
        const int Lower=Kit.Stairs(First,Pi,450.,ToGallery,190.,OakPale,Vermilion);
        Banister(Lower,First,450.,ToGallery,.04,.7,106.);
        const int Upper=Kit.Stairs(Second,Pi,480.,ToLoft,190.,OakPale,Vermilion);
        Banister(Upper,Second,480.,ToLoft,.08,.97,108.);
        Kit.RestOn(Upper,Deck[3]);
        Kit.RestOn(Upper,Skirt[6][0]);
        const int Street=Kit.Stairs(Outside,Pi,450.,ToGallery,190.,OakPale,Vermilion);
        Banister(Street,Outside,450.,ToGallery,.03,.97,0.);

        // Small fires climb the wall 85 above both inner flights. Each belongs
        // to the piece of wall that it hangs on.
        const FEasel Low=Room(6,650.),Mid=Stave(6,Hem,Waist),High=Stave(6,Waist,Shoulder);
        for(double Y:{-130.,0.})Fire(Hall[6][0],Low.On(V(1.5,Y,250.+Y*.733)),30,50);
        Fire(Skirt[6][0],Mid.On(V(-37.5,-130,40),Spin(Pi)),30,50);
        Fire(Skirt[6][0],Mid.On(V(-37.5,150,194),Spin(Pi)),30,50);
        Fire(Skirt[6][0],Mid.On(V(-37.5,20,288),Spin(Pi)),30,50);
        Fire(Belfry[6],High.On(V(-35.5,-110,33),Spin(Pi)),30,50);

        // Powder is kept dry under the outside stair.
        const int Stash=Kit.Panel(Part::Prop);
        Keg(Stash,V(112,768,0),33,86,Oak);
        Keg(Stash,V(38,806,0),33,86,Vermilion);
    }

    // Castings -------------------------------------------------------------

    void Castings()
    {
        // The great bell hangs over the balcony, 292 above its boards. Its beam is
        // built into the wall under the loft window and comes down with it.
        const int Great=Kit.Panel(Part::Roof,190);
        Mass(Great,Plan(),V(592,-14,742),V(848,14,768),Timber);
        Round(Great,V(790,0,0),45.,622.,714.);
        Kit.RestOn(Great,Belfry[0]);

        // Goods go up to the hatch by rope. The bell on the hook ends at 352.
        const int Jib=Kit.Panel(Part::Timber);
        const FEasel Rear=Bay(4,0.);
        Mass(Jib,Rear,V(560,-10,616),V(1012,10,640),Timber);
        Kit.Block(Jib,Rear.At(V(985,0,384)),V(32,32,32),Rear.Turn);
        Kit.RestOn(Jib,Skirt[4][0]);

        // Bronze is being poured in the corner beside the loading door.
        const V Pit=Compass(5.*Eighth)*552.;
        const int Mould=Kit.Panel(Part::Masonry,150);
        Core(Mould,Pit,66.,-16.,118.);
        const int Ladle=Kit.Panel(Part::Prop,90);
        Kit.Block(Ladle,Pit+Up(234),V(33,33,25));
        Kit.RestOn(Ladle,Deck[2]);
        if(!Ornate)return;

        auto& Gold=Kit.Art(Great);
        const V Mouth(790,0,622);
        const FEasel Bell=Plan().On(Mouth);
        // One stands right under it on the balcony, so its lip is a true circle.
        PourBell(Gold,Kit.At(Mouth),60,Gilt,GiltPale,36,Kit.Turn());
        // Two copper wires are let into it, over the lip and under the stars.
        Spun(Great,Bell,{{53.,12.4,Shade(Copper,.7)},{55.6,15.,Copper},{50.6,18.4,Shade(Copper,.9)}},36);
        Spun(Great,Bell,{{43.8,36.2,Shade(Copper,.7)},{46.6,39.,Copper},{42.8,42.2,Shade(Copper,.9)}},36);
        Gold.Globe(Kit.At(Mouth-Up(6)),V(12.),Copper,14);
        Spar(Great,Mouth-Up(2),Mouth+Up(62),2.6,Copper);
        for(int K=0;K<6;++K)
        {
            // Each star is cast on a round boss, and both lean back with the wall of the bell.
            const double A=K*Pi/3.;
            const FQuat Look=Spin(A)*FQuat(V::RightVector,-.19);
            Spun(Great,FEasel{Mouth+Compass(A)*41.+Up(52),Look*Axle()},{{9.6,-1.,Shade(Gilt,.7)},{8.4,1.8,Shade(GiltPale,.9)},{0.,2.4,Gilt}},12);
            Spark(Great,Mouth+Compass(A)*42.5+Up(52),Look,10,GiltPale,Blaze);
        }
        // Its crown: a stem with four loops, gathered round the beam's pin.
        Spun(Great,Bell,{{17.,90.,Shade(Copper,.7)},{12.,95.,Copper},{7.4,101.,Shade(Copper,.86)},{8.4,109.,Copper},{6.,122.,Shade(Copper,.8)}},14);
        for(int K=0;K<4;++K)
        {
            const V Out=Compass(K*Pi*.5+Eighth);
            const V Marks[]={Out*19.+Up(86),Out*27.+Up(97),Out*25.+Up(111),Out*15.+Up(119),Out*4.+Up(121)};
            V Loop[9];
            for(int J=0;J<9;++J)Loop[J]=Mouth+Through(Marks,J*.5);
            Tube(Great,Loop,4.4,3.2,8,Copper);
        }
        Spark(Great,V(850,0,755),FQuat::Identity,24,Gilt,Blaze);
        Tail(Great,Mouth-Up(16),V(0,11,0),Up(-34),2,PaperRed,PaperCream,.007,.05);

        const V Sheave=Rear.At(V(985,0,594)),Load=Rear.At(V(985,0,352));
        const FQuat Across=Rear.Turn*FQuat(V::ForwardVector,Pi*.5);
        // A copper sheave with a groove for the rope, between gilded cheeks.
        Spun(Jib,FEasel{Sheave,Across},{{0.,-7.,Gilt},{9.,-6.6,Gilt},{12.,-4.6,Shade(Gilt,.7)},{21.,-4.4,Copper},{24.,-3.,Shade(Copper,1.1)},
            {18.6,0.,Shade(Copper,.55)},{24.,3.,Shade(Copper,1.1)},{21.,4.4,Copper},{12.,4.6,Shade(Gilt,.7)},{9.,6.6,Gilt},{0.,7.,Gilt}},18);
        Spar(Jib,Sheave,Sheave+Up(24),4,Timber);
        for(double S:{-1.,1.})Spar(Jib,Sheave+V(S*20,0,0),Load+V(S*4,0,66),1.8,OakPale,4);
        Spar(Jib,Sheave+V(20,0,-4),Rear.At(V(664,0,604)),1.8,OakPale,4);
        PourBell(Kit.Art(Jib),Kit.At(Load),40,Copper,Gilt,22,Kit.Turn());
        // Both ropes are made fast to a ring on its crown.
        Kit.Art(Jib).Hoop(Kit.At(Load+Up(66)),6.5,2.4,Copper,14,6,Kit.Turn(FQuat(V::ForwardVector,Pi*.5)));
        Eased(Jib,Rear,V(1004,-14,611),V(1017,14,645),Gilt,2.6);

        // The outer mould is clay in iron hoops. The sprue still glows.
        Vase(Mould,Pit,{{73.,0.,Shade(CopperShade,.8)},{70.,28.,CopperShade},{61.4,106.,Mix(CopperShade,Brick,.9f)},{58.,117.,Mix(CopperShade,Brick,1.f)},
            {52.,119.,Mix(CopperShade,OakPale,.5f)}});
        Lid(Mould,Pit+Up(118),52.,OakPale);
        Spun(Mould,Plan().On(Pit),{{23.,118.4,Shade(Brick,.7)},{21.,121.4,Brick},{18.6,119.6,Ember},{0.,119.2,Blaze}},16);
        Hoop(Mould,Pit,{70.,18.},9.,5.,Timber);
        Hoop(Mould,Pit,{64.,78.},9.,5.,Timber);
        // A crucible with a full belly and a rolled mouth, brim-full.
        Vase(Ladle,Pit,{{26.,210.,Shade(Timber,.8)},{33.6,226.,Timber},{37.6,244.,Mix(Timber,CopperShade,.7f)},{38.6,257.,CopperShade},
            {36.,259.6,Shade(CopperShade,1.2)},{34.,252.,Shade(CopperShade,.6)}},.14);
        Lid(Ladle,Pit+Up(210),25.,Ember,true);
        Lid(Ladle,Pit+Up(254),34.,Blaze);
        Hoop(Ladle,Pit,{39.,244.},11.,2.,Gilt);
        // Without the mould to catch it, the bronze runs out on the floor.
        Spar(Ladle,Pit+Up(212),Pit+Up(3),2.8,Blaze,7);
        for(double S:{-1.,1.})Spar(Ladle,Pit+V(S*39,0,254),Pit+V(S*5,0,292),2.6,Timber,6);
        Spun(Ladle,FEasel{Pit+Up(294),FQuat(V::ForwardVector,Pi*.5)},{{0.,-4.4,Gilt},{11.,-4.,Shade(Gilt,.8)},{13.4,-2.6,Gilt},{9.6,0.,Shade(Gilt,.6)},
            {13.4,2.6,Gilt},{11.,4.,Shade(Gilt,.8)},{0.,4.4,Gilt}},14);
    }

    // Furniture ------------------------------------------------------------

    void Furnishings()
    {
        // Rockets are rolled by the loading door, 180 from the nearest column.
        const int Bench=Kit.Panel(Part::Prop,110);
        const FEasel Work=Bay(3,0.);
        Mass(Bench,Work,V(596,-116,-10),V(648,116,84),Oak);

        // They are packed on the gallery, beside the landing door.
        const int Table=Kit.Panel(Part::Prop,110);
        const FEasel Pack=Plan(GalleryZ);
        Mass(Table,Pack,V(52,590,0),V(248,642,82),Oak);
        Crate(Table,Pack.On(V(96,616,82),Spin(Pi*.5)),V(20,30,13),Vermilion);
        Kit.RestOn(Table,Deck[1]);

        // And stand ready behind the balcony.
        const int Rack=Kit.Panel(Part::Prop,110);
        Mass(Rack,Pack,V(602,-262,0),V(650,-152,88),Vermilion);
        Kit.Block(Rack,Pack.At(V(625,-207,114)),V(15,50,26));
        Kit.RestOn(Rack,Deck[0]);

        // Bells are tuned against a row of tubes in the loft.
        const int Tubes=Kit.Panel(Part::Prop,110);
        const FEasel Tune=Bay(1,0.,LoftZ);
        Mass(Tubes,Tune,V(520,-82,0),V(570,82,56),Vermilion);
        Kit.RestOn(Tubes,Ring[0]);

        const int Stores=Kit.Panel(Part::Prop,100);
        Crate(Stores,Bay(7,0.,LoftZ).On(V(536,66,0),Spin(.12)),V(42,48,37),Lagoon);
        Crate(Stores,Bay(7,0.,LoftZ).On(V(540,62,74),Spin(-.25)),V(29,33,24),Vermilion);
        Kit.RestOn(Stores,Ring[3]);
        if(!Ornate)return;

        Dress(Bench,Work,V(592,-121,77),V(650,121,85),OakPale);
        for(int J=-1;J<=1;++J)Dress(Bench,Work,V(593,J*76-31,10),V(597,J*76+31,70),Lagoon);
        const FQuat Along(V::ForwardVector,-Pi*.5);
        for(int J=0;J<3;++J)Rocket(Bench,Work.On(V(606+J*15,-104+J*7,92.5),Along),7,52,J==1?PaperCream:PaperRed,Gilt);
        Shell(Bench,Work.At(V(622,22,99)),14,NightGlass);
        Shell(Bench,Work.At(V(618,56,97)),12,Vermilion);
        Spun(Bench,Work.On(V(624,92,85)),{{15.,0.,Shade(PaperJade,.8)},{3.4,24.,PaperJade},{3.4,24.,BellMouth},{0.,23.,BellMouth}},12);

        Dress(Table,Pack,V(47,586,75),V(253,644,83),OakPale);
        for(double X:{84.,150.,216.})Dress(Table,Pack,V(X-26.,587,10),V(X+26.,591,68),Lagoon);
        for(int J=0;J<3;++J)Shell(Table,Pack.At(V(160+J*30,614,97)),14,J==1?Vermilion:J?Verdigris:NightGlass);

        // The nozzles start 5 cm into the rack. Nose cones end with its block.
        for(int J=0;J<4;++J)Rocket(Rack,Pack.On(V(625,-245+J*25.4,83)),10.5,30,J%2?PaperCream:PaperRed,J%2?Vermilion:Gilt);
        Dress(Rack,Pack,V(598,-265,80),V(653,-149,89),Gilt);
        for(int J=0;J<2;++J)Flame(Rack,Pack.On(V(601,-234+J*54,12),Spin(Pi)),42,60,Cream);

        Dress(Tubes,Tune,V(516,-86,48),V(574,86,57),Gilt);
        for(double S:{-1.,1.})Spar(Tubes,Tune.At(V(545,S*76,56)),Tune.At(V(545,S*76,196)),5,Timber);
        Spar(Tubes,Tune.At(V(545,-90,192)),Tune.At(V(545,90,192)),6,Timber);
        for(int J=0;J<7;++J)
        {
            const double Y=(J-3)*20.;
            Spar(Tubes,Tune.At(V(545,Y,192)),Tune.At(V(545,Y,176)),1.,OakPale,3);
            // Every pipe has a capped head with a collar, and is open and dark below.
            const Paint& Tone=J%2?Copper:Gilt;
            const double Foot=78.+J*9.;
            Spun(Tubes,Tune.On(V(545,Y,0)),{{0.,Foot+9.,BellMouth},{3.4,Foot+.6,BellMouth},{4.7,Foot,Shade(Tone,.8)},{4.6,Foot+3.,Tone},{4.6,169.,Tone},
                {5.7,170.4,Shade(Tone,1.1)},{5.7,174.6,Tone},{3.,178.,Shade(Tone,1.1)},{0.,178.8,Tone}},10);
        }
        for(int J=0;J<2;++J)Flame(Tubes,Tune.On(V(519,(J?1:-1)*38,8),Spin(Pi)),36,38,Cream);
    }

    // Yard -----------------------------------------------------------------

    // Two gilded sprays on tall staffs frame the way in from the road.
    void Standard(double Way)
    {
        const int Id=Kit.Panel(Part::Timber,130);
        const FEasel E=Plan().On(V(985,Way*270,0));
        Mass(Id,E,V(-28,-28,-14),V(28,28,34),Brick);
        Mass(Id,E,V(-10,-10,34),V(10,10,404),Vermilion);
        if(!Ornate)return;
        Dress(Id,E,V(-32,-32,28),V(32,32,36),Cream);
        for(double Z:{120.,300.,390.})Dress(Id,E,V(-13,-13,Z),V(13,13,Z+11.),Gilt);
        for(int K=0;K<6;++K)Flare(Id,E.Base,K*Pi/3.,{8.,398.},{26.,510.},{98.,505.},6.5,15.);
        Spar(Id,E.At(V(0,0,400)),E.At(V(0,0,560)),5,Gilt);
        for(double Turn:{0.,Pi*.5})Spark(Id,E.At(V(0,0,566)),Spin(Turn),24,Gilt,Blaze);
        Spar(Id,E.At(V(0,-Way*8,330)),E.At(V(0,-Way*52,336)),3.4,Gilt);
        Lamp(Id,E.At(V(0,-Way*49,335)),17);
        const V Wind=Kit.Heading.UnrotateVector(Compass(.52));
        Tail(Id,E.At(V(0,0,376)),Up(13),Wind*126.-Up(38),4,PaperRed,PaperCream,.006);
    }
    // The yard is sheltered by thick brick. The low end can be fired over from
    // a crouch, the high end while standing.
    void BlastWall(double Angle,double Far)
    {
        const int Id=Kit.Panel(Part::Masonry);
        const FEasel E{Compass(Angle)*Far,Spin(Angle)};
        Mass(Id,E,V(-23,-140,-20),V(23,56,116),Brick);
        Mass(Id,E,V(-23,56,-20),V(23,140,66),Brick);
        Dress(Id,E,V(-28,-145,109),V(28,59,117),Cream);
        Dress(Id,E,V(-28,56,59),V(28,145,67),Cream);
        Dress(Id,E,V(-26,-142,-8),V(26,142,16),CopperShade);
        Burst(Id,E.On(V(23,-44,62)),36,CopperShade,Gilt,Copper);
        Flame(Id,E.On(V(-24.2,-44,24),Spin(Pi)),56,76,Gilt);
    }

    void Yard()
    {
        for(double Way:{-1.,1.})Standard(Way);
        BlastWall(-48.*Pi/180.,1400.);
        BlastWall(101.*Pi/180.,1350.);
        BlastWall(207.*Pi/180.,1390.);

        // A gate of chimes for the festival. Nothing hangs below 244.
        const FEasel Gate{Compass(-.448)*1243.,Spin(-.448)};
        const int Posts=Kit.Panel(Part::Timber),Yoke=Kit.Panel(Part::Timber,130);
        for(double S:{-1.,1.})
        {
            Mass(Posts,Gate,V(-11,S*142-11.,-16),V(11,S*142+11.,296),Vermilion);
            Dress(Posts,Gate,V(-18,S*142-18.,-8),V(18,S*142+18.,20),Brick);
            Dress(Posts,Gate,V(-14,S*142-14.,262),V(14,S*142+14.,272),Gilt);
        }
        Mass(Yoke,Gate,V(-13,-192,296),V(13,192,320),Timber);
        Kit.RestOn(Yoke,Posts);
        for(double S:{-1.,1.})
        {
            Dress(Yoke,Gate,V(-15,S*186,293),V(15,S*196,323),Gilt);
            Flame(Yoke,Gate.On(V(0,S*166,320)),40,56,Gilt);
        }
        Burst(Yoke,Gate.On(V(14,0,320)),40,CopperShade,Gilt,Copper);
        Burst(Yoke,Gate.On(V(-14,0,320),Spin(Pi)),40,CopperShade,Gilt,Copper);
        // Over the beam, a band joins the two marks to one thick medallion.
        // It has the corners of their frames.
        if(Ornate)Kit.Art(Yoke).Lathe(Kit.At(Gate.At(V(0,0,320))),-11.,11.,48.8,48.8,Shade(Gilt,.68),BurstSides(40.)/2,0.,Pi,Kit.Turn(Gate.Turn*Axle()));
        for(int J=-2;J<=2;++J)Chime(Yoke,Gate.At(V(0,J*46,297)),Gate.Turn.GetAxisY(),J%2?9:10,J%2?PaperRed:PaperJade);

        // The centrepiece for tonight, loaded and pointing at the road.
        const int Cart=Kit.Panel(Part::Prop,140);
        const FEasel Bed{V(1120,520,0),Spin(.44)};
        Mass(Cart,Bed,V(-104,-48,38),V(104,48,82),Vermilion);
        for(double S:{-1.,1.})Kit.Block(Cart,Bed.At(V(-14,S*56,42)),V(36,7,42),Bed.Turn);
        const FEasel Cradle=Bed.On(V(4,0,138),FQuat(V::RightVector,-.4));
        Kit.Block(Cart,Cradle.Base,V(120,23,23),Cradle.Turn);

        // Seven mortars in a sand box make low cover on the open side.
        const int Mortars=Kit.Panel(Part::Prop,150);
        const FEasel Battery{V(90,-1120,0),Spin(-Pi*.5)};
        Mass(Mortars,Battery,V(-42,-152,-14),V(42,152,44),Oak);
        Kit.Block(Mortars,Battery.At(V(0,0,94)),V(18,58,50),Battery.Turn);
        for(double S:{-1.,1.})Kit.Block(Mortars,Battery.At(V(0,S*97,79)),V(18,39,35),Battery.Turn);

        // Bells that are too big for the door cool outside, one on a timber crib.
        const int Giant=Kit.Panel(Part::Roof,170),Sister=Kit.Panel(Part::Roof,110);
        const V Crib(-430,-1090,0),Earth(-610,-1000,0);
        for(double S:{-1.,1.})Mass(Giant,Plan().On(Crib),V(-100,S*52-13.,-8),V(100,S*52+13.,28),Timber);
        Round(Giant,Crib,64.,28.,158.);
        Round(Sister,Earth,39.,-4.,84.);

        const int Logs=Kit.Panel(Part::Timber,130);
        const FEasel Pile{V(-660,980,0),Spin(.55)};
        Kit.Block(Logs,Pile.At(V(0,0,23)),V(104,71,25),Pile.Turn);
        Kit.Block(Logs,Pile.At(V(0,0,66)),V(104,47,22),Pile.Turn);

        const int Kegs=Kit.Panel(Part::Prop,110),Cargo=Kit.Panel(Part::Prop,120);
        Keg(Kegs,V(-950,-318,0),36,92,Oak);
        Keg(Kegs,V(-1030,-342,0),36,92,Vermilion);
        Keg(Kegs,V(-972,-396,0),32,80,Oak);
        Crate(Cargo,Plan().On(V(-944,352,0),Spin(.3)),V(48,58,46),Lagoon);
        Crate(Cargo,Plan().On(V(-948,348,92),Spin(.62)),V(35,40,32),Vermilion);
        if(!Ornate)return;

        Dress(Cart,Bed,V(-108,-52,74),V(108,52,83),Gilt);
        for(double S:{-1.,1.})
        {
            const FEasel Wheel=Bed.On(V(-14,S*56,42),FQuat(V::ForwardVector,-S*Pi*.5));
            constexpr int Rounds=30;
            Spun(Cart,Wheel,{{38.,6.,OakPale},{0.,6.,OakPale}},Rounds);
            Spun(Cart,Wheel,{{0.,-6.,OakPale},{42.,-6.,OakPale}},Rounds);
            // One tyre, rolled over on the side that shows.
            Spun(Cart,Wheel,{{42.,-6.,Shade(Timber,.8)},{42.6,-3.,Timber},{42.6,4.4,Shade(Timber,1.2)},{40.,7.8,Shade(Timber,1.4)},{36.,7.,Timber},
                {35.6,5.6,Shade(Timber,.7)}},Rounds);
            Spun(Cart,Wheel,{{12.,5.4,Shade(Gilt,.7)},{11.,9.,Gilt},{7.4,13.4,Shade(Gilt,1.08)},{0.,14.6,Gilt}},14);
            for(int K=0;K<4;++K)Dress(Cart,Wheel.On(V(0.),Spin(K*Eighth)),V(-38,-3,5),V(38,3,8),Vermilion);
            Spar(Cart,Bed.At(V(96,S*34,54)),Bed.At(V(196,S*30,12)),4.5,Timber);
        }
        for(double X:{-70.,46.})Dress(Cart,Cradle,V(X-7.,-30,-33),V(X+7.,30,-12),Timber);
        for(double S:{-1.,1.})Dress(Cart,Bed,V(52,S*20-5.,80),V(64,S*20+5.,134),Timber);
        // A paper tube bound in gilt and red. Its full nose and brass tip meet whoever comes in
        // from the road, and its copper nozzle and four swept fins face the door.
        const FEasel Shot=Cradle.On(V(-120,0,0),FQuat(V::RightVector,Pi*.5));
        constexpr int Turns=24;
        Spun(Cart,Shot,{{0.,-2.,BellMouth},{9.6,-3.,BellMouth},{15.2,-7.8,Shade(Copper,.6)},{16.8,-7.6,Shade(Copper,1.1)},{13.8,-4.4,Copper},
            {11.8,-1.4,Copper},{14.,1.6,Shade(Copper,.8)}},18);
        Spun(Cart,Shot,{{13.,1.2,CopperShade},{23.8,0.,CopperShade},{25.,1.2,Shade(CopperShade,1.3)},{25.,1.2,Shade(PaperCream,.84)},{25.,166.,PaperCream}},Turns);
        Spun(Cart,Shot,{{24.4,37.6,Shade(Gilt,.7)},{27.,40.,Gilt},{26.4,43.,Shade(Gilt,.9)},{26.4,57.,Gilt},{27.,60.,Shade(Gilt,1.1)},{24.4,62.4,Shade(Gilt,.84)}},Turns);
        Spun(Cart,Shot,{{24.4,97.,Shade(Vermilion,.7)},{26.6,99.6,Vermilion},{26.6,138.4,Vermilion},{24.4,141.,Shade(Vermilion,1.1)}},Turns);
        Spun(Cart,Shot,{{24.4,163.,Shade(Gilt,.7)},{30.8,166.6,Shade(Gilt,.9)},{32.,169.2,Gilt},{31.,171.8,Shade(Gilt,1.1)},{31.,171.8,Shade(Vermilion,.84)},
            {29.6,179.,Vermilion},{25.4,191.,Vermilion},{19.8,202.4,Shade(Vermilion,1.04)},{13.2,213.4,Shade(Vermilion,1.08)},{6.8,222.6,Shade(Vermilion,1.08)},
            {6.8,222.6,Shade(Gilt,.9)},{4.4,226.4,Gilt},{0.,231.,Shade(Gilt,1.1)}},Turns);
        for(int K=0;K<4;++K)Fin(Cart,Shot.On(V(0.),Spin(K*Pi*.5+Eighth)),24.,46.,1.,56.,Gilt);

        Dress(Mortars,Battery,V(-46,-156,37),V(46,156,45),Gilt);
        Dress(Mortars,Battery,V(-39,-149,44),V(39,149,46),OakPale);
        for(int J=-3;J<=3;++J)
        {
            const double Tall=FMath::Abs(J)<2?144.:114.;
            const FEasel Barrel=Battery.On(V(0,J*39,0));
            // The barrel, its belt, and a muzzle that is dark inside.
            const Paint& Tone=J%2?Copper:Lagoon;
            Spun(Mortars,Barrel,{{18.,44.,Shade(Tone,.76)},{18.,Tall-12.,Tone}},20);
            Spun(Mortars,Barrel,{{17.6,Tall-13.,Shade(Gilt,.7)},{20.2,Tall-9.,Gilt},{20.2,Tall-3.,Shade(Gilt,1.08)},{18.4,Tall,Gilt},{16.,Tall-1.,Shade(Gilt,.6)},
                {15.,Tall-14.,BellMouth},{0.,Tall-16.,BellMouth}},20);
        }

        PourBell(Kit.Art(Giant),Kit.At(Crib+Up(28)),84,Copper,Gilt,40,Kit.Turn(),false);
        Kit.Art(Giant).Hoop(Kit.At(Crib+Up(158)),13,5,Copper,18,8,Kit.Turn(Axle()));
        // The mark leans back with the wall that it is cast on.
        Burst(Giant,Plan().On(Crib+V(0,-67,68),Spin(-Pi*.5)*FQuat(V::RightVector,-.28)),24,CopperShade,Gilt,GiltPale,13.);
        PourBell(Kit.Art(Sister),Kit.At(Earth+Up(-2)),54,Verdigris,Gilt,32,Kit.Turn(),false);

        for(int J=0;J<5;++J)
        {
            const bool Upper=J>2;
            const V From(-104,Upper?(J-3.5)*48.:(J-1)*47.,Upper?64.:23.);
            Spar(Logs,Pile.At(From),Pile.At(From+V(208,0,0)),23.5,J%2?Brick:Timber,8);
            for(double X:{-105.,105.})
            {
                const FEasel Sawn=Pile.On(V(X,From.Y,From.Z),FQuat(V::RightVector,X>0.?Pi*.5:-Pi*.5));
                Spun(Logs,Sawn,{{20.4,0.,OakPale},{0.,0.,OakPale}},18);
            }
        }
    }

    // Sockets --------------------------------------------------------------

    // Four rooms on three floors. The first four walks follow the order of the
    // chests and use the front door, the loading door, the outside stair and
    // both inner flights. The last goes round the front of the gallery.
    void Sockets()
    {
        constexpr double L=GalleryZ,T=LoftZ;
        // In the fire of the kiln, straight ahead from the road.
        Kit.Chest(V(-130,0,0),0.);
        Kit.Walk({V(1650,0,0),V(690,0,0),V(300,0,0),V(8,0,0)});
        // In the hall, below the shelves on the blind wall.
        Kit.Chest(V(0,590,0),-Pi*.5);
        Kit.Walk({V(-1650,0,0),V(-690,0,0),V(-470,0,0),V(-440,215,0),V(-358,358,0),V(-215,445,0),V(0,452,0)});
        // On the gallery, under a window beside the balcony.
        Kit.Chest(V(413.7,413.7,L),-Pi*.75,Deck[0]);
        Kit.Walk({V(1150,1150,0),V(640,830,0),V(395,800,0),V(-55,800,L),V(-140,800,L),V(-140,570,L),V(-60,450,L),
            V(160,440,L),V(316,316,L)});
        // At the far side of the loft from its stair.
        Kit.Chest(V(-386,386,T),-Pi*.25,Ring[1]);
        Kit.Walk({V(1650,0,0),V(690,0,0),V(480,0,0),V(410,-320,0),V(290,-530,0),V(225,-545,0),V(-225,-545,L),
            V(-290,-520,L),V(-330,-400,L),V(-200,-352,L),V(150,-352,L),V(310,-372,L),V(345,-450,L),V(306,-520,L),V(264,-545,L),
            V(-216,-545,T),V(-272,-484,T),V(-300,-380,T),V(-415,-240,T),V(-432,-100,T),V(-432,110,T),V(-345,235,T),
            V(-290,290,T)});
        Kit.Walk({V(1650,0,0),V(690,0,0),V(480,0,0),V(410,-320,0),V(290,-530,0),V(225,-545,0),V(-225,-545,L),
            V(-290,-520,L),V(-330,-400,L),V(-200,-352,L),V(150,-352,L),V(335,-385,L),V(520,-215,L),V(545,0,L),
            V(520,215,L),V(316,316,L)});
    }

    void Build()
    {
        Plaza();
        HallWalls();
        Kiln();
        GalleryFloor();
        SkirtWalls();
        Ledges();
        LoftFloor();
        BelfryWalls();
        CrownRoof();
        Flights();
        Castings();
        Furnishings();
        Yard();
        Sockets();
    }
};
}

void Foundry(FNightLandscape& Site,FVector Origin,double Yaw)
{
    FoundryArt::FFoundry(Site,Origin,Yaw).Build();
}
}
