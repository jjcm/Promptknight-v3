#include "NightBreakFX.h"
#include "NightAtlas.h"
#include "NightFelling.h"
#include "NightIsland.h"
#include "NightStructure.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"

namespace ShoalArt
{
namespace BreakArt
{
using V=FVector;
using XY=FVector2D;
using C=FLinearColor;
using Reef::Dye;

constexpr double Weight=980.*1.31;     // debris falls as fast as the fighters
constexpr double CrackSpeed=4200.;     // crosses a long wall in a tenth of a second
constexpr double AirDrag=1.1;
constexpr double Reveal=.075;          // time constant for clearing the sight line
constexpr double SeaLevel=-2.;

// The four particle budgets cover fragments, dust, light and sparks.
// Close timber pieces have their own vertex layout within the fragment
// budget. A slot keeps its triangles for
// good and only its corners move, so the render proxy and its buffers are
// made once.
constexpr int Brick=0,Haze=1,Cloud=2,Glint=3,FormCount=4;
struct FForm
{
    int Corners;
    const TCHAR* Finish;
};
// Pieces wear the brushed finish of the buildings they come out of. Dust is
// blended, because added light only bleaches a sunlit wall.
constexpr int Board=FormCount,Strips=5;
constexpr FForm Forms[]={{24,TEXT("Lacquer")},{17,TEXT("Glass")},{17,TEXT("Add")},{5,TEXT("Add")},
                         {4*(4*Strips+2),TEXT("Lacquer")}};
static_assert(UE_ARRAY_COUNT(Forms)==Board+1);

// Each split board replaces one of the 128 pieces. At most 76 use the
// detailed cut, with no change to the 20 puffs, 16 lights or 96 sparks.
struct FRun
{
    int Form,Slots;
};
constexpr FRun Runs[]={{Brick,64},{Brick,52},{Brick,12},{Haze,14},{Haze,6},{Cloud,12},{Cloud,4},
                       {Glint,56},{Glint,28},{Glint,12},{Board,36},{Board,28},{Board,12}};
constexpr int RunCount=UE_ARRAY_COUNT(Runs);
constexpr int Capacity(int Form)
{
    int Slots=0;
    for(const FRun& Run:Runs)if(Run.Form==Form)Slots+=Run.Slots;
    return Slots;
}
constexpr int Limits[]={Capacity(Brick),Capacity(Haze),Capacity(Cloud),Capacity(Glint)};

// A wound on a panel that still stands: the paint is off in the middle, seven
// cracks run out from there, five more fork from those and four tie neighbours
// together. 366 vertices and 283 triangles, all of them opaque.
constexpr int Knots=5,Arms=7,Forks=5,Ties=4,CrackCount=Arms+Forks+Ties,Lobes=9;
constexpr int ScarPoints=CrackCount*4*Knots+5*Lobes+1;
// Sixteen of them on four pages. A blow rewrites its own page, and a wound that
// has stopped growing costs nothing but the draw.
constexpr int PageScars=4,PageCount=4,ScarCount=PageScars*PageCount;
constexpr int FirstPage=RunCount+1;    // after the hidden section that holds the bounds

// Corners 0-3 face the blow, 4-7 lie behind them. Every side is wound like
// FReefMesh::Quad, with (B-A)^(D-A) pointing out of the piece.
constexpr uint8 Sides[6][4]={{0,1,2,3},{5,4,7,6},{4,5,1,0},{5,6,2,1},{6,7,3,2},{7,4,0,3}};

// What a part of the kit turns into once it is open. Lengths are half
// extents in centimetres: with the grain, across it and through it.
struct FCraft
{
    // Plain, trim and odd faces, for a panel whose own paint can't be read,
    // then the fresh break.
    uint32 Skin[3],Heart;
    uint32 Dust,Ember;
    V Piece,Chip;
    double Wander,Fork;        // how far joints stray, and cracks leave the grain
    double Push,Turn,Bounce;   // cm/s at the hit, radians/s, share of speed kept
    double Powder;             // how large its dust billows
    float Rough,Metal,Glow;
};
static const FCraft& Craft(ENightPart Kind)
{
    // In the order of ENightPart. Faces use the workshop and market colours.
    // The inside is always cedar, clay or pale stone, whatever the paint was.
    static const FCraft List[]={
        {{0xffdfa6,0x73354a,0xc7744f},0xf6b768,0xfff0cd,0xffae3f,V(78,21,9),V(12,2.7,1.7),.16,.3,520.,5.2,.31,1.,.66f,0.f,0.f},
        {{0xf7dcae,0x8b7795,0xcbb2a2},0xdcc3a5,0xfff4de,0xffd58a,V(50,33,14),V(5.2,4.3,3.6),.3,.75,360.,3.6,.17,1.4,.88f,0.f,0.f},
        {{0xffc463,0xa6f4e6,0xffe9b0},0xf2fffa,0xfff8e4,0xc4fff1,V(26,24,1.4),V(7.4,4.3,.7),.54,1.,610.,12.5,.36,.6,.14f,.08f,.2f},
        {{0xdf8350,0x2a9a8c,0xd25c48},0xe99059,0xffe6c0,0xffb457,V(36,25,4.5),V(7.2,5.2,1.3),.2,.9,450.,8.6,.38,1.15,.42f,.04f,0.f},
        {{0xb46d51,0x73354a,0xc98659},0xf6b768,0xffe9c2,0xffae3f,V(92,18,5),V(12,2.8,1.5),.15,.3,300.,4.6,.28,1.,.68f,0.f,0.f},
        {{0xefa94c,0x73354a,0xb46d51},0xf6b768,0xffe9c2,0xffbe50,V(80,16,5),V(11,2.8,1.6),.12,.3,380.,6.,.3,.9,.6f,.05f,0.f},
        {{0xf7dfb6,0x2eb59c,0x53394e},0xf6b768,0xffe9c2,0xffc04a,V(40,13,3),V(8.6,3.1,1.4),.14,.5,560.,9.,.36,.8,.6f,0.f,0.f}};
    static_assert(UE_ARRAY_COUNT(List)==int(ENightPart::Prop)+1);
    return List[FMath::Min(int(Kind),int(ENightPart::Prop))];
}

// Gold straight off the crack, cooling into the piece's own colour. Alpha is
// the glow it has anyway, such as the paper of a lit window.
static C Heated(C Base,double Heat)
{
    C Out=FMath::Lerp(Base,Dye(0xffcf74),float(.8*Heat));
    Out.A=FMath::Min(1.f,Base.A+float(.42*Heat));
    return Out;
}

// Between matches the island is only kept out of the player's camera.
static bool Dormant(const USceneComponent* Host)
{
    const auto* Isle=Cast<ANightIsland>(Host->GetOwner());
    return Isle && !Isle->Open;
}

struct FBlow
{
    FNightBlock Box;
    V Hit,Out,Wake;
    ENightPart Kind=ENightPart::Timber;
    int Seed=0;
    bool Broken=false;
    // Judged against the view when the queue is resolved. Span is half the
    // width of the picture at this distance, in centimetres.
    double Span=1.,Want[FormCount]={};
    float Worth=0.f;
    int Scar=INDEX_NONE;       // the wound it landed in
    double Bite=0.;            // share of the panel's strength it took, if known

    // Nothing struck it. It came down with its support.
    bool Loose() const {return Out.IsZero();}
    // Crates, stalls and barrels are hollow, unlike a beam or a wall.
    bool Shell() const {return Kind==ENightPart::Prop && Box.Extent.GetMin()>.45*Box.Extent.GetMax();}
    int Pieces() const
    {
        if(Shell())return 20;
        const V Size=Craft(Kind).Piece;
        const double Area=Box.Extent.X*Box.Extent.Y*Box.Extent.Z/Box.Extent.GetMin();
        const double Split=Kind==ENightPart::Glass?2.:1.;
        return FMath::Clamp(FMath::RoundToInt32(Split*Area/(Size.X*Size.Y)),4,34);
    }
};

// One side of a box. U runs with the grain, W across it and T faces out.
// U x W = T keeps every piece cut from it wound the right way round.
struct FFacet
{
    V Mid,U,W,T;
    double Long,Wide,Deep;
};
static FFacet Facet(const FNightBlock& Box,int Thin,bool Flip,bool Level=false)
{
    const V Axes[]={Box.Rotation.GetAxisX(),Box.Rotation.GetAxisY(),Box.Rotation.GetAxisZ()};
    int Grain=(Thin+1)%3,Cross=(Thin+2)%3;
    if(Level?FMath::Abs(Axes[Grain].Z)>FMath::Abs(Axes[Cross].Z):Box.Extent[Grain]<Box.Extent[Cross])
        Swap(Grain,Cross);
    FFacet F;
    F.Mid=Box.Center;
    F.T=Flip?-Axes[Thin]:Axes[Thin];
    F.U=Axes[Grain];
    F.W=F.T^F.U;
    F.Long=Box.Extent[Grain];
    F.Wide=Box.Extent[Cross];
    F.Deep=Box.Extent[Thin];
    return F;
}
// Stone courses, rows of tiles and treads lie level. Boards and panes split
// along their length.
static bool Coursed(ENightPart Kind)
{
    return Kind==ENightPart::Masonry || Kind==ENightPart::Roof || Kind==ENightPart::Stair;
}
static FFacet Broadside(const FBlow& Blow)
{
    const V E=Blow.Box.Extent;
    const int Thin=E.X<=E.Y?(E.X<=E.Z?0:2):(E.Y<=E.Z?1:2);
    const bool Level=Coursed(Blow.Kind);
    const FFacet Front=Facet(Blow.Box,Thin,false,Level);
    return (Front.T|Blow.Out)<0.?Facet(Blow.Box,Thin,true,Level):Front;
}
// The side that was hit. On a post or the end of a wall that is not the broad one.
static FFacet Struck(const FBlow& Blow)
{
    const V Way=Blow.Box.Rotation.UnrotateVector(Blow.Out);
    int Axis=0;
    for(int J=1;J<3;++J)if(FMath::Abs(Way[J])>FMath::Abs(Way[Axis]))Axis=J;
    return Facet(Blow.Box,Axis,Way[Axis]<0.,Coursed(Blow.Kind));
}

// A place on a facet and what the panel shows there: the outermost paint on
// the side of the blow, then on the side behind it.
struct FSpot
{
    XY At=XY::ZeroVector;                  // along U and W
    C Paint[2]={C::White,C::White};
    XY Finish[2]={XY(.7,0.),XY(.7,0.)};    // roughness and metal
    double Depth[2]={-1.e9,1.e9};          // along T
    bool Known[2]={};                      // whether the paint is real
    bool Has(int Side) const {return FMath::Abs(Depth[Side])<1.e8;}
};

// The most triangles that are read for one blow.
constexpr int Thorough=20000;

// What a panel is drawn with. Trees and boulders are instances and have none.
static const FProcMeshSection* Drawn(const ANightIsland* Isle,int Id)
{
    if(!Isle || !Isle->Architecture.Panels.IsValidIndex(Id))return nullptr;
    const FNightPanel& Panel=Isle->Architecture.Panels[Id];
    UProceduralMeshComponent* Model=Panel.Section==INDEX_NONE?nullptr:Panel.Model.Get();
    return Model?Model->GetProcMeshSection(Panel.Section):nullptr;
}

// Looks spots up in the triangles of a panel, between two depths. It reads no
// more than Most of them, or what is left of the frame's allowance, and reports
// whether that was all. After a partial look any spot without paint takes the
// broadest coat that was seen.
static bool Probe(const ANightIsland* Isle,int Id,const FFacet& F,TArrayView<FSpot> Spots,double Low,double High,int Most,int& Allowance)
{
    const FProcMeshSection* Part=Drawn(Isle,Id);
    const int Room=FMath::Min(Most,Allowance);
    if(!Part || Spots.IsEmpty() || Part->ProcIndexBuffer.Num()<3 || Room<16)return false;
    const auto& Points=Part->ProcVertexBuffer;
    const auto& Faces=Part->ProcIndexBuffer;
    const int Count=Faces.Num()/3;
    int Stride=(Count+Room-1)/Room;
    // Quads are pairs of triangles. An odd step meets both halves.
    if(Stride>1)Stride|=1;
    Allowance-=Count/Stride;

    FBox2D Area(ForceInit);
    for(const FSpot& Spot:Spots)Area+=Spot.At;
    C Coat[2]={C::White,C::White};
    XY Sheen[2]={XY::ZeroVector,XY::ZeroVector};
    double Widest[2]={};
    for(int J=0;J<Count;J+=Stride)
    {
        const FProcMeshVertex& First=Points[int(Faces[3*J])];
        const double Facing=First.Normal|F.T;
        if(FMath::Abs(Facing)<.3)continue;
        const FProcMeshVertex* Tips[]={&First,&Points[int(Faces[3*J+1])],&Points[int(Faces[3*J+2])]};
        V Q[3];
        for(int I=0;I<3;++I)
        {
            const V Arm=Tips[I]->Position-F.Mid;
            Q[I]=V(Arm|F.U,Arm|F.W,Arm|F.T);
        }
        const double Twice=(Q[1].X-Q[0].X)*(Q[2].Y-Q[0].Y)-(Q[1].Y-Q[0].Y)*(Q[2].X-Q[0].X);
        if(FMath::Abs(Twice)<.5)continue;
        const int Side=Facing>0.?0:1;
        if(FMath::Abs(Twice)>Widest[Side])
        {
            Widest[Side]=FMath::Abs(Twice);
            Coat[Side]=First.Color.ReinterpretAsLinear();
            Sheen[Side]=First.UV0;
        }
        const XY Lo(FMath::Min3(Q[0].X,Q[1].X,Q[2].X),FMath::Min3(Q[0].Y,Q[1].Y,Q[2].Y));
        const XY Hi(FMath::Max3(Q[0].X,Q[1].X,Q[2].X),FMath::Max3(Q[0].Y,Q[1].Y,Q[2].Y));
        if(Lo.X>Area.Max.X || Hi.X<Area.Min.X || Lo.Y>Area.Max.Y || Hi.Y<Area.Min.Y)continue;
        for(FSpot& Spot:Spots)
        {
            const XY At=Spot.At;
            if(At.X<Lo.X || At.X>Hi.X || At.Y<Lo.Y || At.Y>Hi.Y)continue;
            double Share[3];
            for(int I=0;I<3;++I)
            {
                const V& A=Q[(I+1)%3];
                const V& B=Q[(I+2)%3];
                Share[I]=((A.X-At.X)*(B.Y-At.Y)-(A.Y-At.Y)*(B.X-At.X))/Twice;
            }
            if(FMath::Min3(Share[0],Share[1],Share[2])<-1.e-4)continue;
            const double Depth=Share[0]*Q[0].Z+Share[1]*Q[1].Z+Share[2]*Q[2].Z;
            if(Depth<Low || Depth>High || (Side?Depth>=Spot.Depth[1]:Depth<=Spot.Depth[0]))continue;
            C Mix(0.f,0.f,0.f,0.f);
            for(int I=0;I<3;++I)Mix+=Tips[I]->Color.ReinterpretAsLinear()*float(Share[I]);
            Spot.Depth[Side]=Depth;
            Spot.Paint[Side]=Mix;
            Spot.Finish[Side]=First.UV0;
            Spot.Known[Side]=true;
        }
    }
    if(Stride==1)return true;
    for(FSpot& Spot:Spots)for(int Side=0;Side<2;++Side)
    {
        if(Spot.Known[Side] || Widest[Side]<=0.)continue;
        Spot.Paint[Side]=Coat[Side];
        Spot.Finish[Side]=Sheen[Side];
        Spot.Known[Side]=true;
    }
    return false;
}

// The terrain around a break as a plane, down to the water. Good enough for
// chips and for whatever comes down with a building.
struct FGround
{
    V Foot,Up;
    explicit FGround(V Near):Foot(ANightIsland::At(Near.X,Near.Y)),Up(ANightIsland::Normal(Near.X,Near.Y)){}
    double Under(V P) const
    {
        return FMath::Max(SeaLevel,Foot.Z+((Foot.X-P.X)*Up.X+(Foot.Y-P.Y)*Up.Y)/FMath::Max(.5,Up.Z));
    }
};

struct FCrack
{
    V Knot[Knots];
    double Run[Knots]={};                  // length from the root to each knot
    double From=0.,Girth=1.;               // it opens once the wound reaches this far
};
// What a standing panel shows of the blows it took. The size is the share of its
// strength that is gone, so a look tells how much more it will take.
struct FScar
{
    int Panel=INDEX_NONE;                  // none while the slot is free
    int Seen=0;                            // health of the panel when last read
    uint32 Stamp=0;                        // the latest of a panel takes its next loss
    double Charge=0.,Gain=0.;              // strength lost here, in all and in this frame
    double Reach=0.,Room=4.;               // how far the cracks have run, and space for the bare patch
    double Light=.7;
    float Heat=1.f;
    V Mid=V::ZeroVector,N=V::UpVector,Side=V::ForwardVector,Rise=V::RightVector;   // Side x Rise = N
    C Paint=C::White,Heart=C::White;
    double Lobe[Lobes]={};
    FCrack Lines[CrackCount];
    V Way[Arms];                           // where the long cracks point. The break follows them.

    // A bullet leaves cracks of about 20 cm, the first swing of the hammer 80 cm
    // in stone and over a metre in timber.
    double Goal() const {return 8.+165.*FMath::Pow(FMath::Min(1.,Charge),.8);}
};

// Everything the parts of one blow have in common.
struct FStrike
{
    const FBlow& Blow;
    const FCraft& Kit;
    FRandomStream R;
    FFacet Main;
    bool Loose;
    V N,Core,Shed=V::ZeroVector;           // Core is where the cracks run from
    V Back;                                // through the panel, away from the viewer
    FGround Ground;
    double Pixel;                          // roughly one pixel of a 1080p picture, in centimetres
    double BedEstimate=-1.e12;             // one floor sounding shared by every loose splinter
    double Light=.7;                       // how bright dust hangs here
    const ANightIsland* Isle=nullptr;
    const FScar* Scar=nullptr;             // the wound this break opens up
    TArray<C,TInlineAllocator<64>> Paint;  // coats that came off the panel
    FStrike(const FBlow& In,V Eye)
        :Blow(In),Kit(Craft(In.Kind)),R(In.Seed),Main(Broadside(In)),Loose(In.Loose()),N(Loose?Main.T:In.Out),
         Core(In.Hit),Back(((Eye-In.Hit)|N)<0.?N:-N),Ground(In.Broken?In.Box.Center:In.Hit),Pixel(In.Span*.00104)
    {
        // Loose tiles follow the pitch of the roof before they fall.
        if(In.Kind==ENightPart::Roof)Shed=(Main.T*Main.T.Z-V::UpVector)*420.;
    }
    V Scatter()
    {
        const double A=R.FRandRange(-.94,.94),B=R.FRandRange(-.94,.94);
        return Main.Mid+Main.U*(Main.Long*A)+Main.W*(Main.Wide*B);
    }
    float Fuse(V Spot) const {return float(FMath::Min(.12,(Spot-Core).Size()/CrackSpeed));}
    C Coat(int J) const {return Paint.IsEmpty()?Dye(Kit.Skin[J%3],Kit.Glow):Paint[J%Paint.Num()];}
    C Break() const {return Dye(Kit.Heart,0.f);}
    // Dust has no shading of its own, so it brings the light of the place along.
    C Dust(float Alpha) const
    {
        C Tone=FMath::Lerp(Dye(Kit.Dust),Coat(0),.4f)*float(Light);
        Tone.A=Alpha;
        return Tone;
    }
};

// The outline of one piece on a facet, in the order that faces out. The last
// two corners of a triangle coincide.
struct FPiece
{
    XY Corner[4];
    bool Trim=false;
    XY Middle() const {return (Corner[0]+Corner[1]+Corner[2]+Corner[3])*.25;}
};

struct FShard
{
    V At,Velocity,Axis;        // rests in the wall while Age is negative
    FVector3f Corner[8];       // world oriented, about the centre
    C Skin[2],Heart;           // towards the blow, away from it, and the fresh break
    XY Finish[2];              // roughness and metal of both skins
    double Spin=0.,Land=0.,Rebound=0.,Radius=0.;
    float Rough=.6f,Heat=1.f,Snap=0.f;
    uint32 Grain=0;
    float Age=0.f,Life=1.f,Worth=0.f;

    float Keep() const {return Worth*(1.f-FMath::Max(0.f,Age)/Life);}
    // Motion is solved from age alone: a flight, one bounce and a short slide.
    // Frame rate, a hitch or time spent off screen cannot bend the arc.
    V Place(double T) const
    {
        const double Air=FMath::Min(T,Land),Rest=T-Air;
        const double Carry=FMath::Exp(-AirDrag*Air);
        const double Reach=(1.-Carry)/AirDrag+.6*Carry*(1.-FMath::Exp(-7.*Rest))/7.;
        const double Fall=(Velocity.Z-.5*Weight*Air)*Air;
        const double Hop=FMath::Max(0.,(Rebound-.5*Weight*Rest)*Rest);
        return At+V(Velocity.X*Reach,Velocity.Y*Reach,Fall+Hop);
    }
    double Angle(double T) const
    {
        const double Air=FMath::Min(T,Land);
        return Spin*(Air+.08*(1.-FMath::Exp(-6.*(T-Air))));
    }
    // Drawn in quickly so the opening can be seen through, then whole until the
    // last moment. It leaves from the ground, not out of the air.
    double Size(double T) const
    {
        return (1.-Snap*(1.-FMath::Exp(-T/Reveal)))*(1.-FMath::SmoothStep(double(Life)-.22,double(Life),T));
    }
};

struct FMote
{
    V At,Velocity=V::ZeroVector;
    V Span=V::ZeroVector;      // half length of a stroke, zero for sparks and dust
    C Hue;                     // alpha is the opacity at its brightest
    double Size=1.,Drag=3.,Lift=0.,Pivot=0.;
    double Fore=0.;            // drawn this much nearer the eye, clear of the wall
    float Phase=0.f,Age=0.f,Life=1.f,Worth=0.f;
    float Keep() const {return Worth*(1.f-FMath::Max(0.f,Age)/Life);}
};

// The local player's view. Slope is half the picture width at unit depth.
struct FLens
{
    V Eye,Ahead,Right,Up;
    double Slope=1.,Cone=1.,Skew=1.;

    bool Open(const USceneComponent* Host)
    {
        if(!Host || Dormant(Host))return false;
        const auto* World=Host->GetWorld();
        const auto* PC=World?World->GetFirstPlayerController():nullptr;
        if(!PC || !PC->PlayerCameraManager)return false;
        const auto& Camera=*PC->PlayerCameraManager;
        const FRotationMatrix Basis(Camera.GetCameraRotation());
        Eye=Camera.GetCameraLocation();
        Ahead=Basis.GetUnitAxis(EAxis::X);
        Right=Basis.GetUnitAxis(EAxis::Y);
        Up=Basis.GetUnitAxis(EAxis::Z);
        Slope=FMath::Tan(FMath::DegreesToRadians(.5*FMath::Clamp(double(Camera.GetFOVAngle()),5.,160.)));
        // Wide enough for the corners of a 21:9 picture.
        Cone=1.45*Slope;
        Skew=FMath::Sqrt(1.+Cone*Cone);
        return true;
    }
    bool Sees(V Spot,double Radius) const
    {
        const V Ray=Spot-Eye;
        const double Depth=Ray|Ahead;
        if(Depth<-Radius)return false;
        return Ray.SizeSquared()-Depth*Depth<=FMath::Square(FMath::Max(0.,Depth)*Cone+Radius*Skew);
    }
};

struct FSheet
{
    Reef::FReefMesh Mesh;
    int Used=0,Stale=0;        // slots filled this frame, slots with old corners
    bool Shown=false;

    void Lay(const FRun& Run)
    {
        const int Stride=Forms[Run.Form].Corners,Count=Run.Slots*Stride;
        Mesh.P.Init(V::ZeroVector,Count);
        Mesh.N.Init(V::UpVector,Count);
        Mesh.UV.Init(FVector2D(.6,0.),Count);
        Mesh.Colors.Init(C(0.f,0.f,0.f,0.f),Count);
        for(int K=0;K<Count;K+=Stride)
        {
            if(Run.Form==Brick || Run.Form==Board)
            {
                for(int A=K;A<K+Stride;A+=4)
                {
                    Mesh.Tri(A,A+2,A+1);
                    Mesh.Tri(A,A+3,A+2);
                }
                continue;
            }
            const int Spokes=Run.Form==Glint?4:8;
            for(int J=0;J<Spokes;++J)
            {
                const int A=K+1+J,B=K+1+(J+1)%Spokes;
                Mesh.Tri(K,A,B);
                if(Run.Form==Glint)continue;
                Mesh.Tri(A,A+Spokes,B+Spokes);
                Mesh.Tri(A,B+Spokes,B);
            }
        }
    }
};

// Four wounds. They lie still for most of a match, apart from the debris that
// moves every frame.
struct FPage
{
    Reef::FReefMesh Mesh;
    bool Dirty=false,Shown=false;

    void Lay()
    {
        const int Count=PageScars*ScarPoints;
        Mesh=Reef::FReefMesh();
        Mesh.P.Init(V::ZeroVector,Count);
        Mesh.N.Init(V::UpVector,Count);
        Mesh.UV.Init(XY(.84,0.),Count);
        Mesh.Colors.Init(C(0.f,0.f,0.f,0.f),Count);
        for(int S=0;S<PageScars;++S)
        {
            // Across a crack lie its left lip, the bottom twice and its right lip.
            int K=S*ScarPoints;
            for(int J=0;J<CrackCount;++J,K+=4*Knots)for(int I=0;I<Knots-1;++I)
                for(int A:{K+4*I,K+4*I+2})
                {
                    Mesh.Tri(A+1,A,A+5);
                    Mesh.Tri(A,A+4,A+5);
                }
            for(int J=0;J<Lobes;++J,K+=4)
            {
                Mesh.Tri(K,K+2,K+1);
                Mesh.Tri(K,K+3,K+2);
            }
            for(int J=0;J<Lobes;++J)Mesh.Tri(K,K+1+(J+1)%Lobes,K+1+J);
        }
    }
};

template<class T>
static void Advance(TArray<T>& Pool,float Dt)
{
    for(int J=Pool.Num()-1;J>=0;--J)
    {
        Pool[J].Age+=Dt;
        if(Pool[J].Age>=Pool[J].Life)Pool.RemoveAtSwap(J,1,EAllowShrinking::No);
    }
}

// Frees slots in a full pool, faintest parts first. An event may take its
// first few from anything less worthy, so a late wave of a collapse still
// shows. Beyond that it only gets what is nearly spent. A scan per slot is
// far cheaper than a sort per event when a whole building goes at once.
template<class T>
static int Reserve(TArray<T>& Pool,int Limit,int Want,int Least,float Worth)
{
    int Free=Limit-Pool.Num();
    while(Free<Want && Pool.Num()>0)
    {
        int Pick=0;
        float Faintest=Pool[0].Keep();
        for(int J=1;J<Pool.Num();++J)
        {
            const float Keep=Pool[J].Keep();
            if(Keep>=Faintest)continue;
            Faintest=Keep;
            Pick=J;
        }
        if(Faintest>=Worth*(Free<Least?1.f:.55f))break;
        Pool.RemoveAtSwap(Pick,1,EAllowShrinking::No);
        ++Free;
    }
    return FMath::Clamp(Free,0,Want);
}

class FRubble
{
public:
    FRubble()
    {
        Shards.Reserve(Limits[Brick]);
        for(int Form=Haze;Form<FormCount;++Form)Motes[Form-1].Reserve(Limits[Form]);
    }
    ~FRubble(){if(auto* Mesh=Canvas.Get())Mesh->DestroyComponent();}
    UE_NONCOPYABLE(FRubble)

    void Record(USceneComponent* Root,const FNightBlock& Box,ENightPart Kind,V Hit,V Outward,int Seed,bool Broken,V Wake)
    {
        if(!Anchor.IsValid() || Anchor->GetOwner()!=Root->GetOwner())Anchor=Root;
        int Twins=0;
        for(int J=Blows.Num()-1;J>=0 && Box.Panel!=INDEX_NONE;--J)
        {
            if(Blows[J].Box.Panel!=Box.Panel)continue;
            // One break speaks for every pellet that caused it, and three
            // chips are enough for the rest of a shotgun pattern.
            if(Blows[J].Broken)return;
            if(Broken)Blows.RemoveAtSwap(J,1,EAllowShrinking::No);
            else if(++Twins==3)return;
        }
        if(Blows.Num()>=256)return;
        // The seed lasts a whole match. The spot, to the centimetre that is sent
        // to everyone, keeps two hits on a panel from throwing the same chips.
        const FIntVector Place(FMath::RoundToInt32(Hit.X),FMath::RoundToInt32(Hit.Y),FMath::RoundToInt32(Hit.Z));
        const uint32 Salt=HashCombineFast(uint32(Seed)+7919u*uint32(Blows.Num()),GetTypeHash(Place));
        auto& Blow=Blows.AddDefaulted_GetRef();
        Blow.Box=Box;
        Blow.Box.Extent=Box.Extent.GetAbs().ComponentMax(V(1.));
        Blow.Hit=Hit;
        Blow.Out=Outward.GetSafeNormal();
        Blow.Wake=Wake;
        Blow.Kind=Kind;
        Blow.Seed=int(HashCombineFast(Salt,uint32(Box.Panel)*2u+uint32(Broken)));
        Blow.Broken=Broken;
        if(Broken)
        {
            const V Local=Box.Rotation.UnrotateVector(Hit-Box.Center);
            Blow.Hit=Box.Center+Box.Rotation.RotateVector(Local.BoundToBox(-Blow.Box.Extent,Blow.Box.Extent));
        }
    }

    void Step(float Dt)
    {
        if(Blows.IsEmpty() && Settled() && !Wounded)return;
        FLens Lens;
        if(!Lens.Open(Anchor.Get()) || !Raise())
        {
            // The island is closed or has no viewer. Let go of everything.
            Blows.Reset();
            Shards.Reset();
            for(auto& Pool:Motes)Pool.Reset();
            for(int Slot=0;Slot<ScarCount;++Slot)Heal(Slot);
            Publish();
            return;
        }
        const auto* Isle=Cast<ANightIsland>(Anchor->GetOwner());
        Allowance=30000;
        Soundings=64;
        Advance(Shards,Dt);
        for(auto& Pool:Motes)Advance(Pool,Dt);
        if(Isle)Tend(*Isle,Lens,Dt);
        if(!Blows.IsEmpty())Resolve(Lens,Isle);
        if(Isle)Bury(*Isle);
        int Split=0;
        for(const auto& S:Shards)Split+=S.Grain!=0;
        Fit(Brick,Shards.Num()-Split);
        Fit(Board,Split);
        for(const auto& Shard:Shards)Carve(Shard,Lens);
        for(int Form=Haze;Form<FormCount;++Form)
        {
            const auto& Pool=Motes[Form-1];
            Fit(Form,Pool.Num());
            for(const auto& Mote:Pool)Shine(Mote,Form,Lens);
        }
        Publish();
    }

private:
    TWeakObjectPtr<USceneComponent> Anchor;
    TWeakObjectPtr<UProceduralMeshComponent> Canvas;
    FSheet Sheets[RunCount];
    int Lead[UE_ARRAY_COUNT(Forms)]={};  // first section to fill for each form
    int BoardRoom=0;
    TArray<FBlow> Blows;
    TArray<FShard> Shards;
    TArray<FMote> Motes[FormCount-1];  // every form but the pieces
    FPage Pages[PageCount];
    FScar Scars[ScarCount];
    int Wounded=0;                     // wounds in use
    uint32 Stamps=0;
    int Allowance=0;                   // triangles this frame may still look at
    int Soundings=0;                   // and traces for pieces that need a floor
    V Sunward=V(.637,-.516,.574);

    bool Settled() const
    {
        for(const auto& Pool:Motes)if(!Pool.IsEmpty())return false;
        return Shards.IsEmpty();
    }

    // The first event of a match pays for the buffers, usually a single chip.
    // Nothing is created or recreated once a building starts to fall.
    bool Raise()
    {
        auto* Host=Anchor.Get();
        if(!Host)return false;
        if(auto* Old=Canvas.Get())
        {
            if(Old->GetOwner()==Host->GetOwner())return true;
            Old->DestroyComponent();
        }
        auto* Mesh=Reef::Make<UProceduralMeshComponent>(Host);
        Mesh->SetWorldTransform(FTransform::Identity);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        Mesh->bUseAsOccluder=false;
        for(int J=0;J<RunCount;++J)
        {
            auto& Sheet=Sheets[J];
            Sheet=FSheet();
            Sheet.Lay(Runs[J]);
            Sheet.Mesh.Section(Mesh,J,Forms[Runs[J].Form].Finish);
            Mesh->SetMeshSectionVisible(J,false);
        }
        // Occlusion results lag a frame or two behind a component that jumps
        // across the map, and would swallow the flash. Bounds over the whole
        // island avoid that test. Anything off screen is dropped here instead.
        constexpr double Edge=NightReach::Half;
        Reef::FReefMesh Shoal;
        for(V Corner:{V(-Edge,-Edge,-1000.),V(Edge,Edge,20000.),V(-Edge,Edge,-1000.)})
            Shoal.Vertex(Corner,V::UpVector,Reef::FPaint(0xffffff));
        Shoal.Tri(0,1,2);
        Shoal.Section(Mesh,RunCount,TEXT("Lacquer"));
        Mesh->SetMeshSectionVisible(RunCount,false);

        for(FScar& Scar:Scars)Scar.Panel=INDEX_NONE;
        Wounded=0;
        for(int J=0;J<PageCount;++J)
        {
            FPage& Page=Pages[J];
            Page.Lay();
            Page.Mesh.Section(Mesh,FirstPage+J,TEXT("Lacquer"));
            Page.Dirty=Page.Shown=false;
            Mesh->SetMeshSectionVisible(FirstPage+J,false);
            // From here on an empty channel means unchanged.
            Page.Mesh.I.Empty();
            Page.Mesh.UV.Empty();
        }
        TArray<UDirectionalLightComponent*> Lamps;
        Host->GetOwner()->GetComponents(Lamps);
        const UDirectionalLightComponent* Sun=nullptr;
        for(const auto* Lamp:Lamps)if(!Sun || Lamp->Intensity>Sun->Intensity)Sun=Lamp;
        if(Sun)Sunward=-Sun->GetForwardVector();
        Canvas=Mesh;
        return true;
    }

    void Fold(int Slot)
    {
        FPage& Page=Pages[Slot/PageScars];
        const int K=Slot%PageScars*ScarPoints;
        for(int J=0;J<ScarPoints;++J)Page.Mesh.P[K+J]=V::ZeroVector;
        Page.Dirty=true;
    }
    void Heal(int Slot)
    {
        if(Scars[Slot].Panel==INDEX_NONE)return;
        Scars[Slot].Panel=INDEX_NONE;
        --Wounded;
        Fold(Slot);
    }
    // The oldest mark, protecting the panel currently being worked on.
    // Otherwise a second distant hit repeatedly erases its own first hit.
    int Vacate(int Panel)
    {
        int Pick=0;
        uint32 Oldest=0;
        for(int J=0;J<ScarCount;++J)
        {
            if(Scars[J].Panel==INDEX_NONE)return J;
            if(Scars[J].Panel==Panel)continue;
            const uint32 Ticks=Stamps-Scars[J].Stamp;
            if(Ticks>=Oldest){Oldest=Ticks;Pick=J;}
        }
        Heal(Pick);
        return Pick;
    }
    double Daylight(const ANightIsland& Isle,V Spot) const
    {
        const UWorld* World=Isle.GetWorld();
        const bool Shade=!World || World->LineTraceTestByObjectType(Spot,Spot+Sunward*2600.,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(NightDaylight),false));
        return Shade?.36:.92;
    }

    // Start in the tightest section that holds everything, so a chip never
    // uploads the buffers of a collapse.
    void Fit(int Form,int Count)
    {
        bool Found=false;
        for(int J=0;J<RunCount;++J)
        {
            if(Runs[J].Form!=Form || (Found && Runs[J].Slots<Count))continue;
            Lead[Form]=J;
            Found=true;
        }
    }
    int Claim(int Form,FSheet*& Sheet)
    {
        for(int J=0;J<RunCount;++J)
        {
            const int Index=(Lead[Form]+J)%RunCount;
            if(Runs[Index].Form!=Form || Sheets[Index].Used==Runs[Index].Slots)continue;
            Sheet=&Sheets[Index];
            return Sheet->Used++*Forms[Form].Corners;
        }
        return INDEX_NONE;
    }
#if !UE_BUILD_SHIPPING
    // Inspect the animated mesh before the section upload. Quads use
    // independent normal and colour vertices. Each edge of a closed board
    // must therefore have an exact reversed edge on the adjacent face.
    static bool Study()
    {
        static const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("NightBreakStudy"));
        return Trace;
    }
    static void CheckWood(const Reef::FReefMesh& Mesh,int Used)
    {
        int Flipped=0,Seam=0,Invalid=0;
        constexpr int Stride=Forms[Board].Corners;
        for(int Base=0;Base<Used*Stride;Base+=Stride)
        {
            for(int I=0;I<Stride;++I)
            {
                const V& A=Mesh.P[Base+I];
                const V& Normal=Mesh.N[Base+I];
                const int Next=(I%4==3?I-3:I+1);
                const V& B=Mesh.P[Base+Next];
                if(A.ContainsNaN() || Normal.ContainsNaN() || !Normal.IsNormalized())++Invalid;
                if(!(I%4))
                {
                    const V& D=Mesh.P[Base+I+2];
                    const V& E=Mesh.P[Base+I+3];
                    Flipped+=(((B-A)^(D-A))|Normal)<=1.e-8;
                    Flipped+=(((D-A)^(E-A))|Normal)<=1.e-8;
                }
                int Twin=0;
                for(int J=0;J<Stride;++J)
                {
                    if(Mesh.P[Base+J]!=B)continue;
                    if(Mesh.P[Base+(J%4==3?J-3:J+1)]==A)++Twin;
                }
                Seam+=Twin!=1;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Night cut boards %d triangles %d invalid %d flipped %d seams %d"),
            Used,Used*Stride/2,Invalid,Flipped,Seam);
    }
#endif

    void Publish()
    {
        auto* Mesh=Canvas.Get();
        for(int J=0;J<RunCount;++J)
        {
            auto& Sheet=Sheets[J];
            const int Used=Sheet.Used;
            Sheet.Used=0;
            if(!Mesh)continue;
            if(Used>0)
            {
#if !UE_BUILD_SHIPPING
                if(Runs[J].Form==Board && Study())CheckWood(Sheet.Mesh,Used);
#endif
                // Fold whatever an earlier frame left in the spare slots.
                auto& P=Sheet.Mesh.P;
                const int Stride=Forms[Runs[J].Form].Corners;
                for(int K=Used*Stride;K<Sheet.Stale*Stride;++K)P[K]=P[0];
                Sheet.Stale=Used;
                Mesh->UpdateMeshSection_LinearColor(J,P,Sheet.Mesh.N,Sheet.Mesh.UV,Sheet.Mesh.Colors,{},false);
            }
            if(Sheet.Shown==(Used>0))continue;
            Sheet.Shown=Used>0;
            Mesh->SetMeshSectionVisible(J,Sheet.Shown);
        }
        for(int J=0;J<PageCount && Mesh;++J)
        {
            FPage& Page=Pages[J];
            bool Busy=false;
            for(int S=0;S<PageScars;++S)Busy|=Scars[J*PageScars+S].Panel!=INDEX_NONE;
            if(Busy && Page.Dirty)
            {
                Mesh->UpdateMeshSection_LinearColor(FirstPage+J,Page.Mesh.P,Page.Mesh.N,Page.Mesh.UV,Page.Mesh.Colors,{},false);
                Page.Dirty=false;
            }
            if(Page.Shown==Busy)continue;
            Page.Shown=Busy;
            Mesh->SetMeshSectionVisible(FirstPage+J,Busy);
        }
    }

    // Plans a wound flat and lays it on the triangles the panel is drawn with.
    // Cracks end where those do, at a window, a frame or the edge. It fails where
    // there is no surface behind the collision, or too much of it to look through.
    bool Engrave(FScar& Scar,const FBlow& Blow,const ANightIsland& Isle)
    {
        const FProcMeshSection* Panel=Drawn(&Isle,Blow.Box.Panel);
        if(!Panel || Panel->ProcIndexBuffer.Num()/3>FMath::Min(Thorough,Allowance))return false;
        const FCraft& Kit=Craft(Blow.Kind);
        FFacet F=Struck(Blow);
        const V Offset=Blow.Hit-F.Mid;
        double Room=FMath::Min(F.Long-FMath::Abs(Offset|F.U),F.Wide-FMath::Abs(Offset|F.W));
        F.Mid=Blow.Hit;
        FRandomStream R(Blow.Seed^0x5ca8d);

        // Short steps near the blow and long ones at the tip, never quite straight,
        // and stretched along the grain.
        static constexpr double Steps[Knots-1]={.16,.22,.28,.34};
        constexpr double Longest=173.;
        const double Cross=FMath::Lerp(.5,1.,FMath::Min(1.,Kit.Fork));
        XY Plan[CrackCount][Knots];
        auto Walk=[&](XY* Path,XY Root,double Angle,double Length)
        {
            Path[0]=Root;
            for(int J=1;J<Knots;++J)
            {
                const double Bent=Angle+(J%2?1.:-1.)*R.FRandRange(.06f,.34f);
                Path[J]=Path[J-1]+XY(FMath::Cos(Bent),Cross*FMath::Sin(Bent))*(Length*Steps[J-1]);
            }
        };
        const double Start=R.FRandRange(0.f,6.28f);
        for(int J=0;J<Arms;++J)
        {
            const double Angle=Start+UE_DOUBLE_TWO_PI*(J+R.FRandRange(-.28f,.28f))/Arms;
            Walk(Plan[J],XY::ZeroVector,Angle,Longest*R.FRandRange(.6f,1.f));
        }
        int Stems[CrackCount][2]={},Joint[CrackCount]={};
        for(int J=0;J<Forks;++J)
        {
            const int Line=Arms+J,Stem=(3*J+1)%Arms,At=2+J%2;
            const XY Ahead=Plan[Stem][At]-Plan[Stem][At-1];
            const double Turn=(J%2?1.:-1.)*R.FRandRange(.5f,.95f);
            Walk(Plan[Line],Plan[Stem][At],FMath::Atan2(Ahead.Y/Cross,Ahead.X)+Turn,Longest*R.FRandRange(.2f,.34f));
            Stems[Line][0]=Stems[Line][1]=Stem;
            Joint[Line]=At;
        }
        for(int J=0;J<Ties;++J)
        {
            const int Line=Arms+Forks+J,Stem=2*J%Arms,Next=(Stem+1)%Arms,At=2+J%2;
            for(int I=0;I<Knots;++I)
            {
                const double T=double(I)/(Knots-1),Bow=I%(Knots-1)?double(R.FRandRange(.9f,1.06f)):1.;
                Plan[Line][I]=(Plan[Stem][At]*(1.-T)+Plan[Next][At]*T)*Bow;
            }
            Stems[Line][0]=Stem;
            Stems[Line][1]=Next;
            Joint[Line]=At;
        }

        FSpot Spots[CrackCount*Knots+1];
        for(int J=0;J<CrackCount*Knots;++J)Spots[J].At=Plan[J/Knots][J%Knots];
        const FSpot& Centre=Spots[CrackCount*Knots];
        if(!Probe(&Isle,Blow.Box.Panel,F,MakeArrayView(Spots),-16.,26.,Thorough,Allowance) || !Centre.Has(0))return false;

        const double Lift=Blow.Kind==ENightPart::Roof?2.6:1.1;
        for(int J=0;J<CrackCount;++J)
        {
            FCrack& Line=Scar.Lines[J];
            const FSpot* Path=Spots+J*Knots;
            bool Holds=Path[0].Has(0);
            for(int I=0;I<Knots;++I)
            {
                if(I && Holds)Holds=Path[I].Has(0) && FMath::Abs(Path[I].Depth[0]-Path[I-1].Depth[0])<6.;
                if(I && !Holds)
                {
                    Line.Knot[I]=Line.Knot[I-1];
                    Line.Run[I]=Line.Run[I-1];
                    continue;
                }
                Line.Knot[I]=F.Mid+F.U*Path[I].At.X+F.W*Path[I].At.Y+F.T*((Holds?Path[I].Depth[0]:0.)+Lift);
                Line.Run[I]=I?Line.Run[I-1]+V::Distance(Line.Knot[I],Line.Knot[I-1]):0.;
            }
            if(J<Arms)
            {
                // The bare patch keeps clear of a window as well.
                Room=FMath::Min(Room,FMath::Max(8.,Line.Run[Knots-1]));
                Scar.Way[J]=(F.U*Plan[J][2].X+F.W*Plan[J][2].Y).GetSafeNormal();
                continue;
            }
            // A fork opens as its stem runs past, a tie once both have. Neither
            // does if a stem stopped short.
            double Passed=0.;
            for(int Stem:Stems[J])
            {
                const double* Run=Scar.Lines[Stem].Run+Joint[J];
                Passed=FMath::Max(Passed,Run[0]>Run[-1]?Run[0]:1.e9);
            }
            const bool Fork=J<Arms+Forks;
            Line.From=Fork?Passed:1.1*Passed;
            Line.Girth=Fork?.62:.55;
        }
        Scar.Mid=F.Mid+F.T*(Centre.Depth[0]+Lift);
        Scar.N=F.T;
        Scar.Side=F.U;
        Scar.Rise=F.W;
        Scar.Room=FMath::Max(4.,Room);
        Scar.Heart=Dye(Kit.Heart,0.f);
        Scar.Paint=Centre.Paint[0];
        Scar.Light=Daylight(Isle,Blow.Hit+F.T*30.);
        for(double& Edge:Scar.Lobe)Edge=R.FRandRange(.78f,1.18f);
        return true;
    }

    // The wound a blow lands in. Shots close together widen the same one and a
    // panel shows three at most, so a burst never turns a wall into noise.
    int Wound(const FBlow& Blow,const ANightIsland& Isle,V Eye)
    {
        const int Id=Blow.Box.Panel;
        if(Blow.Loose() || !Isle.Architecture.IsLive(Id) || V::DistSquared(Blow.Hit,Eye)>FMath::Square(5200.))return INDEX_NONE;
        const FNightPanel& Panel=Isle.Architecture.Panels[Id];
        if(Panel.Section==INDEX_NONE)return INDEX_NONE;    // a tree or a boulder
        int Slot=INDEX_NONE,Count=0;
        double Spent=0.,Nearest=1.e12;
        for(int J=0;J<ScarCount;++J)
        {
            const FScar& Old=Scars[J];
            if(Old.Panel!=Id)continue;
            ++Count;
            Spent+=Old.Charge;
            const double Gap=V::DistSquared(Old.Mid,Blow.Hit);
            if((Old.N|Blow.Out)<.7 || Gap>=Nearest)continue;
            Nearest=Gap;
            Slot=J;
        }
        if(Slot==INDEX_NONE || (Count<3 && Nearest>FMath::Square(85.)))
        {
            FScar Fresh;
            if(Engrave(Fresh,Blow,Isle))
            {
                Fresh.Panel=Id;
                Fresh.Seen=Panel.Remaining;
                Fresh.Charge=Fresh.Gain=FMath::Max(0.,1.-double(Panel.Remaining)/FMath::Max(1,Panel.Strength)-Spent);
                Fresh.Heat=Fresh.Gain>.2?1.f:.6f;
                Fresh.Reach=.5*Fresh.Goal();
                Slot=Vacate(Id);
                Scars[Slot]=Fresh;
                ++Wounded;
            }
        }
        if(Slot!=INDEX_NONE)Scars[Slot].Stamp=++Stamps;
        return Slot;
    }

    // Reads the health of every marked panel, so the cracks tell the truth in
    // whatever order a guest hears of the blow and of the damage. A rematch makes
    // a panel whole again, and its wounds close.
    void Tend(const ANightIsland& Isle,const FLens& Lens,float Dt)
    {
        const FNightArchitecture& House=Isle.Architecture;
        for(FBlow& Blow:Blows)if(!Blow.Broken)Blow.Scar=Wound(Blow,Isle,Lens.Eye);
        for(int J=0;J<ScarCount;++J)
        {
            FScar& Scar=Scars[J];
            if(!House.IsLive(Scar.Panel))continue;
            const FNightPanel& Panel=House.Panels[Scar.Panel];
            if(Panel.Remaining>Scar.Seen)
            {
                Heal(J);
                continue;
            }
            if(Panel.Remaining<Scar.Seen)
            {
                bool Latest=true;
                for(const FScar& Other:Scars)
                    if(Other.Panel==Scar.Panel && Other.Stamp>Scar.Stamp)Latest=false;
                const double Loss=double(Scar.Seen-Panel.Remaining)/FMath::Max(1,Panel.Strength);
                Scar.Seen=Panel.Remaining;
                if(Latest)
                {
                    Scar.Charge+=Loss;
                    Scar.Gain+=Loss;
                    Scar.Heat=FMath::Max(Scar.Heat,Loss>.2?1.f:.6f);
                }
            }
            const double Goal=Scar.Goal();
            if(Scar.Heat<=0.f && Scar.Reach==Goal)continue;
            const double Next=Goal+(Scar.Reach-Goal)*FMath::Exp(-double(Dt)/.026);
            Scar.Reach=FMath::Abs(Next-Goal)<.4?Goal:Next;
            Scar.Heat=Scar.Heat<.02f?0.f:Scar.Heat*float(FMath::Exp(-double(Dt)/.15));
            Etch(J);
        }
        for(FBlow& Blow:Blows)if(Blow.Scar!=INDEX_NONE)Blow.Bite=Scars[Blow.Scar].Gain;
    }

    // Once the pieces have taken over from the cracks.
    void Bury(const ANightIsland& Isle)
    {
        for(int J=0;J<ScarCount;++J)
        {
            Scars[J].Gain=0.;
            if(!Isle.Architecture.IsLive(Scars[J].Panel))Heal(J);
        }
    }

    const FScar* Marked(const FBlow& Blow) const
    {
        const FScar* Best=nullptr;
        double Nearest=FMath::Square(150.);
        for(const FScar& Scar:Scars)
        {
            const double Gap=V::DistSquared(Scar.Mid,Blow.Hit);
            if(Scar.Panel==INDEX_NONE || Scar.Panel!=Blow.Box.Panel || Gap>=Nearest)continue;
            Nearest=Gap;
            Best=&Scar;
        }
        return Best;
    }

    // Cracks are cut as a V, pale at the lips for a dark wall and dark at the
    // bottom for a pale one, with a side in the light and a side out of it.
    void Etch(int Slot)
    {
        const FScar& Scar=Scars[Slot];
        FPage& Page=Pages[Slot/PageScars];
        Page.Dirty=true;
        int K=Slot%PageScars*ScarPoints;
        auto Put=[&](V Spot,V Normal,const C& Tint)
        {
            Page.Mesh.P[K]=Spot;
            Page.Mesh.N[K]=Normal;
            Page.Mesh.Colors[K++]=Tint;
        };
        const C Lip=Heated(Scar.Heart,Scar.Heat),Pit=Heated(Dye(0x2a1524,0.f),.85*Scar.Heat);
        for(const FCrack& Line:Scar.Lines)
        {
            const double Length=FMath::Min(Scar.Reach-Line.From,Line.Run[Knots-1]);
            const double Wide=Line.Girth*(.55+.021*Scar.Reach);
            for(int J=0;J<Knots;++J)
            {
                if(Length<1.)
                {
                    for(int I=0;I<4;++I)Put(Scar.Mid,Scar.N,Pit);
                    continue;
                }
                // Knots ahead of the tip wait in it.
                V Spot=Line.Knot[J];
                double Along=Line.Run[J];
                if(Along>Length)
                {
                    int Next=1;
                    while(Line.Run[Next]<Length)++Next;
                    const double T=(Length-Line.Run[Next-1])/FMath::Max(.01,Line.Run[Next]-Line.Run[Next-1]);
                    Spot=Line.Knot[Next-1]+(Line.Knot[Next]-Line.Knot[Next-1])*T;
                    Along=Length;
                }
                const V Way=(Line.Knot[FMath::Min(J+1,Knots-1)]-Line.Knot[FMath::Max(J-1,0)]).GetSafeNormal(UE_SMALL_NUMBER,Scar.Side);
                const V Across=(Scar.N^Way).GetSafeNormal();
                const V Half=Across*(Wide*FMath::Pow(FMath::Max(0.,1.-Along/Length),.7));
                const V Left=Scar.N*.6-Across*.8,Right=Scar.N*.6+Across*.8;
                Put(Spot+Half,Left,Lip);
                Put(Spot,Left,Pit);
                Put(Spot,Right,Pit);
                Put(Spot-Half,Right,Lip);
            }
        }
        // The bare patch, with a bevel that leans in all around.
        const double Bare=FMath::Min(Scar.Room,1.+.21*Scar.Reach);
        const V Mid=Scar.Mid+Scar.N*.7;
        auto Around=[&](int J,double Share)
        {
            const double A=UE_DOUBLE_TWO_PI*J/Lobes;
            return (Scar.Side*FMath::Cos(A)+Scar.Rise*FMath::Sin(A))*(Bare*Share*Scar.Lobe[J%Lobes]);
        };
        const C Wall=Heated(Scar.Heart*.8f,.6*Scar.Heat),Bed=Heated(Scar.Heart*.5f,.5*Scar.Heat);
        for(int J=0;J<Lobes;++J)
        {
            const V A=Around(J,1.),B=Around(J+1,1.);
            const V Slope=(Scar.N*.55-(A+B).GetSafeNormal()*.83).GetSafeNormal();
            Put(Mid+A,Slope,Lip);
            Put(Mid+B,Slope,Lip);
            Put(Mid+Around(J+1,.68),Slope,Wall);
            Put(Mid+Around(J,.68),Slope,Wall);
        }
        Put(Mid,Scar.N,Bed);
        for(int J=0;J<Lobes;++J)Put(Mid+Around(J,.68),Scar.N,Bed);
    }

    // A split board has two painted faces, narrow edges of exposed
    // heartwood and two ends that shear along the grain. Adjacent bands
    // share their end points. The same teeth are cut through both faces.
    // All offsets come from the piece and stay fixed while it tumbles.
    static void SplitBoard(Reef::FReefMesh& Mesh,int K,const V* Corner,const C* Tints,const XY* Finish,
                           uint32 Grain,double Open)
    {
        [[maybe_unused]] const int First=K;
        auto Band=[&](V A,V B,V D,V E,int Face,float Light)
        {
            const V Normal=((B-A)^(E-A)).GetSafeNormal();
            C Tone=Tints[Face]*Light;
            Tone.A=Tints[Face].A;
            for(const V& Pt:{A,B,D,E})
            {
                Mesh.P[K]=Pt;
                Mesh.N[K]=Normal;
                Mesh.UV[K]=Finish[Face];
                Mesh.Colors[K++]=Tone;
            }
        };
        // Break the left and right ends at different fibres. Use the same
        // grain for both depths so a tooth has a closed, lit end.
        constexpr double Across[]={0.,.22,.304,.55,.687,1.};
        static_assert(UE_ARRAY_COUNT(Across)==Strips+1);
        V Row[2][4];
        const bool Flip=(Grain&1u)!=0;
        for(int J=0;J<=Strips;++J)
        {
            const int L=J%2;
            auto& Slice=Row[L];
            // Each board has a different set of splits. A long strip can
            // lose a single corner or carry three thin tongues of fibre.
            const uint32 Salt=HashCombineFast(Grain,uint32(J)*0x9e3779b9u);
            const double Edge=Flip?1.-Across[Strips-J]:Across[J];
            const double Shift=(J==0 || J==Strips)?0.:.003*(int(Salt&15u)-7);
            const double T=Edge+Shift;
            const double Bite=.074+.017*double((Salt>>5)&7u);
            const double Split=.103+.021*double((Salt>>12)&7u);
            const int Shape=(Grain>>25)&3u;
            const int Tooth=(Grain>>23)&1u;
            const bool Catch=Shape==0?(J==2+Tooth || J==5):Tooth==L;
            const bool Cut=Shape==1?(J==3-Tooth || J==0):int((Grain>>21)&1u)==L;
            const double Left=Open*(Catch?Bite:.005*(1+((Salt>>16)&7u)));
            const double Right=Open*(Cut?Split:.006*(1+((Salt>>19)&7u)));
            for(int Side=0;Side<2;++Side)
            {
                const V* Face=Corner+Side*4;
                const V A=FMath::Lerp(Face[0],Face[3],T);
                const V B=FMath::Lerp(Face[1],Face[2],T);
                Slice[Side?3:0]=FMath::Lerp(A,B,Left);
                Slice[Side?2:1]=FMath::Lerp(B,A,Right);
            }
            if(J==0)
            {
                Band(Slice[3],Slice[2],Slice[1],Slice[0],2,.86f);
                continue;
            }
            const auto& Prev=Row[1-L];
            const float Tone=.906f+.029f*float((Salt>>10)&7u);
            Band(Prev[0],Prev[1],Slice[1],Slice[0],0,Tone);
            Band(Prev[1],Prev[2],Slice[2],Slice[1],2,L?.92f:.69f);
            Band(Prev[2],Prev[3],Slice[3],Slice[2],1,Tone);
            Band(Prev[3],Prev[0],Slice[0],Slice[3],2,L?.73f:1.04f);
            if(J==Strips)Band(Slice[1],Slice[2],Slice[3],Slice[0],2,.94f);
        }
        checkSlow(K-First==Forms[Board].Corners);
    }

    void Carve(const FShard& S,const FLens& Lens)
    {
        const double T=FMath::Max(0.,double(S.Age));
        const V P=S.Place(T);
        // A board that passes the camera shrinks away before it fills the view.
        const double Size=S.Size(T)*FMath::SmoothStep(90.,240.,(P-Lens.Eye).Size());
        if(Size<.02 || !Lens.Sees(P,S.Radius))return;
        FSheet* Sheet=nullptr;
        int K=Claim(S.Grain?Board:Brick,Sheet);
        if(!Sheet)return;
        const FQuat Turn(S.Axis,S.Angle(T));
        const V X=Turn.GetAxisX()*Size,Y=Turn.GetAxisY()*Size,Z=Turn.GetAxisZ()*Size;
        V Corner[8];
        for(int J=0;J<8;++J)Corner[J]=P+X*S.Corner[J].X+Y*S.Corner[J].Y+Z*S.Corner[J].Z;
        // The faces keep their paint and only warm a little as the crack arrives,
        // so it is plainly the same wall. The gold is in the joints and on the
        // broken edges, which cool last.
        const double Pop=S.Age<0.f?FMath::Lerp(.35,1.,FMath::Exp(S.Age/.02)):FMath::Exp(-T/.055);
        const C Tint[]={Heated(S.Skin[0],.2*S.Heat*Pop),Heated(S.Skin[1],.2*S.Heat*Pop),
                        Heated(S.Heart,S.Heat*FMath::Exp(-T/.2))};
        const XY Finish[]={S.Finish[0],S.Finish[1],XY(S.Rough,0.)};
        auto& Mesh=Sheet->Mesh;
        if(S.Grain)
        {
            SplitBoard(Mesh,K,Corner,Tint,Finish,S.Grain,.18+.82*FMath::SmoothStep(0.,.09,T));
            return;
        }
        for(int Face=0;Face<6;++Face)
        {
            const uint8* Pick=Sides[Face];
            const V& A=Corner[Pick[0]];
            const V Normal=((Corner[Pick[1]]-A)^(Corner[Pick[2]]-A)).GetSafeNormal();
            for(int J=0;J<4;++J,++K)
            {
                Mesh.P[K]=Corner[Pick[J]];
                Mesh.N[K]=Normal;
                Mesh.UV[K]=Finish[FMath::Min(Face,2)];
                Mesh.Colors[K]=Tint[FMath::Min(Face,2)];
            }
        }
    }

    void Shine(const FMote& M,int Form,const FLens& Lens)
    {
        if(M.Age<0.f)return;
        const bool Stroke=!M.Span.IsZero();
        const double T=M.Age,Left=1.-T/M.Life;
        const double Carry=FMath::Exp(-M.Drag*T);
        V P=M.At+M.Velocity*((1.-Carry)/M.Drag)+V(0,0,.5*M.Lift*T*T);
        V Long=M.Span;
        double Wide=M.Size,Alpha=M.Hue.A*Left;
        if(Stroke)
        {
            // Strokes race out along their length, then thin as they fade.
            Long*=1.-.75*FMath::Exp(-T/.03);
            P+=Long*M.Pivot;
            Wide*=.35+.65*Left;
        }
        else if(Form==Cloud)
        {
            Wide*=1.-.68*FMath::Exp(-T/.06);
            Alpha*=FMath::Sqrt(Left);
        }
        else if(Form==Haze)
        {
            // It rolls up out of nothing, hangs for a moment and thins.
            Wide*=1.25-.75*FMath::Exp(-T/.14);
            Alpha*=Left*FMath::Min(1.,T/.04);
        }
        else
        {
            Long=(M.Velocity*Carry+V(0,0,M.Lift*T))*.02;
            if(M.Lift>0.)
            {
                P+=V(FMath::Cos(M.Phase),FMath::Sin(M.Phase),0.)*(26.*T*FMath::Sin(5.5*T+M.Phase));
                Alpha*=.74+.26*FMath::Sin(M.Phase+37.*T);
            }
        }
        const V Ray=P-Lens.Eye;
        const double Range=Ray.Size();
        Alpha*=Form==Glint?FMath::SmoothStep(120.,340.,Range):FMath::SmoothStep(170.,480.,Range);
        if(Form==Haze)
        {
            // Never thick around the reticle, where an opponent may be standing.
            const double Depth=FMath::Max(1.,Ray|Lens.Ahead);
            const double Off=FMath::Sqrt(FMath::Max(0.,Range*Range-Depth*Depth))/(Depth*Lens.Slope);
            Alpha*=.25+.75*FMath::SmoothStep(.08,.4,Off);
        }
        if(Alpha<.004 || !Lens.Sees(P,Wide+Long.Size()))return;
        V Lat;
        const double Stretch=Long.Size();
        if(Stretch>Wide)
        {
            Lat=(Long^Ray).GetSafeNormal(UE_SMALL_NUMBER,Lens.Right)*Wide;
            if(!Stroke)Long*=1.+Wide/Stretch;
        }
        else
        {
            const double Sin=FMath::Sin(double(M.Phase)),Cos=FMath::Cos(double(M.Phase));
            Long=(Lens.Up*Cos+Lens.Right*Sin)*Wide;
            Lat=(Lens.Right*Cos-Lens.Up*Sin)*Wide;
        }
        // Along the sight line, so it keeps its place in the picture.
        P-=Ray*(FMath::Min(M.Fore,.3*Range)/Range);
        FSheet* Sheet=nullptr;
        int K=Claim(Form,Sheet);
        if(!Sheet)return;
        auto& Mesh=Sheet->Mesh;
        C Core=M.Hue;
        Core.A=float(Alpha);
        // Light reddens towards its edge. Dust keeps its colour and only clears.
        const C Rim=Core*(Form==Haze?C(1.f,1.f,1.f,0.f):C(1.f,.72f,.4f,0.f));
        auto Put=[&](V Spot,C Tint)
        {
            Mesh.P[K]=Spot;
            Mesh.Colors[K++]=Tint;
        };
        Put(P,Core);
        if(Form==Glint)
        {
            Put(P+Long,Rim);
            Put(P+Lat,Rim);
            Put(P-Long,Rim);
            Put(P-Lat,Rim);
            return;
        }
        // Cosines by eighths of a turn. Six steps ahead gives the sine.
        static constexpr double Eighth[]={1.,.70710678,0.,-.70710678,-1.,-.70710678,0.,.70710678};
        C Body=Core;
        Body.A*=.68f;
        for(int J=0;J<8;++J)
            Put(P+Long*(.56*Eighth[J])+Lat*(.56*Eighth[(J+6)%8]),Body);
        for(int J=0;J<8;++J)
        {
            const double Edge=Stroke?1.:1.+.11*FMath::Sin(M.Phase+2.4*J);
            Put(P+Long*(Edge*Eighth[J])+Lat*(Edge*Eighth[(J+6)%8]),Rim);
        }
    }

    // Rank everything that happened since the last frame, then hand out the
    // budget. What was struck comes first. What fell with it shares the rest
    // by one factor and opens into fewer, larger pieces, down to one slab per
    // wall, so a collapse loses detail evenly instead of losing walls.
    void Resolve(const FLens& Lens,const ANightIsland* Isle)
    {
        // Assign the cut when the plank is born. It keeps its silhouette
        // if the lens moves or the next panel collapses over it.
        BoardRoom=Capacity(Board);
        for(const auto& S:Shards)if(S.Grain)--BoardRoom;
        double Demand[2][FormCount]={};    // struck, then fallen
        int Crowd[2]={};
        for(auto& Blow:Blows)
        {
            const int Group=Blow.Loose()?1:0;
            const V Spot=Blow.Broken?Blow.Box.Center:Blow.Hit;
            const double Radius=Blow.Broken?Blow.Box.Extent.Size():14.;
            Blow.Span=FMath::Max(60.,(Spot-Lens.Eye).Size()*Lens.Slope);
            const bool Seen=Lens.Sees(Spot,Radius+(Blow.Broken?240.:60.));
            const double Apparent=FMath::Min(1.,(Blow.Broken?3.:40.)*Radius/Blow.Span);
            const float Rank=!Blow.Broken?.5f:Group==0?2.f:1.6f;
            Blow.Worth=Rank*(Seen?1.f:.35f)*float(.3+.7*Apparent);
            double Detail=FMath::Max(Blow.Broken?.34:.5,FMath::Sqrt(Apparent));
            // A wall may still be falling when the player turns round. A chip
            // out of view, or smaller than a few pixels, is never missed.
            if(Blow.Broken)Detail*=(Seen?1.:.6)*(Group==0?1.:.7);
            else if(!Seen || Apparent<.07)Detail=0.;
            // A swing of the hammer throws far more than a bullet. If the damage
            // isn't known yet the hit counts as something in between.
            const double Force=Blow.Bite>0.?FMath::Clamp(Blow.Bite/.3,.15,1.):.5;
            const double Full[FormCount]={Blow.Broken?(Group==0?1.7:1.2)*Blow.Pieces():4.+9.*Force,
                                          Blow.Broken?9.:1.+2.*Force,
                                          Blow.Broken && Group==0 && Seen?5.:0.,
                                          Blow.Broken?26.:5.+6.*Force};
            for(int J=0;J<FormCount;++J)
            {
                // The flash and the strokes around it only make sense as a set.
                Blow.Want[J]=Full[J]*(J==Cloud?1.:Detail);
                if(Blow.Broken)Demand[Group][J]+=Blow.Want[J];
            }
            if(Blow.Broken)++Crowd[Group];
        }
        double Share[2][FormCount]={};
        int Floor[2][FormCount]={};
        for(int J=0;J<FormCount;++J)
        {
            const double First=FMath::Min(Demand[0][J],FMath::Max(.5*Limits[J],Limits[J]-Demand[1][J]));
            const double Room[]={First,Limits[J]-First};
            const int Fewest=J==Cloud?0:1,Enough=J==Brick || J==Glint?4:Fewest;
            for(int K=0;K<2;++K)
            {
                Share[K][J]=FMath::Min(1.,Room[K]/FMath::Max(1.,Demand[K][J]));
                Floor[K][J]=FMath::Clamp(int(Room[K]/FMath::Max(1,Crowd[K])),Fewest,Enough);
            }
        }
        Blows.Sort([](const FBlow& A,const FBlow& B){return A.Worth>B.Worth;});
        for(const auto& Blow:Blows)
        {
            if(Blow.Want[Brick]<=0.)continue;
            const int Group=Blow.Loose()?1:0;
            int Count[FormCount]={},Total=0;
            for(int J=0;J<FormCount;++J)
            {
                // Walls round down, or the first would use up the last one's share.
                const int Least=Blow.Broken?Floor[Group][J]:0;
                const int Want=Blow.Broken?FMath::Max(Least,int(Blow.Want[J]*Share[Group][J])):
                                           FMath::RoundToInt32(Blow.Want[J]);
                Count[J]=J==Brick?Reserve(Shards,Limits[J],Want,Least,Blow.Worth):
                                  Reserve(Motes[J-1],Limits[J],Want,Least,Blow.Worth);
                Total+=Count[J];
            }
            if(Total==0)continue;
            FStrike K(Blow,Lens.Eye);
            K.Isle=Isle;
            if(!Blow.Broken)
            {
                if(Blow.Scar!=INDEX_NONE)
                {
                    K.Light=Scars[Blow.Scar].Light;
                    K.Paint.Add(Scars[Blow.Scar].Paint);
                }
                Nick(K,Count);
                continue;
            }
            if(Isle && !K.Loose)
            {
                K.Light=Daylight(*Isle,Blow.Hit+K.N*40.);
                K.Scar=Marked(Blow);
                if(K.Scar)K.Core=K.Scar->Mid;
            }
            Shatter(K,Count);
        }
        Blows.Reset();
    }

    // The storey, awning or crate below the blow. Reserve the last half
    // of the ray budget for the player's direct hits.
    double Landing(const FStrike& K,V P,double From)
    {
        const double Soil=K.Ground.Under(P);
        const UWorld* World=K.Isle && Soundings>(K.Loose?32:0) && From>Soil+20.?K.Isle->GetWorld():nullptr;
        if(!World)return Soil;
        --Soundings;
        FHitResult Below;
        const bool Found=World->LineTraceSingleByObjectType(Below,V(P.X,P.Y,From),V(P.X,P.Y,Soil-20.),
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(NightDebris),false));
        const bool Holds=Found && !Below.bStartPenetrating && Below.ImpactNormal.Z>.6
            && K.Isle->Breakable(Below)!=K.Blow.Box.Panel;
        return Holds?Below.ImpactPoint.Z:Soil;
    }

    // Rest is how long a large piece lies there. Without it Life is final.
    void Throw(FShard& S,const FStrike& K,float Rest=0.f)
    {
        if(Shards.Num()>=Limits[Brick])return;
        for(const auto& Tip:S.Corner)S.Radius=FMath::Max(S.Radius,double(Tip.Size()));
        // Solve the landing once. The first pass finds out how far it gets, the
        // second what lies there. A slab looks for its floor from below itself.
        const double Low=S.At.Z-3.-FMath::Min(20.,.4*S.Radius*(1.-S.Snap));
        const double From=S.At.Z-FMath::Abs(K.Main.T.Z)*(K.Main.Deep+8.);
        double Speed=0.;
        for(int J=0;J<2;++J)
        {
            const V Spot=S.Place(S.Land);
            const double Estimate=K.BedEstimate<From?FMath::Max(K.Ground.Under(Spot),K.BedEstimate):K.Ground.Under(Spot);
            const bool Trace=J==1 && Rest>0.f && Soundings>(K.Loose?32:0);
            const double Bed=Trace?Landing(K,Spot,From):Estimate;
            Speed=FMath::Sqrt(FMath::Square(S.Velocity.Z)+2.*Weight*FMath::Max(0.,Low-Bed));
            S.Land=(S.Velocity.Z+Speed)/Weight;
        }
        S.Rebound=K.Kit.Bounce*Speed;
        if(Rest>0.f)S.Life=FMath::Min(1.6f,float(S.Land)+Rest);
        // A whole wall turns over slowly.
        S.Spin*=FMath::Min(1.,140./FMath::Max(1.,S.Radius));
        S.Rough=K.Kit.Rough;
        S.Worth=K.Blow.Worth;
        Shards.Add(S);
    }
    void Kindle(int Form,FMote& M,const FStrike& K)
    {
        auto& Pool=Motes[Form-1];
        if(Pool.Num()>=Limits[Form])return;
        M.Worth=K.Blow.Worth;
        Pool.Add(M);
    }

    // Courses in a running bond. Joints lean and seams wander, but neighbours
    // share them, so the first frame is still the whole panel with its joints lit.
    static void Course(FStrike& K,const FFacet& F,int Limit,TArray<FPiece>& Out)
    {
        if(Limit<=0)return;
        auto& R=K.R;
        const V Unit=K.Kit.Piece;
        const double Wander=K.Kit.Wander;
        const int Split=K.Blow.Kind==ENightPart::Glass?2:1;
        const double Ideal=F.Long*F.Wide/(Unit.X*Unit.Y);
        const double Cells=FMath::Clamp(Ideal,1.,FMath::Max(1.,double(Limit)/Split));
        const double Grow=FMath::Sqrt(Ideal/Cells);
        int Columns=FMath::Max(1,FMath::RoundToInt32(F.Long/(Unit.X*Grow)));
        int Rows=FMath::Max(1,FMath::RoundToInt32(F.Wide/(Unit.Y*Grow)));
        while((Columns*Rows+Rows/2)*Split>Limit && Columns*Rows>1)
        {
            if(Columns>Rows)--Columns;
            else --Rows;
        }
        const double Reach=2.*F.Long/Columns,Tall=2.*F.Wide/Rows;
        const double Phase=R.FRandRange(0.,UE_DOUBLE_TWO_PI);
        auto Seam=[&](int Line,double U)
        {
            const double Level=Line*Tall-F.Wide;
            return Line%Rows==0?Level:Level+.5*Wander*Tall*FMath::Sin(Phase+2.4*Line+4.*U/F.Long);
        };
        for(int Row=0;Row<Rows;++Row)
        {
            const bool Lap=Row%2==1,Trim=Rows>2 && Row%(Rows-1)==0;
            const int Parts=Columns+(Lap?1:0);
            double Low=-F.Long,High=-F.Long;
            for(int J=0;J<Parts;++J)
            {
                double NextLow=F.Long,NextHigh=F.Long;
                if(J+1<Parts)
                {
                    const double Joint=Reach*(J+(Lap?.5:1.)+Wander*R.FRandRange(-.5,.5))-F.Long;
                    const double Lean=Reach*Wander*R.FRandRange(-.4,.4);
                    NextLow=Joint-Lean;
                    NextHigh=Joint+Lean;
                }
                const XY A(Low,Seam(Row,Low)),B(NextLow,Seam(Row,NextLow));
                const XY D(NextHigh,Seam(Row+1,NextHigh)),E(High,Seam(Row+1,High));
                if(Split==1)Out.Add(FPiece{{A,B,D,E},Trim});
                else if(R.FRand()<.5f)
                {
                    Out.Add(FPiece{{A,B,D,D},Trim});
                    Out.Add(FPiece{{A,D,E,E},Trim});
                }
                else
                {
                    Out.Add(FPiece{{A,B,E,E},Trim});
                    Out.Add(FPiece{{B,D,E,E},Trim});
                }
                Low=NextLow;
                High=NextHigh;
            }
        }
    }

    // Opens a facet the way it cracked: wedges around the point that was struck,
    // parted by rings. The long cracks of the wound are joints here. So are the
    // corners of the panel, which keeps its rim straight.
    static void Star(FStrike& K,const FFacet& F,int Limit,TArray<FPiece>& Out)
    {
        auto& R=K.R;
        const bool Pane=K.Blow.Kind==ENightPart::Glass;
        const int Rings=Limit>=24?3:2;
        const int Rays=FMath::Clamp(Limit/(Pane?2*Rings-1:Rings),4,16);
        const V Arm=K.Core-F.Mid;
        const XY Eye(FMath::Clamp(Arm|F.U,-.84*F.Long,.84*F.Long),FMath::Clamp(Arm|F.W,-.84*F.Wide,.84*F.Wide));
        TArray<XY,TInlineAllocator<16>> Rim={XY(-F.Long,-F.Wide),XY(F.Long,-F.Wide),XY(F.Long,F.Wide),XY(-F.Long,F.Wide)};
        const bool Cracked=K.Scar && FMath::Abs(K.Scar->N|F.T)>.9;
        for(int J=0;J<Arms && Cracked && Rim.Num()<Rays;++J)
        {
            const XY Way(K.Scar->Way[J]|F.U,K.Scar->Way[J]|F.W);
            const double AlongU=FMath::Abs(Way.X)>1.e-4?((Way.X<0.?-F.Long:F.Long)-Eye.X)/Way.X:1.e9;
            const double AlongW=FMath::Abs(Way.Y)>1.e-4?((Way.Y<0.?-F.Wide:F.Wide)-Eye.Y)/Way.Y:1.e9;
            const XY End=Eye+Way*FMath::Min(AlongU,AlongW);
            bool Clear=true;
            for(const XY& Tip:Rim)Clear=Clear && XY::DistSquared(Tip,End)>FMath::Square(.3*F.Wide);
            if(Clear)Rim.Add(End);
        }
        Rim.Sort([&](const XY& A,const XY& B)
        {
            return FMath::Atan2(A.Y-Eye.Y,A.X-Eye.X)<FMath::Atan2(B.Y-Eye.Y,B.X-Eye.X);
        });
        while(Rim.Num()<Rays)
        {
            int Widest=0;
            double Most=0.;
            for(int J=0;J<Rim.Num();++J)
            {
                const double Gap=XY::DistSquared(Rim[J],Rim[(J+1)%Rim.Num()]);
                if(Gap<=Most)continue;
                Most=Gap;
                Widest=J;
            }
            const XY A=Rim[Widest],B=Rim[(Widest+1)%Rim.Num()];
            Rim.Insert(A+(B-A)*R.FRandRange(.38,.62),Widest+1);
        }

        // Rings from the rim down to the middle, each shared by the pieces on
        // either side of it.
        static constexpr double Shares[2][4]={{1.,.4,0.,0.},{1.,.58,.24,0.}};
        const int Count=Rim.Num();
        TArray<XY,TInlineAllocator<64>> Net;
        for(int Ring=0;Ring<=Rings;++Ring)for(const XY& End:Rim)
        {
            const double Stray=Ring==0 || Ring==Rings?1.:double(R.FRandRange(.84,1.16));
            Net.Add(Eye+(End-Eye)*(Shares[Rings-2][Ring]*Stray));
        }
        for(int Ring=0;Ring<Rings;++Ring)for(int J=0;J<Count;++J)
        {
            const XY* Outer=Net.GetData()+Ring*Count;
            const XY* Inner=Outer+Count;
            const int Next=(J+1)%Count;
            if(Ring==Rings-1)Out.Add(FPiece{{Outer[J],Outer[Next],Inner[J],Inner[J]}});
            else if(!Pane)Out.Add(FPiece{{Outer[J],Outer[Next],Inner[Next],Inner[J]}});
            else
            {
                Out.Add(FPiece{{Outer[J],Outer[Next],Inner[Next],Inner[Next]}});
                Out.Add(FPiece{{Outer[J],Inner[Next],Inner[J],Inner[J]}});
            }
        }
    }

    // Makes the outlines into pieces of the very panel that stood here, with its
    // paint on both faces and its own depth between them. What was a hole in it
    // stays one.
    void Part(FStrike& K,const FFacet& F,TConstArrayView<FPiece> Cells,double Burst,bool Planks=false)
    {
        auto& R=K.R;
        TArray<FSpot,TInlineAllocator<64>> Spots;
        for(const FPiece& Cell:Cells)Spots.AddDefaulted_GetRef().At=Cell.Middle();
        const bool Whole=Probe(K.Isle,K.Blow.Box.Panel,F,Spots,-F.Deep-24.,F.Deep+24.,K.Loose?600:Thorough,Allowance);
        int Solid=0;
        for(const FSpot& Spot:Spots)if(Spot.Has(0) || Spot.Has(1))++Solid;
        const bool Holes=Whole && 3*Solid>=Spots.Num();

        // Beams and posts keep their full section. A thick wall parts behind the
        // face that was struck.
        const double Stout=FMath::Min(F.Long,F.Wide)<1.6*F.Deep?1.e6:2.6*K.Kit.Piece.Z;
        const double Joint=FMath::Clamp(1.1*K.Pixel,1.,4.);
        for(int J=0;J<Cells.Num();++J)
        {
            const FSpot& Spot=Spots[J];
            if(Holes && !Spot.Has(0) && !Spot.Has(1))continue;
            double Front=Spot.Has(0)?Spot.Depth[0]:F.Deep;
            double Rear=FMath::Min(Spot.Has(1)?Spot.Depth[1]:-F.Deep,Front-1.6);
            const int Inside=Front-Rear<=Stout?INDEX_NONE:K.Loose && J%2?0:1;
            if(Inside==0)Front=Rear+Stout;
            else if(Inside==1)Rear=Front-Stout;

            FShard S;
            S.At=F.Mid+F.U*Spot.At.X+F.W*Spot.At.Y+F.T*(.5*(Front+Rear));
            if(S.At.Z<K.Ground.Under(S.At)-12.)continue;    // part of the foundations
            // Joints stand open from the first frame, for the light to come
            // through. Behind its face a piece is broken off smaller.
            const bool Tiles=!K.Blow.Wake.IsNearlyZero() && K.Blow.Kind==ENightPart::Roof;
            const double Half=Tiles?FMath::Clamp(.5*(Front-Rear),3.,7.):.5*(Front-Rear)+.6;
            double Across=1.;
            for(const XY& Tip:Cells[J].Corner)Across=FMath::Max(Across,XY::Distance(Tip,Spot.At));
            // With an entire roof in a single frame, each slot represents
            // a patch of tiles. Throw one broken tile from each patch.
            const double Face=FMath::Min(1.-FMath::Min(.3,Joint/Across),Tiles?74./Across:1.);
            const double Taper=Face*(1.-FMath::Min(double(R.FRandRange(.04,.32)),1.6*Half/Across));
            for(int I=0;I<4;++I)
            {
                const XY Tip=Cells[J].Corner[I]-Spot.At;
                const V Flat=F.U*Tip.X+F.W*Tip.Y;
                S.Corner[I]=FVector3f(Flat*Face+F.T*Half);
                S.Corner[I+4]=FVector3f(Flat*Taper-F.T*Half);
            }

            if(Planks && BoardRoom>0 && Across>FMath::Max(23.,12.*K.Pixel))
            {
                // Keep the paint and the motion random stream independent
                // of close-up geometry and therefore of screen size.
                S.Grain=1u+HashCombineFast(uint32(K.Blow.Seed),GetTypeHash(S.At))%0x7fffffffu;
                --BoardRoom;
            }
            S.Heart=K.Break()*R.FRandRange(.88f,1.06f);
            const C Plain=Dye(K.Kit.Skin[Cells[J].Trim?1:R.FRand()<.22f?2:0],K.Kit.Glow);
            for(int Side=0;Side<2;++Side)
            {
                const int Look=Spot.Known[Side]?Side:1-Side;
                const bool Known=Spot.Known[Look];
                S.Skin[Side]=Side==Inside?S.Heart:Known?Spot.Paint[Look]:Plain;
                S.Finish[Side]=Side==Inside?XY(K.Kit.Rough,0.):Known?Spot.Finish[Look]:XY(K.Kit.Rough,K.Kit.Metal);
            }
            if(Spot.Known[0] && K.Paint.Num()<48)K.Paint.Add(Spot.Paint[0]);

            V Away=S.At-K.Core;
            const double Close=K.Loose?.15:FMath::Lerp(1.,.38,FMath::Min(1.,Away.Size()/460.));
            const double Force=K.Kit.Push*Close;
            Away-=K.N*(Away|K.N);
            const V Radial=Away.GetSafeNormal(1.,F.U);
            // Most pieces leave on the far side, clear of the sight line that
            // opened the wall. About one in four tumbles back.
            const double Through=R.FRand()<.24f?R.FRandRange(.2,.46):-R.FRandRange(.45,1.);
            const double Hop=R.FRandRange(30.,190.)*(1.-FMath::Abs(K.N.Z))*(K.Loose?.2:1.);
            S.Velocity=K.N*(Force*Through)+Radial*(Force*R.FRandRange(.22,.6))+F.T*(Force*Burst)+K.Shed+V(0,0,Hop);
            // The edge nearest the hit takes the push. The wall opens away
            // from it like petals.
            S.Axis=((Radial^K.N)+R.VRand()*.5).GetSafeNormal();
            S.Spin=K.Kit.Turn*R.FRandRange(.55,1.35)*(.35+.65*Close);
            S.Age=-(K.Fuse(S.At)+R.FRandRange(0.f,.012f));
            // A car peels the roof open along its path. Send panels past
            // either shoulder, leaving a gap through the middle of the shot.
            if(!K.Blow.Wake.IsNearlyZero())
            {
                const V Right=V::UpVector^K.Blow.Wake;
                const double Side=((S.At-K.Blow.Box.Center)|Right)>0.?1.:-1.;
                S.Velocity+=K.Blow.Wake*R.FRandRange(720.,1430.)+Right*(Side*R.FRandRange(530.,1040.))
                            +V::UpVector*R.FRandRange(650.,1280.);
                S.Spin*=Tiles?2.6:1.6;
                S.Age*=.2f;
            }
            // What was in front of the hammer clears out furthest.
            S.Snap=K.Loose?.5f:float(FMath::Lerp(.4,.66,(Close-.38)/.62));
            S.Heat=K.Loose?.5f:1.f;
            Throw(S,K,K.Loose?R.FRandRange(.12f,.3f):R.FRandRange(.3f,.6f));
        }
    }

    // Splinters and crumbs, pinched at one end, painted on one side and raw on
    // the other. The first few can be whole flakes of paint. A distant hit throws
    // slightly larger ones so its material can still be read.
    void Chips(FStrike& K,int Count,int Flakes)
    {
        auto& R=K.R;
        const bool Open=K.Blow.Broken;
        const double Grow=FMath::Clamp(K.Blow.Span/1500.,1.,2.4);
        for(int J=0;J<Count;++J)
        {
            FShard S;
            const V Half=(J<Flakes?V(8.5,6.5,1.1):K.Kit.Chip)*(Grow*R.FRandRange(.6,1.45));
            const double Pinch=R.FRandRange(.15,.8);
            const FQuat Pose(R.VRand(),R.FRandRange(0.,UE_DOUBLE_TWO_PI));
            for(int I=0;I<4;++I)
            {
                const bool Tip=I==1 || I==2;
                const double X=(Tip?1.:-1.)*R.FRandRange(.65,1.);
                const double Y=(I<2?-1.:1.)*(Tip?Pinch:1.)*R.FRandRange(.65,1.);
                S.Corner[I]=FVector3f(Pose.RotateVector(V(X,Y,1.)*Half));
                S.Corner[I+4]=FVector3f(Pose.RotateVector(V(X,Y,-1.)*Half));
            }
            if(Open)
            {
                S.At=J%2?K.Scatter():K.Core;
                S.Age=-K.Fuse(S.At);
                S.Velocity=(K.N*(J%4?-.7:.6)+R.VRand())*(R.FRandRange(260.,640.)*(K.Loose?.35:1.));
                S.Life=R.FRandRange(.42f,.78f);
            }
            else
            {
                S.At=K.Blow.Hit+K.N*(2.+Half.Z);
                S.Velocity=(K.N+R.VRand()*.8).GetSafeNormal()*R.FRandRange(170.,430.);
                S.Life=R.FRandRange(.32f,.52f);
            }
            S.Velocity.Z+=R.FRandRange(40.,160.);
            S.Axis=R.VRand();
            S.Spin=K.Kit.Turn*R.FRandRange(1.3,2.8);
            S.Heat=.75f;
            S.Heart=S.Skin[1]=K.Break();
            S.Skin[0]=K.Coat(J);
            S.Finish[0]=XY(K.Kit.Rough,K.Kit.Metal);
            S.Finish[1]=XY(K.Kit.Rough,0.);
            Throw(S,K);
        }
    }

    // The wound tells what a hit did. This is only the moment of it: more and
    // broader flakes for a swing, crumbs for a bullet.
    void Nick(FStrike& K,const int (&Count)[FormCount])
    {
        auto& R=K.R;
        Chips(K,Count[Brick],K.Blow.Bite>.2?4:0);
        const V Side=FMath::Abs(K.Main.U|K.N)<.9?K.Main.U:K.Main.W;
        const V Rise=(K.N^Side).GetSafeNormal();
        const V Along=Rise^K.N;
        // Short enough to stay on a post or a crate.
        const double Room=.5*FMath::Min(K.Main.Long,K.Main.Wide)+5.;
        const int Cracks=K.Blow.Scar==INDEX_NONE?FMath::Min(5,(Count[Glint]+1)/2):0;
        const double Start=R.FRandRange(0.,UE_DOUBLE_TWO_PI);
        for(int J=0;J<Count[Glint];++J)
        {
            FMote M;
            M.At=K.Blow.Hit+K.N*3.;
            M.Phase=R.FRandRange(0.f,6.28f);
            if(J<Cracks)
            {
                // Where there is no wound to see, on a tree or far away, gold
                // runs a short way through the struck face and goes out. It
                // follows the grain of timber and stars across glass.
                const double A=Start+UE_DOUBLE_TWO_PI*(J+R.FRandRange(-.28,.28))/Cracks;
                const double Length=FMath::Min(Room,FMath::Max(1.,.6*K.Pixel)*R.FRandRange(9.,23.));
                M.Span=(Along*FMath::Cos(A)+Rise*(K.Kit.Fork*FMath::Sin(A)))*Length;
                M.Pivot=.96;
                M.Fore=18.;
                M.Hue=Dye(K.Kit.Dust,.85f);
                M.Size=FMath::Max(1.2,1.5*K.Pixel);
                M.Life=.17f;
            }
            else
            {
                M.Velocity=(K.N+R.VRand()*.8)*R.FRandRange(190.,420.);
                M.Lift=-560.;
                M.Hue=Dye(K.Kit.Ember,.9f);
                M.Size=FMath::Max(1.7,1.7*K.Pixel);
                M.Life=R.FRandRange(.2f,.36f);
            }
            Kindle(Glint,M,K);
        }
        for(int J=0;J<Count[Haze];++J)
        {
            FMote M;
            M.At=K.Blow.Hit+K.N*8.;
            M.Velocity=(K.N+R.VRand()*.7)*R.FRandRange(60.,150.);
            M.Drag=5.;
            M.Hue=K.Dust(R.FRandRange(.3f,.42f));
            M.Size=K.Kit.Powder*FMath::Max(16.,9.*K.Pixel)*R.FRandRange(.85,1.3);
            M.Fore=.5*M.Size;
            M.Phase=R.FRandRange(0.f,6.28f);
            M.Life=R.FRandRange(.24f,.36f);
            Kindle(Haze,M,K);
        }
    }

    // A balcony, gate or window is a single logical panel, but its merged
    // bounds can contain much more air than wood. Subdivide actual beams
    // instead of letting a sheet of solid debris appear across the gaps.
    bool Beams(FStrike& K,int Limit,TArray<FPiece>& Cells)
    {
        const int Id=K.Blow.Box.Panel;
        if(!K.Isle || !K.Isle->Architecture.Panels.IsValidIndex(Id) || Limit<1)return false;
        const auto& Boxes=K.Isle->Architecture.Panels[Id].Boxes;
        if(Boxes.Num()<2)return false;
        auto Size=[](V Half){return Half.X*Half.Y*Half.Z;};
        double Filled=0.;
        for(int Index:Boxes)Filled+=Size(K.Isle->Obstacles[Index].Extent);
        if(Filled>=.72*Size(K.Blow.Box.Extent))return false;
        struct FBeam
        {
            FFacet Face;
            double Weight;
            int Pieces;
        };
        TArray<FBeam,TInlineAllocator<16>> Parts;
        for(int Index:Boxes)
        {
            FBlow One=K.Blow;
            One.Box=K.Isle->Obstacles[Index];
            const auto Face=Broadside(One);
            const bool StruckHere=!K.Loose && FBox(-One.Box.Extent,One.Box.Extent).ComputeSquaredDistanceToPoint(
                One.Box.Rotation.UnrotateVector(One.Hit-One.Box.Center))<4.;
            Parts.Add({Face,Face.Long*Face.Wide*(StruckHere?2.:1.),0});
        }
        // Allocate one piece at a time to the largest remaining patch. Even
        // several dozen panels falling together honour the frame budget.
        for(int J=0;J<Limit;++J)
        {
            int Pick=0;
            double Score=-1.;
            for(int I=0;I<Parts.Num();++I)
            {
                const double Merit=Parts[I].Weight/(.36+Parts[I].Pieces);
                if(Merit>Score){Pick=I;Score=Merit;}
            }
            ++Parts[Pick].Pieces;
        }
        const FFacet Whole=K.Main;
        for(const FBeam& Beam:Parts)
        {
            if(!Beam.Pieces)continue;
            K.Main=Beam.Face;
            Cells.Reset();
            Course(K,K.Main,Beam.Pieces,Cells);
            if(Cells.Num()>Beam.Pieces)Cells.SetNum(Beam.Pieces,EAllowShrinking::No);
            Part(K,K.Main,Cells,0.,K.Blow.Kind==ENightPart::Timber);
        }
        K.Main=Whole;
        return true;
    }

    void Shatter(FStrike& K,const int (&Count)[FormCount])
    {
        auto& R=K.R;
        const FFacet& Main=K.Main;
        const ENightPart Kind=K.Blow.Kind;
        const bool Shell=K.Blow.Shell();
        const int First=Shards.Num();
        const int Small=FMath::Min(12,Count[Brick]/4),Large=Count[Brick]-Small;
        TArray<FPiece> Cells;
        K.BedEstimate=Landing(K,Main.Mid,Main.Mid.Z-FMath::Abs(Main.T.Z)*(Main.Deep+8.));
        const bool Open=Beams(K,Large,Cells);
        if(!Open && !Shell)
        {
            // Tiles, floorboards and treads part where they were laid, and so
            // does anything long and narrow or too far away for the difference.
            // A fresh timber wall parts along the boards. Preserve the
            // radial fracture around an existing wound from a previous hit.
            const bool Timber=Kind==ENightPart::Timber;
            const bool Laid=Kind==ENightPart::Roof || Kind==ENightPart::Floor || Kind==ENightPart::Stair || (Timber && !K.Scar);
            const bool Stars=!K.Loose && !Laid && Main.Long<3.2*Main.Wide && Large>=(Kind==ENightPart::Glass?12:8);
            if(Stars || (Kind==ENightPart::Roof && !K.Blow.Wake.IsNearlyZero() && Large>=8))Star(K,Main,Large,Cells);
            else Course(K,Main,Large,Cells);
            Part(K,Main,Cells,0.,Timber && !Stars);
        }
        else if(!Open)for(int Side=0;Side<6 && Large>0;++Side)
        {
            // Every side but the base bursts along its own normal.
            FFacet F=Facet(K.Blow.Box,Side/2,Side%2==1);
            if(F.T.Z<-.7)continue;
            const double Inset=FMath::Max(0.,F.Deep-K.Kit.Piece.Z);
            F.Deep-=Inset;
            F.Mid+=F.T*Inset;
            Cells.Reset();
            Course(K,F,FMath::Max(1,Large/5),Cells);
            Part(K,F,Cells,.55);
        }
        Chips(K,Small,0);
#if !UE_BUILD_SHIPPING
        if(Study())
        {
            int Cut=0;
            for(int J=First;J<Shards.Num();++J)Cut+=Shards[J].Grain!=0;
            UE_LOG(LogTemp,Display,TEXT("Night cut source %d kind %d loose %d pieces %d split %d half %.1f by %.1f"),
                K.Blow.Box.Panel,int(Kind),int(K.Loose),Shards.Num()-First,Cut,Main.Long,Main.Wide);
        }
#endif

        if(Count[Cloud]>0)
        {
            // Lantern light from behind the opening. The pieces stand dark in
            // front of it, and it doesn't wash over them or this side's players.
            FMote M;
            M.At=Shell?K.Blow.Box.Center:K.Core+K.Back*(Main.Deep+26.);
            M.Velocity=K.Back*60.;
            M.Hue=Dye(0xffc65c,.6f);
            M.Size=FMath::Clamp(.3*(Main.Long+Main.Wide)+50.,60.,150.);
            M.Life=.2f;
            Kindle(Cloud,M,K);
        }
        // Four brush strokes mark the opening that was just made. They stand
        // off the wall, or the panels either side would cover them.
        const int Strokes=Count[Cloud]>=5 && !Shell?4:0;
        for(int J=0;J<Strokes;++J)
        {
            const bool Along=J<2;
            const V Shift=(Along?Main.W:Main.U)*(J%2?1.:-1.);
            FMote M;
            M.At=Main.Mid+Shift*(Along?Main.Wide:Main.Long);
            M.Span=Along?Main.U*(1.12*Main.Long):Main.W*(1.12*Main.Wide);
            M.Velocity=Shift*85.;
            M.Fore=Main.Deep+30.;
            M.Hue=Dye(K.Kit.Dust,.5f);
            M.Size=FMath::Clamp(4.*K.Pixel,2.6,15.);
            M.Life=.25f;
            Kindle(Cloud,M,K);
        }

        // Dust rolls away along the foot of a wall on both sides, or out from
        // the edge of a hole. The opening itself stays clear to aim through.
        const bool Upright=FMath::Abs(Main.T.Z)<.6,Level=FMath::Abs(Main.U.Z)<=FMath::Abs(Main.W.Z);
        const V Rail=Level?Main.U*Main.Long:Main.W*Main.Wide;
        V Down=Level?Main.W*Main.Wide:Main.U*Main.Long;
        if(Down.Z>0.)Down=-Down;
        const double Puff=K.Kit.Powder*FMath::Clamp(.2*FMath::Min(Main.Long,Main.Wide)+22.,26.,62.);
        for(int J=0;J<Count[Haze];++J)
        {
            FMote M;
            const double S=2.*(J+R.FRandRange(.2,.8))/Count[Haze]-1.,Way=J%2?1.:-1.;
            if(Upright)
            {
                M.At=Main.Mid+Down+Rail*S+Main.T*(Way*(Main.Deep+8.));
                M.Velocity=Main.T*(Way*R.FRandRange(110.,240.))+Rail.GetSafeNormal()*(70.*S);
            }
            else
            {
                const double A=UE_DOUBLE_PI*S;
                const V Edge=Rail*FMath::Cos(A)+Down*FMath::Sin(A);
                M.At=Main.Mid+Edge;
                M.Velocity=Edge.GetSafeNormal()*R.FRandRange(60.,150.);
            }
            M.At.Z=FMath::Max(M.At.Z,K.Ground.Under(M.At))+.3*Puff;
            M.Velocity.Z+=R.FRandRange(12.,46.);
            M.Age=-K.Fuse(M.At);
            M.Drag=3.2;
            M.Hue=K.Dust(R.FRandRange(.3f,.42f)*(K.Loose?.6f:1.f));
            M.Size=Puff*R.FRandRange(.8,1.2);
            M.Fore=.5*M.Size;
            M.Phase=R.FRandRange(0.f,6.28f);
            M.Life=R.FRandRange(.42f,.66f);
            Kindle(Haze,M,K);
        }
        for(int J=0;J<Count[Glint];++J)
        {
            FMote M;
            M.Hue=FMath::Lerp(Dye(K.Kit.Ember),Dye(0xfff4d2),R.FRandRange(0.f,.6f));
            M.Hue.A=R.FRandRange(.7f,1.f);
            M.Phase=R.FRandRange(0.f,6.28f);
            const FShard* Fallen=nullptr;
            if(J%4==3 && Shards.Num()>First)Fallen=&Shards[R.RandRange(First,Shards.Num()-1)];
            if(Fallen && Fallen->Land<.72*Fallen->Life)
            {
                // Struck off the ground at the instant this piece comes down.
                M.At=Fallen->Place(Fallen->Land)+V(0,0,3.);
                M.Age=Fallen->Age-float(Fallen->Land);
                M.Velocity=V(R.FRandRange(-130.,130.),R.FRandRange(-130.,130.),R.FRandRange(150.,290.));
                M.Lift=-900.;
                M.Life=.22f;
                M.Size=FMath::Max(2.1,2.*K.Pixel);
            }
            else if(J%3==0)
            {
                // Loosed like small lanterns. These drift up and linger longest.
                M.At=K.Scatter();
                M.Age=-K.Fuse(M.At);
                M.Velocity=V(R.FRandRange(-70.,70.),R.FRandRange(-70.,70.),R.FRandRange(20.,110.));
                M.Drag=1.5;
                M.Lift=R.FRandRange(70.,170.);
                M.Life=R.FRandRange(.7f,1.2f);
                M.Size=FMath::Max(2.6,2.2*K.Pixel)*R.FRandRange(.8,1.3);
            }
            else
            {
                M.At=J%2?K.Scatter():K.Core;
                M.Age=-K.Fuse(M.At);
                M.Velocity=(K.N*(J%4?-.6:.7)+R.VRand())*(R.FRandRange(260.,720.)*(K.Loose?.35:1.));
                M.Drag=3.1;
                M.Lift=-640.;
                M.Life=R.FRandRange(.28f,.62f);
                M.Size=FMath::Max(1.9,1.8*K.Pixel)*R.FRandRange(.7,1.25);
            }
            Kindle(Glint,M,K);
        }
    }
};
}

struct FBreakFX::FYard:BreakArt::FRubble
{
    FFelling Woods;
};

FBreakFX::FBreakFX()=default;
FBreakFX::~FBreakFX()=default;

void FBreakFX::Impact(USceneComponent* Root,const FNightBlock& Block,ENightPart Kind,
                      FVector Hit,FVector Outward,int Seed,bool Broken,FVector Wake)
{
    if(!FApp::CanEverRender() || !IsValid(Root) || !Root->GetOwner() || BreakArt::Dormant(Root))return;
    if((Block.Center+Block.Extent+Hit+Outward).ContainsNaN() || Block.Rotation.ContainsNaN())return;
    if(!Yard)Yard=MakeUnique<FYard>();
    // A felled tree comes apart into its own wood and leaves. A blow that it
    // survives chips it like anything else.
    if(Broken && Kind==ENightPart::Timber && Yard->Woods.Take(Root,Block,Hit,Outward,Seed))return;
    Yard->Record(Root,Block,Kind,Hit,Outward,Seed,Broken,Wake);
}
void FBreakFX::Tick(float Dt)
{
    if(!Yard)return;
    Yard->Step(FMath::Max(0.f,Dt));
    Yard->Woods.Step(FMath::Max(0.f,Dt));
}
}
