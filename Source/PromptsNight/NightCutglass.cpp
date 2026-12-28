#include "NightLandscape.h"
#include "Misc/App.h"
#include <initializer_list>

// The showroom of a saltworks. Blocks of white salt step along its parapets
// over a band of fluted glass, and a wide stair climbs from the street to an
// open terrace. A second flight goes on to a belvedere. One plan serves three
// plots. Each edition has its own glass, pylons, crest, relief and crown.
// Local +X faces the street and the sea lies behind.
namespace ShoalArt
{
namespace CutglassArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Eighth=UE_DOUBLE_PI*.25;
// Finished levels. The ground floor is the salt flat itself.
constexpr double Buried=-20.,Soffit=306.,DeckZ=330.,LoftSoffit=636.,LookZ=660.;

const Paint Snow(0xfffaf1,.46f,.05f),Shade(0xaebcd2,.8f);
const Paint Night(0x2b3062,.6f,.05f),Dusk(0x4d5a97,.66f);
const Paint Brass(0xf0b352,.34f,.5f,.08f),Amber(0xffc772,.34f,.05f,1.2f);
const Paint Coral(0xf2705a,.72f),Plank(0xd9c3a0,.8f),Nacre(0xfff1f8,.1f,.2f,.35f);

// What sets one edition apart from the next in paint.
struct FGlaze
{
    Paint Deep,Mid,Lit,Pale;    // caustic glass, from trough to crest
    Paint Blush,Sheen;          // the two casts of a pearl
    Paint Root,Quartz,Tip;      // violet quartz
};
const FGlaze Glazes[3]=
{
    {Paint(0x123a94,.2f,.1f,.14f),Paint(0x1f62d6,.2f,.1f,.2f),Paint(0x43a8f4,.2f,.1f,.3f),Paint(0xcdf3ff,.22f,.08f,.42f),
     Paint(0xeed8e4,.4f,.08f),Paint(0xd3e8f2,.36f,.1f),
     Paint(0x4a2496,.18f,.1f,.2f),Paint(0x8f57e6,.16f,.1f,.4f),Paint(0xe2c8ff,.16f,.06f,.7f)},
    {Paint(0x0b5490,.2f,.1f,.14f),Paint(0x1590cf,.2f,.1f,.2f),Paint(0x4bc9ec,.2f,.1f,.3f),Paint(0xdafcf6,.22f,.08f,.42f),
     Paint(0xf4dfcf,.4f,.08f),Paint(0xd2ece3,.36f,.1f),
     Paint(0x5a218c,.18f,.1f,.2f),Paint(0xa755dc,.16f,.1f,.4f),Paint(0xf0c4ff,.16f,.06f,.7f)},
    {Paint(0x232c92,.2f,.1f,.14f),Paint(0x3a5be4,.2f,.1f,.2f),Paint(0x74a4fb,.2f,.1f,.3f),Paint(0xe2ecff,.22f,.08f,.42f),
     Paint(0xe4d8f0,.4f,.08f),Paint(0xd7e0f6,.36f,.1f),
     Paint(0x36259a,.18f,.1f,.2f),Paint(0x7460ea,.16f,.1f,.4f),Paint(0xcfcaff,.16f,.06f,.7f)}
};

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static Paint Mixed(const Paint& A,const Paint& B,double T)
{
    const float U=float(FMath::Clamp(T,0.,1.));
    return Paint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}
// A fixed number from 0 to 1 for each piece of trim. It only ever picks paint.
static double Speck(int K){return FMath::Frac(sin(K*12.9898+4.1414)*43758.5453);}
// The same paint in more or less light. Its finish and its glow stay.
static Paint Dim(Paint Tone,double Light)
{
    const float K=float(Light);
    Tone.Color=FLinearColor(Tone.Color.R*K,Tone.Color.G*K,Tone.Color.B*K,Tone.Color.A);
    return Tone;
}
// Brass down in a hollow, and along an edge that catches the light.
const Paint Tarnish=Dim(Brass,.6),Gleam=Dim(Brass,1.2);

// One rim of a turned profile: how far out, how high, and its paint. A run of rims is
// lit as one curve. The same rim twice is a crease, where light and colour may break.
struct FRim
{
    double Out,Up;
    Paint Tone;
};
using FForm=std::initializer_list<FRim>;
// One rim of a cut stone: how far out its corners would lie if they were sharp, how high it
// is, and its place on the violet scale.
struct FGirdle {double Out,Up,Tone;};

// One face of the building. X points out, Y runs along the wall, Z is up.
struct FBay
{
    V Base;
    double Angle;
    FQuat Turn;
    FBay(V In,double Facing):Base(In),Angle(Facing),Turn(V::UpVector,Facing){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
};

// Something to run a moulding along. It is either the face of a bay, or an arc
// about the base of one. Lengths on an arc are measured along its rim, from the
// way the bay faces.
struct FLine
{
    FBay Bay;
    double Radius;
    bool Inside=false;
    FLine(const FBay& In,double R=0.):Bay(In),Radius(R){}
    FBay At(double S,double Proud=0.) const
    {
        if(Radius<=0.)return FBay(Bay.At(V(Proud,S,0.)),Bay.Angle);
        const double A=Bay.Angle+(Inside?-S:S)/Radius;
        return FBay(Bay.Base+Compass(A)*(Radius+(Inside?-Proud:Proud)),Inside?A+Pi:A);
    }
    // The same line from behind. Lengths change their sign.
    FLine Back() const
    {
        FLine Other=*this;
        if(Radius<=0.)Other.Bay=FBay(Bay.Base,Bay.Angle+Pi);
        else Other.Inside=!Inside;
        return Other;
    }
};

// One block of a stepped parapet, along a bay.
struct FStep {double From,To,Top;};

struct FCutglass
{
    FNightBuild Kit;
    // Ornament only. No panel, body, support, socket or walk reads this.
    const bool Ornate;
    const int Look;
    const FGlaze& Glaze;
    // Plan is the plot itself. The others are the outer faces of the ground
    // floor. Along them, Y of the bay is +Y on the street side, -X in the lane,
    // +X on the quay and -Y toward the sea.
    const FBay Plan,Brow,Lane,Quay,Sea;
    // The rounded corner between the street and the lane.
    const FLine Bow;

    int FrontL=INDEX_NONE,FrontR=INDEX_NONE,Corner=INDEX_NONE,SideF=INDEX_NONE,SideM=INDEX_NONE,SideR=INDEX_NONE;
    int RearM=INDEX_NONE,RearR=INDEX_NONE,LeftB=INDEX_NONE,LeftM=INDEX_NONE,LeftF=INDEX_NONE;
    int PartL=INDEX_NONE,PartR=INDEX_NONE,Balcony=INDEX_NONE,BelvL=INDEX_NONE,BelvR=INDEX_NONE;
    // Index 0 is the quay side and 1 the lane side.
    int Column[2]={},Pylon[2]={},RearDeck[2]={},MidDeck[2]={},FrontDeck[2]={};

    FCutglass(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Look((Edition%3+3)%3),Glaze(Glazes[Look]),
         Plan(V(0,0,0),0.),Brow(V(540,0,0),0.),Lane(V(0,560,0),Pi*.5),Quay(V(0,-430,0),-Pi*.5),Sea(V(-700,0,0),Pi),
         Bow(FBay(V(340,360,0),Eighth),218.){}

    // Turns a lathe so it faces out of a wall. Angle zero lies along the wall.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}

    // Every pane takes its paint from one of three scales, each from 0 to 1.
    Paint Brine(double T) const
    {
        if(T<.36)return Mixed(Glaze.Deep,Glaze.Mid,T/.36);
        if(T<.72)return Mixed(Glaze.Mid,Glaze.Lit,(T-.36)/.36);
        return Mixed(Glaze.Lit,Glaze.Pale,(T-.72)/.28);
    }
    Paint Violet(double T) const
    {
        return T<.55?Mixed(Glaze.Root,Glaze.Quartz,T/.55):Mixed(Glaze.Quartz,Glaze.Tip,(T-.55)/.45);
    }
    // Pearl walls, from a rosy foot to a white head on each storey. It goes by
    // height alone, so the blocks around an opening match.
    Paint Wash(double Z) const
    {
        const double Storey=Z<318.?0.:DeckZ;
        return Mixed(Glaze.Blush,Snow,(Z-Storey)/280.);
    }
    // Light through rippled water gathers in threads. One field covers every
    // wall, so a thread runs on from one panel to the next. Paint is only kept
    // at the corners of a flute, some 8 by 20 cm apart. The threads that lean
    // over are broad and soft, or they would break up into dots.
    double Glint(const V& P) const
    {
        const double Along=(P.X-P.Y)*.05+Look*1.7,Up=P.Z*.03;
        const double A=sin(Along+.9*sin(Up+Along*.31)),B=sin(.74*Along-.9*Up+1.1*sin(.43*Along+2.));
        return FMath::Min(1.,FMath::Pow(1.-FMath::Abs(A),2.2)+.6*FMath::Pow(1.-FMath::Abs(B),1.6));
    }
    // On the decks it spreads in rings from the oculus, about 160 cm apart.
    Paint Water(const V& P) const
    {
        const double R=V::Dist2D(P,V(320,60,0)),Warp=.8*sin(P.X*.0113+1.)+.8*sin(P.Y*.0127+Look);
        const double Ripple=FMath::Pow(.5+.5*cos(2.*(R*.0196+Warp)),1.6);
        return Mixed(Glaze.Sheen,Brine(.64),.05+.52*Ripple);
    }

    // Structure. Corners may arrive mirrored, so extents are always absolute.
    int Make(Part Kind,std::initializer_list<int> Under,int Strength=0)
    {
        const int Id=Kit.Panel(Kind,Strength);
        for(int On:Under)Kit.RestOn(Id,On);
        return Id;
    }
    void Body(int Id,const FBay& F,V Lo,V Hi)
    {
        Kit.Block(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);
    }
    void Stone(int Id,const FBay& F,V Lo,V Hi)
    {
        Body(Id,F,Lo,Hi);
        Tint(Id,F,Lo,Hi,Wash(FMath::Min(Lo.Z,Hi.Z)),Wash(FMath::Max(Lo.Z,Hi.Z)));
    }
    void Mass(int Id,V Lo,V Hi){Stone(Id,Plan,Lo,Hi);}
    // An exact octagonal body from four crossed boxes. Reach runs to a flat.
    void Eight(int Id,V Heart,double Reach,double Lo,double Hi)
    {
        for(int J=0;J<4;++J)
            Kit.Block(Id,Heart+Lift((Lo+Hi)*.5),V(Reach,Reach*.41421356,(Hi-Lo)*.5),FQuat(V::UpVector,J*Eighth));
    }

    // Ornament. A pane shows along (B-A)^(D-A) and fades from AB to DE.
    void Pane(int Id,V A,V B,V D,V E,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Q[]={Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E)};
        const V Normal=((Q[1]-Q[0])^(Q[2]-Q[0])).GetSafeNormal();
        const int K=Mesh.P.Num();
        for(int J=0;J<4;++J)Mesh.Vertex(Q[J],Normal,J<2?Low:High);
        Mesh.Tri(K,K+2,K+1);
        Mesh.Tri(K,K+3,K+2);
    }
    void Shard(int Id,V P0,V P1,V P2,const Paint& T0,const Paint& T1,const Paint& T2)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const int K=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,T0);
        Mesh.Vertex(P1,Normal,T1);
        Mesh.Vertex(P2,Normal,T2);
        Mesh.Tri(K,K+2,K+1);
    }
    // A box whose paint fades from its foot to its top.
    void Tint(int Id,const FBay& F,V Lo,V Hi,const Paint& Low,const Paint& High,bool Capped=true)
    {
        if(!Ornate)return;
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        const V X(Half.X,0.,0.),Y(0.,Half.Y,0.),Z(0.,0.,Half.Z);
        const V Out[]={X,Y,-X,-Y},Way[]={Y,-X,-Y,X};
        for(int J=0;J<4;++J)
        {
            const V Face=Mid+Out[J];
            Pane(Id,F.At(Face-Way[J]-Z),F.At(Face+Way[J]-Z),F.At(Face+Way[J]+Z),F.At(Face-Way[J]+Z),Low,High);
        }
        if(Capped)Pane(Id,F.At(Mid-X-Y+Z),F.At(Mid+X-Y+Z),F.At(Mid+X+Y+Z),F.At(Mid-X+Y+Z),High,High);
        if(Mid.Z-Half.Z>1.)Pane(Id,F.At(Mid-X+Y-Z),F.At(Mid+X+Y-Z),F.At(Mid+X-Y-Z),F.At(Mid-X-Y-Z),Low,Low);
    }
    void Trim(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    void Bar(int Id,V Low,V High,double R,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,Low,High,R,Tone,Sides);
    }
    // A small ball. Each pole is a single corner, so it is rounder than a globe of the kit
    // that has as many.
    void Bead(int Id,V Heart,double R,const Paint& Tone,int Steps=10)
    {
        Skin(Id,4,Steps,true,[&](int J,int I)
        {
            const double Rise=Pi*(J*.25-.5);
            return Heart+(Compass(I*2.*Pi/Steps)*cos(Rise)+Lift(sin(Rise)))*R;
        },[&](int J,int){return Dim(Tone,.84+.06*J);});
    }
    // A turned surface with one paint at each rim, so glass can fade.
    void Turned(int Id,V Heart,FQuat Pose,double Lo,double Hi,double R0,double R1,const Paint& Low,const Paint& High,
        int Steps,double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Heart);
        const FQuat R=Kit.Turn(Pose);
        const V Up=R.GetAxisZ();
        const int K=Mesh.P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const V D=R.RotateVector(Compass(FMath::Lerp(From,To,double(J)/Steps)));
            const V Normal=(D*(Hi-Lo)+Up*(R0-R1)).GetSafeNormal();
            Mesh.Vertex(Base+D*R0+Up*Lo,Normal,Low);
            Mesh.Vertex(Base+D*R1+Up*Hi,Normal,High);
            if(!J)continue;
            const int B=K+(J-1)*2;
            if(R0>0.)Mesh.Tri(B,B+3,B+2);
            if(R1>0.)Mesh.Tri(B,B+1,B+3);
        }
    }
    // A flat ring, square in section.
    void Ring(int Id,V Heart,FQuat Pose,double Inner,double Outer,double Half,const Paint& Tone,
        int Steps,double From=0.,double To=2.*Pi)
    {
        Turned(Id,Heart,Pose,-Half,Half,Outer,Outer,Tone,Tone,Steps,From,To);
        Turned(Id,Heart,Pose,Half,-Half,Inner,Inner,Tone,Tone,Steps,From,To);
        Turned(Id,Heart,Pose,Half,Half,Outer,Inner,Tone,Tone,Steps,From,To);
        Turned(Id,Heart,Pose,-Half,-Half,Inner,Outer,Tone,Tone,Steps,From,To);
    }
    // A drum with a lid: a plinth, a jar, a saw blade.
    void Puck(int Id,V Heart,FQuat Pose,double R,double Lo,double Hi,const Paint& Rim,const Paint& Core,int Steps)
    {
        Turned(Id,Heart,Pose,Lo,Hi,R,R,Rim,Rim,Steps);
        Turned(Id,Heart,Pose,Hi,Hi,R,0.,Rim,Core,Steps);
        Turned(Id,Heart,Pose,Lo,Lo,0.,R,Core,Rim,Steps);
    }
    // A profile turned about the axis of Pose, from its foot to its head. It is lit along
    // its curve and not face by face, so it stays soft with few steps.
    void Spin(int Id,V Heart,FQuat Pose,int Steps,FForm Form)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FRim* Rim=Form.begin();
        const int Count=int(Form.size());
        const V Base=Kit.At(Heart);
        const FQuat R=Kit.Turn(Pose);
        const V Up=R.GetAxisZ();
        // The way that the band above a rim looks, out and up. Across a crease it is zero.
        auto Band=[&](int J)
        {
            FVector2D Way(0.,0.);
            if(J>=0 && J+1<Count)Way=FVector2D(Rim[J+1].Up-Rim[J].Up,Rim[J].Out-Rim[J+1].Out).GetSafeNormal();
            return Way;
        };
        for(int J=0;J<Count;++J)
        {
            FVector2D Way=(Band(J-1)+Band(J)).GetSafeNormal();
            if(Rim[J].Out<=0.)Way=FVector2D(0.,Way.Y<0.?-1.:1.);
            const int First=Mesh.P.Num(),Below=First-Steps;
            for(int K=0;K<Steps;++K)
            {
                const V D=R.RotateVector(Compass(K*2.*Pi/Steps));
                Mesh.Vertex(Base+D*Rim[J].Out+Up*Rim[J].Up,D*Way.X+Up*Way.Y,Rim[J].Tone);
            }
            if(Band(J-1).IsZero())continue;
            for(int K=0;K<Steps;++K)
            {
                const int Next=(K+1)%Steps;
                if(Rim[J-1].Out>0.)Mesh.Tri(Below+K,First+Next,Below+Next);
                if(Rim[J].Out>0.)Mesh.Tri(Below+K,First+K,First+Next);
            }
        }
    }
    // One soft skin over a grid of points, lit as a whole. It looks along column x row, so
    // columns run anticlockwise round a body while rows climb it. A row drawn together into
    // a point takes a single corner.
    template<class FShape,class FTone>
    void Skin(int Id,int Rows,int Cols,bool Round,const FShape& Shape,const FTone& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Around=Round?Cols:Cols+1,First=Mesh.P.Num(),Start=Mesh.I.Num();
        TArray<FIntPoint,TInlineAllocator<16>> Lines;    // the first corner of a row, and its stride
        for(int J=0;J<=Rows;++J)
        {
            const V Heart=Shape(J,0);
            const bool Drawn=Heart.Equals(Shape(J,Around/2),.001) && Heart.Equals(Shape(J,Around-1),.001);
            Lines.Emplace(Mesh.P.Num(),Drawn?0:1);
            for(int I=0;I<(Drawn?1:Around);++I)Mesh.Vertex(Kit.At(Shape(J,I)),V::ZeroVector,Tone(J,I));
        }
        auto Place=[&](int J,int I){return Lines[J].X+Lines[J].Y*(I%Around);};
        auto Cell=[&](int A,int B,int D){if(A!=B && B!=D && D!=A)Mesh.Tri(A,B,D);};
        for(int J=0;J<Rows;++J)for(int I=0;I<Cols;++I)
        {
            const int A=Place(J,I),B=Place(J,I+1),D=Place(J+1,I+1),E=Place(J+1,I);
            Cell(A,D,B);
            Cell(A,E,D);
        }
        // A corner leans with the faces around it, and the broad ones count for most.
        for(int T=Start;T<Mesh.I.Num();T+=3)
        {
            const int A=Mesh.I[T],B=Mesh.I[T+1],D=Mesh.I[T+2];
            const V Way=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            for(int K:{A,B,D})Mesh.N[K]+=Way;
        }
        for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal(1.e-12,V::UpVector);
    }
    // A pearl. It blushes underneath, and a cooler light lies over one shoulder.
    // On the large ones a thin, wavy band of colour follows the growth rings.
    void Luster(int Id,V Heart,double R,int Steps)
    {
        const Paint Rose(Dim(Glaze.Blush,.84).Color,Nacre.Rough,Nacre.Metal),Cool(Glaze.Sheen.Color,Nacre.Rough,Nacre.Metal);
        auto Way=[&](int J,int I)
        {
            const double Rise=Pi*(2.*J/Steps-.5);
            return Compass(I*2.*Pi/Steps)*cos(Rise)+Lift(sin(Rise));
        };
        Skin(Id,Steps/2,Steps,true,[&](int J,int I){return Heart+Way(J,I)*R;},[&](int J,int I)
        {
            const V D=Way(J,I);
            Paint Shell=Mixed(Mixed(Nacre,Rose,.4-.8*D.Z),Cool,.55*(D.Z+D.Y)-.15);
            if(R<17.)return Shell;
            const double Rise=D.Z+.19*sin(2.*D.Y+.6*D.X);
            const double Band=FMath::Pow(.5+.5*cos(12.*Rise),2.);
            Shell=Mixed(Shell,Rise<-.3?Violet(.64):Brine(.75),.06+.22*Band);
            const double Glare=FMath::Max(0.,D.X*.72-D.Y*.48+D.Z*.5);
            return Mixed(Shell,Paint(0xfff7dc,.12f,.1f,1.4f),FMath::Pow(Glare,38.));
        });
    }
    // A lamp glass. It is open where its fitting holds it, above or below, and burns
    // brightest at the far end.
    void Bulb(int Id,V Heart,double R,bool Hanging,int Steps=18)
    {
        const Paint Hot(0xffe0ac,.34f,.05f,1.45f),Warm(0xf89e50,.34f,.05f,.95f);
        Spin(Id,Heart,FQuat(V::ForwardVector,Hanging?0.:Pi),Steps,{{0,-R,Hot},{.391*R,-.921*R,Hot},{.707*R,-.707*R,Mixed(Hot,Amber,.5)},{.914*R,-.407*R,Amber},
            {R,-.017*R,Amber},{.951*R,.309*R,Mixed(Amber,Warm,.5)},{.766*R,.643*R,Warm}});
    }
    // A glass jar of brine under a turned brass stopper. R is its radius and Neck that of its
    // neck, Tall is its height up to the lip and Cap that of the stopper. The glass is darkest at
    // the foot, and a bright thread runs round it where the brine stands. Fill is how high that
    // is, as a share of the way up to the shoulder.
    void Jar(int Id,V Foot,double R,double Neck,double Tall,double Cap,double Fill,const Paint& Low,const Paint& High,int Steps)
    {
        const double Slope=R-Neck,Rise=1.25*Slope,Top=.9*Tall-Rise,Brim=Fill*Top,Flange=Neck+.075*R,Knob=.27*R+.2;
        const Paint Thread=Mixed(High,Glaze.Pale,.7);
        Spin(Id,Foot,FQuat::Identity,Steps,{{.88*R,0,Dim(Low,.6)},{.985*R,.055*Tall,Dim(Low,.9)},{R,.2*Tall,Low},{R,Brim,Mixed(Low,High,.64)},
            {R,Brim,Thread},{R,Brim+.05*R,Thread},
            {R,Brim+.05*R,Mixed(Low,High,.92)},{R-.08*Slope,Top+.24*Rise,High},{R-.38*Slope,Top+.62*Rise,High},{R-.8*Slope,Top+.9*Rise,High},
            {Neck,.93*Tall,Dim(High,.8)},{Neck+.07*R,.95*Tall,High},{Neck+.085*R,.975*Tall,High},{Neck+.04*R,Tall,High}});
        Spin(Id,Foot+Lift(Tall),FQuat::Identity,FMath::Max(10,Steps-4),{{Neck,-.08*Cap,Tarnish},{Flange,.02*Cap,Brass},{Flange,.14*Cap,Brass},{.72*Flange,.3*Cap,Gleam},
            {.5*Knob,.42*Cap,Tarnish},{Knob,.66*Cap,Brass},{.72*Knob,.9*Cap,Gleam},{0,Cap,Gleam}});
    }
    // A limb swept along a path in the upright plane of Aim. Each knot has its way out along
    // Aim, its height and its girth. The limb closes where its girth runs out.
    template<class FTone>
    void Sweep(int Id,V Base,V Aim,TConstArrayView<V> Path,int Cols,const FTone& Tone)
    {
        const int Last=Path.Num()-1;
        const V Aside=Aim^V::UpVector;
        Skin(Id,Last,Cols,true,[&](int J,int I)
        {
            const V Run=Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)];
            const FVector2D Way=FVector2D(Run.X,Run.Y).GetSafeNormal();
            const double A=I*2.*Pi/Cols,Girth=Path[J].Z,Over=Girth*cos(A);
            return Base+Aim*(Path[J].X-Way.Y*Over)+Lift(Path[J].Y+Way.X*Over)+Aside*(Girth*sin(A));
        },Tone);
    }
    // Loose salt. It is round on top and slumps at the foot, and no two sides are alike.
    void Heap(int Id,V Foot,FQuat Pose,double R,double Tall,int Cols=12)
    {
        Skin(Id,4,Cols,true,[&](int J,int I)
        {
            static constexpr double Out[]={1.,.84,.6,.31,0.},Up[]={0.,.32,.68,.92,1.};
            const double A=I*2.*Pi/Cols,Slump=1.+.07*sin(3.*A+R)+.05*cos(5.*A+Tall);
            return Foot+Pose.RotateVector(Compass(A)*(R*Out[J]*Slump)+Lift(Tall*Up[J]));
        },[&](int J,int){return Paint(FMath::Lerp(Shade.Color,Snow.Color,FMath::Min(1.f,.3f+.3f*J)),Snow.Rough,Snow.Metal);});
    }
    // A stuffed cushion that fills the same box as Trim. It is full in the middle of each
    // side and round at every corner.
    void Cushion(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        Skin(Id,4,12,true,[&](int J,int I)
        {
            static constexpr double Out[]={.87,.985,.985,.8,0.},Up[]={-1.,-.64,.6,.9,1.};
            auto Full=[](double S){return FMath::Sign(S)*pow(FMath::Abs(S),.36);};
            const V D=Compass(I*Pi/6.);
            return F.At(Mid+V(Half.X*Out[J]*Full(D.X),Half.Y*Out[J]*Full(D.Y),Half.Z*Up[J]));
        },[&](int J,int)
        {
            static constexpr double Light[]={.6,.84,1.,1.08,1.08};
            return Dim(Tone,Light[J]);
        });
    }
    // A long round cushion, gathered in at both ends.
    void Bolster(int Id,V From,V To,double R,const Paint& Tone)
    {
        const double Long=V::Distance(From,To);
        const Paint Fold=Dim(Tone,.66);
        Spin(Id,From,FQuat::FindBetweenNormals(V::UpVector,(To-From).GetSafeNormal()),10,{{0,.12*R,Fold},{.68*R,0,Fold},{.94*R,.2*R,Tone},
            {R,.55*R,Tone},{R,Long-.55*R,Tone},{.94*R,Long-.2*R,Tone},{.68*R,Long,Fold},{0,Long-.12*R,Fold}});
    }
    // A block like Trim, but with its upper edges ground off, so that they catch the light.
    void Dressed(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,double Cut,const Paint* Lower=nullptr)
    {
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        auto Spot=[&](int K,double In,double Z)
        {
            static constexpr double Ox[]={1.,1.,-1.,-1.},Oy[]={-1.,1.,1.,-1.};
            return F.At(Mid+V(Ox[K%4]*(Half.X-In),Oy[K%4]*(Half.Y-In),Z));
        };
        const Paint Edge=Dim(Tone,1.3);
        const double Arris=Half.Z-Cut;
        for(int K=0;K<4;++K)
        {
            Pane(Id,Spot(K,0.,-Half.Z),Spot(K+1,0.,-Half.Z),Spot(K+1,0.,Arris),Spot(K,0.,Arris),Lower?*Lower:Tone,Tone);
            Pane(Id,Spot(K,0.,Arris),Spot(K+1,0.,Arris),Spot(K+1,Cut,Half.Z),Spot(K,Cut,Half.Z),Edge,Edge);
        }
        Pane(Id,Spot(0,Cut,Half.Z),Spot(1,Cut,Half.Z),Spot(2,Cut,Half.Z),Spot(3,Cut,Half.Z),Tone,Tone);
        Pane(Id,Spot(3,0.,-Half.Z),Spot(2,0.,-Half.Z),Spot(1,0.,-Half.Z),Spot(0,0.,-Half.Z),Tone,Tone);
    }
    // One leaf of an agave, hollow along its face and keeled behind. It swings out from the
    // heart of the plant and comes upright again at its tip.
    void Leaf(int Id,V Root,V Aim,double Long,double Half)
    {
        const V Way=Aim.GetSafeNormal(),Face=(Lift(1.)-Way*Way.Z).GetSafeNormal(),Aside=Face^Way;
        Skin(Id,4,4,true,[&](int J,int I)
        {
            static constexpr double Along[]={0.,.26,.54,.8,1.},Broad[]={.6,1.,.9,.5,0.},Across[]={1.,0.,-1.,0.},Deep[]={.34,.04,.34,-.5};
            const double T=Along[J],W=Half*Broad[J];
            return Root+Way*(Long*T)+Aside*(W*Across[I])+Face*(W*Deep[I]-.34*Long*T*(1.-T));
        },[](int J,int I)
        {
            // The rims are pale, and the keel is the darkest part.
            const Paint Low(0x2f7f86,.7f),High(0x9fe0cf,.6f);
            return Mixed(Low,High,.08+.19*J+(I%2==0?.26:I==3?-.14:0.));
        });
    }
    // A stone cut after a profile, whose rims run from its foot to its point. Every side is a
    // flat face with a light of its own. The edges between them are ground off by Arris and
    // turn from one face to the next, so some part of an edge always glints. A rim where the
    // profile turns a corner is ground too, if the stone is large enough to show it. Over a
    // slight bend the light runs on, or it would draw a ring around the stone.
    // Each face has its own polish, and a thread of light climbs from rim to rim and changes
    // edges at each one, as if it were thrown back inside. All of this lies within the sharp
    // stone, and takes no more corners than its bare faces do.
    void Gem(int Id,V Heart,FQuat Pose,int Sides,double Arris,int Start,std::initializer_list<FGirdle> Cuts)
    {
        if(!Ornate)return;
        struct FRow
        {
            double Out,Up,Tone;
            int Rim;            // a ground rim has two rows
            FVector2D Way;      // where its faces look, out and up
        };
        TArray<FRow,TInlineAllocator<8>> Rows;
        const FGirdle* Rim=Cuts.begin();
        const int Count=int(Cuts.size());
        const bool Ground=Arris>.5;
        auto Slope=[&](int J)
        {
            return FVector2D(Rim[J+1].Up-Rim[J].Up,(Rim[J].Out-Rim[J+1].Out)*cos(Pi/Sides)).GetSafeNormal();
        };
        for(int J=0;J<Count;++J)
        {
            const FVector2D Below=Slope(FMath::Max(J-1,0)),Above=Slope(FMath::Min(J,Count-2));
            if((Below|Above)>.94)
            {
                Rows.Add({Rim[J].Out,Rim[J].Up,Rim[J].Tone,J,(Below+Above).GetSafeNormal()});
                continue;
            }
            // Both rows lie on the faces of the sharp stone, and the one above is polished brighter.
            for(int S:{-1,1})
            {
                const FVector2D Run(Rim[J+S].Out-Rim[J].Out,Rim[J+S].Up-Rim[J].Up);
                const double T=Ground?Arris/Run.Size():0.;
                Rows.Add({Rim[J].Out+Run.X*T,Rim[J].Up+Run.Y*T,Rim[J].Tone+.065*S,J,S<0?Below:Above});
            }
        }

        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Heart);
        const FQuat R=Kit.Turn(Pose);
        const V Axis=R.GetAxisZ();
        const int First=Mesh.P.Num(),Round=2*Sides,Last=Rows.Num()-1;
        for(const FRow& Row:Rows)
        {
            // A face has two corners on every row, and one of its own at the point.
            const bool Tip=Row.Out<=0.;
            const double In=Tip?0.:FMath::Min(.3,Arris/(2.*sin(Pi/Sides)*Row.Out));
            for(int K=0;K<(Tip?Sides:Round);++K)
            {
                static constexpr double Polish[]={.04,-.05,.02,.05,-.04,-.01};
                const int Face=Tip?K:K/2,Edge=(Face+K%2)%Sides;
                const V D0=R.RotateVector(Compass(Face*2.*Pi/Sides)),D1=R.RotateVector(Compass((Face+1)*2.*Pi/Sides));
                Paint Tone=Violet(Row.Tone+Polish[Face%6]+(Tip?0.:(Edge+Row.Rim+Start)%2?-.15:.15));
                // Every other face is satin. A step on quartz rings like glass from .135 to .24, and
                // on anything smoother it would splash.
                Tone.Rough=Face%2?.22f:.14f;
                Mesh.Vertex(Base+FMath::Lerp(D0,D1,K%2?1.-In:In)*Row.Out+Axis*Row.Up,
                    (D0+D1).GetSafeNormal()*Row.Way.X+Axis*Row.Way.Y,Tone);
            }
        }
        // Faces and edges take turns around a row.
        auto Place=[&](int J,int K){return First+J*Round+(Rows[J].Out>0.?K%Round:K%Round/2);};
        for(int J=0;J<Last;++J)
        {
            // The two rows of a rim that is not ground share one place, and leave a plain crease.
            if(!Ground && Rows[J].Rim==Rows[J+1].Rim)continue;
            for(int K=0;K<Round;++K)
            {
                const int A=Place(J,K),B=Place(J,K+1),D=Place(J+1,K+1),E=Place(J+1,K);
                if(Rows[J+1].Out<=0.)
                {
                    Mesh.Tri(A,D,B);
                    continue;
                }
                // A face is folded along its thread of light.
                const bool Leftward=K%2==0 && (K/2+Rows[J].Rim+Start)%2!=0;
                Mesh.Tri(A,Leftward?E:D,B);
                Mesh.Tri(Leftward?B:A,E,D);
            }
        }
    }
    // How much is ground off the edges of a stone with this radius.
    static double Bevel(double R){return FMath::Clamp(.068*R,.36,2.2);}
    // One point of quartz: a long six-sided shaft and its tip. A large one swells a little above
    // its root. Cast moves all of it along the violet scale.
    void Crystal(int Id,V Foot,V Aim,double R,double Long,double Cast=0.)
    {
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Aim.GetSafeNormal());
        const int Start=FMath::RoundToInt32(Long+R)%2;
        if(Long>64.)Gem(Id,Foot,Pose,6,Bevel(R),Start,{{.82*R,0,Cast},{R,.22*Long,.3+Cast},{.94*R,.49*Long,.49+Cast},{.88*R,.76*Long,.68+Cast},{0,Long,1}});
        else Gem(Id,Foot,Pose,6,Bevel(R),Start,{{.82*R,0,.05+Cast},{R,.76*Long,.68+Cast},{0,Long,1}});
    }
    // A Spread below 1 draws the outer points in, for a stand with little room.
    void Cluster(int Id,V Foot,double Tall,double Spin,double Spread=1.)
    {
        // Bearing, lean, radius and length of each point, and its cast, which tells it from
        // the ones behind it.
        static constexpr double Points[][5]={{0.,.06,.17,1.,.04},{.5,.4,.13,.72,-.05},{1.8,.52,.14,.58,.03},
            {2.9,.36,.12,.8,-.07},{4.1,.58,.13,.5,.05},{5.3,.44,.15,.66,-.02}};
        for(const auto& P:Points)
        {
            // Those that lean start a little below Foot, to bury their edges.
            const V D=Compass(Spin+P[0])*(P[1]*Spread);
            Crystal(Id,Foot+D*(Tall*.2)-Lift(Tall*.03),D+Lift(1.),Tall*P[2],Tall*P[3],P[4]);
        }
    }
    // A cut drop on a hook. Its girdle is the widest part of it, so that is always ground.
    void Drop(int Id,V Hook,double R,double Long)
    {
        Gem(Id,Hook,FQuat(V::ForwardVector,Pi),5,FMath::Max(.55,.1*R),FMath::RoundToInt32(Long)%2,{{.35*R,0,.3},{R,.4*Long,.6},{0,Long,1}});
    }
    // A low six-sided stone on a wall.
    void Stud(int Id,const FBay& F,V Heart,double R,double Proud)
    {
        Gem(Id,F.At(Heart),F.Turn*Outward(),6,Bevel(R),0,{{R,0,.1},{0,Proud,.95}});
    }
    // An open shell. Round ribs of pearl and glass fan out from its hinge and meet in
    // creases. Their white lip rolls over and runs back by Thick. Two shells back to back
    // need none, since their lips meet.
    void Scallop(int Id,const FBay& F,V Heart,double Wide,double Tall,int Blades,double Thick)
    {
        const int Cuts=Wide>100.?4:3;
        for(int K=0;K<Blades;++K)
        {
            // A rib is highest along its middle and reaches furthest out there, which
            // scallops the lip.
            auto Full=[&](int I){return sin(Pi*I/Cuts);};
            auto Spot=[&](int I,double T,double Proud)
            {
                const double A=Pi*(K+1.-double(I)/Cuts)/Blades,Far=T*(.94+.06*Full(I));
                return F.At(Heart+V(Proud,Wide*Far*cos(A),Tall*Far*sin(A)));
            };
            auto Rise=[&](int I,double T){return 1.+1.2*T*T+9.*Full(I)*pow(T,.6);};
            static constexpr double Reach[]={0.,.3,.58,.82,.97};
            Skin(Id,4,Cuts,false,[&](int J,int I){return Spot(I,Reach[J],Rise(I,Reach[J]));},[&](int J,int I)
            {
                const double T=Reach[J];
                return K%2?Brine(.1+T*(.66+.2*Full(I))):Dim(Mixed(Glaze.Blush,Snow,T),.84+.16*Full(I));
            });
            Skin(Id,2,Cuts,false,[&](int J,int I)
            {
                return J==0?Spot(I,.97,Rise(I,.97)):Spot(I,1.,J==1?Rise(I,1.)-2.:-Thick);
            },[](int,int){return Snow;});
        }
    }

    // Half-round flutes up a wall, with a crease between each two. They are
    // caustic glass, or else pearl.
    void Reeds(int Id,const FLine& L,double From,double To,double Lo,double Hi,double Proud,double Deep,double Pitch,int Rows,bool Pearl=false)
    {
        if(!Ornate)return;
        constexpr int Cuts=3;
        const int Count=FMath::Max(1,FMath::RoundToInt32((To-From)/Pitch));
        const double Wide=(To-From)/Count;
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<Count;++K)
        {
            const int First=Mesh.P.Num();
            for(int J=0;J<=Cuts;++J)
            {
                const double U=double(J)/Cuts,Round=sin(Pi*U);
                const FBay Here=L.At(From+Wide*(K+U),Proud+Deep*Round);
                const V Normal=Kit.Turn(Here.Turn).RotateVector(V(1.,-Deep*Pi*cos(Pi*U)/Wide,0.).GetSafeNormal());
                for(int I=0;I<=Rows;++I)
                {
                    const double T=double(I)/Rows;
                    const V P=Here.Base+Lift(FMath::Lerp(Lo,Hi,T));
                    Mesh.Vertex(Kit.At(P),Normal,Pearl?Mixed(Glaze.Blush,Snow,.2+.9*Round):Brine(.06+.28*T+.12*Round+.6*Glint(P)));
                }
                if(!J)continue;
                for(int I=0;I<Rows;++I)
                {
                    const int B=First+J*(Rows+1)+I,A=B-Rows-1;
                    Mesh.Tri(A,B+1,B);
                    Mesh.Tri(A,A+1,B+1);
                }
            }
        }
    }
    // A square moulding along a line, from In to Out of its face.
    void Course(int Id,const FLine& L,double From,double To,double Lo,double Hi,double In,double Out,const Paint& Tone)
    {
        if(!Ornate)return;
        if(L.Radius<=0.)
        {
            Trim(Id,L.Bay,V(In,From,Lo),V(Out,To,Hi),Tone);
            return;
        }
        const int Steps=FMath::Max(3,FMath::RoundToInt32((To-From)/26.));
        Ring(Id,L.Bay.Base+Lift((Lo+Hi)*.5),FQuat::Identity,L.Radius+In,L.Radius+Out,(Hi-Lo)*.5,Tone,Steps,
            L.Bay.Angle+From/L.Radius,L.Bay.Angle+To/L.Radius);
        // A curve is open at both ends, and a joint or a window would show it.
        const FBay First=L.At(From),Last=L.At(To);
        Pane(Id,First.At(V(In,0,Lo)),First.At(V(Out,0,Lo)),First.At(V(Out,0,Hi)),First.At(V(In,0,Hi)),Tone,Tone);
        Pane(Id,Last.At(V(Out,0,Lo)),Last.At(V(In,0,Lo)),Last.At(V(In,0,Hi)),Last.At(V(Out,0,Hi)),Tone,Tone);
    }
    void Tube(int Id,const FLine& L,double From,double To,double Z,double Gauge,const Paint& Tone)
    {
        if(!Ornate)return;
        if(L.Radius<=0.)
        {
            Bar(Id,L.At(From).Base+Lift(Z),L.At(To).Base+Lift(Z),Gauge,Tone,8);
            return;
        }
        Kit.Art(Id).Hoop(Kit.At(L.Bay.Base+Lift(Z)),L.Radius,Gauge,Tone,FMath::Max(4,FMath::RoundToInt32((To-From)/34.)),8,
            Kit.Turn(),L.Bay.Angle+From/L.Radius,L.Bay.Angle+To/L.Radius);
    }
    // The blue band that ties the house together. Brass closes its top and both
    // ends, and a white bead its foot.
    void Fascia(int Id,const FLine& L,double From,double To,double Lo,double Hi,double Proud=5.,double Deep=6.)
    {
        const double Brim=Proud+Deep+3.;
        Reeds(Id,L,From,To,Lo,Hi,Proud,Deep,23.,FMath::Max(2,FMath::RoundToInt32((Hi-Lo)/20.)));
        Course(Id,L,From,To,Hi-1.,Hi+5.,-2.,Brim,Brass);
        Course(Id,L,From,To,Lo-8.,Lo+1.,-2.,Brim,Snow);
        Course(Id,L,From,From+3.,Lo+1.,Hi-1.,-2.,Brim-1.,Brass);
        Course(Id,L,To-3.,To,Lo+1.,Hi-1.,-2.,Brim-1.,Brass);
    }
    // A post around the place where two bands meet. Ox and Oy point outward.
    void Quoin(int Id,V Foot,double Ox,double Oy,double Lo,double Hi)
    {
        Trim(Id,Plan,Foot+V(-Ox*5.,-Oy*5.,Lo),Foot+V(Ox*16.,Oy*16.,Hi),Snow);
        Trim(Id,Plan,Foot+V(-Ox*5.,-Oy*5.,Hi),Foot+V(Ox*18.,Oy*18.,Hi+6.),Brass);
    }
    void Skirt(int Id,const FLine& L,double From,double To)
    {
        Course(Id,L,From,To,Buried,27.,-2.,9.,Night);
        Course(Id,L,From,To,27.,31.,-2.,7.,Brass);
    }
    // Blue fan tiles. The kiln has left a streak of pale glaze on every
    // ridge. A rolled string course laps the foot of the fans.
    void Dado(int Id,const FBay& F,double From,double To,double Floor=0.)
    {
        if(!Ornate)return;
        Tint(Id,F,V(-2,From,Floor-2.),V(3,To,Floor+70.),Night,Glaze.Deep);
        Trim(Id,F,V(-2,From,Floor+70.),V(6,To,Floor+75.),Brass);
        const double Span=To-From;
        const int Count=FMath::Max(1,FMath::RoundToInt32(Span/47.));
        const double Half=.5*Span/Count;
        for(int K=0;K<Count;++K)
        {
            const double Y=From+(K*2+1)*Half;
            Skin(Id,5,8,false,[&](int J,int I)
            {
                static constexpr double Radii[]={0.,.42,.8,.91,1.,1.};
                static constexpr double Proud[]={5.4,5.6,5.2,5.5,5.,2.7};
                const double A=Pi*I/8.,R=Radii[J];
                return F.At(V(Proud[J]+(I%2 && J<5?1.6*R:0.),Y-(Half-.8)*R*cos(A),Floor+13.+51.*R*sin(A)));
            },[&](int J,int I)
            {
                if(J>=4)return J==4?Glaze.Sheen:Glaze.Deep;
                static constexpr double Tone[]={.05,.2,.44,.73};
                return Brine(Tone[J]+(I%2?.17:0.)+.07*sin(Y*.09));
            });
        }
        Bar(Id,F.At(V(4.4,From,Floor+13.)),F.At(V(4.4,To,Floor+13.)),2.4,Brass,8);
    }
    // Frame of a real opening. The two lips of the sill and the enamel
    // uprights sit outside the aperture, leaving its full view.
    void Casing(int Id,const FBay& F,double From,double To,double Sill,double Head,double Thick)
    {
        if(!Ornate)return;
        Dressed(Id,F,V(-Thick-5.,From-9.,Sill-8.),V(9,To+9.,Sill+1.),Snow,2.4);
        Trim(Id,F,V(-Thick-4.,From-7.,Head-1.),V(6,To+7.,Head+8.),Snow);
        Trim(Id,F,V(-Thick-4.,From-7.,Sill+1.),V(6,From+1.,Head-1.),Snow);
        Trim(Id,F,V(-Thick-4.,To-1.,Sill+1.),V(6,To+7.,Head-1.),Snow);
        Trim(Id,F,V(-Thick-6.,From-10.,Sill-11.),V(7,To+10.,Sill-8.),Brass);
        Dressed(Id,F,V(-Thick-5.,From-10.,Head+8.),V(10,To+10.,Head+14.),Brass,1.6);
        const double Mid=(From+To)*.5;
        for(double S:{-1.,1.})
        {
            const double Edge=S<0.?From:To;
            const V Foot(4.6,Edge+S*5.,Sill+1.),Cap(4.6,Edge+S*5.,Head-1.);
            Bar(Id,F.At(Foot),F.At(Cap),4.7,Glaze.Mid,10);
            Bar(Id,F.At(Foot)-F.Turn.GetAxisX()*(Thick+8.),F.At(Cap)-F.Turn.GetAxisX()*(Thick+8.),3.4,Glaze.Mid,8);
            for(double Z:{Sill+2.,Head-8.})
                Trim(Id,F,V(-Thick-7.,Edge+S*1.4,Z),V(10,Edge+S*9.,Z+6.),Brass);
        }
        // A little violet keystone in the brow with a white-gold rim.
        const V Key(0,Mid,Head+16.);
        Spin(Id,F.At(Key),F.Turn*Outward(),12,{{12,-1,Night},{13,9,Brass},{11.2,12,Gleam},{8.6,12,Tarnish},{0,11,Brass}});
        Stud(Id,F,Key+V(11,0,0),9,6);
    }
    // One panel of wall around an open window.
    void Pierced(int Id,const FBay& F,double A0,double A1,double From,double To,double Floor,double Sill,double Head,double Top,double Thick,
        bool Framed=true)
    {
        Stone(Id,F,V(-Thick,A0,Floor),V(0,From,Top));
        Stone(Id,F,V(-Thick,To,Floor),V(0,A1,Top));
        Stone(Id,F,V(-Thick,From,Floor),V(0,To,Sill));
        Stone(Id,F,V(-Thick,From,Head),V(0,To,Top));
        if(Framed)Casing(Id,F,From,To,Sill,Head,Thick);
    }
    // Frame of a doorway. Each jamb belongs to its own wall and the head to the
    // lintel. Left is the low end of the bay.
    void Portal(int Left,int Right,int Head,const FBay& F,double From,double To,double Floor,double Top,double Thick)
    {
        Trim(Left,F,V(-Thick-4.,From-11.,Floor),V(7,From+1.,Top-1.),Snow);
        Trim(Right,F,V(-Thick-4.,To-1.,Floor),V(7,To+11.,Top-1.),Snow);
        Trim(Head,F,V(-Thick-4.,From-11.,Top-1.),V(7,To+11.,Top+11.),Snow);
        Trim(Head,F,V(-Thick-6.,From-14.,Top+11.),V(10,To+14.,Top+15.),Brass);
        for(int K:{0,1})
        {
            const int Id=K?Right:Left;
            const double Centre=K?To+5.:From-5.;
            for(double X:{7.,-Thick-4.})
            {
                const V Base=F.At(V(X,Centre,0));
                Bar(Id,Base+Lift(Floor+18.),Base+Lift(Top-10.),3.4,Glaze.Mid,8);
                for(double Z:{Floor+19.,Floor+68.,Top-13.})
                    Bar(Id,Base+Lift(Z),Base+Lift(Z+5.),4.,Brass,8);
            }
            Dressed(Id,F,V(-Thick-8.,Centre-5.6,Floor-1.),V(11,Centre+5.6,Floor+22.),Night,2.);
        }
    }

    // The top of a deck, fine enough for its ripples to read from the air.
    void Ripples(int Id,double X0,double X1,double Y0,double Y1,double Z)
    {
        if(!Ornate)return;
        const int Across=FMath::Max(1,FMath::CeilToInt32((X1-X0)/32.)),Along=FMath::Max(1,FMath::CeilToInt32((Y1-Y0)/32.));
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(int J=0;J<=Along;++J)for(int I=0;I<=Across;++I)
        {
            const V P(FMath::Lerp(X0,X1,double(I)/Across),FMath::Lerp(Y0,Y1,double(J)/Along),Z);
            Mesh.Vertex(Kit.At(P),V::UpVector,Water(P));
        }
        for(int J=0;J<Along;++J)for(int I=0;I<Across;++I)
        {
            const int K=First+J*(Across+1)+I;
            Mesh.Tri(K,K+Across+2,K+1);
            Mesh.Tri(K,K+Across+1,K+Across+2);
        }
    }
    void Slab(int Id,double X0,double X1,double Y0,double Y1,double Top)
    {
        Body(Id,Plan,V(X0,Y0,Top-24.),V(X1,Y1,Top));
        Tint(Id,Plan,V(X0,Y0,Top-24.),V(X1,Y1,Top),Glaze.Sheen,Snow,false);
        Ripples(Id,X0,X1,Y0,Y1,Top);
    }
    // A breastwork of salt blocks. Its steps run in order along the bay, whose
    // face is the outside. The joints show a darker core.
    void Rampart(int Id,const FBay& F,double Floor,double Thick,std::initializer_list<FStep> Steps)
    {
        int Tally=Id*7;
        for(const FStep& S:Steps)
        {
            Body(Id,F,V(-Thick,S.From,Floor),V(0,S.To,S.Top));
            if(!Ornate)continue;
            const double Bed=S.Top-29.;
            Tint(Id,F,V(-Thick,S.From,Floor),V(0,S.To,Bed),Mixed(Glaze.Blush,Snow,.35),Snow,false);
            Trim(Id,F,V(-Thick+3.,S.From+1.,Bed-1.),V(-3,S.To-1.,S.Top-3.),Shade);
            const int Count=FMath::Max(1,FMath::RoundToInt32((S.To-S.From)/44.));
            for(int K=0;K<Count;++K)
            {
                const double A=FMath::Lerp(S.From,S.To,double(K)/Count),B=FMath::Lerp(S.From,S.To,(K+1.)/Count);
                const double Cast=Speck(++Tally)*2.-1.;
                const Paint Foot=Mixed(Snow,Cast<0.?Glaze.Blush:Glaze.Sheen,.25+.75*FMath::Abs(Cast));
                Dressed(Id,F,V(-Thick-2.,A+.6,Bed),V(2,B-.6,S.Top),Snow,2.6,&Foot);
            }
        }
    }
    // One step of the wall beside a stair, with glass let into its outer face.
    void Cheek(int Id,const FBay& F,double A0,double A1,double Foot,double Top,double Thick=24.)
    {
        const double From=FMath::Min(A0,A1),To=FMath::Max(A0,A1);
        Body(Id,F,V(-Thick,From,Foot),V(0,To,Top));
        const double Cap=Top-10.,Low=FMath::Max(Foot<0.?36.:Foot+12.,Cap-92.);
        Tint(Id,F,V(-Thick,From,Foot),V(0,To,Cap),Glaze.Blush,Snow,false);
        Tint(Id,F,V(-Thick-2.5,From-1.5,Cap),V(4,To+1.5,Top),Glaze.Sheen,Snow);
        Reeds(Id,F,From+9.,To-9.,Low,Cap-9.,1.,5.,24.,3);
        Trim(Id,F,V(-1,From+6.,Cap-10.),V(8,To-6.,Cap-6.),Brass);
        Trim(Id,F,V(-1,From+6.,Low-4.),V(8,To-6.,Low),Brass);
    }
    // The square post at the foot of a stair, crowned with quartz.
    void Newel(int Id,V Foot,double Tall)
    {
        Body(Id,Plan,Foot+V(-22,-22,Buried),Foot+V(22,22,Tall));
        Tint(Id,Plan,Foot+V(-22,-22,Buried),Foot+V(22,22,Tall-8.),Glaze.Blush,Snow,false);
        Trim(Id,Plan,Foot+V(-25,-25,Buried),Foot+V(25,25,24),Night);
        Dressed(Id,Plan,Foot+V(-25,-25,Tall-8.),Foot+V(25,25,Tall),Brass,3.);
        Cluster(Id,Foot+Lift(Tall-3.),56,Foot.Y*.01);
        if(Ornate)Kit.Kindle(Id,Kit.At(Foot+Lift(Tall+30.)),16.,0x9a62ff);
    }
    // Fluted wind glass under a brass rail, for the sides that look to the sea.
    // The line runs down its middle.
    void Balustrade(int Id,const FLine& L,double From,double To,double Floor,int Posts)
    {
        if(!Ornate)return;
        Course(Id,L,From,To,Floor-1.,Floor+12.,-11.,11.,Snow);
        Reeds(Id,L,From,To,Floor+12.,Floor+74.,1.,3.5,17.,3);
        Reeds(Id,L.Back(),-To,-From,Floor+12.,Floor+74.,1.,3.5,17.,3);
        Course(Id,L,From,To,Floor+74.,Floor+78.,-6.,6.,Brass);
        Tube(Id,L,From,To,Floor+91.,4.8,Brass);
        for(int K=0;K<=Posts;++K)
        {
            const V Foot=L.At(FMath::Lerp(From+4.,To-4.,double(K)/Posts)).Base;
            Bar(Id,Foot+Lift(Floor),Foot+Lift(Floor+92.),3.4,Brass);
        }
    }

    // The highest blocks carry a pearl in one edition and quartz in the others. Either is
    // held in a turned brass cup, whose lip closes on it.
    void Finial(int Id,V Foot)
    {
        const FQuat Level=FQuat::Identity;
        if(Look==1)
        {
            Spin(Id,Foot,Level,10,{{12.2,-1,Tarnish},{12.2,1.4,Brass},{7.4,3.6,Tarnish},{8.4,6.2,Brass},{13.4,9.8,Gleam},{11.2,10.6,Tarnish}});
            Luster(Id,Foot+Lift(18.),14.,12);
        }
        else
        {
            Spin(Id,Foot,Level,10,{{14.2,-1,Tarnish},{14.2,1.2,Brass},{9.,3.8,Tarnish},{9.8,6.2,Gleam},{5.6,6.7,Tarnish}});
            Crystal(Id,Foot+Lift(4.),Lift(1.),8.,Look?36.:48.);
        }
    }
    // A slatted seat of pearl and glass. It faces out of F and runs Half to
    // each side.
    void Pew(int Id,const FBay& F,double Half)
    {
        Trim(Id,F,V(4,-Half+6.,-1),V(40,Half-6.,24),Dusk);
        Trim(Id,F,V(0,-Half,20),V(45,Half,25),Brass);
        const int Count=FMath::Max(1,FMath::RoundToInt32(Half/25.));
        const double Wide=2.*Half/Count;
        for(int J=0;J<Count;++J)
            Dressed(Id,F,V(2,-Half+J*Wide+1.,24),V(44,-Half+(J+1)*Wide-1.,43),J%2?Snow:Glaze.Mid,3.);
    }

    // A pearl lamp under a ceiling. Its lowest point is Cord+2*R below Hook.
    void Pendant(int Id,V Hook,double Cord,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(Cord+R);
        Bar(Id,Hook+Lift(1.),Heart+Lift(R*.8),1.6,Brass,5);
        // The cap turns in under its brim, and draws in to the rod above. It has as many sides as
        // the glass.
        Spin(Id,Heart,FQuat::Identity,18,{{.78*R,.6*R,Tarnish},{.92*R,.5*R,Brass},{.84*R,.7*R,Gleam},{.44*R,.95*R,Brass},{.1*R,1.06*R,Tarnish}});
        Bulb(Id,Heart,R,true);
        Kit.Kindle(Id,Kit.At(Heart),R,0xffb25a);
    }
    // Breeze reads the sway of each corner from UV0.X, zero at the knot.
    void Sail(int Id,V A,V B,V D,V E,const Paint& Tone,double Near,double Far)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Ribbon(Id);
        const int K=Mesh.P.Num();
        Mesh.Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E),Tone);
        for(int J=0;J<4;++J)Mesh.UV[K+J].X=J<2?Near:Far;
    }
    // Loose silk beside a window. It hangs in folds and moves most at the hem.
    void Curtain(int Id,const FBay& F,double From,double To,double Top,double Fall,const Paint& Tone)
    {
        constexpr int Folds=6,Rows=3;
        auto Spot=[&](int K,int J)
        {
            const double T=double(J)/Rows;
            return F.At(V((K%2?14.:7.)+3.*T,FMath::Lerp(From,To,double(K)/Folds),Top-Fall*T));
        };
        for(int K=0;K<Folds;++K)for(int J=0;J<Rows;++J)
            Sail(Id,Spot(K+1,J),Spot(K,J),Spot(K,J+1),Spot(K+1,J+1),K%3?Tone:Snow,.3*J*J/Rows,.3*(J+1)*(J+1)/Rows);
    }
    void Streamer(int Id,V Knot,V Wind,double Long,double Half,const Paint& Tone)
    {
        constexpr int Parts=6;
        auto Spot=[&](int J,double Edge)
        {
            const double T=double(J)/Parts;
            return Knot+Wind*(Long*T)+Lift(Edge*Half*(1.-.8*T)-40.*T*T+8.*T*sin(6.*T));
        };
        for(int J=0;J<Parts;++J)
            Sail(Id,Spot(J,-1.),Spot(J,1.),Spot(J+1,1.),Spot(J+1,-1.),Tone,2.*J/Parts,2.*(J+1)/Parts);
    }

    // A four-point star. Its glints are part of the setting, so
    // they catch the light at different angles as one walks past.
    void Spark(int Id,const FBay& F,V Heart,double Half,double Tall,double Depth,const Paint& Tip)
    {
        auto Point=[&](int J)
        {
            const double A=J*Eighth,R=J%2?.34:1.;
            return F.At(Heart+V(0,Half*R*cos(A),Tall*R*sin(A)));
        };
        const V Peak=F.At(Heart+V(Depth,0,0)),Back=F.At(Heart-V(Depth*.72,0,0));
        for(int J=0;J<8;++J)
        {
            const V A=Point(J),B=Point(J+1);
            const Paint Edge=J%2?Gleam:Tarnish;
            Shard(Id,Peak,A,B,Tip,Edge,Edge);
            Shard(Id,Back,B,A,Tip,Edge,Edge);
        }
    }
    // The house mark is a pearl on six wings of enamel. Each wing has
    // two gold edges around a ribbon of blue. Its feathers
    // shorten in steps and turn up at the ends like the prow of a skiff.
    void Badge(int Id,const FBay& F,V Heart,double Scale)
    {
        const V Pin=F.At(Heart);
        const FQuat Face=F.Turn*Outward();
        for(int K=0;K<3;++K)for(double S:{-1.,1.})
        {
            Skin(Id,8,12,true,[&](int J,int I)
            {
                static constexpr double Run[]={0.,.2,.4,.56,.7,.81,.9,.966,1.};
                static constexpr double Proud[]={-6,3,7,9,9.6,10,10,9.6,9,7,3,-6};
                static constexpr double Height[]={1.,1.,.94,.8,.67,.58,-.58,-.67,-.8,-.94,-1.,-1.};
                const int L=S<0.?11-I:I;
                const double T=Run[J],Tip=FMath::Sqrt(1.-T*T*T*T);
                const double Y=18.+(100.-13.*K)*T,Z=17.-21.*K+(30.-3.*K)*T*T+4.*T;
                return F.At(Heart+V(Proud[L]*Tip,S*Y,Z+(9.8-.5*K)*Height[L]*Tip)*Scale);
            },[&](int J,int I)
            {
                const int L=I<6?I:11-I;
                if(J==8 || L==3)return Gleam;
                if(L==5)return Brine(.24+.55*J/8.+((S<0.)==(I>=6)?.2:0.));
                return L==0?Night:L==1?Tarnish:Brass;
            });
        }
        Spin(Id,Pin,Face,32,{{0,-10*Scale,Night},{39*Scale,-10*Scale,Night},
            {39*Scale,-10*Scale,Night},{41*Scale,0,Glaze.Deep},{40*Scale,6*Scale,Night},
            {37*Scale,9*Scale,Tarnish},{36*Scale,12*Scale,Gleam},{33*Scale,13*Scale,Brass},{32*Scale,11*Scale,Tarnish},
            {31*Scale,9*Scale,Glaze.Deep},{0,9*Scale,Brine(.8)}});
        Luster(Id,Pin+Face.GetAxisZ()*(11.*Scale),29.*Scale,24);
        Spark(Id,F,Heart+V(36,-12,12)*Scale,7.*Scale,12.*Scale,3.*Scale,Amber);
        Spark(Id,F,Heart+V(27,-21,3)*Scale,3.*Scale,5.*Scale,2.*Scale,Nacre);
    }

    // The blank wall by the door carries one relief in each edition: a frozen
    // fountain, a sunrise, or waves in rows.
    void Relief(int Id,const FBay& F)
    {
        if(!Ornate)return;
        const FQuat Pose=F.Turn*Outward();
        Trim(Id,F,V(-1,-110,31),V(16,110,43),Snow);
        Trim(Id,F,V(-1,-96,43),V(12,96,52),Brass);
        if(Look==0)
        {
            constexpr double Spring[]={96,138,176,208},Arc[]={45,35,26,18},Fall[]={30,32,28,24};
            Reeds(Id,F,-11,11,52,238,1.,6.,11.,6);
            for(int K=0;K<4;++K)for(double S:{-1.,1.})
            {
                // Higher tiers stand further out, so none shares a plane.
                const double R=Arc[K],Y=S*(11.+R),End=S*(11.+2.*R),Proud=3.+K*2.;
                const Paint& Tone=K%2?Brass:Snow;
                Turned(Id,F.At(V(Proud-1.,Y,Spring[K])),Pose,0.,0.,R-4.,0.,Brine(.95-K*.08),Brine(.1+K*.1),12,0.,Pi);
                // Each jet is one round stream out of the middle one. It bends over in twelve
                // steps, falls in two more and thins on the way down to its drop.
                Skin(Id,16,3,false,[&](int J,int I)
                {
                    static constexpr double Across[]={4.5,2.7,-2.7,-4.5};
                    if(J==0)return F.At(V(1.,S*5.,Spring[K]-2.));
                    if(J==16)return F.At(V(Proud,End,Spring[K]-Fall[K]));
                    const double A=Pi*FMath::Max(0,13-J)/12.,Down=.5*FMath::Max(0,J-13),Reach=R+S*Across[I]*(1.-.5*Down);
                    return F.At(V(I%3?Proud+4.:-1.,Y+S*Reach*cos(A),Spring[K]+Reach*sin(A)-Fall[K]*Down));
                },[&](int,int I){return Dim(Tone,I%3?1.06:.72);});
                Drop(Id,F.At(V(Proud,End,Spring[K]-Fall[K]+1.)),6.,20.);
            }
            Crystal(Id,F.At(V(5,0,234)),Lift(1.),10.,40.);
        }
        else if(Look==1)
        {
            constexpr int Rays=9;
            constexpr double Reach[Rays]={108,118,144,186,214,186,144,118,108};
            auto Spot=[&](double A,double R,double Proud){return F.At(V(Proud,R*cos(A),52.+R*sin(A)));};
            for(int K=0;K<Rays;++K)
            {
                const double A0=Pi*K/Rays,A1=Pi*(K+1)/Rays,Mid=(A0+A1)*.5,Tall=Reach[K];
                const Paint Low=K%2?Snow:Brine(.1),High=K%2?Glaze.Blush:Brine(.95);
                Pane(Id,Spot(Mid,40.,8.),Spot(A0,40.,2.),Spot(A0,Tall,2.),Spot(Mid,Tall,12.),Low,High);
                Pane(Id,Spot(A1,40.,2.),Spot(Mid,40.,8.),Spot(Mid,Tall,12.),Spot(A1,Tall,2.),Low,High);
                Pane(Id,Spot(A0,Tall,2.),Spot(A0,Tall,-1.),Spot(Mid,Tall,-1.),Spot(Mid,Tall,12.),Brass,Brass);
                Pane(Id,Spot(Mid,Tall,12.),Spot(Mid,Tall,-1.),Spot(A1,Tall,-1.),Spot(A1,Tall,2.),Brass,Brass);
                if(K%2)Stud(Id,F,V(9.,Tall*.76*cos(Mid),52.+Tall*.76*sin(Mid)),10.,9.);
            }
            Turned(Id,F.At(V(0,0,52)),Pose,-1.,10.,44.,38.,Brass,Brass,12,0.,Pi);
            Turned(Id,F.At(V(0,0,52)),Pose,10.,15.,38.,0.,Amber,Amber,12,0.,Pi);
        }
        else
        {
            constexpr int Rows=7;
            constexpr double Curl=55.;
            for(int J=0;J<Rows;++J)
            {
                // Each row stands in front of the one above it.
                const double Z=52.+J*Curl*.5,Proud=2.+(Rows-1-J)*1.7;
                auto Wave=[&](double Y,double A0,double A1)
                {
                    const V Heart=F.At(V(Proud,Y,Z));
                    const int Steps=A1-A0>2.?12:6;
                    Turned(Id,Heart,Pose,-Proud-1.,0.,Curl,Curl,Snow,Snow,Steps,A0,A1);
                    Turned(Id,Heart,Pose,0.,0.,Curl,45.,Snow,Snow,Steps,A0,A1);
                    Turned(Id,Heart,Pose,0.,0.,45.,31.,Brine(.1+J*.06),Brine(.35+J*.08),Steps,A0,A1);
                    Turned(Id,Heart,Pose,0.,0.,31.,24.,Brass,Brass,Steps,A0,A1);
                    Turned(Id,Heart,Pose,0.,0.,24.,0.,Brine(.5+J*.07),Brine(1.),Steps,A0,A1);
                };
                if(J%2)
                {
                    Wave(0.,0.,Pi);
                    Wave(-110.,0.,Pi*.5);
                    Wave(110.,Pi*.5,Pi);
                }
                else for(double S:{-1.,1.})Wave(S*Curl,0.,Pi);
            }
        }
    }

    // An amber tube in a turned lamp housing. Light from the slot on
    // the jamb shows through its face and picks out two gold ribs.
    void Sconce(int Id,const FBay& F,V Centre)
    {
        const V Pin=F.At(Centre);
        Spin(Id,Pin,FQuat::Identity,16,{{0,-72,Tarnish},{6,-65,Brass},{7,-52,Gleam},{12,-50,Brass},
            {14,-46,Gleam},{13,-43,Tarnish},{11,-41,Brass},{11,-41,Dim(Amber,.68)},{12,-30,Amber},
            {12,28,Amber},{11,41,Dim(Amber,.7)},{11,41,Tarnish},{14,43,Gleam},{14,46,Brass},
            {12,49,Tarnish},{7,50,Brass},{6,60,Gleam},{0,70,Brass}});
        for(double S:{-1.,1.})
        {
            const V Rib=F.At(Centre+V(7,S*9.,0));
            Bar(Id,Rib-Lift(45.),Rib+Lift(45.),1.5,Brass,6);
            const V At=Centre+V(-12,0,S*45.);
            Spin(Id,F.At(At),F.Turn*Outward(),14,{{14,-1,Night},{16,3,Brass},{15,7,Tarnish},{12,14,Brass},{0,16,Gleam}});
        }
        Spark(Id,F,Centre+V(11.5,0,0),9.,18.,4.,Nacre);
    }

    // Two fins flank the door and carry the canopy. They are what a player sees
    // of the house from across the flats.
    void Pylons()
    {
        static constexpr double Shaft[3][2]={{548,548},{486,486},{520,604}};
        for(int K:{0,1})
        {
            const double S=K?1.:-1.,Tall=Shaft[Look][K];
            const int Id=Make(Part::Masonry,{},320);
            Pylon[K]=Id;
            Mass(Id,V(540,S*128,Buried),V(590,S*176,Tall));
            Mass(Id,V(540,S*134,Tall),V(580,S*170,Tall+34.));
            Mass(Id,V(540,S*141,Tall+34.),V(570,S*163,Tall+64.));
            if(!Ornate)continue;
            const FBay Face(V(590,S*152,0),0.),Slot(V(565,S*128,0),-S*Pi*.5);
            Trim(Id,Face,V(-56,-32,Buried),V(8,32,30),Night);
            Trim(Id,Face,V(-54,-30,30),V(6,30,35),Brass);
            Reeds(Id,Face,-16,16,34,Tall-9.,1.,5.,16.,FMath::RoundToInt32(Tall/36.));
            for(double E:{-1.,1.})Trim(Id,Face,V(-1,E*17.,34),V(9,E*21.,Tall-9.),Brass);
            Trim(Id,Face,V(-52,-27,Tall-9.),V(10,27,Tall+1.),Snow);
            Trim(Id,Face,V(-52,-21,Tall+27.),V(-7,21,Tall+35.),Brass);
            Sconce(Id,Face,V(12,0,161));
            Spark(Id,Face,V(6,0,Tall-44.),17,34,7,Amber);
            // A slot of lamplight on the side toward the door.
            Trim(Id,Slot,V(-1,-6,92),V(2.5,6,228),Amber);
            for(double Z:{86.,228.})Trim(Id,Slot,V(-1,-9,Z),V(4,9,Z+6.),Brass);
            Kit.Kindle(Id,Kit.At(Slot.At(V(14,0,170))),18.,0xffb25a);
            const V Peak(555,S*152,Tall+62.);
            if(Look==1)
            {
                Turned(Id,Peak,FQuat::Identity,0.,12.,8.,17.,Brass,Brass,10);
                Luster(Id,Peak+Lift(24),19.,12);
            }
            else
            {
                Crystal(Id,Peak,Lift(1.),12.,Look?70.:92.);
                for(double E:{-1.,1.})Crystal(Id,Peak+V(2,E*6.,-1),V(.1,E*.34,1),6.,42.);
                if(Look==2)Ring(Id,Peak+V(0,0,31),Outward(),24,30,3,Brass,18);
            }
        }
    }

    // Seventeen walls and posts on the ground, and the lintels between them.
    // Three doors and six open windows let a fight through.
    void Ground()
    {
        FrontL=Make(Part::Masonry,{});
        Mass(FrontL,V(510,-430,Buried),V(540,-115,Soffit));
        FrontR=Make(Part::Masonry,{});
        Pierced(FrontR,Brow,115,443,215,400,Buried,92,250,Soffit,30);
        // The corner wall is flat, inside a round drum. Two thin bodies fill out
        // the swelling where a shot would notice it.
        const FBay Facet(Bow.Bay.At(V(200,0,0)),Eighth);
        Corner=Make(Part::Masonry,{});
        Pierced(Corner,Facet,-82.8,82.8,-62,62,Buried,92,250,Soffit,30,false);
        Body(Corner,Facet,V(0,-46,Buried),V(14,46,92));
        Body(Corner,Facet,V(0,-46,250),V(14,46,Soffit));
        SideF=Make(Part::Masonry,{});
        Pierced(SideF,Lane,-423,-90,-400,-250,Buried,92,250,Soffit,30);
        SideM=Make(Part::Masonry,{});
        Mass(SideM,V(-280,530,Buried),V(90,560,Soffit));
        SideR=Make(Part::Masonry,{});
        Mass(SideR,V(-670,530,Buried),V(-280,560,Soffit));
        RearR=Make(Part::Masonry,{});
        Pierced(RearR,Sea,-560,-225,-500,-270,Buried,92,250,Soffit,30);
        RearM=Make(Part::Masonry,{});
        Pierced(RearM,Sea,-225,110,-150,40,Buried,92,250,Soffit,30);
        LeftB=Make(Part::Masonry,{});
        Pierced(LeftB,Quay,-700,-310,-600,-420,Buried,92,250,Soffit,30);
        Mass(LeftB,V(-700,-400,Buried),V(-670,-330,Soffit));
        LeftM=Make(Part::Masonry,{});
        Mass(LeftM,V(-310,-430,Buried),V(-165,-400,Soffit));
        LeftF=Make(Part::Masonry,{});
        Mass(LeftF,V(55,-430,Buried),V(510,-400,Soffit));
        PartL=Make(Part::Masonry,{});
        Mass(PartL,V(-310,-400,Buried),V(-280,100,Soffit));
        PartR=Make(Part::Masonry,{});
        Mass(PartR,V(-310,320,Buried),V(-280,530,Soffit));
        for(int K:{0,1})
        {
            const V Foot(125,K?345:-215,0);
            const FQuat Level=FQuat::Identity;
            const int Id=Make(Part::Masonry,{});
            Column[K]=Id;
            Body(Id,Plan,Foot+V(-23,-23,Buried),Foot+V(23,23,Soffit));
            // The plinth and both brass rings are rolled, and the capital opens like a trumpet.
            Spin(Id,Foot,Level,16,{{32,Buried,Night},{32,13,Night},{30.6,18,Dim(Night,1.5)},{28.4,19.6,Night},
                {28.4,19.6,Tarnish},{29.4,22,Brass},{27.2,24.8,Gleam},{21.6,26.4,Tarnish}});
            Reeds(Id,FLine(FBay(Foot,0.),22.),-Pi*22.,Pi*22.,20,254,0.,3.,11.5,2,true);
            Spin(Id,Foot,Level,16,{{21.6,249.4,Tarnish},{27.8,250.8,Brass},{29.4,254,Gleam},{27.6,257,Brass},{24.4,258.4,Tarnish}});
            Spin(Id,Foot,Level,16,{{24.8,257.4,Glaze.Mid},{26.6,270,Brine(.5)},{31.8,284,Brine(.72)},{42,297,Mixed(Glaze.Pale,Snow,.5)},{58,Soffit,Snow}});
        }

        const int Gate=Make(Part::Masonry,{FrontL,FrontR});
        Mass(Gate,V(510,-115,262),V(540,115,Soffit));
        const int SeaDoor=Make(Part::Masonry,{RearM,LeftB});
        Mass(SeaDoor,V(-700,-330,262),V(-670,-110,Soffit));
        const int PorchDoor=Make(Part::Masonry,{LeftM,LeftF});
        Mass(PorchDoor,V(-165,-430,262),V(55,-400,Soffit));
        const int Arch=Make(Part::Masonry,{PartL,PartR});
        Mass(Arch,V(-310,100,262),V(-280,320,Soffit));
        Pylons();
        if(!Ornate)return;

        const FBay Hall(V(-280,0,0),0.),Shop(V(-310,0,0),Pi);
        Portal(FrontL,FrontR,Gate,Brow,-115,115,Buried,262,30);
        Portal(RearM,LeftB,SeaDoor,Sea,110,330,Buried,262,30);
        Portal(LeftM,LeftF,PorchDoor,Quay,-165,55,Buried,262,30);
        Portal(PartL,PartR,Arch,Hall,100,320,Buried,262,30);

        Skirt(FrontL,Brow,-430,-184);
        Skirt(FrontR,Brow,184,446);
        Skirt(Corner,Bow,-82,82);
        Skirt(SideF,Lane,-426,-222);
        Skirt(SideR,Lane,560,709);
        Skirt(RearR,Sea,-560,-225);
        Skirt(RearM,Sea,-225,98);
        Skirt(LeftB,Sea,342,430);
        Skirt(LeftB,Quay,-709,-310);
        Skirt(LeftM,Quay,-310,-177);
        // It sits midway between the stair wall and the pylon.
        Relief(FrontL,FBay(V(540,-295,0),0.));
        // Fluting runs under each window on the sides that a player walks past.
        Reeds(FrontR,Brow,206,409,34,82,1.,4.,23.,2);
        Reeds(SideF,Lane,-409,-241,34,82,1.,4.,23.,2);
        Reeds(RearR,Sea,-509,-261,34,82,1.,4.,23.,2);
        Reeds(RearM,Sea,-159,49,34,82,1.,4.,23.,2);
        Reeds(LeftB,Quay,-609,-411,34,82,1.,4.,23.,2);

        // The drum around the corner window is pearl, below and above.
        Reeds(Corner,Bow,-82,82,31,84,0.,5.,23.4,2,true);
        Reeds(Corner,Bow,-82,82,258,286,0.,5.,23.4,1,true);
        Course(Corner,Bow,-82,82,84,93,-48.,9.,Snow);
        Course(Corner,Bow,-82,82,249,258,-48.,9.,Snow);
        for(double S:{-1.,1.})Course(Corner,Bow,S<0.?-82.:66.,S<0.?-66.:82.,93,249,-46.,4.,Snow);

        const FBay StreetIn(V(510,0,0),Pi),QuayIn(V(0,-400,0),Pi*.5),LaneIn(V(0,530,0),-Pi*.5),SeaIn(V(-670,0,0),0.);
        Dado(FrontL,StreetIn,126,400);
        Dado(FrontR,StreetIn,-430,-126);
        Dado(LeftF,QuayIn,-510,-66);
        Dado(LeftM,QuayIn,176,280);
        Dado(LeftB,QuayIn,310,670);
        Dado(SideM,LaneIn,-280,90);
        Dado(SideF,LaneIn,90,430);
        Dado(SideR,LaneIn,-670,-310);
        Dado(PartL,Hall,-400,89);
        Dado(PartR,Hall,331,530);
        Dado(PartL,Shop,-89,400);
        Dado(PartR,Shop,-530,-331);
        Dado(RearM,SeaIn,-99,225);
        Dado(RearR,SeaIn,225,530);

        // Each chest on this floor has a sign on the wall behind it: an open
        // shell in the hall, three spare saw blades in the workshop.
        Trim(PartL,Hall,V(-1,-191,132),V(12,-15,141),Brass);
        Scallop(PartL,Hall,V(0,-103,140),84,76,9,2);
        Spin(PartL,Hall.At(V(0,-103,141)),Hall.Turn*Outward(),12,{{12,-1,Tarnish},{12.4,4,Brass},{10.2,8.2,Gleam},{5,11,Brass},{0,11.6,Gleam}});
        for(int J=0;J<3;++J)
        {
            const double X=-554.+J*64.,Z=J==1?206.:182.;
            Puck(SideR,LaneIn.At(V(0,X,Z)),LaneIn.Turn*Outward(),J==1?34:24,-1,4,Brass,Shade,16);
            Bar(SideR,LaneIn.At(V(0,X,Z)),LaneIn.At(V(9,X,Z)),4,Night);
        }
    }

    // The middle of the street front rises between the pylons. It is solid, so
    // it is also the one place on the terrace with full cover from the street.
    void Crest()
    {
        const int Id=Make(Part::Masonry,{FrontDeck[0],FrontDeck[1],Pylon[0],Pylon[1]},240);
        const FBay Middle(V(526,0,0),0.),Within(V(512,0,0),Pi);
        if(Look==0)
        {
            // A ziggurat of salt around one great stone.
            Rampart(Id,Brow,DeckZ,28,{{-128,-98,426},{-98,-66,462},{-66,-34,498},{-34,34,538},{34,66,498},{66,98,462},{98,128,426}});
            for(const FBay* F:{&Brow,&Within})
            {
                // It sits in a rolled brass collar.
                Spin(Id,F->At(V(0,0,460)),F->Turn*Outward(),24,{{37,-1,Tarnish},{37,4.6,Brass},{33.6,8,Gleam},{29.6,6,Brass},{28.8,0,Tarnish}});
                Stud(Id,*F,V(1,0,460),30,17);
            }
        }
        else if(Look==1)
        {
            // An open scallop, with a face to the street and one to the terrace.
            Rampart(Id,Brow,DeckZ,28,{{-128,128,426}});
            Body(Id,Middle,V(-14,-106,426),V(14,106,478));
            Body(Id,Middle,V(-14,-82,478),V(14,82,512));
            Body(Id,Middle,V(-14,-46,512),V(14,46,540));
            for(double A:{0.,Pi})
            {
                const FBay F(Middle.Base,A);
                Scallop(Id,F,V(0,0,426),122,122,11,0);
                Turned(Id,F.At(V(0,0,426)),F.Turn*Outward(),0.,16.,27.,22.,Brass,Brass,12,0.,Pi);
                Turned(Id,F.At(V(0,0,426)),F.Turn*Outward(),16.,20.,22.,0.,Violet(.4),Violet(1.),12,0.,Pi);
            }
        }
        else
        {
            // Three fins of glass between shoulders of salt.
            Rampart(Id,Brow,DeckZ,28,{{-128,-96,426},{-96,-60,500},{-60,-28,440},{-28,28,584},{28,60,440},{60,96,500},{96,128,426}});
            Course(Id,Within,-95,95,398,405,-2,8,Brass);
            for(const FBay* F:{&Brow,&Within})
            {
                Reeds(Id,*F,-20,20,404,550,1.,5.,20.,7);
                Course(Id,*F,-21,21,549,555,-2,8,Brass);
                for(double S:{-78.,78.})
                {
                    Reeds(Id,*F,S-12.,S+12.,404,466,1.,5.,12.,3);
                    Course(Id,*F,S-13.,S+13.,465,471,-2,8,Brass);
                }
            }
            Crystal(Id,V(526,0,580),Lift(1.),13,66);
            for(double S:{-1.,1.})Crystal(Id,V(526,S*78.,496),Lift(1.),9,42);
        }
        Fascia(Id,Brow,-127,127,292,394);
        if(Ornate)Badge(Id,Brow,V(18,0,357),1.);
    }

    // A marquee in three thin leaves. It clears a walker's head by a wide
    // margin and will bear anyone who steps down from the crest.
    void Canopy()
    {
        const int Id=Make(Part::Roof,{Pylon[0],Pylon[1]});
        Body(Id,Plan,V(540,-128,272),V(592,128,302));
        // Three boxes follow the round front to within 8 cm.
        Body(Id,Plan,V(592,-194,272),V(676,194,302));
        Body(Id,Plan,V(676,-174,272),V(708,174,302));
        Body(Id,Plan,V(708,-140,272),V(730,140,302));
        if(!Ornate)return;
        // The wide lip turns under the awning to meet a smaller one.
        // Its two bends share their rings with the soffit and the roof.
        constexpr int Bend=9,Last=Bend*2+3;
        auto Edge=[](int I,double Out,double Z)
        {
            if(I==0 || I==Last)return V(592.,(I?1.:-1.)*(196.+Out),Z);
            const bool Right=I>Bend+1;
            const double A=Pi*.5*((I-(Right?Bend+2:1))/double(Bend)+(Right?0.:-1.));
            return V(650.+(80.+Out)*cos(A),(Right?120.:-120.)+(76.+Out)*sin(A),Z);
        };
        const FRim Strip[]={
            {-16,272,Dim(Brass,.68)},{-15,275,Brass},{-12,277,Gleam},{-7,278,Brass},{-4,280,Tarnish},
            {-3,282,Brine(.16)},{-1.2,287,Brine(.44)},{-2,291,Brine(.93)},{-2.5,292,Glaze.Pale},
            {0,293,Brass},{1.4,294.5,Gleam},{1.6,296,Brass},{1.2,299,Snow},{-1,301,Glaze.Sheen},{-4,302,Snow}
        };
        constexpr int Top=UE_ARRAY_COUNT(Strip)-1;
        auto Lip=[&](int J,int I){return Edge(I,Strip[J].Out,Strip[J].Up);};
        Skin(Id,Top,Last,false,Lip,[&](int J,int I)
        {
            return J>=5 && J<=8?Dim(Strip[J].Tone,.78+.36*Glint(Lip(J,I))):Strip[J].Tone;
        });
        for(int J=0;J<Top;++J)
            Pane(Id,Lip(J,Last),Lip(J,0),Lip(J+1,0),Lip(J+1,Last),Strip[J].Tone,Strip[J+1].Tone);
        for(int I=0;I<=Last;++I)
        {
            const int Next=(I+1)%(Last+1);
            Shard(Id,V(640,0,302),Lip(Top,I),Lip(Top,Next),Snow,Glaze.Sheen,Glaze.Sheen);
            Shard(Id,V(640,0,272),Lip(0,Next),Lip(0,I),Glaze.Deep,Brine(.5),Brine(.5));
        }
        Tint(Id,Plan,V(540,-127,274),V(593,127,300),Glaze.Sheen,Snow);
        static constexpr double Lamps[][2]={{632,-132},{632,-44},{632,44},{632,132},{692,-88},{692,0},{692,88}};
        for(const auto& P:Lamps)
        {
            const V Lamp(P[0],P[1],272);
            Spin(Id,Lamp,FQuat::Identity,16,{{0,-9,Nacre},{7,-8,Amber},{10,-6,Amber},{10.8,-4.2,Amber},
                {10.8,-4.2,Tarnish},{12.5,-5,Brass},{15,-4,Gleam},{17,-1,Brass},{17,1,Tarnish}});
        }
        for(double S:{-1.,1.})
        {
            Kit.Kindle(Id,Kit.At(V(655,S*80.,256)),20.,0xffc27a);
            Bar(Id,V(588,S*152.,456),V(690,S*122.,301),2.8,Brass);
            Bar(Id,V(588,S*152.,456),V(632,S*172.,301),2.8,Brass);
        }
    }

    // Six slabs make one level floor in the open air. Each bears on at least
    // three walls, so it takes work to bring one down.
    void Terrace()
    {
        RearDeck[0]=Make(Part::Floor,{LeftB,RearM,PartL});
        Slab(RearDeck[0],-700,-295,-430,65,DeckZ);
        RearDeck[1]=Make(Part::Floor,{RearR,SideR,PartR});
        Slab(RearDeck[1],-700,-295,65,560,DeckZ);
        MidDeck[0]=Make(Part::Floor,{PartL,LeftM,LeftF,Column[0]});
        Slab(MidDeck[0],-295,125,-430,65,DeckZ);
        MidDeck[1]=Make(Part::Floor,{PartR,SideM,Column[1]});
        Slab(MidDeck[1],-295,125,65,560,DeckZ);
        FrontDeck[0]=Make(Part::Floor,{FrontL,LeftF,Column[0]});
        Slab(FrontDeck[0],125,540,-430,-60,DeckZ);
        const FBay Facet(Bow.Bay.At(V(200,0,0)),Eighth);
        const int Bright=Make(Part::Floor,{FrontR,SideF,Corner,Column[1]});
        FrontDeck[1]=Bright;
        Slab(Bright,125,540,-60,443,DeckZ);
        Slab(Bright,125,423,443,560,DeckZ);
        Body(Bright,Facet,V(-82.7,-82.8,Soffit),V(0,82.8,DeckZ));
        if(Ornate)
        {
            const V Inner(423,443,0),East(540,443,0),South(423,560,0),Top=Lift(DeckZ),Under=Lift(Soffit);
            Shard(Bright,Inner+Top,East+Top,South+Top,Water(Inner),Water(East),Water(South));
            Shard(Bright,Inner+Under,South+Under,East+Under,Glaze.Sheen,Glaze.Sheen,Glaze.Sheen);
            // The foot of the oculus lights the hall just inside the door.
            const FQuat Level=FQuat::Identity;
            const V Well(320,60,Soffit);
            Spin(Bright,Well,Level,32,{{0,-24,Nacre},{14,-23,Brine(1.)},{26,-20,Brine(.84)},{38,-12,Brine(.56)},
                {38,-12,Tarnish},{40,-14,Gleam},{43,-12,Brass},{44,-7,Tarnish},{44,-7,Brine(.9)},
                {53,-10,Brine(.64)},{64,-11,Brine(.84)},{74,-6,Brine(.34)},
                {74,-6,Tarnish},{77,-11,Gleam},{82,-12,Brass},{86,-9,Tarnish},{87,1,Night}});
            Kit.Kindle(Bright,Kit.At(Well-Lift(30.)),24.,0x8fdcff);
            Turned(Bright,V(320,60,DeckZ+.6),Level,0.,0.,100.,93.,Brass,Brass,24);
            // A mariner's rose on the deck. Its four long points stop just
            // short of the slab edges. The shorter rays echo it in the hall.
            for(int K=0;K<16;++K)
            {
                const double A=K*Pi/8.;
                const V D=Compass(A),Left=Compass(A-.09),Right=Compass(A+.09);
                const V Origin(320,60,DeckZ+1.1);
                const V Start=Origin+D*88.,End=Origin+D*(K%4==0?117.:K%2?103.:110.);
                Shard(Bright,Start,Origin+Left*97.,End,Night,Glaze.Deep,Glaze.Mid);
                Shard(Bright,Start,End,Origin+Right*97.,Tarnish,Gleam,Brass);
                const V Hook=Well+D*60.-Lift(10.);
                Bar(Bright,Well+D*39.-Lift(10.),Hook,1.4,Brass,6);
                Bar(Bright,Hook,Well+D*79.-Lift(8.),1.4,Brass,6);
                if(K%2==0)Bead(Bright,Hook,4.,K%4?Nacre:Amber,8);
            }
            // Beams between the columns and the walls.
            Trim(FrontDeck[0],Plan,V(125,-226,Soffit-14.),V(510,-204,Soffit+1.),Dusk);
            Trim(MidDeck[0],Plan,V(-280,-226,Soffit-14.),V(125,-204,Soffit+1.),Dusk);
            Trim(Bright,Plan,V(125,334,Soffit-14.),V(510,356,Soffit+1.),Dusk);
            Trim(MidDeck[1],Plan,V(-280,334,Soffit-14.),V(125,356,Soffit+1.),Dusk);
            Trim(RearDeck[0],Plan,V(-670,-121,Soffit-14.),V(-310,-99,Soffit+1.),Dusk);
            Trim(RearDeck[1],Plan,V(-670,289,Soffit-14.),V(-310,311,Soffit+1.),Dusk);
        }

        // White salt steps up to every corner, over the blue band.
        const int CoveL=Make(Part::Masonry,{FrontDeck[0]},180);
        Rampart(CoveL,Brow,DeckZ,28,{{-430,-384,486},{-384,-338,466},{-338,-292,446},{-292,-128,426}});
        Fascia(CoveL,Brow,-430,-177,292,394);
        Quoin(CoveL,V(540,-430,0),1.,-1.,282,400);
        Finial(CoveL,V(526,-407,486));
        const int CoveR=Make(Part::Masonry,{Bright},180);
        Rampart(CoveR,Brow,DeckZ,28,{{128,351,426},{351,397,446},{397,443,466}});
        Fascia(CoveR,Brow,177,448,292,394);
        const int Drum=Make(Part::Masonry,{Bright},200);
        Body(Drum,Facet,V(-28,-82.8,DeckZ),V(0,82.8,486));
        Body(Drum,Facet,V(0,-46,DeckZ),V(14,46,486));
        Fascia(Drum,Bow,-83,83,292,394,5.4);
        Course(Drum,Bow,-83,83,DeckZ-1.,400,-37.,0.,Mixed(Glaze.Blush,Snow,.7));
        Course(Drum,Bow,-82,82,399,484,-35.,-1.,Shade);
        for(int J=0;J<2;++J)
        {
            // Two courses of curved blocks, with staggered joints.
            const double Z=399.+J*43.5;
            const int Count=J?3:4;
            for(int K=0;K<Count;++K)
            {
                const double A=-83.+166.*K/Count,B=-83.+166.*(K+1)/Count;
                Course(Drum,Bow,A+.7,B-.7,Z,Z+43.5,-39.,3.,Mixed(Snow,(J+K)%2?Glaze.Blush:Glaze.Sheen,.7));
            }
        }
        Cluster(Drum,Bow.Bay.At(V(200,0,483)),Look==1?78:64,.4);
        const int CoveLane=Make(Part::Masonry,{Bright},180);
        Rampart(CoveLane,Lane,DeckZ,28,{{-423,-377,466},{-377,-331,446},{-331,-220,426},{-220,-196,446}});
        Fascia(CoveLane,Lane,-428,-222,292,394);
        // A finial stands to each side of a stair head.
        Finial(CoveLane,V(208,546,446));
        // Shallow glass on this side, since the street stair runs beside it.
        const int CoveQuay=Make(Part::Masonry,{FrontDeck[0],MidDeck[0]},180);
        Rampart(CoveQuay,Quay,DeckZ,28,{{60,84,446},{84,374,426},{374,420,446},{420,466,466},{466,512,486}});
        Fascia(CoveQuay,Quay,88,536,292,394,1.,4.);
        Finial(CoveQuay,V(72,-416,446));
        const int CoveRear=Make(Part::Masonry,{RearDeck[0],MidDeck[0]},180);
        Rampart(CoveRear,Quay,DeckZ,28,{{-700,-654,486},{-654,-608,466},{-608,-562,446},{-562,-194,426},{-194,-170,446}});
        Rampart(CoveRear,Sea,DeckZ,28,{{355,402,466}});
        Fascia(CoveRear,Quay,-700,-192,292,394);
        Fascia(CoveRear,Sea,374,430,292,394);
        Quoin(CoveRear,V(-700,-430,0),-1.,-1.,282,400);
        Finial(CoveRear,V(-677,-416,486));
        Finial(CoveRear,V(-182,-416,446));
        Crest();
        Canopy();
    }

    // Half an octagon out over the sea door, with its glass drawn as a curve.
    // The rail goes on beside it as far as the salon.
    void SeaBalcony()
    {
        const V Heart(-700,-220,0);
        const FBay Out(Heart,Pi);
        Balcony=Make(Part::Floor,{RearDeck[0]});
        Body(Balcony,Out,V(0,-55.9,Soffit),V(135,55.9,DeckZ));
        Body(Balcony,Out,V(0,-135,Soffit),V(56,135,DeckZ));
        const int Bend=Make(Part::Glass,{Balcony},130);
        for(int J=-1;J<=1;++J)
        {
            const FBay F(Heart,Pi+J*Eighth);
            if(J)Body(Balcony,F,V(0,-55.9,Soffit),V(135,55.9,DeckZ));
            Body(Bend,F,V(121,-55.9,DeckZ),V(135,55.9,426));
        }
        for(double S:{-1.,1.})Body(Bend,Out,V(0,S*121.,DeckZ),V(56,S*135.,426));
        const int Rail=Make(Part::Glass,{RearDeck[0]},120);
        Body(Rail,Sea,V(-26,-90,DeckZ),V(-4,84,426));
        const int Scope=Make(Part::Prop,{Balcony});
        Body(Scope,Plan,V(-789,-193,DeckZ),V(-763,-167,440));
        if(!Ornate)return;

        const FQuat Level=FQuat::Identity;
        const double From=Pi*.5,To=Pi*1.5;
        Turned(Balcony,Heart+Lift(DeckZ),Level,0.,0.,143.,104.,Glaze.Sheen,Snow,16,From,To);
        Turned(Balcony,Heart+Lift(DeckZ),Level,0.,0.,104.,97.,Brass,Brass,16,From,To);
        Turned(Balcony,Heart+Lift(DeckZ),Level,0.,0.,97.,0.,Brine(.6),Glaze.Sheen,16,From,To);
        Turned(Balcony,Heart+Lift(Soffit),Level,0.,0.,0.,143.,Snow,Glaze.Sheen,16,From,To);
        Fascia(Balcony,FLine(Out,140.),-219,219,292,332);
        // A lining, since the glass hangs lower than the slab and shows its back.
        Course(Balcony,FLine(Out,140.),-219,219,284,Soffit+1.,-5.,-1.,Snow);
        for(double S:{-1.,1.})Bar(Balcony,Heart+V(-1,S*121.,226),Heart+V(-92,S*82.,Soffit+1.),5,Brass,8);
        Pendant(Balcony,Heart+V(-74,0,Soffit),4,14);
        Balustrade(Bend,FLine(Out,129.),-201,201,DeckZ,6);
        Balustrade(Rail,FBay(V(-685,0,0),Pi),-90,84,DeckZ,2);
        Fascia(Rail,Sea,-92,66,292,332);

        // A brass telescope on three legs, trained on the horizon.
        const V Pivot(-776,-180,432);
        for(int J=0;J<3;++J)Bar(Scope,Pivot-Lift(10.),V(-776,-180,DeckZ)+Compass(J*2.*Pi/3.)*24.,2.4,Plank);
        Bead(Scope,Pivot-Lift(6.),7,Brass,8);
        const V Aim=V(-1.,.12,.16).GetSafeNormal();
        Bar(Scope,Pivot-Aim*30.,Pivot+Aim*14.,5.5,Glaze.Mid,10);
        Bar(Scope,Pivot+Aim*14.,Pivot+Aim*48.,7.5,Brass,10);
        Bar(Scope,Pivot-Aim*38.,Pivot-Aim*30.,4,Brass,8);
    }

    // The deco stair. Two flights at 31 degrees and a broad half landing, all
    // under the open sky, with a porch beneath the upper end.
    void StreetStair()
    {
        const FBay Outer(V(0,-694,0),-Pi*.5),Inner(V(0,-406,0),Pi*.5);
        Kit.Stairs(V(800,-550,0),Pi,270,165,240,Snow,Glaze.Mid);
        const int Halfway=Make(Part::Masonry,{},320);
        Body(Halfway,Plan,V(330,-670,Buried),V(530,-430,165));
        Tint(Halfway,Plan,V(330,-670,Buried),V(530,-430,165),Glaze.Blush,Snow,false);
        Ripples(Halfway,330,530,-670,-430,165);
        const int Wedge=Make(Part::Masonry,{});
        Mass(Wedge,V(120,-670,Buried),V(144,-430,264));
        const int Upper=Kit.Stairs(V(330,-550,165),Pi,270,165,240,Snow,Glaze.Mid);
        Kit.RestOn(Upper,Halfway);
        Kit.RestOn(Upper,Wedge);

        // The walls beside it stand on the ground and close the space below.
        const int Low=Make(Part::Masonry,{}),Middle=Make(Part::Masonry,{}),High=Make(Part::Masonry,{}),Near=Make(Part::Masonry,{});
        for(int K=0;K<3;++K)
        {
            const double Top=109.5+55.*K;
            Cheek(Low,Outer,800.-90.*K,710.-90.*K,Buried,Top);
            Cheek(Near,Inner,-800.+90.*K,K<2?-710.+90.*K:-540.,Buried,Top);
        }
        Cheek(Middle,Outer,530,330,Buried,255);
        Cheek(Middle,Outer,330,240,Buried,274.5);
        Cheek(High,Outer,240,150,Buried,329.5);
        Cheek(High,Outer,150,60,Buried,384.5);
        Newel(Low,V(812,-690,0),126);
        Newel(Near,V(812,-410,0),126);

        const int Porch=Make(Part::Masonry,{});
        Stone(Porch,Outer,V(-24,-190,Buried),V(0,-170,262));
        Cheek(Porch,Outer,-190,60,262,426);
        const int Landing=Make(Part::Floor,{Porch,Wedge,LeftM,LeftF});
        Slab(Landing,-190,60,-670,-430,DeckZ);
        const int Rail=Make(Part::Glass,{Landing},120);
        Body(Rail,Plan,V(-190,-670,DeckZ),V(-170,-430,426));
        if(!Ornate)return;
        Balustrade(Rail,FBay(V(-180,0,0),Pi),431,669,DeckZ,3);
        Course(Landing,FBay(V(-190,0,0),Pi),430,694,Soffit-6.,DeckZ-1.,-2.,6.,Brass);
        Skirt(Low,Outer,530,788);
        Skirt(Middle,Outer,240,530);
        Skirt(High,Outer,60,240);
        Skirt(Near,Inner,-788,-540);
        Trim(Porch,Outer,V(-27,-193,Buried),V(5,-167,27),Night);
        // A brass bead marks the edge of the half landing from below.
        Trim(Halfway,Plan,V(526,-669,161),V(531,-431,165.6),Brass);
        Pendant(Landing,V(-60,-550,Soffit),5,15);
    }

    // The way up from the lane faces the other way, so the terrace always has
    // two approaches that one player cannot watch at once.
    void LaneStair()
    {
        const FBay Outer(V(0,810,0),Pi*.5),End(V(220,0,0),0.);
        Kit.Stairs(V(-550,673,0),0.,540,DeckZ,226,Snow,Glaze.Mid);
        const int Low=Make(Part::Masonry,{}),High=Make(Part::Masonry,{});
        for(int K=0;K<6;++K)Cheek(K<3?Low:High,Outer,550.-90.*K,460.-90.*K,Buried,109.5+55.*K);
        Newel(Low,V(-562,798,0),126);
        const int Face=Make(Part::Masonry,{}),Tail=Make(Part::Masonry,{});
        Cheek(Face,Outer,10,-220,Buried,426);
        Cheek(Tail,End,560,786,Buried,426);
        const int Landing=Make(Part::Floor,{Face,Tail,SideM,SideF});
        Slab(Landing,-10,196,560,786,DeckZ);
        if(!Ornate)return;
        Skirt(Low,Outer,280,538);
        Skirt(High,Outer,10,280);
        Skirt(Face,Outer,-220,10);
        Skirt(Tail,End,560,810);
        // Five organ pipes of glass on the end that looks down the street.
        static constexpr double Pipe[]={146,206,266,206,146};
        for(int J=0;J<5;++J)
        {
            const double A=578.+J*39.;
            Reeds(Tail,End,A,A+34.,36,Pipe[J],1.,6.,17.,FMath::RoundToInt32(Pipe[J]/40.));
            Trim(Tail,End,V(-1,A-2.,Pipe[J]),V(10,A+36.,Pipe[J]+6.),Brass);
        }
    }

    // The only room upstairs. Its door opens on the sea terrace, and two broad
    // openings look over the water and the lane.
    void Salon()
    {
        const int Rear=RearDeck[1],Mid=MidDeck[1];
        const FBay Porch(V(0,90,0),-Pi*.5),Within(V(-674,0,0),0.);
        const int DoorL=Make(Part::Masonry,{Rear});
        Mass(DoorL,V(-700,90,DeckZ),V(-580,116,LoftSoffit));
        const int DoorR=Make(Part::Masonry,{Rear,Mid});
        Mass(DoorR,V(-370,90,DeckZ),V(-250,116,LoftSoffit));
        const int View=Make(Part::Masonry,{Rear});
        Pierced(View,Sea,-534,-116,-460,-190,DeckZ,425,580,LoftSoffit,26);
        const int Side=Make(Part::Masonry,{Rear});
        Pierced(Side,Lane,250,700,380,600,DeckZ,425,580,LoftSoffit,26);
        const int Fore=Make(Part::Masonry,{Mid});
        Mass(Fore,V(-276,116,DeckZ),V(-250,534,LoftSoffit));
        const int Head=Make(Part::Masonry,{DoorL,DoorR});
        Mass(Head,V(-580,90,590),V(-370,116,LoftSoffit));
        BelvL=Make(Part::Floor,{DoorL,DoorR,View,Fore});
        Slab(BelvL,-700,-250,90,325,LookZ);
        BelvR=Make(Part::Floor,{View,Side,Fore});
        Slab(BelvR,-700,-250,325,560,LookZ);

        // Keep the floor by the door and below the belvedere's chest clear.
        const int Sofa=Make(Part::Prop,{Rear});
        Body(Sofa,Plan,V(-400,466,DeckZ),V(-286,528,374));
        Body(Sofa,Plan,V(-400,512,374),V(-286,528,412));
        const int Table=Make(Part::Prop,{Rear});
        Body(Table,Plan,V(-354,336,DeckZ),V(-306,384,376));
        if(!Ornate)return;

        Portal(DoorL,DoorR,Head,Porch,-580,-370,DeckZ,590,26);
        Fascia(View,Sea,-560,-92,292,394);
        Quoin(View,V(-700,560,0),-1.,1.,282,400);
        Fascia(Side,Lane,250,696,292,394,1.,4.);
        // Two lanterns of quartz mark the door.
        for(double X:{-634.,-312.})
        {
            const int Id=X<-500.?DoorL:DoorR;
            Trim(Id,Porch,V(-1,X-11.,470),V(16,X+11.,478),Brass);
            Crystal(Id,Porch.At(V(8,X,477)),Lift(1.),7,46);
        }
        const FBay DoorIn(V(0,116,0),Pi*.5),SideIn(V(0,534,0),-Pi*.5),ForeIn(V(-276,0,0),Pi);
        Dado(DoorL,DoorIn,591,674,DeckZ);
        Dado(DoorR,DoorIn,276,359,DeckZ);
        Dado(View,Within,116,534,DeckZ);
        Dado(Side,SideIn,-674,-276,DeckZ);
        Dado(Fore,ForeIn,-534,-116,DeckZ);
        // Silk at the sea window, on one brass pole.
        Bar(View,Within.At(V(10,150,602)),Within.At(V(10,500,602)),2.6,Brass);
        for(double Y:{154.,496.})Trim(View,Within,V(-1,Y-3.,598),V(12,Y+3.,606),Brass);
        Curtain(View,Within,158,214,600,196,Glaze.Sheen);
        Curtain(View,Within,436,492,600,196,Glaze.Sheen);
        // Three cut stones in a brass frame, on the wall across from the sea.
        Trim(Fore,ForeIn,V(-1,-330,440),V(6,-190,560),Brass);
        Trim(Fore,ForeIn,V(5,-324,446),V(8,-196,554),Night);
        for(int J=0;J<3;++J)Stud(Fore,ForeIn,V(8,-300.+J*40.,500),J==1?22:16,15);

        for(int J=0;J<4;++J)
        {
            const double Y0=116.+J*104.5;
            Trim(J<2?BelvL:BelvR,Plan,V(-674,Y0+44.,LoftSoffit-12.),V(-276,Y0+60.,LoftSoffit+1.),Dusk);
        }
        Pendant(BelvR,V(-470,400,LoftSoffit),8,17);

        // A rolled-arm sofa and a round table set for tea.
        const FBay Seat(V(-343,528,DeckZ),-Pi*.5);
        Trim(Sofa,Seat,V(4,-57,-1),V(60,57,16),Night);
        for(double S:{-1.,1.})
        {
            Cushion(Sofa,Seat,V(6,S*1.5,15),V(62,S*45.5,43),Coral);
            Cushion(Sofa,Seat,V(3,S*1.5,40),V(20,S*45.5,85),Coral);
            // An arm is a panel under a roll, with a brass button in the end of it.
            Trim(Sofa,Seat,V(0,S*46.,16),V(59,S*56.,47),Glaze.Mid);
            Bolster(Sofa,Seat.At(V(1,S*51.5,46.6)),Seat.At(V(62,S*51.5,46.6)),7.4,Glaze.Mid);
            Spin(Sofa,Seat.At(V(60.4,S*51.5,46.6)),Seat.Turn*Outward(),8,{{3.4,0,Tarnish},{3.,1.8,Gleam},{0,2.6,Brass}});
        }
        Trim(Sofa,Seat,V(-1,-57,16),V(4,57,82),Glaze.Mid);
        const V Tea(-330,360,DeckZ);
        const FQuat Level=FQuat::Identity;
        // A brass foot sweeps up around a stem of salt, which opens again under the top. That has a
        // rolled brass rim, and a ring of blue glass is let into it.
        Spin(Table,Tea,Level,20,{{22,-1,Tarnish},{22.4,1.2,Brass},{20.8,3.4,Gleam},{15.4,5,Brass},{10.2,7.6,Brass},{7.6,11.6,Dim(Brass,.86)},{6.4,16,Tarnish}});
        Spin(Table,Tea,Level,14,{{6,14,Dim(Snow,.7)},{6.9,17.4,Dim(Snow,.9)},{7.3,22.6,Snow},{6.5,28.4,Snow},{6,32.4,Dim(Snow,.95)},{7.2,36,Dim(Snow,.9)},
            {11.4,38.8,Dim(Snow,.84)},{18,40.4,Dim(Snow,.74)}});
        Spin(Table,Tea,Level,24,{{17,40.2,Dim(Snow,.7)},{30.6,40.2,Dim(Snow,.84)},
            {30.6,40.2,Tarnish},{33,40.3,Dim(Brass,.86)},{34.2,41.9,Brass},{34,44,Gleam},{32.6,45.3,Gleam},{30.8,45,Brass},
            {30.8,45,Dim(Snow,.92)},{25.8,45,Snow},
            {25.8,45,Brine(.3)},{23.2,45,Brine(.5)},
            {23.2,45,Snow},{0,45,Snow}});
        // The pot is blue glass. Its lid, its spout and its handle are brass.
        const V Pot=Tea+V(-6,4,45);
        Spin(Table,Pot,Level,16,{{6.2,0,Brine(.28)},{8.2,1.8,Brine(.42)},{9.7,5.2,Brine(.56)},{10,8.8,Brine(.72)},{8.9,11.6,Brine(.86)},{6.6,13.2,Brine(.95)}});
        Spin(Table,Pot,Level,12,{{6.4,12.9,Tarnish},{7,13.6,Brass},{6,14.9,Gleam},{3.2,16.2,Brass},{1.3,16.8,Tarnish},{2.1,18,Brass},{1.4,19.2,Gleam},{0,19.5,Gleam}});
        const V Nose[]={V(7.4,5,2.7),V(11.2,6,2.3),V(14,8.2,1.8),V(15.7,11.6,1.45),V(17.2,14,1.35),V(18.2,14.9,1.6),V(18.35,15.05,1.),V(18.4,15.1,0)};
        Sweep(Table,Pot,V(0,-1,0),Nose,8,[](int J,int){return J>5?Dim(Brass,.34):J==5?Gleam:J==0?Tarnish:Brass;});
        const V Ear[]={V(8.6,11,.9),V(10.8,12.7,1.),V(13.4,13,1.1),V(15.4,11.7,1.15),V(16.3,9.4,1.15),V(15.9,6.9,1.15),V(14.2,4.9,1.1),V(11.7,4.1,1.),V(8.4,4.6,.9)};
        Sweep(Table,Pot,V(0,1,0),Ear,6,[](int J,int){return J==0 || J==8?Tarnish:Brass;});
        // Two bowls stand on saucers, and both are full.
        const Paint Brew(0xb5712c,.14f,.05f);
        for(double S:{-1.,1.})
        {
            const V Bowl=Tea+V(12,S*14.,45);
            Spin(Table,Bowl,Level,16,{{3.6,0,Dim(Snow,.66)},{7.2,.9,Dim(Snow,.84)},{8,1.7,Snow},{7.3,1.9,Snow},{2.2,.95,Dim(Snow,.8)}});
            Spin(Table,Bowl,Level,14,{{2.4,.9,Dim(Snow,.7)},{2.7,1.7,Dim(Snow,.8)},{4.3,3,Dim(Snow,.94)},{5.3,5.2,Snow},{5.6,7.2,Snow},{5.2,7.5,Snow},{4.9,6.2,Dim(Snow,.76)},
                {4.9,6.2,Dim(Brew,.7)},{0,6.2,Brew}});
        }
    }

    // A slender orbit around the tallest roof crystal. The band widens
    // into a golden crescent on the sea side. Its ends die away to points.
    void Crescent(int Id,V Perch)
    {
        const FBay Frame(Perch+Lift(810.),.54);
        Skin(Id,32,10,true,[&](int J,int I)
        {
            const double T=J/32.,A=Pi*(.34+1.25*T),B=I*Pi/5.,U=sin(Pi*T);
            const double R=98.+13.*U*sin(B);
            return Frame.At(V(7.*U*cos(B),R*cos(A),R*sin(A)));
        },[](int J,int I)
        {
            if(J==0 || J==32 || I==3)return Gleam;
            return I>=6 && I<=9?Tarnish:Brass;
        });
        Spark(Id,Frame,V(0,48,86),11,23,9,Amber);
        Spark(Id,Frame,V(0,-96,17),15,30,12,Nacre);
    }
    // A last flight in the open to the top of the house. Below it stands a
    // solid pier, with quartz on show toward the terrace.
    void Belvedere()
    {
        const int Rise0=MidDeck[0],Rise1=MidDeck[1];
        const FBay Fore(V(-34,0,0),0.),Aft(V(-272,0,0),Pi),Door(V(0,90,0),-Pi*.5),Well(V(-250,0,0),0.);
        const int Pier=Make(Part::Masonry,{Rise1},320);
        Body(Pier,Plan,V(-250,340,DeckZ),V(-34,560,LookZ));
        Tint(Pier,Plan,V(-250,340,DeckZ),V(-34,560,LookZ),Glaze.Blush,Snow,false);
        Ripples(Pier,-250,-34,340,560,LookZ);
        Mass(Pier,V(-34,532,DeckZ),V(-10,560,446));
        const int Flight=Kit.Stairs(V(-153,-200,DeckZ),Pi*.5,540,LookZ-DeckZ,194,Snow,Glaze.Mid);
        Kit.RestOn(Flight,Rise0);
        Kit.RestOn(Flight,Pier);
        const int Low=Make(Part::Masonry,{Rise0}),High=Make(Part::Masonry,{Rise1}),Back=Make(Part::Masonry,{Rise0});
        for(int K=0;K<6;++K)Cheek(K<3?Low:High,Fore,-200.+90.*K,-110.+90.*K,DeckZ,439.5+55.*K,22);
        Cheek(Back,Aft,200,110,DeckZ,439.5,22);
        Cheek(Back,Aft,110,20,DeckZ,494.5,22);
        Cheek(Back,Aft,20,-90,DeckZ,590,22);

        const int Head=Make(Part::Masonry,{Pier},180);
        Rampart(Head,Fore,LookZ,22,{{340,364,776},{364,514,756},{514,560,776}});
        Rampart(Head,Lane,LookZ,26,{{56,250,756}});
        const int Left=Make(Part::Masonry,{BelvL},180);
        Rampart(Left,Door,LookZ,26,{{-674,-628,776},{-628,-322,756},{-322,-276,776}});
        // The gap between this wall and the next is the way in from the stair.
        const int Inner=Make(Part::Masonry,{BelvL},180);
        Rampart(Inner,Well,LookZ,26,{{90,136,776},{136,326,756},{326,350,776}});
        const int Right=Make(Part::Masonry,{BelvR},180);
        Rampart(Right,Lane,LookZ,26,{{250,296,776},{296,628,756},{628,674,776}});
        const int Rail=Make(Part::Glass,{BelvL,BelvR},130);
        Body(Rail,Sea,V(-26,-560,LookZ),V(-4,-90,756));

        // Nobody can walk through the crown. Shots pass between its outer points,
        // so the body above the plinth is only as thick as the middle stone.
        static constexpr double Core[3][2]={{36,900},{32,850},{22,860}};
        const V Perch(-590,440,0);
        const int Crown=Make(Part::Masonry,{BelvR},220);
        Eight(Crown,Perch,46,LookZ,712);
        Body(Crown,Plan,Perch+V(-Core[Look][0],-Core[Look][0],712),Perch+V(Core[Look][0],Core[Look][0],Core[Look][1]));
        const int Lookout=Make(Part::Prop,{BelvL});
        Body(Lookout,Plan,V(-640,140,LookZ),V(-595,300,704));
        if(!Ornate)return;
        Pew(Lookout,FBay(V(-595,220,LookZ),Pi),80);

        // The second blue band goes round the head of the house.
        Fascia(Head,Fore,340,560,626,718);
        Fascia(Head,Lane,34,250,626,718);
        Fascia(Left,Door,-700,-250,626,718);
        Fascia(Inner,Well,90,350,626,718,1.,4.);
        Fascia(Right,Lane,250,700,626,718);
        Fascia(Rail,Sea,-560,-90,626,666);
        Quoin(Head,V(-34,560,0),1.,1.,616,724);
        Quoin(Left,V(-700,90,0),-1.,-1.,616,724);
        Quoin(Inner,V(-250,90,0),1.,-1.,616,724);
        Quoin(Right,V(-700,560,0),-1.,1.,616,724);
        // Two finials flank the head of the stair, one stands at each corner.
        Finial(Head,V(-45,352,776));
        Finial(Head,V(-45,537,776));
        Finial(Left,V(-651,103,776));
        Finial(Inner,V(-263,113,776));
        Finial(Inner,V(-263,338,776));
        Finial(Right,V(-651,547,776));
        Balustrade(Rail,FBay(V(-685,0,0),Pi),-560,-90,LookZ,5);

        // Quartz on two shelves, half sunk into the pier.
        const FBay Case(V(-34,450,0),0.);
        Trim(Pier,Case,V(-1,-78,372),V(8,78,584),Brass);
        Trim(Pier,Case,V(6,-70,380),V(10,70,576),Glaze.Deep);
        for(double Z:{380.,474.})Trim(Pier,Case,V(-1,-72,Z),V(26,72,Z+7.),Snow);
        for(int J=0;J<3;++J)
        {
            const double Y=-44.+J*44.;
            Cluster(Pier,Case.At(V(13,Y,387)),J==1?70:44,J*1.3);
            if(J!=1)Cluster(Pier,Case.At(V(13,Y,481)),58,2.+J);
            else Luster(Pier,Case.At(V(16,Y,500)),20,12);
        }
        Kit.Kindle(Pier,Kit.At(Case.At(V(40,0,470))),18.,0x9a62ff);
        Trim(Pier,Fore,V(-1,340,DeckZ-1.),V(4,532,DeckZ+18.),Night);
        Finial(Pier,V(-22,546,446));
        // The lower band runs on past the salon, beside the lane stair.
        Fascia(Pier,Lane,12,250,292,394,1.,4.);

        // The crown on the roof is the mark of each plot from the air.
        const FQuat Level=FQuat::Identity;
        Turned(Crown,Perch,Level,LookZ-1.,676,56,56,Night,Night,16);
        Turned(Crown,Perch,Level,676,676,56,46,Brass,Brass,16);
        Reeds(Crown,FLine(FBay(Perch,0.),46.),-Pi*46.,Pi*46.,676,702,0.,4.,24.,1);
        Puck(Crown,Perch,Level,52,702,712,Brass,Snow,16);
        Turned(Crown,Perch,Level,LookZ+.6,LookZ+.6,86,79,Brass,Brass,24);
        if(Look==0)
        {
            Cluster(Crown,Perch+Lift(708),236,.9,.7);
            Crescent(Crown,Perch);
        }
        else if(Look==1)
        {
            Cluster(Crown,Perch+Lift(708),168,.2);
            Ring(Crown,Perch+Lift(806),FQuat(V::UpVector,.6)*Outward(),86,97,6,Brass,28);
            for(int J=0;J<8;++J)
            {
                const double A=J*Eighth;
                const FBay Bezel(Perch+Lift(806),.6);
                const V Seat(0,91.*cos(A),91.*sin(A));
                if(J%2)Luster(Crown,Bezel.At(Seat),10,12);
                else Spark(Crown,Bezel,Seat,17,26,14,Amber);
            }
        }
        else
        {
            // An armillary sphere around a single stone.
            const V Orb(-590,440,796);
            Bar(Crown,Perch+Lift(710),Orb,6,Brass,8);
            Crystal(Crown,Orb-Lift(52.),Lift(1.),24,116);
            Ring(Crown,Orb,FQuat(V::RightVector,.4),70,79,4,Brass,26);
            Ring(Crown,Orb,FQuat(V::ForwardVector,1.2),60,68,4,Brass,24);
            Ring(Crown,Orb,FQuat(V::RightVector,-1.1),80,86,3,Snow,26);
            Bar(Crown,Orb-Lift(88.),Orb+Lift(92.),2.6,Brass);
            for(int J=0;J<6;++J)
            {
                const V Seat=Orb+FQuat(V::RightVector,.4).RotateVector(Compass(J*Pi/3.)*74.);
                Luster(Crown,Seat,J%2?7.:10.,12);
            }
            Spark(Crown,FBay(Orb,.7),V(0,0,82),17,28,12,Amber);
        }
        Kit.Kindle(Crown,Kit.At(Perch+V(62,-62,780)),22.,0x9a62ff);
        // A pennant flies from a mast above the stones.
        static constexpr double Mast[]={966,922,912};
        const V Knot=Perch+Lift(Mast[Look]),Wind=Kit.Heading.UnrotateVector(V(.86,.51,0));
        Bar(Crown,Perch+Lift(708),Knot+Lift(10.),2.4,Brass);
        Spin(Crown,Knot,Level,12,{{2,5,Tarnish},{6,9,Gleam},{5,12,Brass},{3,14,Tarnish},{3,19,Brass}});
        Spark(Crown,FBay(Knot,.32),V(0,0,28),12,24,7,Amber);
        Streamer(Crown,Knot,Wind,220,12,Glaze.Lit);
    }

    // The display shell opens into two hollow valves. From a buried hinge
    // the skin runs to a rolled edge and back down the ridged outer face.
    // Each rib is narrower at the root and reaches beyond its neighbours
    // at the crown. The upturned lower lip cradles the pearl.
    void Oyster(int Id,V Shrine)
    {
        for(int Lid:{0,1})
        {
            constexpr int Cuts=6;
            const int Ribs=Lid?13:11;
            auto Flute=[](int I){return sin((I%Cuts)*Pi/Cuts);};
            Skin(Id,14,Ribs*Cuts,false,[&](int J,int I)
            {
                static constexpr double Out[]={0.,.21,.42,.62,.8,.91,.97,1.,1.008,.991,.87,.67,.46,.22,0.};
                static constexpr double Back[]={0.,0.,0.,0.,0.,0.,0.,-.8,-2.4,-4.6,-6.8,-7.,-6.,-5.,-4.};
                static constexpr double Rib[]={3.,3.,3.,3.,3.,3.,2.85,2.4,1.6,.6,-2.,-3.4,-3.,-3.,-3.};
                const double A=I*Pi/(Ribs*Cuts),Lifted=sin(A),Full=Flute(I),R=Out[J]*(.948+.052*Full);
                const double Across=R*cos(A)*(.74+.47*Lifted);
                const double Carving=Rib[J]*(Full-.5)*R+Back[J];
                if(Lid)
                {
                    const double Bowl=(5.*R*R-40.*R*(1.-R))*Lifted;
                    return Shrine+V(-10.+Bowl+Carving,-57.*Across,58.+70.*R*Lifted);
                }
                const double Bowl=(8.*R+10.*R*R)*Lifted;
                return Shrine+V(-10.+59.*R*Lifted,49.*Across,58.+Bowl+Carving);
            },[&](int J,int I)
            {
                const double Full=Flute(I);
                if(J==7 || J==8)return J==7?Gleam:Brass;
                if(J>8)return Brine(.12+.08*(14-J)+.24*Full);
                if(J==6)return Nacre;
                const double Ripple=.5+.5*sin(J*2.6+I*.11);
                const Paint Pink(0xfbb2ad,.26f,.12f,.1f);
                const Paint Inner=Mixed(Pink,Glaze.Pale,.34+.38*Ripple);
                return Mixed(Brine(.08+.44*Full),Inner,.12*J+.36*Full);
            });
        }
        Luster(Id,Shrine+V(18,0,89),27,36);
    }

    // A matching shell of blown glass over the pearl. Its open underside
    // exposes a pool of honey light, ringed by hanging drops of amethyst.
    void Chandelier(int Id,V Halo)
    {
        const FQuat Level=FQuat::Identity;
        Spin(Id,Halo,Level,24,{{0,-16,Nacre},{9,-15,Amber},{16,-10,Amber},{18,-5,Amber},{17,0,Dim(Amber,.76)},
            {17,0,Brass},{19,2,Gleam},{18,7,Tarnish},{12,18,Brass},{8,24,Tarnish},{12,29,Gleam},{22,32,Brass},{23,35,Tarnish}});
        Spin(Id,Halo,Level,36,{{36,2,Brass},{37,-2,Tarnish},{39,-4,Gleam},{43,-4,Brass},{45,-2,Tarnish},{44,1,Brass},{41,3,Gleam},{37,3,Tarnish}});
        Spin(Id,Halo,Level,36,{{18,2,Tarnish},{21,3,Amber},{28,5,Mixed(Amber,Nacre,.5)},{33,4,Amber},{38,1,Brass}});
        Skin(Id,7,54,true,[&](int J,int I)
        {
            static constexpr double Rad[]={39.,41.,38.,34.,28.,20.,12.,8.};
            static constexpr double Up[]={0.,4.,9.,14.,18.,21.,23.,24.};
            const double Fold=sin(Pi*(I%6)/6.);
            const double Angle=I*Pi/27.;
            return Halo+Compass(Angle)*(Rad[J]*(1.+.11*Fold))+Lift(Up[J]+sin(J*Pi/7.)*3.*Fold);
        },[&](int J,int I)
        {
            if(I%6==0 || J==7)return Brass;
            return Brine(.12+.086*J+.25*sin((I%6)*Pi/6.));
        });
        for(int J=0;J<9;++J)
        {
            const V D=Compass(J*2.*Pi/9.),Catch=Halo+D*41.;
            const double Fall=J%3?20.:28.;
            Bead(Id,Catch-Lift(5.),4.2,Gleam,8);
            Drop(Id,Catch-Lift(7.),6.,Fall);
            const V PearlAt=Halo+Compass((J+.5)*2.*Pi/9.)*41.;
            Luster(Id,PearlAt-Lift(6.),5.4,10);
        }
    }

    // The hall sells what the works make. Every piece that looks solid is.
    void Showroom()
    {
        const V Shrine(60,30,0),Geode(392,412,0);
        const int Pearl=Make(Part::Prop,{},130);
        Eight(Pearl,Shrine,46,-10,62);
        Body(Pearl,Plan,Shrine+V(-22,-44,62),Shrine+V(4,44,124));
        Body(Pearl,Plan,Shrine+V(4,-20,62),Shrine+V(42,20,106));
        const int Counter=Make(Part::Prop,{},140);
        Body(Counter,Plan,V(240,-300,-10),V(430,-240,102));
        const int Shelves=Make(Part::Prop,{},140);
        Body(Shelves,Plan,V(-240,470,-10),V(60,530,206));
        const int Stone1=Make(Part::Prop,{},150);
        Eight(Stone1,Geode,46,-10,60);
        Body(Stone1,Plan,Geode+V(-28,-28,60),Geode+V(28,28,180));
        if(!Ornate)return;

        // A giant pearl in an open shell.
        const FQuat Level=FQuat::Identity;
        Spin(Pearl,Shrine,Level,32,{{51,-10,Night},{52,6,Night},{51,10,Dusk},{48,13,Night},
            {48,13,Tarnish},{49,15,Gleam},{46,18,Brass},{42,19,Tarnish},{42,52,Glaze.Deep}});
        Reeds(Pearl,FLine(FBay(Shrine,0.),43.),-Pi*43.,Pi*43.,17,51,0.,4.,22.5,1,true);
        Spin(Pearl,Shrine,Level,32,{{42,49,Tarnish},{48,50,Brass},{51,53,Gleam},{50,55,Brass},{47,56,Tarnish},
            {47,56,Glaze.Deep},{49,59,Brine(.84)},{47,62,Glaze.Pale},{39,62,Brine(.34)},{0,62,Glaze.Deep}});
        Oyster(Pearl,Shrine);
        const V Halo=Shrine+Lift(272);
        Chandelier(MidDeck[0],Halo);
        Kit.Kindle(MidDeck[0],Kit.At(Halo-Lift(14.)),22.,0xffc27a);

        // The counter, with a balance for the finest salt.
        const FBay Till(V(335,-240,0),Pi*.5),Stub(V(430,-270,0),0.);
        Trim(Counter,Plan,V(244,-296,-10),V(426,-244,94),Night);
        Reeds(Counter,Till,-90,90,12,88,-4.,4.,20.,4);
        Reeds(Counter,Stub,-26,26,12,88,-4.,4.,17.,4);
        Trim(Counter,Plan,V(237,-303,94),V(433,-237,102),Snow);
        Trim(Counter,Plan,V(239,-301,89),V(431,-239,94),Brass);
        Tube(Counter,Till,-88,88,16,2.4,Brass);
        const V Scale(300,-270,102);
        Spin(Counter,Scale,Level,16,{{14,-.7,Tarnish},{14,1.2,Brass},{12.8,3.3,Gleam},{8,4.2,Brass},{5.2,6,Tarnish},
            {4,8,Gleam},{2,11,Brass},{1.8,35,Tarnish},{3.5,37,Gleam},{3.,40,Brass},{2.4,45,Tarnish},{0,48,Gleam}});
        const FBay Pin(Scale+Lift(43.),Pi*.5);
        Puck(Counter,Pin.Base,Pin.Turn*Outward(),4.8,-3.,3.6,Brass,Gleam,14);
        Stud(Counter,Pin,V(3.3,0,0),3.3,2.);
        Bar(Counter,Scale+V(-26,0,41),Scale+V(26,0,45),1.2,Brass,8);
        for(double S:{-1.,1.})
        {
            const V Pan=Scale+V(S*26.,0,S<0.?14:18),Hook=Pan+Lift(27.);
            Bead(Counter,Hook,2.,Gleam,8);
            for(int K=0;K<3;++K)
                Bar(Counter,Pan+Compass(K*Pi*2./3.+.45)*12.+Lift(2.),Hook,.44,Brass,5);
            Spin(Counter,Pan,Level,16,{{0,-3.6,Tarnish},{5.6,-3.,Brass},{10,-1,Gleam},{13,1.8,Brass},
                {13.2,2.8,Gleam},{11.9,2.5,Brass},{9,.2,Tarnish},{0,-1,Brass}});
            if(S<0.)Heap(Counter,Pan+Lift(.3),Level,11.,11.);
            else
            {
                for(int K=0;K<3;++K)
                {
                    const V Weight=Pan+Compass(K*Pi*2./3.)*5.5;
                    const double H=3.+2.6*K;
                    Spin(Counter,Weight,Level,10,{{3.5,-.6,Night},{3.8,.8,Tarnish},{3.4,H,Gleam},
                        {2.7,H+.4,Brass},{1,H+.7,Tarnish},{1.5,H+2.,Gleam},{0,H+2.3,Brass}});
                }
            }
        }
        // Ground edges, a pinch of salt and the blue vial that tints it.
        Jar(Counter,V(345,-281,102),8.,4.,19.,6.,.68,Brine(.12),Brine(.86),14);
        Heap(Counter,V(347,-254,101.7),Level,9.,4.);
        for(int J=0;J<3;++J)
        {
            const V Lo(366.+J*9.,-288.,101.7+J*10.6),Hi(414.-J*9.,-252.,112.5+J*10.6);
            Dressed(Counter,Plan,Lo,Hi,Snow,1.6,J%2?&Glaze.Blush:&Glaze.Sheen);
        }

        // Five bays of shelves against the lane wall.
        const FBay Rack(V(-90,500,0),-Pi*.5);
        Tint(Shelves,Rack,V(-27,-91,204),V(-24,91,254),Night,Glaze.Deep);
        Trim(Shelves,Rack,V(-28,-93,253),V(-22,93,257),Brass);
        Badge(Shelves,Rack,V(-21,0,240),.69);
        Trim(Shelves,Rack,V(-30,-149,-10),V(2,149,205),Glaze.Deep);
        for(double Z:{-10.,62.,124.,196.})Trim(Shelves,Rack,V(1,-150,Z),V(30,150,Z+(Z<0.?28.:10.)),Snow);
        for(int J=0;J<=5;++J)Trim(Shelves,Rack,V(1,-150.+J*58.6,18),V(29,-143.+J*58.6,196),J%5?Brass:Snow);
        for(int J=0;J<5;++J)for(int Row=0;Row<3;++Row)
        {
            const double X=-117.2+J*58.6,Base=Row==0?18.:Row==1?72.:134.;
            const double Spring=(Row==0?62.:Row==1?124.:196.)-26.;
            const V Spot=Rack.At(V(15,X,Base));
            const int Kind=(J+Row*2)%3;
            // A glowing arched back to each niche. The lip of the shelf
            // carries a little brass sample card with the maker's mark.
            const Paint Light=Kind==0?Brine(.86):Kind==1?Mixed(Amber,Nacre,.66):Violet(.67);
            const V Arch=Rack.At(V(3,X,Spring));
            Tint(Shelves,Rack,V(1,X-24.,Base),V(3,X+24.,Spring),Glaze.Deep,Light);
            Turned(Shelves,Arch,Rack.Turn*Outward(),0.,0.,24.,0.,Light,Light,16,0.,Pi);
            Turned(Shelves,Arch,Rack.Turn*Outward(),-.4,0.,25.6,24.,Brass,Gleam,16,0.,Pi);
            Dressed(Shelves,Rack,V(29,X-10.,Base-9.),V(32,X+10.,Base-1.),Brass,1.);
            Spark(Shelves,Rack,V(32.3,X,Base-5.),6.,3.4,1.6,Light);
            if(Kind==0)Cluster(Shelves,Spot,Row?40:36,J);
            else if(Kind==1)Jar(Shelves,Spot,12,8.2,26,7.2,.62+.16*((J+Row)%3),Brine(.42),Brine(.84),12);
            else for(int K=0;K<2;++K)
                Dressed(Shelves,FBay(Spot,.2*K),V(-9,-17+K*3,K*13.9),V(9,17-K*3,K*13.9+14.),Snow,1.8,K?&Glaze.Blush:&Glaze.Sheen);
        }

        // The great geode stands where all three corner windows can see it.
        Spin(Stone1,Geode,Level,24,{{51,-10,Night},{52,10,Dusk},{51,14,Night},{48,16,Tarnish},
            {49,19,Gleam},{46,21,Brass},{42,20,Tarnish},{42,52,Glaze.Deep}});
        Reeds(Stone1,FLine(FBay(Geode,0.),43.),-Pi*43.,Pi*43.,19,52,0.,4.,22.,2,true);
        Spin(Stone1,Geode,Level,24,{{41,49,Tarnish},{49,51,Brass},{52,54,Gleam},{52,57,Brass},
            {49,60,Tarnish},{46,61,Violet(.62)},{38,60,Violet(.24)},{0,60,Glaze.Deep}});
        Cluster(Stone1,Geode+Lift(56.),172,1.1);
        // A tilted hoop of small pearls sets off the natural points.
        const V Band=Geode+Lift(106.);
        const FQuat Tilt(V::RightVector,.44);
        Ring(Stone1,Band,Tilt,46.2,48.4,1.1,Brass,36);
        for(int K=0;K<9;++K)
        {
            const V Seat=Band+Tilt.RotateVector(Compass(K*Pi*2./9.)*47.3);
            Luster(Stone1,Seat,K%3?3.8:5.8,10);
        }
        Kit.Kindle(Stone1,Kit.At(Geode+V(-46,-46,150)),24.,0x9a62ff);
    }

    // Salt is cut and packed behind the hall. The middle of the floor stays
    // open for the walk to the chest, and for what falls from upstairs.
    void Workshop()
    {
        const int Stack=Make(Part::Prop,{},150);
        Body(Stack,Plan,V(-664,10,-10),V(-572,190,90));
        const int Bench=Make(Part::Prop,{},130);
        Body(Bench,Plan,V(-402,-360,-10),V(-318,-120,92));
        const int Jars=Make(Part::Prop,{});
        Body(Jars,Plan,V(-540,-396,-10),V(-420,-336,88));
        const int Crate=Make(Part::Prop,{});
        Body(Crate,Plan,V(-410,430,-10),V(-320,520,80));
        if(!Ornate)return;

        for(int Row=0;Row<3;++Row)
            for(int K=0;K<4;++K)
            {
                // Bricks lie across the stack in one row and along it in the next.
                const double Z0=Row*30.+(Row?0.:-4.),Z1=Row*30.+29.4;
                const V Lo=Row%2?V(K%2?-618.:-664.,K<2?10.:100.,Z0):V(-664,10.+K*45.,Z0);
                const V Hi=Row%2?V(K%2?-572.:-618.,K<2?100.:190.,Z1):V(-572,55.+K*45.,Z1);
                const V Gap(.8,.8,0);
                Tint(Stack,Plan,Lo+Gap,Hi-Gap,(Row+K)%2?Glaze.Blush:Glaze.Sheen,Snow);
            }
        // The hoist hangs from the slab above, with one more block on its hook.
        const int Roof=RearDeck[1];
        Trim(Roof,Plan,V(-627,78,Soffit-10.),V(-609,220,Soffit+1.),Brass);
        Bar(Roof,V(-618,112,Soffit-8.),V(-618,112,148),1.8,Night,5);
        Ring(Roof,V(-618,112,146),Outward(),5,8,1.6,Brass,10);
        Tint(Roof,Plan,V(-644,82,102),V(-592,142,134),Glaze.Sheen,Snow);
        for(double Y:{94.,130.})Trim(Roof,Plan,V(-646,Y-3.,100),V(-590,Y+3.,136),Dusk);
        for(double Y:{94.,130.})Bar(Roof,V(-618,Y,135),V(-618,112,142),1.4,Night,5);
        Pendant(Roof,V(-420,160,Soffit),8,17);

        // A saw bench, with a block half cut. Its drawers face the room.
        const FBay Work(V(-360,-240,0),0.);
        Trim(Bench,Work,V(-42,-120,82),V(42,120,92),Plank);
        Tint(Bench,Work,V(-36,-112,-10),V(36,112,82),Glaze.Blush,Snow,false);
        Trim(Bench,Work,V(-39,-115,-10),V(39,115,12),Night);
        for(int J=0;J<3;++J)
        {
            const double Y=-71.+J*71.;
            Trim(Bench,Work,V(-40,Y-33.,22),V(-35,Y+33.,74),Glaze.Mid);
            Trim(Bench,Work,V(-44,Y-11.,50),V(-39,Y+11.,55),Brass);
        }
        Puck(Bench,Work.At(V(0,-30,96)),FQuat(V::ForwardVector,Pi*.5),27,-1,1,Shade,Brass,18);
        Tint(Bench,Work,V(-20,-24,92),V(20,26,118),Glaze.Blush,Snow);
        Tint(Bench,Work,V(-20,-60,92),V(20,-34,118),Glaze.Blush,Snow);
        Heap(Bench,Work.At(V(4,82,91.5)),FQuat::Identity,24,16.5);

        // Brine in three carboys, and a crate ready for the harbour.
        const FBay Cool(V(-480,-366,0),0.);
        Trim(Jars,Cool,V(-60,-30,-10),V(60,30,16),Dusk);
        Trim(Jars,Cool,V(-60,24,40),V(60,30,48),Brass);
        for(int J=0;J<3;++J)
        {
            const V Foot=Cool.At(V(-39.+J*39.,0,16));
            const Paint Low=J==1?Violet(.1):Brine(.15+J*.1),High=J==1?Violet(.8):Brine(.85);
            Jar(Jars,Foot,18.4,6.6,55,10.4,J==1?.72:.88+.03*J,Low,High,18);
        }
        const FBay Load(V(-365,475,0),0.);
        Trim(Crate,Load,V(-43,-43,-10),V(43,43,76),Plank);
        for(double S:{-1.,1.})
        {
            Trim(Crate,Load,V(-45,S*26.,-10),V(45,S*36.,80),Dusk);
            Trim(Crate,Load,V(S*37.,-44,68),V(S*45.,44,79),Glaze.Mid);
        }
        Heap(Crate,Load.At(V(0,0,75)),FQuat::Identity,30,9.5);
    }

    // Low cover on the terrace. It leaves a clear lane between both stair heads
    // and the foot of the last flight.
    void Lounge()
    {
        const V Eye(320,60,0);
        const int Oculus=Make(Part::Glass,{FrontDeck[1]},150);
        Eight(Oculus,Eye,78,DeckZ,372);
        Eight(Oculus,Eye,42,372,394);
        const int Daybed=Make(Part::Prop,{FrontDeck[0]});
        Body(Daybed,Plan,V(288,-342,DeckZ),V(472,-258,372));
        Body(Daybed,Plan,V(452,-342,372),V(472,-258,404));
        const int Trough=Make(Part::Prop,{FrontDeck[1]},120);
        Body(Trough,Plan,V(440,190,DeckZ),V(500,330,386));
        const int Tub=Make(Part::Prop,{RearDeck[0]},120);
        Body(Tub,Plan,V(-664,12,DeckZ),V(-606,78,386));
        const int Settle=Make(Part::Prop,{RearDeck[0]});
        Body(Settle,Plan,V(-345,-160,DeckZ),V(-300,40,374));
        if(!Ornate)return;

        // The lens over the hall is stepped like a lighthouse glass. Each step swells and dips
        // again before the next, and all of them gather light toward the eye in the middle.
        const FQuat Level=FQuat::Identity;
        Spin(Oculus,Eye,Level,24,{{87,DeckZ-1.,Tarnish},{87.4,338,Brass},{85,343.4,Gleam},{79.4,344.4,Tarnish}});
        Spin(Oculus,Eye,Level,24,{{80.4,343,Brine(.12)},{80,352,Brine(.28)},{77,363,Brine(.56)},{70.6,370.4,Brine(.84)},
            {61,373.6,Brine(.66)},{50.6,374.2,Brine(.34)}});
        Spin(Oculus,Eye,Level,24,{{52.8,373,Tarnish},{54,376.4,Brass},{51.4,379.8,Gleam},{47.6,379.2,Tarnish}});
        Spin(Oculus,Eye,Level,24,{{49.4,378,Brine(.4)},{47.8,385.4,Brine(.6)},{42.4,391.6,Brine(.88)},{34,394.2,Brine(.7)},{29.4,393.6,Brine(.48)},
            {24.6,396.2,Brine(.8)},{13.6,399.2,Brine(.94)},{0,400.4,Brine(1.)}});
        Kit.Kindle(Oculus,Kit.At(Eye+Lift(424)),24.,0x8fdcff);

        const FBay Couch(V(380,-300,DeckZ),0.);
        Trim(Daybed,Couch,V(-92,-42,-1),V(92,42,14),Night);
        Trim(Daybed,Couch,V(-93,-43,14),V(93,43,20),Brass);
        for(int J=0;J<3;++J)Cushion(Daybed,Couch,V(-90.5+J*54.,-41,19),V(-36.5+J*54.,41,43),J%2?Snow:Coral);
        // The head is rolled over along its top, and a loose bolster lies against it.
        Trim(Daybed,Couch,V(75,-42,20),V(91,42,66),Glaze.Mid);
        Bolster(Daybed,Couch.At(V(83,-43,64.6)),Couch.At(V(83,43,64.6)),9.4,Glaze.Mid);
        Bolster(Daybed,Couch.At(V(63,-37,50.6)),Couch.At(V(63,37,50.6)),9,Snow);

        // Blue agaves in troughs of salt. The long one has quartz among them.
        for(int K:{0,1})
        {
            const int Id=K?Tub:Trough;
            const FBay Bed(K?V(-635,45,DeckZ):V(470,260,DeckZ),K?Pi*.5:0.);
            const double Long=K?29.:70.,Half=K?33.:30.;
            Tint(Id,Bed,V(-Half,-Long,-1),V(Half,Long,46),Glaze.Blush,Snow,false);
            for(double S:{-1.,1.})
            {
                Trim(Id,Bed,V(S*(Half-7.),-Long-2.,46),V(S*(Half+2.),Long+2.,56),Snow);
                Trim(Id,Bed,V(-Half+7.,S*(Long-7.),46),V(Half-7.,S*(Long+2.),56),Snow);
            }
            Trim(Id,Bed,V(-Half-1.,-Long-1.,8),V(Half+1.,Long+1.,13),Brass);
            Trim(Id,Bed,V(-Half+6.,-Long+6.,40),V(Half-6.,Long-6.,50),Shade);
            for(int J=0;J<(K?1:3);++J)
            {
                const V Heart=Bed.At(V(0,K?0.:-44.+J*44.,48));
                if(J==1){Cluster(Id,Heart,52,.7);continue;}
                for(int N=0;N<9;++N)
                {
                    const V D=Compass(N*2.4+J);
                    Leaf(Id,Heart+D*3.,D*(N<5?.95:.4)+Lift(1.),N<5?34.:42.,N<5?5.6:4.8);
                }
            }
        }
        Pew(Settle,FBay(V(-300,-60,DeckZ),Pi),100);
    }

    // Lamps, a garden of salt and a handcart. They give cover on both sides
    // without coming near the approach.
    void Outdoors()
    {
        for(double S:{-1.,1.})
        {
            const V Foot(960,S*210.,0);
            const int Id=Make(Part::Prop,{},110);
            Body(Id,Plan,Foot+V(-10,-10,Buried),Foot+V(10,10,286));
            if(!Ornate)continue;
            const FQuat Level=FQuat::Identity;
            // The foot sweeps up in one curve, and its brass closes on the shaft.
            Spin(Id,Foot,Level,20,{{24,Buried,Night},{23.4,8.6,Night},{21.2,18,Dim(Night,1.5)},{20.2,20,Dim(Night,1.2)},
                {20.2,20,Tarnish},{21.4,21.8,Brass},{20.4,24.2,Gleam},{16.2,26.6,Brass},{11.8,29.2,Brass},{9,33.2,Dim(Brass,.84)},{6.9,38.4,Tarnish}});
            // The shaft is a bundle of eight glass reeds, like the band on the house. They wind a quarter
            // of the way round it as they climb.
            for(int K=0;K<8;++K)Skin(Id,5,3,false,[&](int J,int I)
            {
                const double T=J/5.,A=(K+I/3.+2.*T)*Eighth;
                return Foot+Compass(A)*(FMath::Lerp(8.5,6.4,T)*(I%3?1.:.84))+Lift(FMath::Lerp(32.,229.,T));
            },[&](int J,int I){return Dim(Mixed(Glaze.Mid,Snow,J/5.),I%3?1.05:.76);});
            // A turned knop closes its head and holds the stone.
            Spin(Id,Foot,Level,14,{{5.2,224,Tarnish},{8.4,226.8,Dim(Brass,.88)},{9.5,231.4,Brass},{9,237.6,Brass},{6.8,241.8,Gleam},{4.4,245.4,Dim(Brass,.86)},
                {4.6,250,Tarnish},{7,256,Brass},{7.4,258.8,Gleam},{6,260.9,Brass},{4.6,260.6,Tarnish}});
            // Both arms are one bar, which dips on the way out and sweeps up under each lamp. Its rows lie
            // closer together where it turns.
            Skin(Id,12,8,true,[&](int J,int I)
            {
                static constexpr double Far[]={0.,.36,.55,.66,.76,.87,1.};
                const double T=Far[FMath::Abs(J-6)]*(J<6?-1.:1.),A=I*Eighth,R=3.2-T*T;
                const V Way=V(0.,34.,(124.*T*T-52.)*T).GetSafeNormal();
                return Foot+V(0.,34.*T,235.+(31.*T*T-26.)*T*T)+V(1,0,0)*(R*cos(A))+(Way^V(1,0,0))*(R*sin(A));
            },[&](int J,int I){return J==0 || J==12?Tarnish:Dim(Brass,1.-.16*sin(I*Eighth));});
            Crystal(Id,Foot+Lift(260.),Lift(1.),7,34);
            for(double E:{-1.,1.})
            {
                // The cup opens like a trumpet, and its lip closes on the glass.
                Spin(Id,Foot+V(0,E*34.,238),Level,18,{{2.2,-1.4,Tarnish},{5,-.5,Dim(Brass,.88)},{9.4,1.9,Brass},{13.2,5.2,Brass},{15.2,8.2,Gleam},{14.9,9.6,Brass}});
                Bulb(Id,Foot+V(0,E*34.,255),17,false);
            }
            Kit.Kindle(Id,Kit.At(Foot+V(-26,0,250)),20.,0xffb25a);
        }

        const V Bed(700,640,0);
        const int Garden=Make(Part::Masonry,{},220);
        static constexpr double Blocks[][5]={{-62,-58,20,34,52},{20,-40,78,30,86},{-34,34,44,92,122}};
        for(const auto& B:Blocks)
        {
            const V Lo=Bed+V(B[0],B[1],Buried),Hi=Bed+V(B[2],B[3],B[4]);
            Body(Garden,Plan,Lo,Hi);
            Tint(Garden,Plan,Lo,Hi-Lift(8.),Glaze.Blush,Snow,false);
            Tint(Garden,Plan,V(Lo.X-2.,Lo.Y-2.,B[4]-8.),V(Hi.X+2.,Hi.Y+2.,B[4]),Glaze.Sheen,Snow);
        }
        Cluster(Garden,Bed+V(4,62,118),98,.3);
        Cluster(Garden,Bed+V(-24,-14,48),62,1.9);
        Crystal(Garden,Bed+V(50,-6,82),V(.2,-.1,1),10,54);

        const FBay Cart(V(-900,60,0),.35);
        const int Barrow=Make(Part::Prop,{},110);
        Body(Barrow,Cart,V(-62,-37,14),V(62,37,86));
        Body(Barrow,Cart,V(-22,-46,-8),V(22,46,40));
        if(!Ornate)return;
        const FQuat Axle=Cart.Turn*FQuat(V::ForwardVector,Pi*.5);
        Trim(Barrow,Cart,V(-62,-37,38),V(62,37,46),Plank);
        for(double S:{-1.,1.})
        {
            Trim(Barrow,Cart,V(-62,S*32.,46),V(62,S*37.,70),Glaze.Mid);
            Trim(Barrow,Cart,V(S*57.,-32,46),V(S*62.,32,70),Glaze.Mid);
            const V Hub=Cart.At(V(0,S*42.,30));
            Ring(Barrow,Hub,Axle,25,32,3,Night,16);
            Puck(Barrow,Hub,Axle,7,-4,4,Brass,Brass,8);
            for(int J=0;J<3;++J)
            {
                const V D=Cart.Turn.RotateVector(V(cos(J*Pi/3.),0,sin(J*Pi/3.)))*27.;
                Bar(Barrow,Hub-D,Hub+D,2,Plank,5);
            }
            Bar(Barrow,Cart.At(V(-58,S*30.,42)),Cart.At(V(-118,S*24.,68)),2.8,Plank);
            Bar(Barrow,Cart.At(V(-46,S*28.,40)),Cart.At(V(-52,S*28.,-6)),3,Plank);
            // Two heaps of salt, and the boards hold both.
            Heap(Barrow,Cart.At(V(S*26.,0,45)),Cart.Turn,31,S<0.?39.:33.,14);
        }
        Bar(Barrow,Cart.At(V(0,-42,30)),Cart.At(V(0,42,30)),3,Night);
    }

    // One walk per chest in the same order, then the other ways in. Between
    // them they take every door and every flight.
    void Sockets()
    {
        constexpr double D=DeckZ,T=LookZ;
        // Showroom, by the street door.
        Kit.Chest(V(-215,-103,0),0.);
        Kit.Walk({V(1620,0,0),V(700,0,0),V(525,0,0),V(330,-30,0),V(190,-103,0),V(-73,-103,0)});
        // Workshop, by the sea door.
        Kit.Chest(V(-490,440,0),-Pi*.5);
        Kit.Walk({V(-1250,-220,0),V(-685,-220,0),V(-500,-220,0),V(-490,-100,0),V(-490,298,0)});
        // Salon, by the street stair and across the terrace.
        Kit.Chest(V(-600,420,D),0.,RearDeck[1]);
        Kit.Walk({V(1400,-550,0),V(800,-550,0),V(530,-550,165),V(330,-550,165),V(60,-550,D),V(-55,-550,D),V(-55,-415,D),V(-55,-300,D),
            V(-475,-300,D),V(-475,103,D),V(-475,300,D),V(-458,420,D)});
        // Belvedere, by the same stair and the last flight. If the floors go, the
        // chest falls clear of the arch in the workshop.
        Kit.Chest(V(-372,185,T),Pi*.5,BelvL);
        Kit.Walk({V(1400,-550,0),V(800,-550,0),V(530,-550,165),V(330,-550,165),V(60,-550,D),V(-55,-550,D),V(-55,-415,D),V(-55,-300,D),
            V(-153,-290,D),V(-153,-200,D),V(-153,340,T),V(-153,442,T),V(-372,442,T),V(-372,327,T)});

        // Showroom by the porch, under the street stair.
        Kit.Walk({V(-55,-1100,0),V(-55,-682,0),V(-55,-415,0),V(-55,-250,0),V(-73,-103,0)});
        // Workshop from the street, through the hall.
        Kit.Walk({V(1620,0,0),V(700,0,0),V(525,0,0),V(330,0,0),V(200,170,0),V(-130,210,0),V(-295,210,0),V(-430,210,0),V(-490,298,0)});
        // Salon and belvedere by the lane.
        Kit.Walk({V(-1150,673,0),V(-550,673,0),V(-10,673,D),V(93,673,D),V(93,545,D),V(93,430,D),V(70,-300,D),V(-55,-300,D),
            V(-475,-300,D),V(-475,103,D),V(-475,300,D),V(-458,420,D)});
        Kit.Walk({V(-1150,673,0),V(-550,673,0),V(-10,673,D),V(93,673,D),V(93,545,D),V(93,430,D),V(70,-290,D),
            V(-153,-290,D),V(-153,-200,D),V(-153,340,T),V(-153,442,T),V(-372,442,T),V(-372,327,T)});
    }

    // Supports always come before the panels that rest on them.
    void Build()
    {
        Ground();
        Terrace();
        SeaBalcony();
        StreetStair();
        LaneStair();
        Salon();
        Belvedere();
        Showroom();
        Workshop();
        Lounge();
        Outdoors();
        Sockets();
    }
};
}

void Cutglass(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    CutglassArt::FCutglass(Site,Origin,Yaw,Edition).Build();
}
}
