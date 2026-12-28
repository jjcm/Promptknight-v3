#include "NightStructure.h"
#include "NightLandscape.h"
#include "Misc/App.h"

// Opalguard, the prism fortress of Mirror Flats. A keep holds the great opal in a
// gold setting. Star bastions, a gatehouse, a saltworks and a signal tower
// stand around its yard, and one raised walk joins them all at 360 cm.
//
// Origin is the centre of a level round site at finished ground. Local +X is
// the main approach. Everything stays within 2300 cm of the centre and below
// 1900 cm. The terrain is the ground floor, so nothing here paves it.
namespace ShoalArt
{
namespace OpalguardArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Eighth=UE_DOUBLE_PI*.25;
// Finished walking levels above the yard. Every slab is 24 cm thick, and every
// flight climbs one storey at 32 degrees.
constexpr double DeckZ=360.,CrownZ=720.,Thick=24.,Below=-40.;
constexpr double FlightRun=576.,FlightRise=360.;

const Paint Ivory(0xf3e5cb,.88f),Carved(0xfff8ea,.84f),Weathered(0xd9cbb9,.92f),Lilac(0xcfc4de,.9f);
const Paint Slate(0x453d63,.84f),Dusk(0x695c93,.84f),Salt(0xf6fafb,.93f),Crust(0xe3ecee,.92f);
const Paint Tile(0xe2d6c4,.9f),Inset(0x8f7fb8,.86f);
const Paint Gold(0xf5bb48,.32f,.55f,.1f),Bronze(0xb27834,.42f,.45f,.04f);
const Paint Board(0xcfae89,.86f),Plank(0xb9946f,.88f),Beam(0x6a4a5a,.82f),Rope(0xe6cf9c,.9f);
const Paint Amber(0xffc46c,.34f,.05f,1.2f),Ember(0xff8a42,.38f,.05f,1.6f),Brine(0x3fd0c6,.16f,.08f,.16f);
const Paint Coral(0xf2735f,.74f),Silk(0x7a45c4,.74f),SilkPale(0xe9d9fb,.74f);
const Paint GemDeep(0x361a72,.2f,.08f,.12f),GemMid(0x7239cb,.18f,.08f,.22f);
const Paint GemLit(0xaa6df4,.18f,.08f,.32f),GemPale(0xead6ff,.18f,.08f,.36f);
const Paint AquaDeep(0x126a78,.2f,.1f,.16f),AquaLit(0x35c5c2,.18f,.1f,.3f),AquaPale(0xc9fff4,.18f,.1f,.34f);

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static FQuat Spin(double A){return FQuat(V::UpVector,A);}
static Paint Mixed(const Paint& A,const Paint& B,double T)
{
    const float U=float(FMath::Clamp(T,0.,1.));
    return Paint(FMath::Lerp(A.Color,B.Color,U),FMath::Lerp(A.Rough,B.Rough,U),FMath::Lerp(A.Metal,B.Metal,U));
}
// Violet crystal on one scale, from a dark root (0) to a pale tip (1).
static Paint Gem(double T)
{
    if(T<.36)return Mixed(GemDeep,GemMid,T/.36);
    if(T<.7)return Mixed(GemMid,GemLit,(T-.36)/.34);
    return Mixed(GemLit,GemPale,(T-.7)/.3);
}
static Paint Aqua(double T)
{
    return T<.55?Mixed(AquaDeep,AquaLit,T/.55):Mixed(AquaLit,AquaPale,(T-.55)/.45);
}
// A fixed pattern for wear and facets. Ornament only, and no stream to advance.
static double Grain(int A,int B,int Seed)
{
    uint32 H=uint32(A)*374761393u+uint32(B)*668265263u+uint32(Seed)*2246822519u;
    H=(H^(H>>13))*1274126177u;
    H^=H>>16;
    return double(H&0xffffu)/65536.;
}

// One face of a building. X points out, Y runs along the face, Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
};

// A cut stone as it leaves the saw. Facets share their corners. Each has three or
// four of them, counterclockwise from outside, with a tone from 0 to 1 at every one.
struct FGem
{
    struct FFacet
    {
        int At[4];
        double Tone[4];
        int Count;
    };
    TArray<V,TInlineAllocator<48>> Nodes;
    TArray<FFacet,TInlineAllocator<72>> Facets;

    int Node(V P){return Nodes.Add(P);}
    // Corners round an axis. Answers the first of them.
    int Ring(V Middle,const FQuat& Pose,int Sides,double R,double Phase=0.)
    {
        const int First=Nodes.Num();
        for(int J=0;J<Sides;++J)Nodes.Add(Middle+Pose.RotateVector(Compass(Phase+J*2.*Pi/Sides))*R);
        return First;
    }
    void Tri(int A,int B,int D,double TA,double TB,double TD){Facets.Add({{A,B,D,D},{TA,TB,TD,TD},3});}
    void Quad(int A,int B,int D,int E,double Low,double High){Facets.Add({{A,B,D,E},{Low,Low,High,High},4});}
    // One broad facet, from the edge AB to a point at D, cut in three around an eye.
    void Star(int A,int B,int D,V Eye,double Low,double High,double Deep)
    {
        const int K=Node(Eye);
        Tri(A,B,K,Low,Low,Deep);
        Tri(B,D,K,Low,High,Deep);
        Tri(D,A,K,High,Low,Deep);
    }
};

// One place along a moulding, and the two ways that its section is laid out there.
struct FStop
{
    V At,Out,Up;
    double Size;
};
// One corner of a section: how far out and up it lies, the bearing between the two
// that it is lit from, and its tone.
struct FLobe
{
    double Out,Up,Way,Tone;
};
using FSection=TArray<FLobe,TInlineAllocator<12>>;
// All in one curve, and a little darker below.
static FSection Oval(double Wide,double Tall,int Count)
{
    FSection Section;
    for(int J=0;J<Count;++J)
    {
        const double A=J*2.*Pi/Count;
        Section.Add({Wide*cos(A),Tall*sin(A),atan2(Wide*sin(A),Tall*cos(A)),.6+.4*sin(A)});
    }
    return Section;
}
// The same quite round, and darker on the side that it turns to whatever it holds.
static FSection Dowel(int Count)
{
    FSection Section=Oval(1.,1.,Count);
    for(FLobe& Lobe:Section)Lobe.Tone=.62+.38*Lobe.Out;
    return Section;
}
// One corner of a turned outline: how far out and up it lies, and its tone.
struct FTurn
{
    double Out,Up,Tone;
};
// A section from its corners alone, from below round the outside. Each is lit evenly between
// the two sides that meet there, and one on the axis of a lathe straight down or up. Wide and
// Tall stretch it.
static FSection Contour(std::initializer_list<FTurn> Line,double Wide=1.,double Tall=1.)
{
    FSection Section;
    const FTurn* Mark=Line.begin();
    const int Last=int(Line.size())-1;
    // The way that the side from one corner to the next looks.
    auto Face=[&](int J)
    {
        return FVector2D((Mark[J+1].Up-Mark[J].Up)*Tall,(Mark[J].Out-Mark[J+1].Out)*Wide).GetSafeNormal();
    };
    for(int J=0;J<=Last;++J)
    {
        const FVector2D Light=Face(FMath::Max(J-1,0))+Face(FMath::Min(J,Last-1));
        const double Way=FMath::Abs(Mark[J].Out)>.001?atan2(Light.Y,Light.X):J?Pi*.5:-Pi*.5;
        Section.Add({Mark[J].Out*Wide,Mark[J].Up*Tall,Way,Mark[J].Tone});
    }
    return Section;
}
// So many turns of rope side by side, each of radius R. They reach Out from whatever they go
// round, and the first and the last of them end inside it.
static FSection Coil(int Turns,double R,double Out)
{
    FSection Section;
    Section.Add({Out-1.6*R,-Turns*R,-1.2,.2});
    for(int J=0;J<Turns;++J)
    {
        const double Up=(2*J+1-Turns)*R;
        if(J)Section.Add({Out-.55*R,Up-R,0.,.25});
        Section.Add({Out,Up-.44*R,-.5,.85});
        Section.Add({Out,Up+.44*R,.5,1.});
    }
    Section.Add({Out-1.6*R,Turns*R,1.2,.3});
    return Section;
}
// A gold band that lies on a stone, from its lower edge to its upper one.
constexpr FLobe Strap[]={{-1.5,0.,-1.35,.3},{4.4,2.4,-.35,.75},{4.4,6.8,.35,1.},{-1.5,9.2,1.35,.85}};
// The setting of the great opal, a channel between two beads, and round to the back.
constexpr FLobe Bezel[]={{8.,-17.,-1.2,.35},{13.,-11.,0.,.9},{9.4,-5.5,.4,.35},{9.4,5.5,-.4,.4},{13.,11.,0.,1.},{8.,17.,1.2,1.},
    {-9.,17.,1.9,.9},{-12.,0.,Pi,.3},{-9.,-17.,4.4,.2}};
// The gold at the foot of the opal's root, from the floor up to the stone.
constexpr FLobe Skirt[]={{14.,-1.,.08,.35},{13.2,7.,.29,.85},{9.4,14.2,.82,1.},{3.,17.,1.32,1.},{-3.,17.6,1.48,.85}};
// The head of a still, from the glass up to its neck. It has a rolled rim, and a bead where the
// neck begins.
constexpr FLobe Helm[]={{17.2,-1.,-.49,.35},{18.8,2.,-.07,.95},{16.6,8.,.54,1.},{10.8,14.4,.63,.95},{7.2,20.6,.13,.7},{8.6,25.6,.26,1.},
    {4.6,29.6,.79,.95}};

// Mouldings in lengths, for walls and square bodies. Here one is how far a section
// stands out, or half of its height. Both of its ends lie inside whatever carries it.
constexpr FLobe Nosing[]={{-.25,-1.,-1.35,.35},{.65,-.72,-.86,.7},{1.,0.,0.,1.},{.65,.7,.91,1.},{-.4,1.,Pi*.5,1.}};
constexpr FLobe Bead[]={{-.3,-1.,-1.2,.3},{1.,0.,0.,1.},{-.3,1.,1.2,.9}};
constexpr FLobe Fillet[]={{-.2,-1.,-1.1,.35},{1.,-.5,-.35,.85},{1.,.5,.35,1.},{-.2,1.,1.1,.95}};
constexpr FLobe Cushion[]={{-.25,-1.,-1.3,.3},{.8,-.7,-.78,.75},{1.,0.,.03,1.},{.75,.72,.9,1.},{-1.75,1.,Pi*.5,.9}};
constexpr FLobe Plinth[]={{1.,-1.,0.,0.},{1.,.6,.3,.25},{-.2,1.,1.35,.4}};
constexpr FLobe Capital[]={{-.1,-1.,-.46,.2},{.1,-.6,-.58,.28},{.42,-.22,-.91,.45},{1.,.06,-.56,.95},{1.,1.,0.,1.}};
constexpr FLobe Cuff[]={{-.2,-1.,-1.4,.3},{.95,-.82,-.52,.9},{.85,-.56,.68,.9},{.3,-.2,.5,.5},{.3,.25,-.56,.55},{1.,.58,-.39,.95},
    {.9,.86,.89,1.},{-.2,1.,1.45,.9}};
// These four are in centimetres. A deck has a dusk fascia under a gold edge, measured
// from its top. The mount of a crystal leaves the wall and laps over the stone. The drip closes
// a capital with nothing on it, from its lip up to the narrower shaft behind.
constexpr FLobe Fascia[]={{-.6,-21.4,-1.2,.35},{3.5,-18.6,-.4,.8},{3.8,-8.6,0.,1.}};
constexpr FLobe Edging[]={{3.4,-9.2,-1.1,.35},{5.1,-7.4,-.35,.9},{4.9,-4.4,.6,1.},{-.6,-2.6,1.3,.9}};
constexpr FLobe Mount[]={{7.,-1.,.05,.3},{6.4,4.2,.48,.85},{3.2,7.,1.43,1.},{.2,5.6,2.4,.8},{-1.3,1.2,2.8,.35}};
constexpr FLobe Drip[]={{6.8,-1.6,-.66,.5},{8.8,1.,-.1,1.},{7.4,3.8,.79,1.},{1.6,6.6,1.23,.9},{-2.6,7.6,1.34,.6}};

// Three pairs of paint on one scale, each from its shade to its light. InBronze stays near the
// dark end of the gold.
constexpr double InSlate=0.,InBronze=1.6,InGold=2.,InIvory=4.;
static Paint Trim(double T)
{
    return T<1.5?Mixed(Slate,Dusk,T):T<3.5?Mixed(Bronze,Gold,T-InGold):Mixed(Lilac,Carved,T-InIvory);
}
// A section, how far it stands out, half of its height, and where its paint begins.
struct FMould
{
    TConstArrayView<FLobe> Section;
    double Proud,Half,Dye;
};
// A place on the way from one point to another, which is pulled out of line towards Bow.
static V Arc(V From,V Bow,V To,double T)
{
    return From*((1.-T)*(1.-T))+Bow*(2.*T*(1.-T))+To*(T*T);
}

// The play of colour in an opal. Sea green and rose drift through the violet in broad
// flakes, and never take it over.
static Paint Flame(double T,V P)
{
    static const Paint Rose(0xffa3d6,.18f,.08f,.34f);
    const double Sea=.5+.5*sin(.019*P.X+.015*P.Y+.011*P.Z),Dawn=.5+.5*sin(.017*P.Y-.021*P.X+.014*P.Z+2.1);
    return Mixed(Mixed(Gem(T),Aqua(T),.24*Sea*Sea),Rose,.17*Dawn*Dawn*FMath::Clamp(1.6*T,0.,1.));
}

struct FOpalguard
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    // Index 0 is the -Y side and 1 the +Y side, unless a comment says otherwise.
    int KeepFront[2]={},KeepSide[4]={},KeepBack[2]={},Survey[6]={},Heart[2]={};
    int UpFront[2]={},UpSide[4]={},UpBack[2]={},Crown[6]={};
    int HubPier=INDEX_NONE,Hub=INDEX_NONE,Bridge=INDEX_NONE,Trestle[2]={},Inner[2]={},Outer[2]={};
    int GateWall[2]={},GateDeck[3]={},Rampart[4]={};
    int StarWall[2][4]={},StarDeck[2][2]={};
    int Yardside[3]={},Eastside[2]={},Southside[3]={},Westside[2]={},Column[2]={},Drying[6]={};
    int Loggia[4]={},Loft=INDEX_NONE;
    int Leg[4]={},Cabin=INDEX_NONE,CabinWall[4]={},Lookout[2]={},Quay[2]={},Turning=INDEX_NONE,Patio=INDEX_NONE;

    FOpalguard(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    static double Way(int K){return K?1.:-1.;}
    // Turns a lathe so it faces out of a wall. Angle zero lies along the wall.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}

    // Structure. Corners may arrive mirrored, so extents are always absolute.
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
        for(int On:Supports)Kit.RestOn(Id,On);
    }
    int Wall(V Lo,V Hi,std::initializer_list<int> Supports={})
    {
        const int Id=Kit.Panel(Part::Masonry);
        Mass(Id,Lo,Hi,Ivory);
        Rest(Id,Supports);
        return Id;
    }
    int Slab(V Lo,V Hi,double Top,const Paint& Tone,std::initializer_list<int> Supports)
    {
        const int Id=Kit.Panel(Part::Floor);
        Mass(Id,V(Lo.X,Lo.Y,Top-Thick),V(Hi.X,Hi.Y,Top),Tone);
        Rest(Id,Supports);
        return Id;
    }
    int Flight(V Start,double Yaw,double Width,std::initializer_list<int> Supports)
    {
        const int Id=Kit.Stairs(Start,Yaw,FlightRun,FlightRise,Width,Carved,Dusk);
        Rest(Id,Supports);
        return Id;
    }
    // A square set corner-on. Half way into a wall it makes one point of a star.
    void Point(int Id,V Foot,double Half,double Lo,double Hi,const Paint& Tone)
    {
        Kit.Solid(Id,V(Foot.X,Foot.Y,(Lo+Hi)*.5),V(Half,Half,(Hi-Lo)*.5),Tone,Spin(Eighth));
    }
    // A post with the body of a Point, and with its upright edges worn round. Its head is closed,
    // because the floor on top of it may go first. Its foot stands in the ground or in a floor.
    void Stake(int Id,V Foot,double Half,double Lo,double Hi,double Nip,const Paint& Tone)
    {
        Kit.Block(Id,V(Foot.X,Foot.Y,(Lo+Hi)*.5),V(Half,Half,(Hi-Lo)*.5),Spin(Eighth));
        Baulk(Id,V(Foot.X,Foot.Y,Lo),V(Foot.X,Foot.Y,Hi),Compass(Eighth),Half,Half,Nip,Tone,1);
    }
    // Two crossed squares make an exact eight-pointed star.
    void Star(int Id,V Foot,double Half,double Lo,double Hi,const Paint& Tone)
    {
        Kit.Solid(Id,V(Foot.X,Foot.Y,(Lo+Hi)*.5),V(Half,Half,(Hi-Lo)*.5),Tone);
        Point(Id,Foot,Half,Lo,Hi,Tone);
    }
    // The faces of an upright square body and its top, with the four long edges rolled over.
    // The broad faces are flat sheets of their own, so they keep their plaster.
    void Hewn(int Id,V Middle,const FQuat& Pose,double HX,double HY,double Tall,const Paint& Tone)
    {
        if(!Ornate)return;
        constexpr double Nip=2.;
        const V X=Pose.GetAxisX(),Y=Pose.GetAxisY(),Rise=Lift(Tall);
        const V Out[]={X,Y,-X,-Y};
        // Where each face begins and ends, on the way round counterclockwise.
        V Near[4],Far[4];
        for(int J=0;J<4;++J)
        {
            const V Mid=Middle+Out[J]*(J%2?HY:HX),Along=Out[(J+1)%4]*((J%2?HX:HY)-Nip);
            Near[J]=Mid-Along;
            Far[J]=Mid+Along;
            Pane(Id,Near[J]-Rise,Far[J]-Rise,Far[J]+Rise,Near[J]+Rise,Tone,Tone);
        }
        auto& Mesh=Kit.Art(Id);
        const Paint Worn=Mixed(Tone,Carved,.4);
        for(int J=0;J<4;++J)
        {
            const int Q=(J+1)%4,K=Mesh.P.Num();
            const V Here=Kit.Turn().RotateVector(Out[J]),There=Kit.Turn().RotateVector(Out[Q]);
            Mesh.Vertex(Kit.At(Far[J]-Rise),Here,Worn);
            Mesh.Vertex(Kit.At(Near[Q]-Rise),There,Worn);
            Mesh.Vertex(Kit.At(Near[Q]+Rise),There,Worn);
            Mesh.Vertex(Kit.At(Far[J]+Rise),Here,Worn);
            Mesh.Tri(K,K+2,K+1);
            Mesh.Tri(K,K+3,K+2);
        }
        const V East=X*(HX-.5*Nip),North=Y*(HY-.5*Nip),Top=Middle+Rise;
        Pane(Id,Top-East-North,Top+East-North,Top+East+North,Top-East+North,Tone,Tone);
    }
    // A square stone post, hewn like that. Its body is the same as that of a Solid.
    void Upright(int Id,V Foot,double Half,double Lo,double Hi,double Yaw,const Paint& Tone)
    {
        const V Middle(Foot.X,Foot.Y,(Lo+Hi)*.5);
        Kit.Block(Id,Middle,V(Half,Half,(Hi-Lo)*.5),Spin(Yaw));
        Hewn(Id,Middle,Spin(Yaw),Half,Half,(Hi-Lo)*.5,Tone);
    }
    // Two of them make a pier in the shape of a Star.
    void Pillar(int Id,V Foot,double Half,double Lo,double Hi,const Paint& Tone)
    {
        for(int J:{0,1})Upright(Id,Foot,Half,Lo,Hi,J*Eighth,Tone);
    }
    // An exact six-sided body from three crossed boxes. Flat is the distance to
    // a face, so the corners of the art stand at Flat*Corner.
    static constexpr double Corner=1.1547005;
    void Hexagon(int Id,V Foot,double Flat,double Lo,double Hi)
    {
        for(int J=0;J<3;++J)
            Kit.Block(Id,V(Foot.X,Foot.Y,(Lo+Hi)*.5),V(Flat,Flat*.5773503,(Hi-Lo)*.5),Spin(J*Pi/3.));
    }
    // A leaning timber, sawn off square at both ends.
    void Strut(int Id,V Low,V High,double Half,const Paint& Tone)
    {
        Body(Id,Low,High,Half);
        Baulk(Id,Low,High,FQuat::FindBetweenNormals(V::UpVector,(High-Low).GetSafeNormal()).GetAxisX(),Half,Half,.28*Half,Tone,2);
    }
    // Only the body of a strut, for one that is drawn in some other way.
    void Body(int Id,V Low,V High,double Half)
    {
        Kit.Block(Id,(Low+High)*.5,V(Half,Half,V::Distance(Low,High)*.5),
            FQuat::FindBetweenNormals(V::UpVector,(High-Low).GetSafeNormal()));
    }
    // A gold bar with that same body and its four edges taken off. Both ends have to
    // lie inside something else.
    void Girder(int Id,V Low,V High,double Half)
    {
        Body(Id,Low,High,Half);
        const V Run=(High-Low).GetSafeNormal(),Out=FQuat::FindBetweenNormals(V::UpVector,Run).GetAxisX();
        const FStop Path[]={{Low,Out,Out^Run,Half},{High,Out,Out^Run,Half}};
        constexpr FLobe Square[]={{1.,-.7,0.,1.},{1.,.7,0.,1.},{.7,1.,Pi*.5,1.},{-.7,1.,Pi*.5,1.},
            {-1.,.7,Pi,1.},{-1.,-.7,Pi,1.},{-.7,-1.,Pi*1.5,1.},{.7,-1.,Pi*1.5,1.}};
        Sweep(Id,Path,Square,false,true,Gold,Gold);
    }
    // Chest-high breastwork under a dusk coping with a gold line.
    void Breast(int Id,V Lo,V Hi,const Paint& Tone=Ivory)
    {
        Mass(Id,Lo,Hi,Tone);
        const V Half=((Hi-Lo)*.5).GetAbs(),Mid=(Lo+Hi)*.5;
        Coping(Id,V(Mid.X,Mid.Y,FMath::Max(Lo.Z,Hi.Z)),FQuat::Identity,Half.X,Half.Y);
    }
    // The same, turned to stand along the two outer edges of a star point.
    void Prow(int Id,V Foot,double Half,double Facing,double Lo,double Hi)
    {
        for(double S:{-1.,1.})
        {
            const FQuat Turn=Spin(Facing+S*Eighth);
            const V Mid=V(Foot.X,Foot.Y,(Lo+Hi)*.5)+Turn.GetAxisX()*(Half-11.);
            Kit.Solid(Id,Mid,V(11.,Half,(Hi-Lo)*.5),Ivory,Turn);
            Coping(Id,V(Mid.X,Mid.Y,Hi),Turn,11.,Half);
        }
    }
    // A tall corner-on merlon, full cover for one, with a cut gem on its head.
    void Merlon(int Id,V Foot,double Half,double Lo,double Hi)
    {
        Upright(Id,Foot,Half,Lo,Hi,Eighth,Carved);
        if(!Ornate)return;
        const V Base(Foot.X,Foot.Y,0.);
        Surround(Id,Base+Lift(Hi-3.),Spin(Eighth),Half,Half,{Cushion,4.,4.,InGold});
        Cap(Id,Base+Lift(Hi+1.),4,Half*1.18,Half*1.15-1.,Gem(.3),GemPale);
    }
    // Breastwork beside a flight, about a metre above its treads.
    void Balustrade(int Id,V Foot,double Yaw,double Half)
    {
        const FQuat Climb=Spin(Yaw)*FQuat(V::RightVector,-atan2(FlightRise,FlightRun));
        const V Mid=Foot+Spin(Yaw).RotateVector(V(FlightRun*.5,0.,FlightRise*.5)),Over=Climb.GetAxisZ();
        const double Long=FMath::Sqrt(FlightRun*FlightRun+FlightRise*FlightRise)*.5;
        Kit.Solid(Id,Mid+Over*32.,V(Long,Half,52.),Ivory,Climb);
        if(!Ornate)return;
        Coping(Id,Mid+Over*84.,Climb,Long-2.,Half);
        for(int J=0;J<4;++J)
            for(double S:{-1.,1.})
                Stud(Id,FBay(Mid+Climb.GetAxisX()*((J-1.5)*Long*.5)+Over*34.+Spin(Yaw).GetAxisY()*(S*Half),Yaw+S*Pi*.5),
                    V(1.,0.,0.),19.,24.,8.,4,0.,Gem(.12+J*.16),Gem(.5+J*.14));
    }
    // Coursed blocks close the low end of a flight, each just under its treads.
    void Undercroft(int Id,V Foot,double Yaw,double Half,double Lo,int Blocks)
    {
        const FBay F(Foot,Yaw);
        const double Step=(FlightRun-96.)/4.;
        for(int J=0;J<Blocks;++J)
        {
            const double X=96.+J*Step;
            Stone(Id,F,V(X,-Half,Lo),V(X+Step,Half,X*FlightRise/FlightRun-6.),J%2?Lilac:Weathered);
        }
    }

    // Ornament.
    void Dress(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone)
    {
        if(Ornate)Kit.Box(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Tone,F.Turn);
    }
    // The same with its upper and its upright edges worn round, from the low corner Lo to Hi.
    // Each face is still a flat sheet of its own, so it keeps its grain. There is no underside,
    // because these rest on something or lie too low for anybody to look under them.
    void Eased(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,double Nip=1.4)
    {
        if(!Ornate)return;
        const V Half=(Hi-Lo)*.5,X=F.Turn.GetAxisX(),Y=F.Turn.GetAxisY(),Out[]={X,Y,-X,-Y};
        const V Foot=F.At((Lo+Hi)*.5)-Lift(Half.Z),Brow=Foot+Lift(2.*Half.Z-Nip);
        // Where each side begins and ends, on the way round counterclockwise, and the corner of
        // the top that comes after it.
        V Near[4],Far[4],Top[4];
        for(int J=0;J<4;++J)
        {
            const V Mid=Out[J]*(J%2?Half.Y:Half.X),Along=Out[(J+1)%4]*((J%2?Half.X:Half.Y)-Nip);
            Near[J]=Mid-Along;
            Far[J]=Mid+Along;
            Top[J]=Brow+Far[J]-Out[J]*Nip+Lift(Nip);
            Pane(Id,Foot+Near[J],Foot+Far[J],Brow+Far[J],Brow+Near[J],Tone,Tone);
        }
        Pane(Id,Top[3],Top[0],Top[1],Top[2],Tone,Tone);
        // The edges are one skin, which rolls the light over from every sheet to the next.
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn();
        const Paint Worn=Mixed(Tone,Carved,.2);
        const int First=Mesh.P.Num();
        for(int J=0;J<4;++J)
        {
            const int Q=(J+1)%4;
            const V Here=Turn.RotateVector(Out[J]),There=Turn.RotateVector(Out[Q]);
            Mesh.Vertex(Kit.At(Foot+Far[J]),Here,Worn);
            Mesh.Vertex(Kit.At(Foot+Near[Q]),There,Worn);
            Mesh.Vertex(Kit.At(Brow+Near[Q]),There,Worn);
            Mesh.Vertex(Kit.At(Top[J]),V::UpVector,Worn);
            Mesh.Vertex(Kit.At(Brow+Far[J]),Here,Worn);
        }
        for(int J=0;J<4;++J)
        {
            // K is the corner that ends this side, and L the one before it.
            const int K=First+5*J,L=First+5*((J+3)%4);
            Mesh.Tri(L+2,L+3,K+3);
            Mesh.Tri(L+2,K+3,K+4);
            Mesh.Tri(K,K+2,K+1);
            Mesh.Tri(K,K+4,K+2);
            Mesh.Tri(K+4,K+3,K+2);
        }
    }
    // A squared timber from one point to another, half as thick as Wide towards Side and as Deep
    // across it. Its four faces are flat sheets, so they keep their grain, and light rolls over
    // the worn edges between them. With one end Sawn it is closed at To, and with two at both.
    // Any other end has to lie inside something that stands and falls with this timber.
    void Baulk(int Id,V From,V To,V Side,double Wide,double Deep,double Nip,const Paint& Tone,int Sawn=0)
    {
        if(!Ornate)return;
        const V Run=(To-From).GetSafeNormal(),X=(Side-Run*(Side|Run)).GetSafeNormal(),Y=Run^X,Out[]={X,Y,-X,-Y};
        const double Reach[]={Wide,Deep,Wide,Deep};
        for(int J=0;J<4;++J)
        {
            const int Q=(J+1)%4;
            const V Mid=Out[J]*Reach[J],Along=Out[Q]*(Reach[Q]-Nip);
            Pane(Id,From+Mid-Along,From+Mid+Along,To+Mid+Along,To+Mid-Along,Tone,Tone);
        }
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn();
        const Paint Worn=Mixed(Tone,Carved,.2);
        // The outline of the section, three corners to an edge.
        V Rim[12];
        for(int J=0;J<4;++J)
        {
            const int Q=(J+1)%4,First=Mesh.P.Num();
            const V Pivot=Out[J]*(Reach[J]-Nip)+Out[Q]*(Reach[Q]-Nip);
            for(int K=0;K<3;++K)
            {
                const V Look=Out[J]*cos(K*Eighth)+Out[Q]*sin(K*Eighth),Spot=Pivot+Look*Nip;
                Rim[3*J+K]=Spot;
                Mesh.Vertex(Kit.At(From+Spot),Turn.RotateVector(Look),Worn);
                Mesh.Vertex(Kit.At(To+Spot),Turn.RotateVector(Look),Worn);
                if(!K)continue;
                const int A=First+2*K-2;
                Mesh.Tri(A,A+3,A+2);
                Mesh.Tri(A,A+1,A+3);
            }
        }
        for(int End=1;End>1-Sawn;--End)
        {
            const int First=Mesh.P.Num();
            for(const V& Spot:Rim)Mesh.Vertex(Kit.At((End?To:From)+Spot),Turn.RotateVector(End?Run:-Run),Tone);
            for(int K=1;K<11;++K)Mesh.Tri(First,First+K+End,First+K+1-End);
        }
    }
    void Bar(int Id,V Low,V High,double R,const Paint& Tone,int Sides=6)
    {
        if(Ornate)Kit.Rod(Id,Low,High,R,Tone,Sides);
    }
    // A flat pane fading from edge AB to edge DE. It shows along (B-A)^(D-A).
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
    // The same, turned toward Out, so mirrored halves can share one recipe.
    void Sheet(int Id,V A,V B,V D,V E,V Out,const Paint& Low,const Paint& High)
    {
        if((((B-A)^(D-A))|Out)<0.)
        {
            Swap(A,B);
            Swap(D,E);
        }
        Pane(Id,A,B,D,E,Low,High);
    }
    void Shard(int Id,V P0,V P1,V P2,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        const int K=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Low);
        Mesh.Vertex(P1,Normal,Low);
        Mesh.Vertex(P2,Normal,High);
        Mesh.Tri(K,K+2,K+1);
    }
    // A flat rectangle on a floor, a little above the slab that carries it.
    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,const Paint& Tone)
    {
        Sheet(Id,V(X0,Y0,Z),V(X1,Y0,Z),V(X1,Y1,Z),V(X0,Y1,Z),V::UpVector,Tone,Tone);
    }
    // Boards laid across the way, with a few replaced over the years.
    void Boards(int Id,V Lo,V Hi,double Z,int Count,bool AlongX,int Seed)
    {
        if(!Ornate)return;
        for(int J=0;J<Count;++J)
        {
            const double Old=Grain(J,Count,Seed);
            const Paint Tone=Old>.86?Weathered:Mixed(Plank,Board,Old);
            const double A=(J+.03)/Count,B=(J+.97)/Count;
            if(AlongX)Flag(Id,FMath::Lerp(Lo.X,Hi.X,A),FMath::Lerp(Lo.X,Hi.X,B),Lo.Y,Hi.Y,Z+.7,Tone);
            else Flag(Id,Lo.X,Hi.X,FMath::Lerp(Lo.Y,Hi.Y,A),FMath::Lerp(Lo.Y,Hi.Y,B),Z+.7,Tone);
        }
    }
    // Stone floors carry a grid of small corner-on insets, so distances read.
    void Diamonds(int Id,V Lo,V Hi,double Z,int Across,int Along)
    {
        if(!Ornate)return;
        const double SX=(Hi.X-Lo.X)/Across,SY=(Hi.Y-Lo.Y)/Along,R=FMath::Min(FMath::Abs(SX),FMath::Abs(SY))*.34;
        for(int I=0;I<Across;++I)for(int J=0;J<Along;++J)
        {
            const V Mid(Lo.X+(I+.5)*SX,Lo.Y+(J+.5)*SY,Z+.7);
            const Paint& Tone=(I+J)%2?Tile:Lilac;
            Sheet(Id,Mid-V(0,R,0),Mid+V(R,0,0),Mid+V(0,R,0),Mid-V(R,0,0),V::UpVector,Tone,Tone);
        }
    }
    // A turned surface with one paint at each rim, so glass can fade.
    void Turned(int Id,V Middle,FQuat Pose,double Lo,double Hi,double R0,double R1,const Paint& Low,const Paint& High,
        int Steps,double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Middle);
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
    // A flat instrument ring, square in section.
    void Band(int Id,V Middle,FQuat Pose,double Near,double Far,double Half,const Paint& Tone,int Steps)
    {
        Turned(Id,Middle,Pose,-Half,Half,Far,Far,Tone,Tone,Steps);
        Turned(Id,Middle,Pose,Half,-Half,Near,Near,Tone,Tone,Steps);
        Turned(Id,Middle,Pose,Half,Half,Far,Near,Tone,Tone,Steps);
        Turned(Id,Middle,Pose,-Half,-Half,Near,Far,Tone,Tone,Steps);
    }
    // A closed disc or drum.
    void Puck(int Id,V Middle,FQuat Pose,double R,double Half,const Paint& Rim,const Paint& Face,int Steps)
    {
        Turned(Id,Middle,Pose,-Half,Half,R,R,Rim,Rim,Steps);
        Turned(Id,Middle,Pose,Half,Half,R,0.,Face,Face,Steps);
        Turned(Id,Middle,Pose,-Half,-Half,0.,R,Face,Face,Steps);
    }
    // Runs a section along a path, all in one skin. The path goes counterclockwise
    // about Up, and the section from below round the outside. Round joins the ends of
    // the path, and Shut those of the section.
    void Sweep(int Id,TConstArrayView<FStop> Path,TConstArrayView<FLobe> Section,bool Round,bool Shut,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn();
        const int First=Mesh.P.Num(),Rows=Path.Num(),Cols=Section.Num();
        for(const FStop& Stop:Path)for(const FLobe& Lobe:Section)
            Mesh.Vertex(Kit.At(Stop.At+(Stop.Out*Lobe.Out+Stop.Up*Lobe.Up)*Stop.Size),
                Turn.RotateVector((Stop.Out*cos(Lobe.Way)+Stop.Up*sin(Lobe.Way)).GetSafeNormal()),Mixed(Low,High,Lobe.Tone));
        for(int I=0;I+(Round?0:1)<Rows;++I)for(int J=0;J+(Shut?0:1)<Cols;++J)
        {
            const int A=First+I*Cols+J,B=First+((I+1)%Rows)*Cols+J,Step=(J+1)%Cols-J;
            // Whatever is turned to a point has nothing on that side.
            if(!Mesh.P[A].Equals(Mesh.P[B],.01))Mesh.Tri(A,B+Step,B);
            if(!Mesh.P[A+Step].Equals(Mesh.P[B+Step],.01))Mesh.Tri(A,A+Step,B+Step);
        }
    }
    // Round work: a ring of this radius or, with none, whatever comes off a lathe. It goes all
    // the way round, or only From one bearing To another.
    void Turnery(int Id,V Middle,const FQuat& Pose,int Steps,double R,TConstArrayView<FLobe> Section,bool Shut,
        const Paint& Low=Bronze,const Paint& High=Gold,double From=0.,double To=2.*Pi)
    {
        if(!Ornate)return;
        const bool Full=To-From>2.*Pi-.01;
        TArray<FStop,TInlineAllocator<32>> Path;
        for(int J=0;J<Steps+(Full?0:1);++J)
        {
            const V D=Pose.RotateVector(Compass(FMath::Lerp(From,To,double(J)/Steps)));
            Path.Add({Middle+D*R,D,Pose.GetAxisZ(),1.});
        }
        Sweep(Id,Path,Section,Full,Shut,Low,High);
    }
    // A full round boss, where several bars come together.
    void Boss(int Id,V Middle,double R,double Half,int Steps=12)
    {
        const FLobe Drum[]={{0.,-Half,-Pi*.5,.35},{.66*R,-Half,-1.2,.4},{R,-.48*Half,-.4,.75},{R,.48*Half,.4,1.},{.66*R,Half,1.2,1.},{0.,Half,Pi*.5,1.}};
        Turnery(Id,Middle,FQuat::Identity,Steps,0.,Drum,false);
    }
    // A band round something with flat sides. It keeps to them, and only its corners
    // are nipped, or with Soft rolled over. R reaches the corners of what it holds.
    void Collar(int Id,V Middle,int Sides,double R,double Phase,double Nip,TConstArrayView<FLobe> Section,bool Shut,bool Soft=false,
        const Paint& Low=Bronze,const Paint& High=Gold)
    {
        if(!Ornate)return;
        const double Half=Pi/Sides;
        TArray<FStop,TInlineAllocator<24>> Path;
        for(int J=0;J<Sides;++J)
        {
            const double A=Phase+2.*J*Half;
            const V D=Compass(A),Tip=Middle+D*R,Before=Compass(A-Half),After=Compass(A+Half);
            Path.Add({Tip-(V::UpVector^Before)*Nip,Before,V::UpVector,1.});
            if(Soft)Path.Add({Tip-D*(Nip*(1./cos(Half)-1.)/tan(Half)),D,V::UpVector,1.});
            Path.Add({Tip+(V::UpVector^After)*Nip,After,V::UpVector,1.});
        }
        Sweep(Id,Path,Section,true,Shut,Low,High);
    }
    // Where a six-sided stone stands in its plinth: a gold lip that covers the rim of that
    // and rolls in against the stone. R reaches the corners of the stone, and Ledge goes on
    // from there to those of the plinth.
    void Socket(int Id,V Middle,double R,double Ledge)
    {
        const double Far=(Ledge+1.3)*Corner;
        const FLobe Lobes[]={{Far-4.2,-2.,-1.3,.3},{Far,-.4,-.65,.8},{Far+.4,3.,.3,1.},{Far-3.,6.6,1.05,1.},{-3.,8.,1.45,.85}};
        Collar(Id,Middle,6,R,Pi/6.,2.,Lobes,false);
    }
    // A bar bent through these points, Thick at the first and Thin at the last. Side leaves
    // whatever it runs round, or the plane of the bend. It starts inside something, and is
    // closed at its other end.
    void Wire(int Id,TConstArrayView<V> Points,V Side,double RootWidth,double Thin,TConstArrayView<FLobe> Section,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const int Last=Points.Num()-1;
        TArray<FStop,TInlineAllocator<8>> Path;
        for(int J=0;J<=Last;++J)
        {
            const V Run=(Points[FMath::Min(J+1,Last)]-Points[FMath::Max(J-1,0)]).GetSafeNormal(),Out=(Side-Run*(Side|Run)).GetSafeNormal();
            Path.Add({Points[J],Out,Out^Run,FMath::Lerp(RootWidth,Thin,double(J)/Last)});
        }
        Sweep(Id,Path,Section,false,true,Low,High);
        auto& Mesh=Kit.Art(Id);
        const int Count=Section.Num(),K=Mesh.P.Num()-Count;
        for(int J=1;J+1<Count;++J)Mesh.Tri(K,K+J,K+J+1);
    }
    // A length of taut rope. Both of its ends lie inside something else.
    void Hawser(int Id,V Low,V High,double R)
    {
        const double Long=V::Distance(Low,High);
        const FLobe Side[]={{R,0.,0.,1.},{R,Long,0.,1.}};
        Turnery(Id,Low,FQuat::FindBetweenNormals(V::UpVector,(High-Low).GetSafeNormal()),8,0.,Side,false,Rope,Rope);
    }
    // Turns of rope round a Stake that is as thick as Half. Those that people see from close by
    // bend round its edges, and the others are nipped there.
    void Wound(int Id,V Middle,double Half,int Turns,double R,double Out,bool Close)
    {
        Collar(Id,Middle,4,Half*FMath::Sqrt(2.),0.,4.,Coil(Turns,R,Out),false,Close,Mixed(Rope,Plank,.55),Rope);
    }
    // A hawser made fast to a Stake. It goes round four times. Then its end comes away from the
    // top turn, on the side that looks to Facing, crosses over the others and hangs down.
    void Moored(int Id,V Middle,double Half,double Facing)
    {
        if(!Ornate)return;
        Wound(Id,Middle,Half,4,2.9,4.4,true);
        // Along that side, up, and out from it. The first of them lies within the top turn.
        static constexpr double Marks[][3]={{-12.,8.7,1.4},{-8.4,8.5,3.4},{-4.8,6.6,5.9},{-.8,1.8,7.},{3.4,-4.6,6.9},{6.8,-10.8,5.7},
            {8.6,-16.4,3.8},{9.,-21.3,2.9},{8.7,-25.4,2.9}};
        const V Out=Compass(Facing),Along=V::UpVector^Out;
        TArray<V,TInlineAllocator<12>> Line;
        for(const auto& Mark:Marks)Line.Add(Middle+Along*Mark[0]+Lift(Mark[1])+Out*(Half+Mark[2]));
        Wire(Id,Line,Out,2.7,2.5,Dowel(6),Mixed(Rope,Plank,.55),Rope);
    }
    // A link of chain: a bar of radius R bent into a loop. It measures twice Long on the outside,
    // and twice Broad the other way.
    void Link(int Id,V Middle,V Along,V Across,double Long,double Broad,double R,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        constexpr int Steps=4;
        const V Up=Along^Across;
        TArray<FStop,TInlineAllocator<12>> Path;
        for(int J=0;J<2*Steps+2;++J)
        {
            // Half round one end, and then half round the other.
            const bool Back=J>Steps;
            const double A=((Back?J-1.:J)/Steps-.5)*Pi;
            const V Out=Along*cos(A)+Across*sin(A);
            Path.Add({Middle+Along*((Long-Broad)*(Back?-1.:1.))+Out*(Broad-R),Out,Up,R});
        }
        Sweep(Id,Path,Dowel(5),true,true,Low,High);
    }
    // Two turns of rope side by side round a load, each as broad as Wide. They run in the YZ plane
    // of Pose, reach HY and HZ from Middle and bend over the corners. A load that is Slung has
    // them all the way round. On any other they come up from below, over the top and down again.
    void Lash(int Id,V Middle,const FQuat& Pose,double Wide,double HY,double HZ,bool Slung)
    {
        if(!Ornate)return;
        constexpr int Steps=3;
        constexpr double Bend=4.;
        const V X=Pose.GetAxisX(),Y=Pose.GetAxisY(),Z=Pose.GetAxisZ();
        TArray<FStop,TInlineAllocator<16>> Path;
        if(!Slung)Path.Add({Middle+Y*HY-Z*HZ,Y,X,1.});
        for(int J=0;J<(Slung?4:2);++J)
        {
            const V Pivot=Middle+Y*(J%3?Bend-HY:HY-Bend)+Z*(J<2?HZ-Bend:Bend-HZ);
            for(int K=0;K<=Steps;++K)
            {
                const double A=(J+double(K)/Steps)*Pi*.5;
                const V Out=Y*cos(A)+Z*sin(A);
                Path.Add({Pivot+Out*Bend,Out,X,1.});
            }
        }
        if(!Slung)Path.Add({Middle-Y*HY-Z*HZ,-Y,X,1.});
        const FLobe Turns[]={{-2.4,-Wide,-1.2,.2},{0.,-.72*Wide,-.5,.9},{0.,-.28*Wide,.5,.9},{-.9,0.,0.,.25},
            {0.,.28*Wide,-.5,.9},{0.,.72*Wide,.5,1.},{-2.4,Wide,1.2,.3}};
        Sweep(Id,Path,Turns,Slung,false,Mixed(Rope,Plank,.55),Rope);
    }

    // One length of moulding along a face that looks Out, from A to B. That way is
    // counterclockwise about Up. A Mitre of 1 cuts both ends to close a corner with the next
    // length, and 0 cuts them square. A Nip holds them back from the corner. Stopped puts a
    // face on either end. Answers the first point. Those at B follow the ones at A.
    int Length(int Id,V A,V B,V Out,V Up,const FMould& Mould,double Mitre,bool Stopped,double Nip=0.)
    {
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn();
        const V Run=(B-A).GetSafeNormal();
        const int First=Mesh.P.Num(),Count=Mould.Section.Num();
        auto Spot=[&](int End,double Far,double Tall)
        {
            return Kit.At((End?B:A)+Run*((Far*Mitre-Nip)*(End?1.:-1.))+Out*Far+Up*Tall);
        };
        for(int End:{0,1})for(const FLobe& Lobe:Mould.Section)
        {
            // Lit as if the section had been stretched to its size.
            const V Light=Out*(cos(Lobe.Way)*Mould.Half)+Up*(sin(Lobe.Way)*Mould.Proud);
            Mesh.Vertex(Spot(End,Lobe.Out*Mould.Proud,Lobe.Up*Mould.Half),Turn.RotateVector(Light.GetSafeNormal()),Trim(Lobe.Tone+Mould.Dye));
        }
        for(int K=First;K+1<First+Count;++K)
        {
            Mesh.Tri(K,K+Count+1,K+Count);
            Mesh.Tri(K,K+1,K+Count+1);
        }
        if(!Stopped)return First;
        // The section may leave the wall at one height and end over it at another. Then its
        // face needs the corner between them as well.
        const FLobe Foot=Mould.Section[0],Head=Mould.Section.Last();
        for(int End:{0,1})
        {
            const int K=Mesh.P.Num();
            const V Look=Turn.RotateVector((Run*(End?1.:-1.)-Out*Mitre).GetSafeNormal());
            auto Put=[&](double Far,double Tall,double Tone)
            {
                Mesh.Vertex(Spot(End,Far*Mould.Proud,Tall*Mould.Half),Look,Trim(Tone+Mould.Dye));
            };
            if(Foot.Out<Head.Out-.01)Put(Foot.Out,Head.Up,Head.Tone);
            if(Head.Out<Foot.Out-.01)Put(Head.Out,Foot.Up,Foot.Tone);
            for(const FLobe& Lobe:Mould.Section)Put(Lobe.Out,Lobe.Up,Lobe.Tone);
            for(int J=K+1;J+1<Mesh.P.Num();++J)
            {
                if(End)Mesh.Tri(K,J,J+1);
                else Mesh.Tri(K,J+1,J);
            }
        }
        return First;
    }
    // The same all round a body with square corners, which reaches HX and HY from Middle.
    // The corners are mitred or, with a Nip, rolled over. A Lid closes it on top.
    void Surround(int Id,V Middle,const FQuat& Pose,double HX,double HY,const FMould& Mould,double Nip=0.,bool Lid=false)
    {
        if(!Ornate)return;
        const V X=Pose.GetAxisX(),Y=Pose.GetAxisY();
        const V Side[]={X,Y,-X,-Y},Tip[]={X*HX-Y*HY,X*HX+Y*HY,Y*HY-X*HX,-X*HX-Y*HY};
        const int Count=Mould.Section.Num();
        int First[4]={};
        for(int J=0;J<4;++J)First[J]=Length(Id,Middle+Tip[J],Middle+Tip[(J+1)%4],Side[J],Pose.GetAxisZ(),Mould,1.,false,Nip);
        auto& Mesh=Kit.Art(Id);
        if(Nip>0.)for(int J=0;J<4;++J)for(int K=0;K+1<Count;++K)
        {
            const int A=First[J]+Count+K,B=First[(J+1)%4]+K;
            Mesh.Tri(A,B+1,B);
            Mesh.Tri(A,A+1,B+1);
        }
        if(!Lid)return;
        TArray<int,TInlineAllocator<8>> Rim;
        for(int Start:First)
        {
            Rim.Add(Start+Count-1);
            if(Nip>0.)Rim.Add(Start+2*Count-1);
        }
        for(int J=2;J<Rim.Num();++J)Mesh.Tri(Rim[0],Rim[J],Rim[J-1]);
    }
    // Dusk coping on a wall, and a gold line under it. Crest is the middle of the top of the
    // wall, which reaches HX and HY from there. The coping stands 6 cm over it. Its top is
    // a face of its own, so it keeps the grain of the stone, and only the nose is polished.
    void Coping(int Id,V Crest,const FQuat& Pose,double HX,double HY,bool Gilt=true)
    {
        if(!Ornate)return;
        const V Up=Pose.GetAxisZ(),X=Pose.GetAxisX()*(HX-1.6),Y=Pose.GetAxisY()*(HY-1.6),Top=Crest+Up*6.;
        Surround(Id,Crest+Up,Pose,HX,HY,{Nosing,4.,5.,InSlate});
        Pane(Id,Top-X-Y,Top+X-Y,Top+X+Y,Top-X+Y,Dusk,Dusk);
        if(Gilt)Surround(Id,Crest-Up*10.,Pose,HX,HY,{Bead,2.,2.6,InGold});
    }
    // A gold line along a wall, cut square at both ends. X is how far the face that carries
    // it stands out of the bay. A Bead is quite round. Where two lines cross at a corner, a
    // Fillet with its flat face closes it better.
    void Gild(int Id,const FBay& F,double From,double To,double Z,const FMould& Mould,double X=0.)
    {
        if(!Ornate)return;
        Length(Id,F.At(V(X,FMath::Min(From,To),Z)),F.At(V(X,FMath::Max(From,To),Z)),F.Turn.GetAxisX(),V::UpVector,Mould,0.,true);
    }

    // Grinds the edges of a stone. Every facet keeps its plane and its own light, and
    // is only drawn in by Rim from the edges that it shares. Narrow strips join them up
    // again, so the light rolls over from each to the next. That takes triangles, but
    // hardly a point more than the bare facets had. With a Glint the strips do get
    // points of their own, to be paler than the stone, and with a Depth each broad
    // facet is deeper in the middle.
    void Polish(int Id,const FGem& Stone,double Rim,TFunctionRef<Paint(double,const V&)> Ink,double Depth=0.,double Glint=0.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn();
        const int Count=Stone.Facets.Num();
        auto Sides=[&](int F){return Stone.Facets[F].Count;};
        // The edge across every edge, with four places kept for each facet.
        TArray<int,TInlineAllocator<288>> Twin;
        Twin.Init(INDEX_NONE,4*Count);
        for(int F=0;F<Count;++F)for(int K=0;K<Sides(F);++K)
        {
            const int A=Stone.Facets[F].At[K],B=Stone.Facets[F].At[(K+1)%Sides(F)];
            for(int G=F+1;G<Count && Twin[4*F+K]==INDEX_NONE;++G)for(int M=0;M<Sides(G);++M)
            {
                if(Stone.Facets[G].At[M]!=B || Stone.Facets[G].At[(M+1)%Sides(G)]!=A)continue;
                Twin[4*F+K]=4*G+M;
                Twin[4*G+M]=4*F+K;
            }
        }
        TArray<int,TInlineAllocator<72>> Base,Edge,Eye;
        for(int F=0;F<Count;++F)
        {
            const FGem::FFacet& Own=Stone.Facets[F];
            const int N=Own.Count;
            V Q[4],In[4],P[4];
            double Off[4],Girth=0.;
            for(int K=0;K<4;++K)Q[K]=Stone.Nodes[Own.At[K]];
            const V Cross=(Q[2]-Q[0])^(Q[3]-Q[1]),Normal=Cross.GetSafeNormal(),Light=Turn.RotateVector(Normal);
            for(int K=0;K<N;++K)
            {
                const V Run=Q[(K+1)%N]-Q[K];
                In[K]=(Normal^Run).GetSafeNormal();
                Girth+=Run.Size();
            }
            // Twice the area over the girth is the circle that just fits inside. An edge
            // that nothing else shares stays where it is.
            const double Least=Cross.Size()/FMath::Max(.01,Girth),Wide=FMath::Min(Rim,.4*Least);
            for(int K=0;K<N;++K)Off[K]=Twin[4*F+K]==INDEX_NONE?0.:Wide;
            V Mid=V::ZeroVector;
            double Tone=0.;
            for(int K=0;K<N;++K)
            {
                const int J=(K+N-1)%N;
                const double Bent=In[J]|In[K],Rest=FMath::Max(.004,1.-Bent*Bent);
                P[K]=Q[K]+((In[J]*(Off[J]-Bent*Off[K])+In[K]*(Off[K]-Bent*Off[J]))/Rest).GetClampedToMaxSize(9.*Wide);
                Mid+=P[K]/double(N);
                Tone+=Own.Tone[K]/N;
            }
            Base.Add(Mesh.P.Num());
            for(int K=0;K<N;++K)Mesh.Vertex(Kit.At(P[K]),Light,Ink(Own.Tone[K],P[K]));
            Edge.Add(Glint>0.?Mesh.P.Num():Base.Last());
            if(Glint>0.)for(int K=0;K<N;++K)Mesh.Vertex(Kit.At(P[K]),Light,Ink(Own.Tone[K]+Glint,P[K]));
            Eye.Add(Depth>0. && Least>10.?Mesh.P.Num():INDEX_NONE);
            if(Eye.Last()!=INDEX_NONE)Mesh.Vertex(Kit.At(Mid),Light,Ink(Tone-Depth,Mid));
        }
        // The strips come first. They tie all the points together, and the facade then
        // takes the stone for one piece.
        for(int F=0;F<Count;++F)for(int K=0;K<Sides(F);++K)
        {
            const int Across=Twin[4*F+K];
            if(Across<4*F+K)continue;
            const int G=Across/4,M=Across%4;
            const int A=Edge[F]+K,B=Edge[F]+(K+1)%Sides(F),D=Edge[G]+M,E=Edge[G]+(M+1)%Sides(G);
            Mesh.Tri(B,E,A);
            Mesh.Tri(B,D,E);
        }
        // Then what is left at each corner, between the ends of the strips. Stepping over
        // the edge that leaves a corner is the way round clockwise.
        TArray<bool,TInlineAllocator<288>> Done;
        Done.Init(false,4*Count);
        for(int F=0;F<Count;++F)for(int K=0;K<Sides(F);++K)
        {
            if(Done[4*F+K])continue;
            // Back up to an open side, unless there is stone all the way round.
            int G=F,M=K,Back=INDEX_NONE;
            for(;;)
            {
                Back=Twin[4*G+(M+Sides(G)-1)%Sides(G)];
                if(Back==INDEX_NONE || Back==4*F+K)break;
                G=Back/4;
                M=Back%4;
            }
            TArray<int,TInlineAllocator<16>> Fan;
            while(!Done[4*G+M])
            {
                Done[4*G+M]=true;
                Fan.Add(Edge[G]+M);
                const int On=Twin[4*G+M];
                if(On==INDEX_NONE)break;
                G=On/4;
                M=(On%4+1)%Sides(G);
            }
            for(int J=2;J<Fan.Num();++J)Mesh.Tri(Fan[0],Fan[J-1],Fan[J]);
            // An edge that runs out at a sharp open corner has cut the point off it. That is
            // put back, so stars and lozenges keep their outline.
            if(Back!=INDEX_NONE || Fan.Num()<2)continue;
            const int A=Fan[0],B=Fan.Last();
            const V Tip=Kit.At(Stone.Nodes[Stone.Facets[F].At[K]]),Light=(Mesh.N[A]+Mesh.N[B]).GetSafeNormal();
            if(V::DistSquared(Tip,(Mesh.P[A]+Mesh.P[B])*.5)<.2*V::DistSquared(Mesh.P[A],Mesh.P[B]))continue;
            if((((Mesh.P[B]-Mesh.P[A])^(Tip-Mesh.P[A]))|Light)>=0.)continue;
            Mesh.Tri(A,B,Mesh.P.Num());
            Mesh.Vertex(Tip,Light,Paint((Mesh.Colors[A]+Mesh.Colors[B])*.5f,float(Mesh.UV[A].X),float(Mesh.UV[A].Y)));
        }
        for(int F=0;F<Count;++F)
        {
            const int N=Sides(F),A=Base[F];
            if(Eye[F]==INDEX_NONE)for(int K=2;K<N;++K)Mesh.Tri(A,A+K,A+K-1);
            else for(int K=0;K<N;++K)Mesh.Tri(Eye[F],A+(K+1)%N,A+K);
        }
    }
    // An upright prism of crystal. Both of its ends are under a collar.
    void Shaft(int Id,V Foot,int Sides,double Lo,double Hi,double R0,double R1,double Low,double High,double Phase)
    {
        if(!Ornate)return;
        FGem Stone;
        const int A=Stone.Ring(Foot+Lift(Lo),FQuat::Identity,Sides,R0,Phase),B=Stone.Ring(Foot+Lift(Hi),FQuat::Identity,Sides,R1,Phase);
        for(int J=0;J<Sides;++J)Stone.Quad(A+J,A+(J+1)%Sides,B+(J+1)%Sides,B+J,Low,High);
        Polish(Id,Stone,3.2,[](double T,const V&){return Gem(T);},.14,.2);
    }
    // A low roof of crystal, on a head with four sides or more.
    void Cap(int Id,V Foot,int Sides,double R,double Tall,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        FGem Stone;
        const int A=Stone.Ring(Foot,FQuat::Identity,Sides,R),Tip=Stone.Node(Foot+Lift(Tall));
        for(int J=0;J<Sides;++J)Stone.Tri(A+J,A+(J+1)%Sides,Tip,0.,0.,1.);
        Polish(Id,Stone,1.8,[&](double T,const V&){return Mixed(Low,High,T);});
    }

    // Crisp frustum with flat facets. Radii reach the corners and R0 is never 0.
    void Cut(int Id,V Foot,FQuat Pose,int Sides,double Lo,double Hi,double R0,double R1,
        const Paint& Low,const Paint& High,double Phase=0.)
    {
        if(!Ornate)return;
        const V Up=Pose.GetAxisZ();
        for(int J=0;J<Sides;++J)
        {
            const V D0=Pose.RotateVector(Compass(Phase+J*2.*Pi/Sides)),D1=Pose.RotateVector(Compass(Phase+(J+1)*2.*Pi/Sides));
            const V A=Foot+D0*R0+Up*Lo,B=Foot+D1*R0+Up*Lo;
            if(R1>0.)Pane(Id,A,B,Foot+D1*R1+Up*Hi,Foot+D0*R1+Up*Hi,Low,High);
            else Shard(Id,A,B,Foot+Up*Hi,Low,High);
        }
    }
    // One cut crystal: a narrow root, a broad shoulder and a long tip. Any under Slender
    // keep bare edges, since a bevel there is lost from a few steps away.
    void Crystal(int Id,V Foot,V Aim,double R,double Long,const Paint& Low,const Paint& High,double Slender=16.)
    {
        if(!Ornate)return;
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Aim.GetSafeNormal());
        if(R<Slender)
        {
            const Paint Mid=Mixed(Low,High,.5);
            Cut(Id,Foot,Pose,6,0.,Long*.56,R*.8,R,Low,Mid);
            Cut(Id,Foot,Pose,6,Long*.56,Long,R,0.,Mid,High);
            return;
        }
        // The great ones have a small star ground into every facet of the tip, and are
        // paler along their edges than in their depth.
        const bool Great=R>30.;
        const V Up=Pose.GetAxisZ();
        FGem Stone;
        const int Root=Stone.Ring(Foot,Pose,6,R*.8),Neck=Stone.Ring(Foot+Up*(Long*.56),Pose,6,R),Tip=Stone.Node(Foot+Up*Long);
        for(int J=0;J<6;++J)
        {
            const int Q=(J+1)%6;
            Stone.Quad(Root+J,Root+Q,Neck+Q,Neck+J,0.,.5);
            if(Great)Stone.Star(Neck+J,Neck+Q,Tip,Foot+Up*(Long*.7)+Pose.RotateVector(Compass((J+.5)*Pi/3.))*(R*.63),.5,1.,.56);
            else Stone.Tri(Neck+J,Neck+Q,Tip,.5,.5,1.);
        }
        Polish(Id,Stone,FMath::Clamp(.07*R,1.3,3.4),[&](double T,const V&){return Mixed(Low,High,T);},Great?.1:0.,Great?.16:0.);
    }
    // Small crystals sprouting around a body that has its own collider.
    void Sprouts(int Id,V Foot,double Ring,double Long,int Count,int Seed,double Slender=16.)
    {
        if(!Ornate)return;
        for(int J=0;J<Count;++J)
        {
            const double A=(J+.6*Grain(J,1,Seed))*2.*Pi/Count,Size=.6+.55*Grain(J,2,Seed);
            const V D=Compass(A);
            Crystal(Id,Foot+D*Ring,D*.42+Lift(1.),Long*.17*Size,Long*Size,Gem(.1+.3*Grain(J,3,Seed)),Gem(.75+.25*Grain(J,4,Seed)),Slender);
        }
    }
    // A low pyramid on a wall.
    void Stud(int Id,const FBay& F,V Middle,double Wide,double Tall,double Proud,int Sides,double Phase,
        const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        auto Rim=[&](int J)
        {
            const double A=Phase+J*2.*Pi/Sides;
            return F.At(Middle+V(0.,Wide*cos(A),Tall*sin(A)));
        };
        const V Peak=F.At(Middle+V(Proud,0.,0.));
        if(FMath::Min(Wide,Tall)<12.)
        {
            for(int J=0;J<Sides;++J)Shard(Id,Rim(J),Rim(J+1),Peak,Low,High);
            return;
        }
        FGem Stone;
        for(int J=0;J<Sides;++J)Stone.Node(Rim(J));
        const int Tip=Stone.Node(Peak);
        for(int J=0;J<Sides;++J)Stone.Tri(J,(J+1)%Sides,Tip,0.,0.,1.);
        // Those with more than four sides mark a door or stand on the heart of the keep.
        Polish(Id,Stone,FMath::Clamp(.062*FMath::Min(Wide,Tall),1.2,2.6),[&](double T,const V&){return Mixed(Low,High,T);},0.,Sides>4?.16:0.);
    }
    // The mark of the fortress. Each ray is folded down its length, lit on one
    // side and shaded on the other.
    void Rose(int Id,const FBay& F,V Middle,double R,const Paint& Light,const Paint& Dark)
    {
        if(!Ornate)return;
        auto Spot=[&](double A,double Far,double Proud){return F.At(Middle+V(Proud,Far*cos(A),Far*sin(A)));};
        // Node 0 is the eye. Then come eight tips, each with the valley to its left.
        FGem Star;
        Star.Node(Spot(0.,0.,1.+R*.14));
        for(int J=0;J<8;++J)
        {
            Star.Node(Spot(J*Eighth,J%2?R*.64:R,1.));
            Star.Node(Spot((J+.5)*Eighth,R*.3,1.));
        }
        for(int J=0;J<8;++J)
        {
            const int Tip=1+2*J;
            Star.Tri(0,2+2*((J+7)%8),Tip,1.,1.,1.);
            Star.Tri(0,Tip,Tip+1,0.,0.,0.);
        }
        Polish(Id,Star,FMath::Clamp(.03*R,.8,1.6),[&](double T,const V&){return Mixed(Dark,Light,T);});
    }
    // The same mark laid flat in a floor.
    void Inlay(int Id,V Middle,double R,const Paint& Light,const Paint& Dark)
    {
        if(!Ornate)return;
        for(int J=0;J<8;++J)
        {
            const double A=J*Eighth;
            const V Tip=Middle+Compass(A)*(J%2?R*.64:R),Left=Middle+Compass(A+Eighth*.5)*(R*.3),Right=Middle+Compass(A-Eighth*.5)*(R*.3);
            Shard(Id,Middle,Right,Tip,Light,Light);
            Shard(Id,Middle,Tip,Left,Dark,Dark);
        }
    }
    // Violet crystal growing out of a wall as one folded sheet in a gold frame.
    void Facets(int Id,const FBay& F,V Lo,V Hi,int Cols,int Rows,double Proud,int Seed)
    {
        if(!Ornate)return;
        const double Y0=FMath::Min(Lo.Y,Hi.Y),Y1=FMath::Max(Lo.Y,Hi.Y),X=FMath::Max(Lo.X,Hi.X);
        // What stands out is thin and pale, and what lies back is deep. That goes by the
        // corner, so the paint runs on over a fold, and only a little of it is the chance
        // of each cut.
        FGem Stone;
        TArray<double,TInlineAllocator<48>> Pale;
        for(int J=0;J<=Rows;++J)for(int I=0;I<=Cols;++I)
        {
            const bool Rim=!I || !J || I==Cols || J==Rows;
            const double U=(I+(Rim?0.:.6*(Grain(I,J,Seed)-.5)))/Cols,W=(J+(Rim?0.:.6*(Grain(J,I,Seed+7)-.5)))/Rows,Out=Grain(I*3+J,I+J*5,Seed+3);
            Stone.Node(F.At(V(X+(Rim?2.:4.+Proud*Out),FMath::Lerp(Y0,Y1,U),FMath::Lerp(Lo.Z,Hi.Z,W))));
            Pale.Add(.12+.56*J/Rows+(Rim?-.04:.3*Out-.02));
        }
        for(int I=0;I<Cols;++I)for(int J=0;J<Rows;++J)
        {
            const int A=J*(Cols+1)+I,B=A+1,E=A+Cols+1,D=E+1;
            const double T=.24*(Grain(I,J,Seed+11)-.5),W=.24*(Grain(J,I,Seed+13)-.5);
            auto Cleave=[&](int P0,int P1,int P2,double Shift){Stone.Tri(P0,P1,P2,Pale[P0]+Shift,Pale[P1]+Shift,Pale[P2]+Shift);};
            Cleave(A,B,(I+J)%2?D:E,(I+J)%2?T:W);
            if((I+J)%2)Cleave(A,D,E,W);
            else Cleave(B,D,E,T);
        }
        Polish(Id,Stone,2.,[](double T,const V&){return Gem(T);});
        // The mount lies on the wall like a picture frame, so its up is the way out of the wall.
        Surround(Id,F.At(V(X,(Y0+Y1)*.5,(Lo.Z+Hi.Z)*.5)),F.Turn*Outward(),(Y1-Y0)*.5,(Hi.Z-Lo.Z)*.5,{Mount,1.,1.,InGold});
    }

    // Salt blown against a wall, thick at its toe and thin along the crest. Lean carries
    // the top to one side of the middle.
    void Bank(int Id,const FBay& F,double Middle,double Wide,double Tall,double Lean)
    {
        if(!Ornate)return;
        constexpr int Steps=6;
        const Paint Thin=Mixed(Crust,Lilac,.4);
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn(F.Turn);
        const int K=Mesh.P.Num();
        Mesh.Vertex(Kit.At(F.At(V(14.+.16*Tall,Middle+.4*Lean*Wide,-4.))),Turn.RotateVector(V(.8,0.,.6)),Salt);
        for(int J=0;J<=Steps;++J)
        {
            const double U=2.*J/Steps-1.,Rise=FMath::Square(cos(.5*Pi*U));
            Mesh.Vertex(Kit.At(F.At(V(10.6,Middle+Wide*(U+Lean*Rise),FMath::Lerp(-4.,Tall,Rise)))),
                Turn.RotateVector(V(1.,.6*U,.35).GetSafeNormal()),Thin);
            if(J)Mesh.Tri(K,K+J,K+1+J);
        }
    }
    // Dark foot with a gold line. Salt has crept up it in soft, uneven banks.
    void Footing(int Id,const FBay& F,double From,double To,int Seed)
    {
        if(!Ornate)return;
        const double Y0=FMath::Min(From,To),Y1=FMath::Max(From,To);
        Dress(Id,F,V(-2.,Y0,Below),V(10.,Y1,46.),Slate);
        Gild(Id,F,Y0,Y1,48.5,{Fillet,7.,2.5,InGold});
        const int Count=FMath::Max(1,int((Y1-Y0)/46.));
        for(int J=0;J<Count;++J)
        {
            const double Wide=14.+15.*Grain(J,1,Seed),Mid=FMath::Clamp(FMath::Lerp(Y0,Y1,(J+Grain(J,2,Seed))/Count),Y0+Wide,FMath::Max(Y0+Wide,Y1-Wide));
            const double Tall=11.+34.*Grain(J,3,Seed)*Grain(J,4,Seed);
            Bank(Id,F,Mid,Wide,Tall,Grain(J,5,Seed)-.5);
        }
    }
    // Pale string course over a gold line, where one storey meets the next.
    void Belt(int Id,const FBay& F,double From,double To,double Z)
    {
        Dress(Id,F,V(-2.,From,Z-26.),V(9.,To,Z-4.),Carved);
        Gild(Id,F,From,To,Z-28.4,{Fillet,6.,2.6,InGold});
    }
    // A few proud stones, some older than the rest.
    void Ashlar(int Id,const FBay& F,double From,double To,double Lo,double Hi,int Count,int Seed)
    {
        if(!Ornate)return;
        const double Y0=FMath::Min(From,To),Y1=FMath::Max(From,To);
        for(int J=0;J<Count;++J)
        {
            const double Wide=18.+18.*Grain(J,1,Seed),Mid=FMath::Lerp(Y0+Wide,Y1-Wide,Grain(J,2,Seed)),Z=FMath::Lerp(Lo,Hi,(J+.2+.6*Grain(J,3,Seed))/Count);
            Dress(Id,F,V(-3.,Mid-Wide,Z-12.),V(2.,Mid+Wide,Z+12.),J%3?Weathered:Lilac);
        }
    }
    // Long and short stones round an outside corner. Ox and Oy point outward.
    void Quoins(int Id,V Foot,double Ox,double Oy,double Lo,double Hi,int Rows)
    {
        if(!Ornate)return;
        const double Step=(Hi-Lo)/Rows;
        for(int J=0;J<Rows;++J)
        {
            const double Long=J%2?26.:46.,Deep=J%2?46.:26.;
            const V Near=V(Foot.X-Ox*Long,Foot.Y-Oy*Deep,Lo+J*Step+1.),Far=V(Foot.X+Ox*4.,Foot.Y+Oy*4.,Lo+(J+1)*Step-1.);
            Kit.Box(Id,(Near+Far)*.5,((Far-Near)*.5).GetAbs(),J%2?Carved:J%4?Weathered:Lilac);
        }
    }
    // Frame of a real opening through a wall of this depth.
    void Casing(int Id,const FBay& F,double From,double To,double Sill,double Head,double Deep=36.)
    {
        const double Y0=FMath::Min(From,To),Y1=FMath::Max(From,To);
        Dress(Id,F,V(-Deep-8.,Y0-14.,Sill-9.),V(10.,Y1+14.,Sill+1.),Dusk);
        Dress(Id,F,V(-Deep-5.,Y0-11.,Head-1.),V(7.,Y1+11.,Head+10.),Carved);
        Dress(Id,F,V(-Deep-5.,Y0-11.,Sill+1.),V(7.,Y0+1.,Head-1.),Carved);
        Dress(Id,F,V(-Deep-5.,Y1-1.,Sill+1.),V(7.,Y1+11.,Head-1.),Carved);
        Gild(Id,F,Y0-11.4,Y1+11.4,Head+5.,{Bead,2.2,2.4,InGold},7.);
        Stud(Id,F,V(6.,(Y0+Y1)*.5,Head+5.),17.,20.,12.,4,0.,GemMid,GemPale);
    }
    // Frame of a doorway. Each jamb belongs to its own wall and the head to the
    // lintel, and a gem marks the way in. Middle is the centre along the face.
    void Portal(int Left,int Right,int Head,const FBay& F,double Middle,double Half,double Base,double Top,double Deep=36.)
    {
        Dress(Left,F,V(-Deep-5.,Middle-Half-15.,Base),V(12.,Middle-Half+1.,Top-1.),Carved);
        Dress(Right,F,V(-Deep-5.,Middle+Half-1.,Base),V(12.,Middle+Half+15.,Top-1.),Carved);
        Dress(Head,F,V(-Deep-5.,Middle-Half-15.,Top-1.),V(12.,Middle+Half+15.,Top+14.),Carved);
        Gild(Head,F,Middle-Half-15.4,Middle+Half+15.4,Top+6.5,{Bead,2.4,2.8,InGold},12.);
        for(double S:{-1.,1.})Gild(S<0.?Left:Right,F,Middle+S*(Half+8.)-7.,Middle+S*(Half+8.)+7.,Base+121.,{Bead,3.4,3.2,InGold},12.);
        Stud(Head,F,V(9.,Middle,Top+38.),22.,30.,18.,6,Pi*.5,GemMid,GemPale);
    }
    // Aqua glass in a gold lattice, set on a blind wall.
    void Glazing(int Id,const FBay& F,double Middle,double Half,double Sill,double Head)
    {
        if(!Ornate)return;
        const double Mid=(Sill+Head)*.5;
        auto Spot=[&](double Y,double Z,double Proud){return F.At(V(Proud,Middle+Y,Z));};
        const V Eye=Spot(0.,Mid,5.),A=Spot(-Half,Sill,2.),B=Spot(Half,Sill,2.),D=Spot(Half,Head,2.),E=Spot(-Half,Head,2.);
        // Four lights under one run of paint, so only their slope tells them apart. The
        // glints lie along both sides of the bars.
        FGem Glass;
        for(const V& P:{A,B,D,E,Eye})Glass.Node(P);
        constexpr double Tone[]={.14,.14,.86,.86};
        for(int J=0;J<4;++J)Glass.Tri(J,(J+1)%4,4,Tone[J],Tone[(J+1)%4],.5);
        Polish(Id,Glass,4.5,[](double T,const V&){return Aqua(T);},.1,.14);
        Bar(Id,A,D,2.4,Gold,4);
        Bar(Id,B,E,2.4,Gold,4);
        Dress(Id,F,V(-2.,Middle-Half-12.,Sill-10.),V(13.,Middle+Half+12.,Sill),Dusk);
        Dress(Id,F,V(-2.,Middle-Half-9.,Head),V(9.,Middle+Half+9.,Head+10.),Carved);
        for(double S:{-1.,1.})Dress(Id,F,V(-2.,Middle+S*Half,Sill),V(9.,Middle+S*(Half+9.),Head),Carved);
    }
    // Low panelling inside a room, with a painted band above it.
    void Wainscot(int Id,const FBay& F,double From,double To,double Base)
    {
        Dress(Id,F,V(-2.,From,Base),V(4.,To,Base+66.),Dusk);
        Gild(Id,F,From,To,Base+69.,{Bead,6.,3.2,InGold});
        Dress(Id,F,V(-2.,From,Base+82.),V(1.4,To,Base+94.),Inset);
    }

    // A cut crystal under a gold bell. Its lowest point is Cord+3.1*R under Hook. The edges are
    // ground, and glint, on a stone that people pass Close by.
    void Lamp(int Id,V Hook,double Cord,double R,bool Violet=false,bool Close=false)
    {
        if(!Ornate)return;
        const V Eye=Hook-Lift(Cord+R*1.5);
        const Paint Low=Violet?GemLit:Ember,High=Violet?GemPale:Amber;
        const double Long=Cord+R*.4;
        const FLobe Line[]={{1.5,0.,0.,1.},{1.5,Long,.3,1.},{0.,Long,Pi*.5,1.}};
        Turnery(Id,Hook-Lift(Long),FQuat::Identity,5,0.,Line,false,Bronze,Bronze);
        if(Close)
        {
            const Paint Spark=Violet?Paint(0xfbf4ff,.18f,.08f,.45f):Paint(0xfff1cc,.3f,.05f,1.4f);
            FGem Stone;
            const int Girdle=Stone.Ring(Eye+Lift(R*.3),FQuat::Identity,6,R),Table=Stone.Ring(Eye+Lift(R*1.1),FQuat::Identity,6,R*.42);
            const int Tip=Stone.Node(Eye-Lift(R*1.5));
            for(int J=0;J<6;++J)
            {
                const int Q=(J+1)%6;
                Stone.Quad(Girdle+J,Girdle+Q,Table+Q,Table+J,1.,0.);
                Stone.Tri(Tip,Girdle+Q,Girdle+J,0.,1.,1.);
            }
            Polish(Id,Stone,1.1,[&](double T,const V&){return T>1.?Mixed(High,Spark,(T-1.)/.3):Mixed(Low,High,T);},0.,.3);
        }
        else
        {
            Cut(Id,Eye,FQuat::Identity,6,R*.3,R*1.1,R,R*.42,High,Low);
            Cut(Id,Eye,FQuat(V::ForwardVector,Pi),6,-R*.3,R*1.5,R,0.,High,Low);
        }
        // The bell has a rolled rim. It sits down on the stone and closes about the cord.
        Turnery(Id,Eye,FQuat::Identity,Close?12:9,0.,Contour({{.42,1.,.3},{.74,1.07,.95},{.6,1.22,1.},{.11,1.46,.85}},R,R),false);
        for(int J=0;J<3;++J)
        {
            // Each claw reaches over the girdle of the stone and closes under it.
            const V D=Compass(J*2.*Pi/3.)*R;
            const V Hold[]={Eye+D*.45+Lift(R*1.06),Eye+D+Lift(R*.74),Eye+D*1.14+Lift(R*.28),Eye+D*.8-Lift(R*.18)};
            Wire(Id,Hold,D,1.6,1.1,Dowel(Close?4:3),Bronze,Gold);
        }
        Kit.Kindle(Id,Kit.At(Eye),R,Violet?0xb884ff:0xffa347);
    }
    void Sconce(int Id,const FBay& F,double Y,double Z,bool Violet=false)
    {
        if(!Ornate)return;
        // One arm rises out of a rose on the wall and bends over to the hook.
        V Arm[7];
        for(int J=0;J<7;++J)Arm[J]=F.At(Arc(V(-4.,Y,Z-24.),V(6.,Y,Z+16.),V(36.,Y,Z+8.6),J/6.));
        Wire(Id,Arm,-F.Turn.GetAxisY(),3.,2.,Oval(1.,1.,6),Bronze,Gold);
        Turnery(Id,F.At(V(0.,Y,Z-11.5)),F.Turn*Outward(),10,0.,Contour({{8.4,-1.,.3},{8.2,1.8,.9},{5.,3.8,1.},{0.,4.6,.9}}),false);
        Lamp(Id,F.At(V(32.,Y,Z+8.)),3.,13.,Violet,true);
    }
    // A blown jar with a full belly and a sloping shoulder, and a gold stopper that rolls over its
    // neck. One that is Backed stands against a wall on its -Y side, and nobody sees its back.
    void Jar(int Id,V Foot,double R,double Tall,const Paint& Low,const Paint& High,bool Backed)
    {
        if(!Ornate)return;
        const int Steps=Backed?7:10;
        const double From=Backed?-.35:0.,To=Backed?Pi+.35:2.*Pi;
        Turnery(Id,Foot,FQuat::Identity,Steps,0.,Contour({{.8,0.,0.},{1.,.14,.2},{.97,.56,.55},{.74,.82,.85},{.46,1.,1.}},R,Tall),
            false,Low,High,From,To);
        Turnery(Id,Foot+Lift(Tall),FQuat::Identity,Steps,0.,Contour({{.4*R,-1.6,.3},{.68*R,.6,1.},{0.,3.6,.9}}),false,Bronze,Gold,From,To);
    }

    // Cloth in one skin, over Falls from the edge that it hangs by and Lanes from side to side.
    // Place gives a corner by its fall and its lane, and the light on it comes from the slope of
    // the cloth there, so a fold has no facets. Ink picks the dye of a triangle by its middle.
    // Triangles of one dye share their corners. Where two dyes meet each has its own, so the
    // colour breaks at the seam and the light runs on. Shade deepens a dye, and Give is the share
    // of a gust that a fall takes, which Breeze reads from UV0.X. Down to Waist the diagonals run
    // out from the middle lane, and below it they run back in.
    template<class FPlace,class FInk,class FShade,class FGive>
    void Drape(int Id,TConstArrayView<double> Falls,TConstArrayView<double> Lanes,double Waist,TConstArrayView<Paint> Dyes,
        FPlace Place,FInk Ink,FShade Shade,FGive Give)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Ribbon(Id);
        const int Cols=Lanes.Num(),Count=Dyes.Num();
        // Where a corner lies in the mesh, once for every dye.
        TArray<int,TInlineAllocator<720>> Laid;
        Laid.Init(INDEX_NONE,Falls.Num()*Cols*Count);
        auto Lay=[&](int I,int J,int Dye)
        {
            int& Own=Laid[(I*Cols+J)*Count+Dye];
            if(Own!=INDEX_NONE)return Own;
            const double T=Falls[I],Lane=Lanes[J];
            const V Across=Place(T,Lane+.02)-Place(T,Lane-.02),Rise=Place(T-.01,Lane)-Place(T+.01,Lane);
            Paint Tone=Dyes[Dye];
            const float Glow=Tone.Color.A;
            Tone.Color*=float(Shade(T,Lane));
            Tone.Color.A=Glow;
            Own=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Place(T,Lane)),Kit.Turn().RotateVector((Across^Rise).GetSafeNormal()),Tone);
            Mesh.UV.Last().X=Give(T);
            return Own;
        };
        // Shows along (P1-P0)^(P2-P0), like a pane.
        auto Face=[&](int I0,int J0,int I1,int J1,int I2,int J2)
        {
            const int Dye=Ink((Falls[I0]+Falls[I1]+Falls[I2])/3.,(Lanes[J0]+Lanes[J1]+Lanes[J2])/3.);
            const int A=Lay(I0,J0,Dye),B=Lay(I1,J1,Dye),D=Lay(I2,J2,Dye);
            Mesh.Tri(A,D,B);
        };
        for(int I=0;I+1<Falls.Num();++I)for(int J=0;J+1<Cols;++J)
        {
            if((Lanes[J]+Lanes[J+1]>0.)==(Falls[I]+Falls[I+1]<2.*Waist))
            {
                Face(I,J,I+1,J,I+1,J+1);
                Face(I,J,I+1,J+1,I,J+1);
            }
            else
            {
                Face(I,J,I+1,J,I,J+1);
                Face(I,J+1,I+1,J,I+1,J+1);
            }
        }
    }
    // A turned gold weight in the point of a cloth. It takes the same share of a gust as the
    // point does, so the two move as one.
    void Plummet(int Id,V Head,double Give)
    {
        if(!Ornate)return;
        constexpr int Steps=6;
        const FSection Line=Contour({{0.,-9.6,.8},{1.9,-5.6,.85},{2.6,-3.,1.},{1.3,-.9,.5},{1.8,.5,1.},{0.,1.8,1.}});
        auto& Mesh=Kit.Ribbon(Id);
        const FQuat Turn=Kit.Turn();
        const int First=Mesh.P.Num(),Cols=Line.Num();
        for(int I=0;I<Steps;++I)
        {
            const V D=Compass(I*2.*Pi/Steps);
            for(const FLobe& Lobe:Line)
            {
                Mesh.Vertex(Kit.At(Head+D*Lobe.Out+Lift(Lobe.Up)),Turn.RotateVector(D*cos(Lobe.Way)+Lift(sin(Lobe.Way))),Mixed(Bronze,Gold,Lobe.Tone));
                Mesh.UV.Last().X=Give;
            }
        }
        // Both of its ends are points, and have nothing on that side.
        for(int I=0;I<Steps;++I)for(int J=0;J+1<Cols;++J)
        {
            const int A=First+I*Cols+J,B=First+(I+1)%Steps*Cols+J;
            if(J)Mesh.Tri(A,B+1,B);
            if(J+2<Cols)Mesh.Tri(A,A+1,B+1);
        }
    }
    // Pointed violet cloth on a gold batten that holds it clear of the wall. The weight in its
    // point draws it taut, so its folds run down it and not across. The prism is let into the
    // cloth and bends with it. Its sides run along the diagonals of the weave.
    void Banner(int Id,const FBay& F,double Middle,double Top,double Half,double Drop)
    {
        if(!Ornate)return;
        // The batten is rounded in front and at both ends, so the light on its nose goes all the way
        // round. It is closed behind as well, because the piers of the gate are narrower than it.
        constexpr int Turns=6;
        TArray<FStop,TInlineAllocator<2*Turns>> Path;
        for(int J=0;J<2*Turns;++J)
        {
            const bool Second=J>=Turns;
            const double Bearing=(J%Turns/double(Turns-1)+(Second?1.:0.))*Pi;
            Path.Add({F.At(V(8.,Middle+(Second?-Half:Half),Top+.5)),F.Turn.RotateVector(Compass(Bearing)),V::UpVector,1.});
        }
        Sweep(Id,Path,Contour({{0.,-3.4,.35},{6.2,-2.8,.6},{9.,0.,1.},{6.2,2.8,1.},{0.,3.4,1.}}),true,false,Bronze,Gold);

        // The last places lie close together, so that only the very edge of the cloth rolls over.
        static constexpr double Falls[]={0.,.1,.24,.316,.392,.496,.6,.8,.97,1.,1.01},
            Lanes[]={-1.04,-1.,-.95,-.8,-.63,-.46,-.23,0.,.23,.46,.63,.8,.95,1.,1.04};
        const Paint Dyes[]={Silk,Coral,SilkPale,Amber};
        // One fold comes forward in the middle and one at either side. Set moves them a little
        // from one banner to the next.
        const double Set=.4*sin(.7*Middle+.3*Top);
        auto Fold=[&](double Side){return cos(5.8*Side+Set);};
        auto Hang=[&](double T,double Lane)
        {
            // Past 1 the cloth is turned back, along both sides and along the hem.
            const double Side=FMath::Clamp(Lane,-1.,1.),Over=Lane-Side,Down=FMath::Min(1.,T),Under=T-Down;
            const double Out=13.+Half*(.024+.1*Down*(1.15-Down))*Fold(Side)+2.6*Down*(1.3-Down)*sin(2.4*Down+.5*Side+Set);
            return F.At(V(Out-30.*FMath::Abs(Over)-120.*Under,Middle+Side*Half*(1.-.045*sin(Pi*Down))+8.*Over,
                Top+.5*(1.-Down)-Drop*Down*(1.-.2*Down*FMath::Pow(FMath::Abs(Side),.85))-40.*Under));
        };
        Drape(Id,Falls,Lanes,.392,Dyes,Hang,[](double T,double Lane)
        {
            // Violet between two coral borders. One side of the prism is pale, and the other is lit.
            const double Far=FMath::Abs(Lane),U=Far/.46;
            if(Far>.8)return 1;
            if(T<FMath::Lerp(.24,.392,U) || T>FMath::Lerp(.6,.392,U))return 0;
            return Lane<0.?2:3;
        },[&](double T,double Lane)
        {
            // It is darkest just under the batten, in the hollows and where it is turned back.
            return .97+.09*Fold(FMath::Clamp(Lane,-1.,1.))-.17*exp(-14.*T)-(T>1. || FMath::Abs(Lane)>1.?.2:0.);
        },[&](double T){return .0032*Drop*FMath::Min(1.,T);});
        Plummet(Id,Hang(1.,0.),.0032*Drop);
    }
    // One pointed flag of a valance, which bellies out in the middle. The belly narrows with the
    // cloth, so the light is not pinched at the point.
    void Lappet(int Id,const FBay& F,double Middle,double Top,double Half,double Drop,const Paint& Tone)
    {
        static constexpr double Falls[]={0.,.5,1.},Lanes[]={-1.,0.,1.};
        const Paint Dyes[]={Tone};
        Drape(Id,Falls,Lanes,-1.,Dyes,[&](double T,double Lane)
        {
            const double Wide=FMath::Max(.012,1.-T);
            return F.At(V(-6.+4.*Wide*cos(1.6*Lane),Middle+Lane*Half*Wide,Top-Drop*T));
        },[](double,double){return 0;},[](double T,double){return .9+.14*T;},[](double T){return .16*T;});
    }
    // A long pennant on the trade wind, on a gold staff. The waves that run down it grow
    // toward its tail.
    void Pennant(int Id,V Knot,double Long,double Half,const Paint& Tone)
    {
        if(!Ornate)return;
        static constexpr double Falls[]={0.,.08,.17,.26,.35,.44,.53,.62,.71,.8,.9,1.},Lanes[]={-1.,0.,1.};
        const Paint Dyes[]={Tone};
        const V Wind=Kit.Heading.UnrotateVector(V(.86,.51,0.)),Aside=V::UpVector^Wind;
        Drape(Id,Falls,Lanes,-1.,Dyes,[&](double T,double Lane)
        {
            return Knot+Wind*(Long*T)+Aside*(T*(8.*sin(5.2*T+.4)+2.*sin(8.*T+1.2*Lane)))
                +Lift(Lane*Half*(1.-.86*T)-40.*T*T+8.*T*sin(6.*T));
        },[](double,double){return 0;},[](double T,double){return 1.+.1*T*cos(5.2*T+.4);},[](double T){return 2.2*T;});
        Turnery(Id,Knot-Lift(28.),FQuat::Identity,8,0.,Contour({{1.5,0.,.5},{1.5,48.,.9},{3.3,50.6,1.},{3.1,54.,1.},{0.,60.,1.}}),false);
    }
    // Timber under a floor, running along X in the given rows.
    void Joists(int Id,double X0,double X1,double Under,std::initializer_list<double> Rows)
    {
        for(double Y:Rows)Dress(Id,FBay(V(0.,Y,Under),0.),V(X0,-7.,-18.),V(X1,7.,1.),Beam);
    }
    // Gold edging along one side of a floor, seen from the yard. From and To are the corners
    // of that floor, and two edges that meet at one are mitred.
    void Lip(int Id,const FBay& F,double From,double To,double Top)
    {
        if(!Ornate)return;
        const V A=F.At(V(0.,FMath::Min(From,To),Top)),B=F.At(V(0.,FMath::Max(From,To),Top)),Out=F.Turn.GetAxisX();
        Length(Id,A,B,Out,V::UpVector,{Fascia,1.,1.,InSlate},1.,true);
        Length(Id,A,B,Out,V::UpVector,{Edging,1.,1.,InGold},1.,true);
    }
    // Carved cap and foot on a star pier, so its load reads at a glance.
    void Dressing(int Id,V Foot,double Half,double Lo,double Hi)
    {
        if(!Ornate)return;
        const V Base(Foot.X,Foot.Y,0.);
        for(int J=0;J<2;++J)
        {
            const FQuat Turn=Spin(J*Eighth);
            Surround(Id,Base+Lift(Lo+13.),Turn,Half,Half,{Plinth,7.,15.,InSlate});
            Surround(Id,Base+Lift(Hi-13.),Turn,Half,Half,{Capital,8.,14.,InIvory});
            Surround(Id,Base+Lift(Hi-31.),Turn,Half,Half,{Fillet,4.,3.8,InGold});
        }
        // A gem core fills the folds between the eight points. It ends inside the foot and
        // the gold band.
        Cut(Id,Base,FQuat::Identity,8,Lo+21.,Hi-31.,Half*1.15,Half*1.15,Gem(.12),Gem(.72),Eighth*.5);
    }

    // Faces of the keep. On a flank, Y of the bay is -S*X outside and S*X inside.
    static FBay KeepBrow(){return FBay(V(-780.,0.,0.),0.);}
    static FBay KeepRear(){return FBay(V(-1740.,0.,0.),Pi);}
    static FBay KeepFlank(double S){return FBay(V(0.,S*500.,0.),S*Pi*.5);}
    static FBay KeepWithin(double S){return FBay(V(0.,S*464.,0.),-S*Pi*.5);}
    static V Gemstone(){return V(-1160.,0.,0.);}

    // The assay hall. A door on each of three sides, and the root of the opal
    // in the middle of the floor. The root props both storeys above it.
    void KeepHall()
    {
        constexpr double Near[]={-950.,-1270.},Far[]={-1160.,-1480.};
        int Lintel[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=KeepFront[K]=Kit.Panel(Part::Masonry);
            Mass(Id,V(-816,S*110,Below),V(-780,S*500,112),Ivory);
            Mass(Id,V(-816,S*110,112),V(-780,S*245,226),Ivory);
            Mass(Id,V(-816,S*395,112),V(-780,S*500,226),Ivory);
            Mass(Id,V(-816,S*110,226),V(-780,S*500,336),Ivory);
            KeepSide[K]=Wall(V(Near[K],S*464,Below),V(-816,S*500,336));
            KeepSide[K+2]=Wall(V(-1740,S*464,Below),V(Far[K],S*500,336));
            Lintel[K]=Wall(V(Far[K],S*464,262),V(Near[K],S*500,336),{KeepSide[K],KeepSide[K+2]});
            KeepBack[K]=Wall(V(-1740,0,Below),V(-1704,S*464,336));
        }
        const int Gate=Wall(V(-816,-110,262),V(-780,110,336),{KeepFront[0],KeepFront[1]});
        Heart[0]=Kit.Panel(Part::Masonry,420);
        Hexagon(Heart[0],Gemstone(),84,Below,336);
        const int Climb=Flight(V(-1604,-288,0),Pi*.5,190,{});
        Undercroft(Climb,V(-1604,-288,0),Pi*.5,90,Below,4);
        if(!Ornate)return;

        const FBay Brow=KeepBrow(),Rear=KeepRear();
        Portal(KeepFront[0],KeepFront[1],Gate,Brow,0,110,Below,262);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Flank=KeepFlank(S),Within=KeepWithin(S);
            Footing(KeepFront[K],Brow,S*126,S*500,11+K);
            Belt(KeepFront[K],Brow,S*110,S*500,336);
            Casing(KeepFront[K],Brow,S*245,S*395,112,226);
            Ashlar(KeepFront[K],Brow,S*126,S*236,62,300,4,21+K);
            Quoins(KeepFront[K],V(-780,S*500,0),1,S,52,304,6);
            Sconce(KeepFront[K],Brow,S*158,268);

            Footing(KeepSide[K],Flank,S*770,-S*Near[K]-S*14,13+K);
            Footing(KeepSide[K+2],Flank,-S*Far[K]+S*14,S*1750,15+K);
            Belt(KeepSide[K],Flank,S*771,-S*Near[K],336);
            Belt(KeepSide[K+2],Flank,-S*Far[K],S*1749,336);
            Belt(Lintel[K],Flank,-S*Near[K],-S*Far[K],336);
            const double Door=-S*(Near[K]+Far[K])*.5;
            Portal(K?KeepSide[1]:KeepSide[2],K?KeepSide[3]:KeepSide[0],Lintel[K],Flank,Door,105,Below,262);
            Quoins(KeepSide[K+2],V(-1740,S*500,0),-1,S,52,304,6);
            Wainscot(KeepSide[K],Within,S*Near[K],-S*816,0);
            Wainscot(KeepSide[K+2],Within,-S*1704,S*Far[K],0);
            Wainscot(KeepFront[K],FBay(V(-816,0,0),Pi),-S*126,-S*464,0);

            Footing(KeepBack[K],Rear,0,-S*500,17+K);
            Belt(KeepBack[K],Rear,0,-S*500,336);
            Facets(KeepBack[K],Rear,V(0,-S*60,82),V(0,-S*410,286),5,3,24,31+K);
            Wainscot(KeepBack[K],FBay(V(-1704,0,0),0.),0,S*464,0);
        }
        Rose(KeepSide[0],KeepFlank(-1.),V(0,-880,186),46,Gold,Bronze);
        Facets(KeepSide[2],KeepFlank(-1.),V(0,-1670,82),V(0,-1240,286),6,3,26,33);
        Glazing(KeepSide[1],KeepFlank(1.),1160,46,104,244);
        Glazing(KeepSide[1],KeepFlank(1.),950,46,104,244);
        Banner(KeepSide[1],KeepFlank(1.),1055,290,34,190);
        Facets(KeepSide[3],KeepFlank(1.),V(0,1530,82),V(0,1690,286),3,3,22,34);

        // The root is cut like the stone it feeds, and lights the hall a little.
        const V Foot=Gemstone();
        const double R=84.*Corner;
        const FQuat Level=FQuat::Identity;
        Cut(Heart[0],Foot,Level,6,Below,30,R+13,R+11,Slate,Slate,Pi/6.);
        Cut(Heart[0],Foot,Level,6,30,30,R+11,R-3,Slate,Slate,Pi/6.);
        Shaft(Heart[0],Foot,6,29,304,R,R,.08,.6,Pi/6.);
        Cut(Heart[0],Foot,Level,6,300,336,R-3,R+26,Carved,Carved,Pi/6.);
        Cut(Heart[0],Foot,Level,6,335.6,335.6,R+26,R-4,Carved,Carved,Pi/6.);
        for(double Z:{52.,286.})Collar(Heart[0],Foot+Lift(Z),6,R,Pi/6.,5.,Strap,false);
        for(int J=0;J<6;++J)
        {
            const double A=J*Pi/3.;
            Stud(Heart[0],FBay(Foot+Compass(A)*84.,A),V(1,0,168),32,86,11,6,Pi*.5,Gem(.24+.06*(J%3)),Gem(.86));
        }
        Kit.Kindle(Heart[0],Kit.At(Foot+V(96,0,170)),22,0xa468ff);
    }

    // The survey room. Broad unglazed openings on three sides make it a firing
    // floor, and its front door leads straight on to the bridge.
    void KeepSurvey()
    {
        constexpr double Near[]={-950.,-1090.},Far[]={-1160.,-1300.};
        for(int K:{0,1})
        {
            const double S=Way(K);
            Survey[K]=Slab(V(-1160,0,0),V(-790,S*498,0),DeckZ,Board,{KeepFront[K],KeepSide[K],Heart[0]});
            Survey[K+2]=Slab(V(-1504,0,0),V(-1160,S*498,0),DeckZ,Board,{KeepSide[K+2],Heart[0]});
            Survey[K+4]=Slab(V(-1738,S*498,0),V(-1504,S*288,0),DeckZ,Board,{KeepSide[K+2],KeepBack[K]});
        }
        // Only the +Y front wall is long enough to reach a second floor.
        Kit.RestOn(Survey[3],KeepSide[1]);
        Flight(V(-1604,-288,DeckZ),Pi*.5,190,{Survey[4]});
        const int Guard=Kit.Panel(Part::Masonry);
        Breast(Guard,V(-1504,-288,DeckZ),V(-1482,288,458));
        Rest(Guard,{Survey[2],Survey[3]});
        for(int K:{0,1})
        {
            const double S=Way(K);
            UpFront[K]=Kit.Panel(Part::Masonry);
            Mass(UpFront[K],V(-816,S*105,336),V(-780,S*190,612),Ivory);
            Mass(UpFront[K],V(-816,S*190,336),V(-780,S*400,458),Ivory);
            Mass(UpFront[K],V(-816,S*400,336),V(-780,S*500,696),Ivory);
            Rest(UpFront[K],{KeepFront[K],Survey[K]});
            UpSide[K]=Kit.Panel(Part::Masonry);
            Mass(UpSide[K],V(Near[K],S*464,336),V(-816,S*500,696),Ivory);
            Mass(UpSide[K],V(Far[K],S*464,336),V(Near[K],S*500,458),Ivory);
            Mass(UpSide[K],V(Far[K],S*464,612),V(Near[K],S*500,696),Ivory);
            Rest(UpSide[K],{KeepSide[K],Survey[K]});
            UpSide[K+2]=Wall(V(-1740,S*464,336),V(Far[K],S*500,696),{KeepSide[K+2],Survey[K+2]});
            UpBack[K]=Wall(V(-1740,0,336),V(-1704,S*464,696),{KeepBack[K],Survey[K+4]});
        }
        const int Lintel=Wall(V(-816,-400,612),V(-780,400,696),{UpFront[0],UpFront[1]});
        Heart[1]=Kit.Panel(Part::Masonry,420);
        // It passes through the floor, so it still stands on the root without it.
        Hexagon(Heart[1],Gemstone(),84,336,696);
        Rest(Heart[1],{Heart[0]});
        if(!Ornate)return;

        const FBay Brow=KeepBrow(),Rear=KeepRear(),Hall(V(-816,0,0),Pi);
        Belt(Lintel,Brow,-400,400,696);
        Rose(Lintel,Brow,V(7,0,646),35,Gold,Bronze);
        Dress(Lintel,Brow,V(-41,-411,611),V(7,411,622),Carved);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Flank=KeepFlank(S),Within=KeepWithin(S);
            Rose(Lintel,Brow,V(7,S*295,646),28,GemLit,GemMid);
            // Each jamb of the door also frames one side of a window.
            Dress(UpFront[K],Brow,V(-41,S*104,DeckZ),V(12,S*120,611),Carved);
            Dress(UpFront[K],Brow,V(-41,S*179,458),V(7,S*191,611),Carved);
            Dress(UpFront[K],Brow,V(-41,S*399,458),V(7,S*411,611),Carved);
            Dress(UpFront[K],Brow,V(-44,S*177,449),V(10,S*413,459),Dusk);
            Stud(UpFront[K],Brow,V(1,S*295,405),74,30,15,4,0.,Gem(.25),GemPale);
            Banner(UpFront[K],Brow,S*149,602,24,196);
            Facets(UpFront[K],Brow,V(0,S*418,384),V(0,S*486,654),2,5,18,41+K);
            Belt(UpFront[K],Brow,S*400,S*500,696);
            Quoins(UpFront[K],V(-780,S*500,0),1,S,362,664,6);
            Wainscot(UpFront[K],Hall,-S*122,-S*464,DeckZ);

            Casing(UpSide[K],Flank,-S*Near[K],-S*Far[K],458,612);
            Stud(UpSide[K],Flank,V(1,-S*(Near[K]+Far[K])*.5,404),70,30,14,4,0.,Gem(.25),GemPale);
            Belt(UpSide[K],Flank,S*771,-S*Far[K],696);
            Belt(UpSide[K+2],Flank,-S*Far[K],S*1749,696);
            Facets(UpSide[K+2],Flank,V(0,-S*(Far[K]-76),392),V(0,S*1668,642),K?4:5,4,28,43+K);
            Quoins(UpSide[K+2],V(-1740,S*500,0),-1,S,362,664,6);
            Wainscot(UpSide[K],Within,S*Far[K],-S*816,DeckZ);
            Wainscot(UpSide[K+2],Within,-S*1704,S*Far[K],DeckZ);
            Belt(UpBack[K],Rear,0,-S*500,696);
            Facets(UpBack[K],Rear,V(0,-S*60,392),V(0,-S*410,642),5,4,28,45+K);

            Diamonds(Survey[K],V(-1150,S*14,0),V(-826,S*454,0),DeckZ,4,5);
            Diamonds(Survey[K+2],V(-1476,S*14,0),V(-1168,S*454,0),DeckZ,4,5);
            Boards(Survey[K+4],V(-1700,S*296,0),V(-1504,S*460,0),DeckZ,5,true,47+K);
            Joists(Survey[K],-1158,-818,336,{S*165,S*330});
            Joists(Survey[K+2],-1502,-1162,336,{S*165,S*330});
            Lamp(Survey[K],V(-930,S*250,336),6,14);
            Lamp(Survey[K+2],V(-1360,S*250,336),6,14);
        }
        Sconce(UpFront[1],Hall,-148,592);
        Sconce(UpFront[0],Hall,148,592);
        const V Foot=Gemstone();
        const double R=84.*Corner;
        const FQuat Level=FQuat::Identity;
        Cut(Heart[1],Foot,Level,6,336,DeckZ,R,R,Gem(.3),Gem(.3),Pi/6.);
        Collar(Heart[1],Foot+Lift(DeckZ),6,R,Pi/6.,2.,Skirt,false);
        Shaft(Heart[1],Foot,6,DeckZ+15,666,R,R,.3,.74,Pi/6.);
        Cut(Heart[1],Foot,Level,6,662,696,R-3,R+26,Carved,Carved,Pi/6.);
        Cut(Heart[1],Foot,Level,6,695.6,695.6,R+26,R-4,Carved,Carved,Pi/6.);
        for(int J=0;J<6;++J)
        {
            const double A=J*Pi/3.;
            Stud(Heart[1],FBay(Foot+Compass(A)*84.,A),V(1,0,522),32,104,11,6,Pi*.5,Gem(.4+.06*(J%3)),GemPale);
        }
        Kit.Kindle(Heart[1],Kit.At(Foot+V(96,0,520)),22,0xb07cff);
    }

    // The crown terrace is a walled fighting deck around the opal. A pointed
    // balcony looks straight down the main approach over the bridge.
    void KeepCrown()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            Crown[K]=Slab(V(-1160,0,0),V(-764,S*516,0),CrownZ,Weathered,{UpFront[K],UpSide[K],Heart[1]});
            Crown[K+2]=Slab(V(-1504,0,0),V(-1160,S*516,0),CrownZ,Weathered,{UpSide[K+2],Heart[1]});
            Crown[K+4]=Slab(V(-1756,S*516,0),V(-1504,S*288,0),CrownZ,Weathered,{UpSide[K+2],UpBack[K]});
        }
        Kit.RestOn(Crown[3],UpSide[1]);
        const int Balcony=Kit.Panel(Part::Floor);
        Point(Balcony,V(-764,0,0),110,CrownZ-Thick,CrownZ,Weathered);
        Rest(Balcony,{Crown[0],Crown[1]});
        const int Beak=Kit.Panel(Part::Masonry);
        Prow(Beak,V(-764,0,0),110,0.,CrownZ,822);
        Kit.RestOn(Beak,Balcony);

        int Front[2]={},Rear[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            Front[K]=Kit.Panel(Part::Masonry);
            Breast(Front[K],V(-794,S*155,CrownZ),V(-764,S*516,822));
            Merlon(Front[K],V(-779,S*322,0),22,CrownZ,866);
            Merlon(Front[K],V(-779,S*501,0),30,CrownZ,892);
            Kit.RestOn(Front[K],Crown[K]);
            // These also close the outer side of the stair well.
            Rear[K]=Kit.Panel(Part::Masonry);
            Breast(Rear[K],V(-1752,0,696),V(-1722,S*486,822));
            Merlon(Rear[K],V(-1737,S*240,0),22,CrownZ,866);
            Merlon(Rear[K],V(-1737,S*501,0),30,696,892);
            Kit.RestOn(Rear[K],UpBack[K]);
        }
        const int SouthA=Kit.Panel(Part::Masonry);
        Breast(SouthA,V(-1160,-516,CrownZ),V(-794,-486,822));
        Merlon(SouthA,V(-977,-501,0),22,CrownZ,866);
        Kit.RestOn(SouthA,Crown[0]);
        const int SouthB=Kit.Panel(Part::Masonry);
        Breast(SouthB,V(-1722,-516,CrownZ),V(-1160,-486,822));
        Merlon(SouthB,V(-1458,-501,0),22,CrownZ,866);
        Rest(SouthB,{Crown[2],Crown[4]});
        // The gap in this side is the head of the sky bridge.
        const int North=Kit.Panel(Part::Masonry);
        Breast(North,V(-1722,486,CrownZ),V(-1010,516,822));
        Merlon(North,V(-1034,501,0),24,CrownZ,880);
        Merlon(North,V(-1390,501,0),22,CrownZ,866);
        Rest(North,{Crown[3],Crown[5]});
        const int Guard=Kit.Panel(Part::Masonry);
        Breast(Guard,V(-1504,-288,CrownZ),V(-1480,288,820));
        Breast(Guard,V(-1722,-312,CrownZ),V(-1480,-288,820));
        Rest(Guard,{Crown[2],Crown[3],Crown[4]});
        if(!Ornate)return;

        const FBay Edge(V(-764,0,0),0.),Behind(V(-1756,0,0),Pi);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Side(V(0,S*516,0),S*Pi*.5);
            Lip(Crown[K],Edge,S*150,S*516,CrownZ);
            Lip(Crown[K],Side,S*764,S*1160,CrownZ);
            Lip(Crown[K+2],Side,S*1160,S*1504,CrownZ);
            Lip(Crown[K+4],Side,S*1504,S*1756,CrownZ);
            Lip(Crown[K+4],Behind,-S*288,-S*516,CrownZ);
            Diamonds(Crown[K],V(-1152,S*12,0),V(-800,S*478,0),CrownZ,4,5);
            Diamonds(Crown[K+2],V(-1474,S*12,0),V(-1168,S*478,0),CrownZ,3,5);
            Diamonds(Crown[K+4],V(-1716,S*322,0),V(-1510,S*478,0),CrownZ,2,2);
            Joists(Crown[K],-1158,-818,696,{S*165,S*330});
            Joists(Crown[K+2],-1502,-1162,696,{S*165,S*330});
            Lamp(Crown[K],V(-930,S*250,696),6,14,true);
            for(double Y:{236.,412.})Stud(Front[K],Edge,V(1,S*Y,768),30,30,11,4,0.,Gem(.3),GemPale);
            for(double Y:{120.,370.})Stud(Rear[K],FBay(V(-1752,0,0),Pi),V(1,-S*Y,762),34,32,11,4,0.,Gem(.3),GemPale);
            // Carved corbels carry the balcony on both sides of its point.
            Kit.Box(Balcony,V(-738,S*62,672),V(42,8,24),Carved);
            Kit.Box(Balcony,V(-756,S*62,634),V(24,8,16),Carved);
        }
        const FBay SideA(V(0,-516,0),-Pi*.5),SideB(V(0,516,0),Pi*.5);
        for(double X:{-1070.,-880.})Stud(SouthA,SideA,V(1,X,768),32,30,11,4,0.,Gem(.3),GemPale);
        for(double X:{-1600.,-1310.})Stud(SouthB,SideA,V(1,X,768),32,30,11,4,0.,Gem(.3),GemPale);
        for(double X:{1200.,1580.})Stud(North,SideB,V(1,X,768),32,30,11,4,0.,Gem(.3),GemPale);
        Lip(Balcony,FBay(V(-764,0,0)+Compass(Eighth)*110.,Eighth),-110,110,CrownZ);
        Lip(Balcony,FBay(V(-764,0,0)+Compass(-Eighth)*110.,-Eighth),-110,110,CrownZ);
    }

    // The great opal. Four ivory claws hold a gold ring, and the ring holds the
    // stone. Its own stem carries it too, so it is the last thing to fall.
    void OpalSetting()
    {
        const V Foot=Gemstone();
        const int Stem=Kit.Panel(Part::Glass,260);
        Hexagon(Stem,Foot,88,696,985);
        Kit.RestOn(Stem,Heart[1]);
        int Claw[4]={};
        for(int J=0;J<4;++J)
        {
            const double S=Way(J&1),E=J<2?1.:-1.;
            const V Base=Foot+V(E*275.,S*275.,0);
            Claw[J]=Kit.Panel(Part::Masonry);
            Upright(Claw[J],Base,22,CrownZ,946,Eighth,Ivory);
            Body(Claw[J],Base+Lift(930),Foot+V(E*180.,S*180.,1192),17);
            Kit.RestOn(Claw[J],Crown[J]);
        }
        const int Ring=Kit.Panel(Part::Timber,220);
        for(int J=0;J<6;++J)
        {
            const FQuat Turn=Spin(J*Pi/3.);
            Kit.Block(Ring,Foot+Turn.GetAxisX()*224.+Lift(1190),V(11,134,16),Turn);
        }
        Rest(Ring,{Claw[0],Claw[1],Claw[2],Claw[3]});
        const int Opal=Kit.Panel(Part::Glass,340);
        Hexagon(Opal,Foot,140,985,1190);
        Hexagon(Opal,Foot,176,1190,1500);
        Kit.Block(Opal,Foot+Lift(1650),V(78,78,150));
        Rest(Opal,{Stem,Ring});
        if(!Ornate)return;

        const FQuat Level=FQuat::Identity;
        Cut(Stem,Foot,Level,6,721.2,721.2,168,150,Gold,Gold,Pi/6.);
        Cut(Stem,Foot,Level,6,721,721,150,96,Dusk,Dusk,Pi/6.);
        Cut(Stem,Foot,Level,6,696,CrownZ,100,100,Slate,Slate,Pi/6.);
        Cut(Stem,Foot,Level,6,CrownZ,752,118,106,Slate,Slate,Pi/6.);
        Socket(Stem,Foot+Lift(752),100.,6.);
        Shaft(Stem,Foot,6,751,985,100,103,.04,.16,Pi/6.);
        Sprouts(Stem,Foot+Lift(716),92,86,7,61);

        // Corners of the stone, six to a ring. Below the belt every side is cut in four
        // around a low keel. Above it are a trapeze, a pair of kites and a broad crown
        // facet, and the last has a star in it. A corner has one tone for all that meet
        // there, so nothing jumps from side to side.
        FGem Stone;
        const int Root=Stone.Ring(Foot+Lift(985),Level,6,103,Pi/6.),Belt0=Stone.Ring(Foot+Lift(1190),Level,6,214,Pi/6.);
        const int High=Stone.Ring(Foot+Lift(1540),Level,6,178,Pi/6.),Tip=Stone.Node(Foot+Lift(1880));
        const int Left=Stone.Ring(Foot+Lift(1330),Level,6,203,Pi/3.-.2),Right=Stone.Ring(Foot+Lift(1330),Level,6,203,Pi/3.+.2);
        const int Keel0=Stone.Ring(Foot+Lift(1092),Level,6,147,Pi/3.);
        for(int J=0;J<6;++J)
        {
            const int Q=(J+1)%6;
            Stone.Tri(Root+J,Root+Q,Keel0+J,.14,.14,.2);
            Stone.Tri(Root+Q,Belt0+Q,Keel0+J,.14,.42,.2);
            Stone.Tri(Belt0+Q,Belt0+J,Keel0+J,.42,.42,.2);
            Stone.Tri(Belt0+J,Root+J,Keel0+J,.42,.14,.2);
            Stone.Quad(Belt0+J,Belt0+Q,Right+J,Left+J,.42,.58);
            Stone.Tri(Belt0+J,Left+J,High+J,.42,.58,.74);
            Stone.Tri(Right+J,Belt0+Q,High+Q,.58,.42,.74);
            Stone.Quad(Left+J,Right+J,High+Q,High+J,.58,.74);
            Stone.Star(High+J,High+Q,Tip,Foot+Compass((J+1)*Pi/3.)*105.+Lift(1668),.74,1.,.68);
        }
        Polish(Opal,Stone,7.,[&](double T,const V& P){return Flame(T,P-Foot);},.12,.15);

        // The setting follows the six bodies of the ring, with its corners rolled over.
        Collar(Ring,Foot+Lift(1190),6,224.*Corner,-Pi/6.,26.,Bezel,true,true);
        for(int J=0;J<4;++J)
        {
            const double S=Way(J&1),E=J<2?1.:-1.;
            const V Base=Foot+V(E*275.,S*275.,0),Head=Foot+V(E*180.,S*180.,1192);
            const FQuat Turn=Spin(Eighth);
            // An ivory claw, broad at the wrist. It bows outward and closes on the ring.
            const V Side=V(E,S,0).GetSafeNormal(),Wrist=Base+Lift(922),Grip=Foot+V(E*177.,S*177.,1198),Bow=(Wrist+Grip)*.5+Side*22.+Lift(14.);
            FSection Bone=Oval(1.,.86,12);
            for(FLobe& Lobe:Bone)Lobe.Tone=.58+.42*Lobe.Out;
            TArray<FStop,TInlineAllocator<8>> Path;
            for(int I=0;I<7;++I)
            {
                const double T=I/6.;
                const V Run=((Bow-Wrist)*(1.-T)+(Grip-Bow)*T).GetSafeNormal(),Out=(Side-Run*(Side|Run)).GetSafeNormal();
                Path.Add({Wrist*((1.-T)*(1.-T))+Bow*(2.*T*(1.-T))+Grip*(T*T),Out,Out^Run,FMath::Lerp(21.,12.,T)});
            }
            Sweep(Claw[J],Path,Bone,false,true,Lilac,Carved);
            Surround(Claw[J],Base+Lift(734),Turn,22.,22.,{Plinth,8.,16.,InSlate});
            Surround(Claw[J],Base+Lift(932),Turn,22.,22.,{Cuff,5.,13.,InGold},5.);
            Surround(Claw[J],Base+Lift(842),Turn,22.,22.,{Bead,2.4,3.4,InGold});
            Crystal(Claw[J],Head-Lift(8),V(-E*.5,-S*.5,1.),24,112,Gold,Amber);
        }
        for(int J=0;J<6;++J)
        {
            // These sit in the channel, between the two beads.
            const double A=J*Pi/3.;
            Stud(Ring,FBay(Foot+Compass(A)*233.,A),V(1,0,1190),30,12,9,4,0.,AquaLit,AquaPale);
        }
        Kit.Kindle(Opal,Kit.At(Foot+V(150,0,960)),28,0xb884ff);
    }

    // A star platform on a star pier, in the middle of the yard. The bridge to
    // the keep and both arms of the catwalk meet on it, and its fourth point is
    // a spotting balcony over the gate road.
    void Catwalks()
    {
        const V Foot(-150,0,0);
        HubPier=Kit.Panel(Part::Masonry,420);
        Pillar(HubPier,Foot,104,Below,58,Lilac);
        Pillar(HubPier,Foot,76,58,336,Ivory);
        Hub=Kit.Panel(Part::Floor,240);
        Star(Hub,Foot,200,336,DeckZ,Weathered);
        Kit.RestOn(Hub,HubPier);
        Bridge=Slab(V(-790,-120,0),V(-340,120,0),DeckZ,Weathered,{KeepFront[0],KeepFront[1],Hub});
        for(int K:{0,1})
        {
            const double S=Way(K);
            Trestle[K]=Kit.Panel(Part::Masonry);
            Pillar(Trestle[K],V(-150,S*640,0),56,Below,336,Ivory);
            // The points of the hub lie in the same plane, so both share one tone.
            Inner[K]=Slab(V(-270,S*190,0),V(-30,S*640,0),DeckZ,Weathered,{Hub,Trestle[K]});
            const int Rail=Kit.Panel(Part::Masonry,180);
            Breast(Rail,V(-764,S*100,DeckZ),V(-352,S*120,456));
            Kit.RestOn(Rail,Bridge);
            if(!Ornate)continue;
            const FBay Side(V(0,S*120,0),S*Pi*.5);
            for(double X:{-690.,-558.,-426.})Stud(Rail,Side,V(1,-S*X,406),34,28,10,4,0.,Gem(.3),GemPale);
            Lip(Bridge,Side,S*358,S*778,DeckZ);
            Boards(Bridge,V(-780,S*2,0),V(-352,S*98,0),DeckZ,9,true,71+K);
        }
        // Corner posts, two crossed squares each, stand between the ways.
        int Post[4]={};
        for(int J=0;J<4;++J)
        {
            const double S=Way(J&1),E=J<2?1.:-1.;
            const V Base=Foot+V(E*168.,S*168.,0);
            Post[J]=Kit.Panel(Part::Masonry);
            Pillar(Post[J],Base,29,DeckZ,496,Carved);
            // The crystal on top stands at head height, so it stops a shot too.
            Kit.Block(Post[J],Base+Lift(542),V(19,19,46),Spin(Eighth));
            Kit.RestOn(Post[J],Hub);
            if(!Ornate)continue;
            for(int Turn:{0,1})
            {
                // The second gold square lies a hair over the first, since both have a lid.
                Surround(Post[J],Base+Lift(374),Spin(Turn*Eighth),29.,29.,{Plinth,4.,14.,InSlate});
                Surround(Post[J],Base+Lift(497.+.4*Turn),Spin(Turn*Eighth),29.,29.,{Cushion,5.,5.,InGold},0.,true);
            }
            Crystal(Post[J],Base+Lift(500),V::UpVector,23,96,Gem(.35),GemPale);
            for(int Turn=0;Turn<3;++Turn)
            {
                // The cage bows out round the shoulder of the stone and closes over its tip.
                const V D=Compass(Turn*2.*Pi/3.+J);
                V Rib[6];
                for(int I=0;I<6;++I)Rib[I]=Base+Arc(D*30.+Lift(500),D*40.+Lift(572),Lift(606),I/5.);
                Wire(Post[J],Rib,D,2.6,1.,Dowel(5),Bronze,Gold);
            }
            Kit.Kindle(Post[J],Kit.At(Base+Lift(548)),20,0xb884ff);
        }
        const int Beak=Kit.Panel(Part::Masonry);
        for(double S:{-1.,1.})
        {
            const FQuat Turn=Spin(S*Eighth);
            const V Mid=Foot+Turn.GetAxisX()*189.-Turn.GetAxisY()*(S*122.);
            Kit.Solid(Beak,Mid+Lift(408),V(11,74,48),Ivory,Turn);
            if(!Ornate)continue;
            Coping(Beak,Mid+Lift(456),Turn,11.,74.);
            Stud(Beak,FBay(Mid+Turn.GetAxisX()*11.,S*Eighth),V(1,0,404),44,28,11,4,0.,Gem(.3),GemPale);
        }
        Kit.RestOn(Beak,Hub);
        if(!Ornate)return;

        Dressing(HubPier,Foot,76,58,336);
        for(int J=0;J<2;++J)Surround(HubPier,Foot+Lift(57.+.4*J),Spin(J*Eighth),104.,104.,{Cushion,4.,5.,InGold},0.,true);
        // Everyone who crosses the yard passes these, so all of them are polished.
        Sprouts(HubPier,Foot-Lift(4),128,92,8,73,0.);
        Inlay(Hub,Foot+Lift(DeckZ+1.1),152,Gold,Dusk);
        Turned(Hub,Foot,FQuat::Identity,DeckZ+.8,DeckZ+.8,166,157,Dusk,Dusk,40);
        // The eight short faces that show between the ways.
        for(int J=0;J<8;++J)
        {
            const double A=J*Eighth;
            Lip(Hub,FBay(Foot+Compass(A)*200.,A),-200,200,DeckZ);
        }
        for(int K:{0,1})
        {
            Dressing(Trestle[K],V(-150,Way(K)*640,0),56,0,336);
            for(double X:{-240.,-60.})
                for(double E:{-1.,1.})
                    Bar(Trestle[K],V(-150+(X<-150.?-1.:1.)*48.,Way(K)*640+E*48,262),V(X,Way(K)*640+E*112,340),6,Beam,5);
        }
    }

    // One length of rail on an arm. E is its side, and From and To are measured
    // outward from the hub.
    void Handrail(int Id,double E,double S,double From,double To)
    {
        const double X=-150.+E*120.;
        Breast(Id,V(X-E*20.,S*From,DeckZ),V(X,S*To,456));
        if(!Ornate)return;
        const FBay Side(V(X,0,0),E>0.?0.:Pi);
        const int Count=FMath::Max(1,int((To-From)/140.+.5));
        for(int J=0;J<Count;++J)
            Stud(Id,Side,V(1,E*S*FMath::Lerp(From,To,(J+.5)/Count),406),34,28,10,4,0.,Gem(.3),GemPale);
    }

    // The far halves of both arms, once there is something for them to land on.
    void CatwalkEnds()
    {
        for(int K:{0,1})
        {
            const double S=Way(K);
            Outer[K]=Slab(V(-270,S*640,0),V(-30,S*(K?1060.:1062.),0),DeckZ,Weathered,{Trestle[K],K?Quay[1]:Yardside[1]});
            for(double E:{-1.,1.})
            {
                // Each side has one gap, so a fighter can drop to the yard. The
                // rails part over the trestle, and each falls with its own floor.
                const bool Early=E*S>0.;
                const int Near=Kit.Panel(Part::Masonry,180),Far=Kit.Panel(Part::Masonry,180);
                Handrail(Near,E,S,214.,Early?395.:640.);
                if(Early)Handrail(Near,E,S,545.,640.);
                Handrail(Far,E,S,Early?640.:790.,1058.);
                Kit.RestOn(Near,Inner[K]);
                Kit.RestOn(Far,Outer[K]);
                if(!Ornate)continue;
                const FBay Side(V(-150.+E*120.,0,0),E>0.?0.:Pi);
                Lip(Inner[K],Side,E*S*200,E*S*640,DeckZ);
                Lip(Outer[K],Side,E*S*640,E*S*1058,DeckZ);
            }
            if(!Ornate)continue;
            Boards(Inner[K],V(-248,S*206,0),V(-52,S*640,0),DeckZ,10,false,75+K);
            Boards(Outer[K],V(-248,S*640,0),V(-52,S*1060,0),DeckZ,10,false,77+K);
            for(double X:{-214.,-86.})
            {
                Dress(Inner[K],FBay(V(X,0,336),0.),V(-8,S*204,-18),V(8,S*640,1),Beam);
                Dress(Outer[K],FBay(V(X,0,336),0.),V(-8,S*640,-18),V(8,S*1056,1),Beam);
            }
            Lamp(Inner[K],V(-150,S*420,336),6,14);
            Lamp(Outer[K],V(-150,S*850,336),6,14);
        }
    }

    // Crystal and trim on the two outer faces of a star point.
    void Blade(int Id,V Foot,double Half,double Facing,int Seed)
    {
        if(!Ornate)return;
        for(int K:{0,1})
        {
            const double A=Facing+Way(K)*Eighth;
            const FBay F(Foot+Compass(A)*Half,A);
            Footing(Id,F,-Half-6.,Half+6.,Seed+K);
            Belt(Id,F,-Half-5.,Half+5.,336);
            Facets(Id,F,V(0,-Half+19.,78),V(0,Half-19.,284),2,4,19,Seed+K+3);
        }
    }
    // Gold edging round the two outer sides of a pointed floor.
    void Keel(int Id,V Foot,double Half,double Facing,double Top)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            const double A=Facing+S*Eighth;
            Lip(Id,FBay(Foot+Compass(A)*Half,A),-Half,Half,Top);
        }
    }
    // A knee-high sill with broad merlons, so there is always a gap to fire
    // through. The bay sits on the walkway, under the middle of the parapet.
    void Battlement(int Id,const FBay& F,double From,double To,int Count)
    {
        const double Y0=FMath::Min(From,To),Y1=FMath::Max(From,To),Step=(Y1-Y0)/Count;
        Stone(Id,F,V(-14,Y0,0),V(14,Y1,54),Ivory);
        Coping(Id,F.At(V(0,(Y0+Y1)*.5,49)),F.Turn,14.,(Y1-Y0)*.5,false);
        for(int J=0;J<Count;++J)
        {
            const double Y=Y0+(J+.5)*Step,Reach=Step*.31;
            Stone(Id,F,V(-14,Y-Reach,54),V(14,Y+Reach,142),Carved);
            Coping(Id,F.At(V(0,Y,143)),F.Turn,14.,Reach);
            for(double S:{-1.,1.})Stud(Id,FBay(F.At(V(S*14.,Y,96)),FMath::Atan2(F.Turn.GetAxisX().Y*S,F.Turn.GetAxisX().X*S)),V(1,0,0),
                Reach*.62,24,10,4,0.,Gem(.3),GemPale);
        }
    }

    // Two star points flank one broad passage. The rooms behind them are open
    // to the yard, and the deck carries a gold survey frame with its plumb gem.
    void Gatehouse()
    {
        int Face[2]={},Flank[2]={},Post[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            GateWall[K]=Wall(V(1280,S*110,Below),V(1640,S*146,336));
            Face[K]=Wall(V(1530,S*146,Below),V(1640,S*400,336));
            Point(Face[K],V(1640,S*273,0),77,Below,336,Ivory);
            Flank[K]=Wall(V(1280,S*364,Below),V(1530,S*400,336));
        }
        const int Arch=Wall(V(1604,-110,262),V(1640,110,336),{GateWall[0],GateWall[1]});
        Mass(Arch,V(1280,-110,262),V(1316,110,336),Ivory);
        GateDeck[0]=Slab(V(1278,-128,0),V(1650,128,0),DeckZ,Weathered,{GateWall[0],GateWall[1]});
        const int Brace=Kit.Panel(Part::Masonry);
        Breast(Brace,V(1616,-157,DeckZ),V(1644,157,456));
        Kit.RestOn(Brace,GateDeck[0]);
        for(int K:{0,1})
        {
            const double S=Way(K);
            GateDeck[K+1]=Slab(V(1278,S*128,0),V(1650,S*400,0),DeckZ,Weathered,{GateWall[K],Face[K],Flank[K]});
            Point(GateDeck[K+1],V(1640,S*273,0),84,336,DeckZ,Weathered);
            const int Guard=Kit.Panel(Part::Masonry);
            Prow(Guard,V(1640,S*273,0),84,0.,DeckZ,456);
            Kit.RestOn(Guard,GateDeck[K+1]);
            // The frame stands on four tall posts, clear of every head below.
            Post[K]=Kit.Panel(Part::Masonry);
            for(double X:{1322.,1598.})Upright(Post[K],V(X,S*366,0),22,DeckZ,540,Eighth,Carved);
            Kit.RestOn(Post[K],GateDeck[K+1]);
        }
        const int Rail=Kit.Panel(Part::Masonry);
        Breast(Rail,V(1278,-141,DeckZ),V(1300,250,456));
        Rest(Rail,{GateDeck[0],GateDeck[2]});
        const V Peak(1460,0,1010);
        const int Frame=Kit.Panel(Part::Timber,220);
        for(double X:{1322.,1598.})for(double S:{-1.,1.})Girder(Frame,V(X,S*366,528),Peak,11);
        Rest(Frame,{Post[0],Post[1]});
        const int Plumb=Kit.Panel(Part::Glass,150);
        Kit.Block(Plumb,V(1460,0,800),V(38,38,74));
        Kit.RestOn(Plumb,Frame);

        const int Climb=Flight(V(702,-255,0),0.,220,{});
        Undercroft(Climb,V(702,-255,0),0.,106,Below,2);
        const int Hand=Kit.Panel(Part::Masonry);
        Balustrade(Hand,V(702,-133,0),0.,11);
        Mass(Hand,V(680,-152,Below),V(720,-114,124),Carved);
        Kit.RestOn(Hand,Climb);
        if(!Ornate)return;

        const FBay Brow(V(1640,0,0),0.),Edge(V(1650,0,0),0.),Yard(V(1280,0,0),Pi);
        Portal(GateWall[0],GateWall[1],Arch,Brow,0,110,Below,262);
        Portal(GateWall[1],GateWall[0],Arch,Yard,0,110,Below,262);
        for(int K:{0,1})
        {
            const double S=Way(K);
            const FBay Outside(V(0,S*400,0),S*Pi*.5),Passage(V(0,S*110,0),-S*Pi*.5),Niche(V(1530,0,0),Pi);
            Blade(Face[K],V(1640,S*273,0),77,0.,101+K*7);
            Quoins(Face[K],V(1640,S*400,0),1,S,52,304,6);
            Footing(Face[K],Outside,-S*1552,-S*1650,115+K);
            Belt(Face[K],Outside,-S*1548,-S*1648,336);
            Footing(Flank[K],Outside,-S*1270,-S*1332,117+K);
            Footing(GateWall[K],Passage,S*1296,S*1624,119+K);
            Facets(GateWall[K],Passage,V(0,S*1350,82),V(0,S*1570,232),4,2,9,121+K);
            Wainscot(Face[K],Niche,-S*146,-S*364,0);
            Rose(Face[K],Niche,V(0,-S*255,196),52,Gold,Bronze);
            Dress(Flank[K],Yard,V(-6,-S*358,Below),V(8,-S*404,334),Carved);
            Dress(GateWall[K],Yard,V(-6,-S*126,Below),V(8,-S*152,334),Carved);
            Banner(GateWall[K],Yard,-S*136,300,20,170);
            Lamp(GateDeck[K+1],V(1400,S*255,336),8,15);

            Diamonds(GateDeck[K+1],V(1310,S*132,0),V(1610,S*380,0),DeckZ,4,3);
            Lip(GateDeck[K+1],Edge,S*128,S*400,DeckZ);
            Lip(GateDeck[K+1],Yard,-S*128,-S*400,DeckZ);
            Lip(GateDeck[K+1],Outside,-S*1278,-S*1650,DeckZ);
            Keel(GateDeck[K+1],V(1640,S*273,0),84,0.,DeckZ);
            Stud(Brace,Brow,V(5,S*102,408),34,28,11,4,0.,Gem(.3),GemPale);
            for(double X:{1322.,1598.})
            {
                const V Base(X,S*366,0);
                Surround(Post[K],Base+Lift(374),Spin(Eighth),22.,22.,{Plinth,4.,14.,InSlate});
                Surround(Post[K],Base+Lift(538),Spin(Eighth),22.,22.,{Cushion,5.,7.,InGold},4.,true);
                Crystal(Frame,Base+Lift(540),V((1460-X)*.2,-S*30,100),15,62,Aqua(.2),AquaPale);
            }
        }
        Stud(Rail,Yard,V(3,-54,406),58,28,11,4,0.,Gem(.3),GemPale);
        Diamonds(GateDeck[0],V(1310,-120,0),V(1610,120,0),DeckZ,4,3);
        Lip(GateDeck[0],Edge,-128,128,DeckZ);
        Lip(GateDeck[0],Yard,-128,128,DeckZ);
        Lamp(GateDeck[0],V(1460,0,336),6,16);
        Rose(Brace,Brow,V(5,0,408),42,Gold,Bronze);
        // Hoops of gold wire hold the frame square, and a cord carries the gem.
        for(double T:{.42,.72})
        {
            const double X=FMath::Lerp(138.,0.,T),Y=FMath::Lerp(366.,0.,T),Z=FMath::Lerp(528.,1010.,T);
            for(double S:{-1.,1.})
            {
                Bar(Frame,V(1460-X,S*Y,Z),V(1460+X,S*Y,Z),4,Gold,5);
                Bar(Frame,V(1460+S*X,-Y,Z),V(1460+S*X,Y,Z),4,Gold,5);
            }
        }
        Boss(Frame,Peak,27,13);
        Crystal(Frame,Peak+Lift(6),V::UpVector,15,66,GemLit,GemPale);
        Bar(Plumb,Peak,V(1460,0,884),2,Bronze,5);
        // The plumb is one stone. It is short and pale over the girdle and runs down to
        // a long dark point, with a star ground into each of its lower sides.
        const V Eye(1460,0,820);
        FGem Stone;
        const int Table=Stone.Ring(Eye+Lift(66),FQuat::Identity,6,14),Girdle=Stone.Ring(Eye,FQuat::Identity,6,52);
        const int Tip=Stone.Node(Eye-Lift(112)),Cap0=Stone.Node(Eye+Lift(71));
        for(int J=0;J<6;++J)
        {
            const int Q=(J+1)%6;
            Stone.Tri(Table+J,Table+Q,Cap0,.95,.95,1.);
            Stone.Quad(Girdle+J,Girdle+Q,Table+Q,Table+J,.55,.95);
            Stone.Star(Girdle+Q,Girdle+J,Tip,Eye+Compass((J+.5)*Pi/3.)*32.-Lift(38),.55,.08,.36);
        }
        Polish(Plumb,Stone,2.6,[](double T,const V&){return Gem(T);},.08,.18);
        Turnery(Plumb,Eye,FQuat::Identity,20,55,Oval(6,4.6,4),true);
        Kit.Kindle(Plumb,Kit.At(V(1460,0,760)),20,0xb884ff);
        Crystal(Hand,V(700,-133,124),V::UpVector,17,58,Gem(.35),GemPale);
    }

    // The curtain between gate and bastion. Each half is one breach.
    void Ramparts()
    {
        for(int K:{0,1})for(int J:{0,1})
        {
            const double S=Way(K),Y0=S*(J?655.:400.),Y1=S*(J?910.:655.);
            const int Id=Rampart[K*2+J]=Wall(V(1330,Y0,Below),V(1550,Y1,DeckZ));
            const int Crest=Kit.Panel(Part::Masonry);
            Battlement(Crest,FBay(V(1536,0,DeckZ),0.),Y0,Y1,2);
            Kit.RestOn(Crest,Id);
            if(!Ornate)continue;
            const FBay Field(V(1550,0,0),0.),Yard(V(1330,0,0),Pi);
            Footing(Id,Field,Y0,Y1,131+K*2+J);
            Footing(Id,Yard,-Y0,-Y1,135+K*2+J);
            Belt(Id,Field,Y0,Y1,DeckZ);
            Belt(Id,Yard,-Y0,-Y1,DeckZ);
            const double Mid=(Y0+Y1)*.5;
            Facets(Id,Field,V(0,Mid-86.,82),V(0,Mid+86.,300),3,3,24,139+K*2+J);
            Glazing(Id,Yard,-Mid,62,92,262);
            for(double E:{-1.,1.})
            {
                Dress(Id,Field,V(-2,Mid+E*106.-9.,51),V(16,Mid+E*106.+9.,330),Carved);
                Dress(Id,Yard,V(-2,-Mid+E*100.-9.,51),V(14,-Mid+E*100.+9.,330),Carved);
            }
            Diamonds(Id,V(1338,Y0+S*6.,0),V(1514,Y1-S*6.,0),DeckZ,2,3);
        }
    }

    // Two bastions watch the main approach. Star points break every long face,
    // and a pair of loopholes in each guard room covers the road.
    void Bastions()
    {
        const V Spur(1130,-910,0);
        for(int K:{0,1})
        {
            const double S=Way(K);
            auto& Shell=StarWall[K];
            const V Tip(1560,S*1230,0),Horn(1240,S*1550,0),Heel(1470,S*1460,0);
            Shell[0]=Wall(V(1440,S*910,Below),V(1560,S*1430,116));
            Mass(Shell[0],V(1440,S*910,116),V(1560,S*1030,220),Ivory);
            Mass(Shell[0],V(1440,S*1106,116),V(1560,S*1354,220),Ivory);
            Mass(Shell[0],V(1440,S*910,220),V(1560,S*1430,336),Ivory);
            Point(Shell[0],Tip,84,Below,336,Ivory);
            // One guard room opens on the docks, the other on the yard.
            if(K)
            {
                Shell[1]=Wall(V(920,910,Below),V(1040,1430,336));
                Shell[2]=Wall(V(1240,910,Below),V(1440,1030,336));
                Mass(Shell[2],V(1040,910,262),V(1240,1030,336),Ivory);
            }
            else
            {
                Shell[1]=Wall(V(920,-1130,Below),V(1040,-910,336));
                Mass(Shell[1],V(920,-1430,Below),V(1040,-1330,336),Ivory);
                Mass(Shell[1],V(920,-1330,262),V(1040,-1130,336),Ivory);
                Shell[2]=Wall(V(1040,-1030,Below),V(1440,-910,336));
                Point(Shell[2],Spur,84,Below,336,Ivory);
            }
            Shell[3]=Wall(V(920,S*1430,Below),V(1560,S*1550,336));
            Point(Shell[3],Horn,84,Below,336,Ivory);

            StarDeck[K][0]=Slab(V(908,S*910,0),V(1240,S*1562,0),DeckZ,Weathered,{Shell[1],Shell[2],Shell[3]});
            StarDeck[K][1]=Slab(V(1240,S*910,0),V(1572,S*1562,0),DeckZ,Weathered,{Shell[0],Shell[2],Shell[3]});
            Point(StarDeck[K][0],Horn,92,336,DeckZ,Weathered);
            Point(StarDeck[K][1],Tip,92,336,DeckZ,Weathered);
            if(!K)Point(StarDeck[K][0],Spur,92,336,DeckZ,Weathered);

            const int Front=Kit.Panel(Part::Masonry);
            Breast(Front,V(1542,S*930,DeckZ),V(1572,S*1113,456));
            Breast(Front,V(1542,S*1347,DeckZ),V(1572,S*1547,456));
            Prow(Front,Tip,92,0.,DeckZ,456);
            Merlon(Front,V(1557,S*932,0),26,DeckZ,500);
            Merlon(Front,V(1557,S*1547,0),30,DeckZ,510);
            Kit.RestOn(Front,StarDeck[K][1]);
            const int Seaward=Kit.Panel(Part::Masonry);
            Breast(Seaward,V(923,S*1532,DeckZ),V(1123,S*1562,456));
            Breast(Seaward,V(1357,S*1532,DeckZ),V(1542,S*1562,456));
            Prow(Seaward,Horn,92,S*Pi*.5,DeckZ,456);
            Merlon(Seaward,V(923,S*1547,0),30,DeckZ,510);
            Rest(Seaward,{StarDeck[K][0],StarDeck[K][1]});
            // The gap in this side takes the bridge from the docks or the saltworks.
            const int Back=Kit.Panel(Part::Masonry);
            Breast(Back,V(908,S*910,DeckZ),V(938,S*(K?1120.:1130.),456));
            Breast(Back,V(908,S*(K?1340.:1350.),DeckZ),V(938,S*1532,456));
            Kit.RestOn(Back,StarDeck[K][0]);
            const int Inward=Kit.Panel(Part::Masonry);
            if(K)Breast(Inward,V(938,910,DeckZ),V(1322,940,456));
            else
            {
                Breast(Inward,V(938,-940,DeckZ),V(1013,-910,456));
                Breast(Inward,V(1247,-940,DeckZ),V(1322,-910,456));
                Prow(Inward,Spur,92,Pi*.5,DeckZ,456);
            }
            Rest(Inward,{StarDeck[K][0],StarDeck[K][1]});
            const int Spire=Kit.Panel(Part::Glass,220);
            Hexagon(Spire,Heel,47,DeckZ,760);
            Kit.RestOn(Spire,StarDeck[K][1]);
            if(!Ornate)continue;

            const FBay Field(V(1560,0,0),0.),Dock(V(920,0,0),Pi),Yard(V(0,S*910,0),-S*Pi*.5),Flank(V(0,S*1550,0),S*Pi*.5);
            Blade(Shell[0],Tip,84,0.,151+K*9);
            Blade(Shell[3],Horn,84,S*Pi*.5,155+K*9);
            Keel(StarDeck[K][1],Tip,92,0.,DeckZ);
            Keel(StarDeck[K][0],Horn,92,S*Pi*.5,DeckZ);
            Inlay(StarDeck[K][1],Tip+Lift(DeckZ+1.1),56,Gold,Dusk);
            Inlay(StarDeck[K][0],Horn+Lift(DeckZ+1.1),56,Gold,Dusk);
            Footing(Shell[0],Field,S*910,S*1430,171+K);
            Footing(Shell[3],Field,S*1430,S*1552,173+K);
            Footing(Shell[3],Flank,-S*918,-S*1562,175+K);
            Footing(Shell[3],Dock,-S*1430,-S*1552,177+K);
            Belt(Shell[0],Field,S*910,S*1430,336);
            Belt(Shell[3],Field,S*1430,S*1550,336);
            Belt(Shell[3],Flank,-S*920,-S*1560,336);
            Belt(Shell[3],Dock,-S*1430,-S*1550,336);
            Belt(Shell[1],Dock,-S*910,-S*1430,336);
            for(double Y:{1030.,1354.})Casing(Shell[0],Field,S*Y,S*(Y+76.),116,220,120);
            for(double X:{984.,1382.})Facets(Shell[3],Flank,V(0,-S*X,82),V(0,-S*(X+114.),286),2,4,22,181+K);
            Quoins(Shell[3],V(1560,S*1550,0),1,S,52,304,6);
            Quoins(Shell[3],V(920,S*1550,0),-1,S,52,304,6);
            Quoins(Shell[1],V(920,S*910,0),-1,-S,52,304,6);
            if(K)
            {
                Footing(Shell[1],Dock,-910,-1430,179);
                Facets(Shell[1],Dock,V(0,-968,82),V(0,-1172,286),4,3,24,183);
                Banner(Shell[1],Dock,-1256,296,32,190);
                Glazing(Shell[1],Dock,-1366,46,104,244);
                Portal(Shell[1],Shell[2],Shell[2],Yard,1140,100,Below,262,120);
                Footing(Shell[1],Yard,918,1024,184);
                Footing(Shell[2],Yard,1256,1330,185);
                Belt(Shell[1],Yard,920,1040,336);
                Belt(Shell[2],Yard,1040,1330,336);
                Sconce(Shell[1],Yard,988,232);
                Sconce(Shell[2],Yard,1290,232);
            }
            else
            {
                Portal(Shell[1],Shell[1],Shell[1],Dock,1230,100,Below,262,120);
                Footing(Shell[1],Dock,910,1114,186);
                Footing(Shell[1],Dock,1346,1430,187);
                Banner(Shell[1],Dock,1012,296,32,190);
                Sconce(Shell[1],Dock,1084,232);
                Sconce(Shell[1],Dock,1388,232);
                Blade(Shell[2],Spur,84,Pi*.5,159);
                Keel(StarDeck[K][0],Spur,92,Pi*.5,DeckZ);
                Footing(Shell[1],Yard,-918,-1040,188);
                Footing(Shell[2],Yard,-1040,-1330,189);
                Belt(Shell[1],Yard,-920,-1040,336);
                Belt(Shell[2],Yard,-1040,-1330,336);
            }
            // Inside: panelled walls, joists and one lamp over the way in.
            Wainscot(Shell[0],FBay(V(1440,0,0),Pi),-S*1030,-S*1430,0);
            Wainscot(Shell[2],FBay(V(0,S*1030,0),S*Pi*.5),-S*(K?1256.:1040.),-S*1440,0);
            Wainscot(Shell[3],FBay(V(0,S*1430,0),-S*Pi*.5),S*1040,S*1440,0);
            if(K)Wainscot(Shell[1],FBay(V(1040,0,0),0.),1030,1430,0);
            else
            {
                Wainscot(Shell[1],FBay(V(1040,0,0),0.),-1030,-1114,0);
                Wainscot(Shell[1],FBay(V(1040,0,0),0.),-1346,-1430,0);
            }
            Joists(StarDeck[K][0],1042,1238,336,{S*1120,S*1340});
            Joists(StarDeck[K][1],1242,1438,336,{S*1120,S*1340});
            Lamp(StarDeck[K][0],V(1190,S*1230,336),8,16);

            for(int J:{0,1})
            {
                const double X0=J?1240.:908.,X1=J?1572.:1240.;
                Lip(StarDeck[K][J],FBay(V(0,S*1562,0),S*Pi*.5),-S*X0,-S*X1,DeckZ);
                Lip(StarDeck[K][J],Yard,S*X0,S*(J?1330.:X1),DeckZ);
                Diamonds(StarDeck[K][J],V(J?1246.:950.,S*952,0),V(J?1530.:1234.,S*1520,0),DeckZ,3,6);
            }
            Lip(StarDeck[K][1],FBay(V(1572,0,0),0.),S*910,S*1562,DeckZ);
            Lip(StarDeck[K][0],FBay(V(908,0,0),Pi),-S*910,-S*1562,DeckZ);
            for(double Y:{1022.,1444.})Stud(Front,FBay(V(1572,0,0),0.),V(1,S*Y,406),46,28,11,4,0.,Gem(.3),GemPale);
            for(double X:{1030.,1450.})Stud(Seaward,FBay(V(0,S*1562,0),S*Pi*.5),V(1,-S*X,406),46,28,11,4,0.,Gem(.3),GemPale);

            const double R=47.*Corner;
            const FQuat Level=FQuat::Identity;
            Cut(Spire,Heel,Level,6,DeckZ,DeckZ+24,R+13,R+9,Slate,Slate,Pi/6.);
            Socket(Spire,Heel+Lift(DeckZ+24),R,9.);
            // One stone from the deck to the point, with a star in each side of its head.
            FGem Stone;
            const int Root=Stone.Ring(Heel+Lift(DeckZ+22),Level,6,R-2,Pi/6.),Neck=Stone.Ring(Heel+Lift(700),Level,6,R+2,Pi/6.);
            const int Point0=Stone.Node(Heel+Lift(980));
            for(int J=0;J<6;++J)
            {
                const int Q=(J+1)%6;
                Stone.Quad(Root+J,Root+Q,Neck+Q,Neck+J,.08,.5);
                Stone.Star(Neck+J,Neck+Q,Point0,Heel+Compass((J+1)*Pi/3.)*36.+Lift(790),.5,1.,.5);
            }
            Polish(Spire,Stone,3.4,[](double T,const V&){return Gem(T);},.1,.18);
            for(double Z:{560.,692.})Collar(Spire,Heel+Lift(Z),6,R+(Z<600.?0.:2.),Pi/6.,5.,Strap,false);
            Sprouts(Spire,Heel+Lift(DeckZ+8),R+4,88,6,191+K);
            Kit.Kindle(Spire,Kit.At(Heel+Lift(630)),24,0xa468ff);
        }
    }

    // Quarried salt, one block set corner-on over another.
    void SaltStack(int Id,V Foot,double Half,double Lo,double Mid,double Hi,int Seed)
    {
        Mass(Id,V(Foot.X-Half,Foot.Y-Half,Lo),V(Foot.X+Half,Foot.Y+Half,Mid),Salt);
        Point(Id,Foot,Half*.68,Mid,Hi,Crust);
        if(!Ornate)return;
        const V Base(Foot.X,Foot.Y,0.);
        Cut(Id,Base,FQuat::Identity,4,Hi,Hi+Half*.24,Half*.9,0.,Salt,Crust);
        Sprouts(Id,Base+Lift(Mid-5.),Half*.9,Half*.46,5,Seed);
        for(int J=0;J<4;++J)
        {
            const FBay F(Base+Compass(J*Pi*.5)*Half,J*Pi*.5);
            Stud(Id,F,V(1.,Half*(Grain(J,1,Seed)-.5),FMath::Max(Lo,0.)+(Mid-FMath::Max(Lo,0.))*.55),Half*.3,Half*.22,5.,4,0.,Gem(.4),GemPale);
        }
    }
    // A dry patch where brine was spilled, just over a floor. Its edge runs in an easy
    // curve through seven tongues.
    void Drift(int Id,V Middle,double R,int Seed)
    {
        if(!Ornate)return;
        constexpr int Tongues=7,Steps=3*Tongues;
        auto& Mesh=Kit.Art(Id);
        const V Up=Kit.Turn().GetAxisZ();
        const int K=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Middle),Up,Salt);
        for(int J=0;J<Steps;++J)
        {
            const double Reach=FMath::SmoothStep(0.,1.,J%3/3.);
            const double Far=R*(.55+.45*FMath::Lerp(Grain(J/3,1,Seed),Grain((J/3+1)%Tongues,1,Seed),Reach));
            Mesh.Vertex(Kit.At(Middle+Compass(J*2.*Pi/Steps)*Far),Up,Crust);
            Mesh.Tri(K,K+1+(J+1)%Steps,K+1+J);
        }
    }
    // A square-cut vat of violet glass in a gold cage, with a still head on it.
    void Vat(int Id,V Foot,double Half,double Lo,double Hi)
    {
        Kit.Block(Id,V(Foot.X,Foot.Y,(Lo+Hi)*.5),V(Half,Half,(Hi-Lo)*.5));
        if(!Ornate)return;
        const V Base(Foot.X,Foot.Y,0.);
        const FQuat Level=FQuat::Identity;
        const double R=Half*1.41;
        Surround(Id,Base+Lift(Lo+9.),Level,Half,Half,{Plinth,4.,10.,InSlate});
        Surround(Id,Base+Lift(Lo+21.),Level,Half,Half,{Bead,2.4,2.8,InGold});
        FGem Glass;
        const int Sole=Glass.Ring(Base+Lift(Lo+19.),Level,4,R,Eighth),Shoulder=Glass.Ring(Base+Lift(Hi-24.),Level,4,R,Eighth);
        const int Neck=Glass.Ring(Base+Lift(Hi),Level,4,R*.66,Eighth),Throat=Glass.Ring(Base+Lift(Hi),Level,4,15.,Eighth);
        for(int J=0;J<4;++J)
        {
            const int Q=(J+1)%4;
            Glass.Quad(Sole+J,Sole+Q,Shoulder+Q,Shoulder+J,.1,.5);
            Glass.Quad(Shoulder+J,Shoulder+Q,Neck+Q,Neck+J,.5,.74);
            Glass.Quad(Neck+J,Neck+Q,Throat+Q,Throat+J,.74,1.);
        }
        Polish(Id,Glass,2.4,[](double T,const V&){return Gem(T);},.1,.16);
        Turnery(Id,Base+Lift(Hi),Level,16,0.,Helm,false);
        for(int J=0;J<4;++J)
        {
            const double A=J*Pi*.5;
            const V D=Compass(A+Eighth)*R;
            // One bar runs up each edge of the glass, bends over its shoulder and ends under
            // the still head.
            const V Rib[]={Base+D+Lift(Lo+21.),Base+D+Lift(Hi-30.),Base+D*.975+Lift(Hi-21.),Base+D*.69+Lift(Hi-1.),
                Base+D*.6+Lift(Hi+.6),Base+D*.2+Lift(Hi+1.)};
            Wire(Id,Rib,D,3.,2.2,Dowel(5),Bronze,Gold);
            Stud(Id,FBay(Base+Compass(A)*Half,A),V(1.,0.,(Lo+Hi)*.5),Half*.62,(Hi-Lo)*.27,8.,4,0.,Gem(.3),GemPale);
        }
    }
    // A hipped roof light of aqua glass on a low stone curb.
    void Skylight(int Id,V Foot,double HX,double HY,double Floor)
    {
        Kit.Block(Id,V(Foot.X,Foot.Y,Floor+27.),V(HX,HY,27.));
        if(!Ornate)return;
        const V Base(Foot.X,Foot.Y,Floor);
        Kit.Box(Id,Base+Lift(17.),V(HX,HY,17.),Carved);
        Surround(Id,Base+Lift(33.5),FQuat::Identity,HX,HY,{Cushion,4.,3.,InGold});
        const V Ridge[]={Base+V(-HX+HY,0.,66.),Base+V(HX-HY,0.,66.)};
        // Three panes to a side and one at each end, between the bars. Each grows paler
        // toward the ridge and stays deep in the middle.
        FGem Glass;
        for(int J=0;J<4;++J)
        {
            const double T=J==0?-1.:J==1?-.33:J==2?.33:1.,X=J%3?T*HX:T*(HX-3.);
            for(double S:{-1.,1.})Glass.Node(Base+V(X,S*(HY-3.),36.));
            Glass.Node(Base+V(T*(HX-HY),0.,66.));
        }
        for(int J=0;J<9;J+=3)
        {
            Glass.Quad(J,J+3,J+5,J+2,.24,.8);
            Glass.Quad(J+4,J+1,J+2,J+5,.24,.8);
        }
        Glass.Tri(9,10,11,.24,.24,.8);
        Glass.Tri(1,0,2,.24,.24,.8);
        Polish(Id,Glass,1.6,[](double T,const V&){return Aqua(T);},.2);
        for(double S:{-1.,1.})
        {
            const V Low0=Base+V(-HX+3.,S*(HY-3.),36.),Low1=Base+V(HX-3.,S*(HY-3.),36.);
            for(int J=0;J<2;++J)
            {
                const V End=Base+V((J?1.:-1.)*(HX-3.),S*(HY-3.),36.);
                Bar(Id,End,Ridge[J],2.4,Gold,5);
                Bar(Id,(Low0+Low1)*.5+V((J?.33:-.33)*HX,0.,0.),(Ridge[0]+Ridge[1])*.5+V((J?.33:-.33)*(HX-HY),0.,0.),1.8,Gold,4);
            }
        }
        Bar(Id,Ridge[0],Ridge[1],3.,Gold,5);
    }

    // Faces of the saltworks. Y of the bay is -X on the yard side, Y on the east
    // side, X on the south side and -Y on the west side.
    static FBay WorksYard(){return FBay(V(0.,-1060.,0.),Pi*.5);}
    static FBay WorksEast(){return FBay(V(480.,0.,0.),0.);}
    static FBay WorksSouth(){return FBay(V(0.,-1900.,0.),-Pi*.5);}
    static FBay WorksWest(){return FBay(V(-720.,0.,0.),Pi);}

    // The boiling hall. Two broad doors, two windows, and a drying deck on top.
    void Saltworks()
    {
        Yardside[0]=Wall(V(-720,-1096,Below),V(-290,-1060,112));
        Mass(Yardside[0],V(-720,-1096,112),V(-590,-1060,226),Ivory);
        Mass(Yardside[0],V(-430,-1096,112),V(-290,-1060,226),Ivory);
        Mass(Yardside[0],V(-720,-1096,226),V(-290,-1060,336),Ivory);
        Yardside[1]=Wall(V(-290,-1096,Below),V(140,-1060,336));
        Mass(Yardside[1],V(140,-1096,262),V(350,-1060,336),Ivory);
        Yardside[2]=Wall(V(350,-1096,Below),V(480,-1060,336));
        Eastside[0]=Wall(V(444,-1380,Below),V(480,-1096,336));
        Mass(Eastside[0],V(444,-1590,262),V(480,-1380,336),Ivory);
        Eastside[1]=Wall(V(444,-1900,Below),V(480,-1590,336));
        Southside[2]=Wall(V(56,-1900,Below),V(444,-1864,336));
        Southside[1]=Wall(V(-332,-1900,Below),V(56,-1864,112));
        Mass(Southside[1],V(-332,-1900,112),V(-220,-1864,226),Ivory);
        Mass(Southside[1],V(-60,-1900,112),V(56,-1864,226),Ivory);
        Mass(Southside[1],V(-332,-1900,226),V(56,-1864,336),Ivory);
        Southside[0]=Wall(V(-720,-1900,Below),V(-332,-1864,336));
        Westside[0]=Wall(V(-720,-1864,Below),V(-684,-1480,336));
        Westside[1]=Wall(V(-720,-1480,Below),V(-684,-1096,336));
        constexpr double Cell[]={-718.,-324.,60.,478.};
        for(int I=0;I<2;++I)
        {
            Column[I]=Kit.Panel(Part::Masonry);
            Pillar(Column[I],V(Cell[I+1],-1480,0),34,Below,336,Ivory);
        }
        for(int I=0;I<3;++I)for(int J:{0,1})
            Drying[I*2+J]=Slab(V(Cell[I],J?-1480.:-1898.,0),V(Cell[I+1],J?-1062.:-1480.,0),DeckZ,Weathered,{});
        Rest(Drying[0],{Westside[0],Southside[0],Column[0]});
        Rest(Drying[1],{Westside[1],Yardside[0],Column[0]});
        Rest(Drying[2],{Southside[1],Column[0],Column[1]});
        Rest(Drying[3],{Yardside[1],Column[0],Column[1]});
        Rest(Drying[4],{Southside[2],Eastside[1],Column[1]});
        Rest(Drying[5],{Yardside[2],Eastside[0],Column[1]});

        // The west stair climbs outside the wall to a landing on its own pier.
        const V Start(-830,-1080,0);
        const int Climb=Flight(Start,-Pi*.5,220,{});
        Undercroft(Climb,Start,-Pi*.5,106,Below,4);
        const int Hand=Kit.Panel(Part::Masonry);
        Balustrade(Hand,V(-952,-1080,0),-Pi*.5,12);
        Mass(Hand,V(-972,-1100,Below),V(-932,-1060,124),Carved);
        Kit.RestOn(Hand,Climb);
        const int Pier=Kit.Panel(Part::Masonry);
        Pillar(Pier,V(-880,-1826,0),34,Below,336,Ivory);
        const int Landing=Slab(V(-940,-1880,0),V(-718,-1656,0),DeckZ,Weathered,{Pier,Westside[0]});
        const int Fence=Kit.Panel(Part::Masonry);
        Breast(Fence,V(-940,-1852,DeckZ),V(-918,-1656,456));
        Breast(Fence,V(-906,-1880,DeckZ),V(-722,-1858,456));
        Merlon(Fence,V(-922,-1864,0),24,DeckZ,506);
        Kit.RestOn(Fence,Landing);
        // The boiler flue stands free of the house and draws on it underground.
        const V Flue(530,-1800,0);
        const int Stack=Kit.Panel(Part::Masonry,360);
        Pillar(Stack,Flue,40,Below,640,Ivory);
        Pillar(Stack,Flue,31,640,1060,Weathered);

        // Furniture. The south-west corner stays clear for a chest from the loft.
        const int Pan=Kit.Panel(Part::Masonry,150);
        Mass(Pan,V(-590,-1380,Below),V(-220,-1190,58),Slate);
        const int Boiler=Kit.Panel(Part::Masonry,150);
        Kit.Block(Boiler,V(-637,-1285,68),V(47,61,108));
        Hewn(Boiler,V(-637,-1285,68),FQuat::Identity,47.,61.,108.,Weathered);
        const int Heap=Kit.Panel(Part::Prop,120);
        SaltStack(Heap,V(-40,-1740,0),58,Below,44,92,211);
        const int Shelf=Kit.Panel(Part::Timber,110);
        Kit.Block(Shelf,V(-535,-1836,53),V(105,28,93));
        const int Bench=Kit.Panel(Part::Timber,110);
        Mass(Bench,V(-70,-1172,Below),V(96,-1108,82),Plank);
        if(!Ornate)return;

        const FBay Yard=WorksYard(),East=WorksEast(),South=WorksSouth(),West=WorksWest();
        Footing(Yardside[0],Yard,290,718,221);
        Footing(Yardside[1],Yard,-124,290,222);
        Footing(Yardside[2],Yard,-482,-366,223);
        Belt(Yardside[0],Yard,290,720,336);
        Belt(Yardside[1],Yard,-350,290,336);
        Belt(Yardside[2],Yard,-480,-350,336);
        Casing(Yardside[0],Yard,430,590,112,226);
        Banner(Yardside[0],Yard,355,300,28,190);
        Glazing(Yardside[1],Yard,164,70,100,250);
        Facets(Yardside[1],Yard,V(0,-76,82),V(0,60,286),3,3,22,224);
        Portal(Yardside[2],Yardside[1],Yardside[1],Yard,-245,105,Below,262);
        Sconce(Yardside[1],Yard,-100,232);
        Sconce(Yardside[2],Yard,-394,232);
        Quoins(Yardside[2],V(480,-1060,0),1,1,52,304,6);
        Quoins(Yardside[0],V(-720,-1060,0),-1,1,52,304,6);

        Footing(Eastside[0],East,-1364,-1058,225);
        Footing(Eastside[1],East,-1902,-1606,226);
        Belt(Eastside[0],East,-1590,-1060,336);
        Belt(Eastside[1],East,-1900,-1590,336);
        Portal(Eastside[1],Eastside[0],Eastside[0],East,-1485,105,Below,262);
        Facets(Eastside[0],East,V(0,-1306,82),V(0,-1122,286),4,3,24,227);
        Sconce(Eastside[0],East,-1342,232);
        Sconce(Eastside[1],East,-1632,232);
        Quoins(Eastside[1],V(480,-1900,0),1,-1,52,304,6);

        Footing(Southside[0],South,-722,-332,228);
        Footing(Southside[1],South,-332,56,229);
        Footing(Southside[2],South,56,482,230);
        Belt(Southside[0],South,-720,-332,336);
        Belt(Southside[1],South,-332,56,336);
        Belt(Southside[2],South,56,480,336);
        Facets(Southside[0],South,V(0,-656,82),V(0,-392,286),5,3,26,231);
        Casing(Southside[1],South,-220,-60,112,226);
        for(double X:{-282.,2.})Banner(Southside[1],South,X,300,26,184);
        Facets(Southside[2],South,V(0,112,82),V(0,388,286),5,3,26,232);
        Quoins(Southside[0],V(-720,-1900,0),-1,-1,52,304,6);
        Footing(Westside[0],West,1660,1864,233);
        Glazing(Westside[0],West,1716,42,104,244);

        const FBay In0(V(0,-1096,0),-Pi*.5),In1(V(444,0,0),Pi),In2(V(0,-1864,0),Pi*.5),In3(V(-684,0,0),0.);
        Wainscot(Yardside[0],In0,-684,-290,0);
        Wainscot(Yardside[1],In0,-290,124,0);
        Wainscot(Yardside[2],In0,366,444,0);
        Wainscot(Eastside[0],In1,1096,1364,0);
        Wainscot(Eastside[1],In1,1606,1864,0);
        Wainscot(Southside[0],In2,332,684,0);
        Wainscot(Southside[1],In2,-56,332,0);
        Wainscot(Southside[2],In2,-444,-56,0);
        Wainscot(Westside[0],In3,-1864,-1480,0);
        Wainscot(Westside[1],In3,-1480,-1096,0);
        for(int I=0;I<2;++I)Dressing(Column[I],V(Cell[I+1],-1480,0),34,0,336);
        for(int I=0;I<3;++I)
        {
            Joists(Drying[I*2],Cell[I]+2.,Cell[I+1]-2.,336,{-1590.,-1720.});
            Joists(Drying[I*2+1],Cell[I]+2.,Cell[I+1]-2.,336,{-1370.,-1240.});
            for(int J:{0,1})
            {
                const double Y0=J?-1480.:-1898.,Y1=J?-1062.:-1480.;
                const int Id=Drying[I*2+J];
                Diamonds(Id,V(Cell[I]+14.,Y0+18.,0),V(Cell[I+1]-14.,Y1-18.,0),DeckZ,4,4);
                Drift(Id,V(Cell[I]+(.3+.4*Grain(I,J,241))*390.,Y0+(.3+.4*Grain(J,I,242))*418.,DeckZ+1.2),88,243+I*2+J);
            }
            Lip(Drying[I*2+1],FBay(V(0,-1062,0),Pi*.5),-Cell[I],-Cell[I+1],DeckZ);
            Lip(Drying[I*2],FBay(V(0,-1898,0),-Pi*.5),Cell[I],Cell[I+1],DeckZ);
        }
        for(int J:{0,1})
        {
            Lip(Drying[4+J],FBay(V(478,0,0),0.),J?-1480.:-1898.,J?-1062.:-1480.,DeckZ);
            Lip(Drying[J],FBay(V(-718,0,0),Pi),J?1480.:1898.,J?1062.:1480.,DeckZ);
        }
        Lamp(Drying[1],V(-420,-1285,336),8,18);
        Lamp(Drying[3],V(-120,-1300,336),8,16);
        Lamp(Drying[4],V(250,-1660,336),8,16);

        Dressing(Pier,V(-880,-1826,0),34,0,336);
        Diamonds(Landing,V(-912,-1850,0),V(-722,-1660,0),DeckZ,2,2);
        Lip(Landing,FBay(V(-940,0,0),Pi),1656,1880,DeckZ);
        Lip(Landing,FBay(V(0,-1880,0),-Pi*.5),-940,-718,DeckZ);
        Crystal(Hand,V(-952,-1080,124),V::UpVector,17,58,Gem(.35),GemPale);

        Dressing(Stack,Flue,40,0,640);
        Dressing(Stack,Flue,31,640,1060);
        for(int J:{0,1})
        {
            const FQuat Turn=Spin(J*Eighth);
            Surround(Stack,Flue+Lift(340),Turn,40.,40.,{Nosing,5.,9.,InGold});
            // People look down on the shoulder from the loft and the keep, so it is closed.
            Surround(Stack,Flue+Lift(640),Turn,40.,40.,{Drip,1.,1.,InIvory});
            // The second gold square lies a hair over the first, since both have a lid.
            Surround(Stack,Flue+Lift(1064.+.4*J),Turn,36.,36.,{Cushion,5.,6.,InGold},0.,true);
        }
        Crystal(Stack,Flue+Lift(1060),V(.1,-.06,1),24,150,Lilac,Salt);
        Sprouts(Stack,Flue+Lift(1062),24,84,6,251);

        // Brine over embers, a boiler to feed it and a rake across the rim. The rim rolls over on
        // both sides, and the brine stands a little below it.
        const FSection Rim=Contour({{-.6,-7.,.3},{4.6,-6.2,.7},{6.4,-1.8,.95},{5.4,3.8,1.},{1.4,7.2,1.},{-8.8,7.4,.95},{-13.2,5.8,.8},{-14.6,2.2,.45}});
        Surround(Pan,V(-405,-1285,55),FQuat::Identity,185.,95.,{Rim,1.,1.,InIvory});
        Sheet(Pan,V(-577,-1367,59.6),V(-233,-1367,59.6),V(-233,-1203,59.6),V(-577,-1203,59.6),V::UpVector,Brine,AquaPale);
        for(int J=0;J<4;++J)Drift(Pan,V(-510.+J*72.,-1285.+64.*(Grain(J,1,252)-.5),60.1),21,253+J);
        for(double S:{-1.,1.})for(int J=0;J<3;++J)
        {
            const FBay F(V(0,-1285.+S*95.,0),S*Pi*.5);
            const double Mid=-S*(-510.+J*105.);
            Dress(Pan,F,V(-2,Mid-24,8),V(3,Mid+24,36),Bronze);
            Stud(Pan,F,V(3,Mid,22),18,10,3,4,Eighth,Ember,Amber);
        }
        Bar(Pan,V(-330,-1400,64.8),V(-200,-1230,64.8),2.6,Beam,5);
        Dress(Pan,FBay(V(-330,-1400,64.8),atan2(170.,130.)),V(-3,-20,-3),V(3,20,3),Plank);
        const FBay Oven(V(-590,-1285,0),0.);
        const FQuat Level=FQuat::Identity,Look=Oven.Turn*Outward();
        const V Drum(-637,-1285,0),Pipe(-650,-1285,0),Eye=Oven.At(V(0,0,118));
        Surround(Boiler,Drum+Lift(172),Level,47.,61.,{Nosing,6.,8.,InSlate});
        Pane(Boiler,V(-681.6,-1343.6,180),V(-592.4,-1343.6,180),V(-592.4,-1226.4,180),V(-681.6,-1226.4,180),Dusk,Dusk);
        Surround(Boiler,Drum+Lift(152.5),Level,47.,61.,{Nosing,4.,3.,InGold});
        // A bowl of ember glass in a turned ring, between two straps with their edges taken off.
        Turnery(Boiler,Eye,Look,16,0.,Contour({{30.,-1.,.3},{29.8,3.6,.85},{26.8,6.4,1.},{23.2,5.2,.9},{21.6,1.4,.4}}),false);
        Turnery(Boiler,Eye,Look,16,0.,Contour({{22.4,1.,0.},{16.6,5.4,.4},{8.6,7.8,.8},{0.,8.6,1.}}),false,Ember,Amber);
        for(double S:{-1.,1.})
            Length(Boiler,Oven.At(V(0,S*44,66)),Oven.At(V(0,S*44,150)),Oven.Turn.GetAxisX(),-Oven.Turn.GetAxisY(),{Fillet,5.,4.,InBronze},0.,true);
        // The pipe spreads where it stands on the boiler, and three gold collars hold it.
        Turnery(Boiler,Pipe,Level,16,0.,Contour({{26.,178.,.2},{25.,182.,.8},{20.6,185.4,.6},{19.,194.,.2},{19.,338.,.2}}),false);
        for(double Z:{200.,262.,322.})
            Turnery(Boiler,Pipe+Lift(Z),Level,16,0.,Contour({{18.6,-5.4,.3},{23.,-3.,.9},{23.,3.,1.},{18.6,5.4,.85}}),false);
        Kit.Kindle(Boiler,Kit.At(V(-560,-1285,118)),22);
        Kit.Box(Shelf,V(-535,-1861,53),V(105,3,93),Slate);
        for(double X:{-637.,-433.})Kit.Box(Shelf,V(X,-1836,53),V(4,28,93),Beam);
        for(int J=0;J<4;++J)
        {
            const double Z=J?J*46.:8.;
            Kit.Box(Shelf,V(-535,-1836,Z),V(100,27,3),J==3?Beam:Plank);
            if(J==3)continue;
            for(int I=0;I<5;++I)
            {
                const bool Violet=Grain(J,I,258)>.5;
                Jar(Shelf,V(-611.+I*38.,-1832,Z+3.),9.,20.+12.*Grain(I,J,257),Violet?Gem(.4):Aqua(.4),Violet?GemPale:AquaPale,true);
            }
        }
        // The scales, with a pinch of the finished salt on them.
        Kit.Box(Bench,V(13,-1140,84),V(88,36,4),Board);
        Kit.Box(Bench,V(-28,-1140,95),V(24,20,8),Bronze);
        Cut(Bench,V(-28,-1140,103),FQuat::Identity,4,0,15,21,0,Salt,Crust,Eighth);
        for(int J=0;J<3;++J)Crystal(Bench,V(26.+J*20.,-1146.+J*6.,86),V(.2*(J-1),.1,1),7,26.+J*6.,Gem(.3),GemPale);
    }

    // Loggia, loft and star canopy stand at the west end of the drying deck.
    // Violet stills and glass roof lights break up the open part of it.
    void SaltDeck()
    {
        constexpr double PX[]={-686.,-358.},PY[]={-1866.,-1514.};
        for(int I:{0,1})for(int J:{0,1})
        {
            const int Id=Loggia[I*2+J]=Kit.Panel(Part::Masonry);
            Pillar(Id,V(PX[I],PY[J],0),34,DeckZ,696,Ivory);
            Kit.RestOn(Id,Drying[0]);
        }
        const int Sill=Kit.Panel(Part::Masonry);
        Breast(Sill,V(-634,-1898,DeckZ),V(-410,-1870,446));
        Kit.RestOn(Sill,Drying[0]);
        Loft=Slab(V(-740,-1920,0),V(-324,-1460,0),CrownZ,Board,{Loggia[0],Loggia[1],Loggia[2],Loggia[3]});
        const V Start(252,-1772,DeckZ);
        const int Climb=Flight(Start,Pi,200,{Drying[4],Drying[2]});
        Undercroft(Climb,Start,Pi,96,0,2);
        const int Hand=Kit.Panel(Part::Masonry);
        for(double Y:{-1661.,-1883.})Balustrade(Hand,V(252,Y,DeckZ),Pi,11);
        Mass(Hand,V(232,-1680,DeckZ),V(272,-1642,484),Carved);
        Kit.RestOn(Hand,Climb);
        const int Seaward=Kit.Panel(Part::Masonry);
        Breast(Seaward,V(-740,-1920,CrownZ),V(-324,-1892,816));
        Breast(Seaward,V(-740,-1892,CrownZ),V(-712,-1488,816));
        Kit.RestOn(Seaward,Loft);
        const int Landward=Kit.Panel(Part::Masonry);
        Breast(Landward,V(-740,-1488,CrownZ),V(-324,-1460,816));
        Breast(Landward,V(-352,-1660,CrownZ),V(-324,-1488,816));
        Kit.RestOn(Landward,Loft);
        int Mast[2]={};
        for(int I:{0,1})
        {
            Mast[I]=Kit.Panel(Part::Timber,200);
            for(double Y:{-1896.,-1484.})Upright(Mast[I],V(I?-348.:-716.,Y,0),15,CrownZ,980,Eighth,Carved);
            Kit.RestOn(Mast[I],Loft);
        }
        const V Eye(-532,-1690,0);
        const int Canopy=Kit.Panel(Part::Roof,220);
        Mass(Canopy,V(-768,-1948,980),V(-296,-1432,1004),Dusk);
        Star(Canopy,Eye,150,1004,1066,Lilac);
        Star(Canopy,Eye,94,1066,1130,Ivory);
        Rest(Canopy,{Mast[0],Mast[1]});
        const int Finial=Kit.Panel(Part::Glass,150);
        Kit.Block(Finial,Eye+Lift(1192),V(33,33,62));
        Kit.RestOn(Finial,Canopy);

        // Fighting parapet. It opens for the catwalk, the bridge and one leap.
        const int NorthA=Kit.Panel(Part::Masonry);
        Breast(NorthA,V(-692,-1088,DeckZ),V(-270,-1060,456));
        Merlon(NorthA,V(-704,-1076,0),26,DeckZ,504);
        Rest(NorthA,{Drying[1],Drying[3]});
        const int NorthB=Kit.Panel(Part::Masonry);
        Breast(NorthB,V(-30,-1088,DeckZ),V(452,-1060,456));
        Breast(NorthB,V(452,-1130,DeckZ),V(480,-1088,456));
        Merlon(NorthB,V(464,-1076,0),28,DeckZ,504);
        Rest(NorthB,{Drying[3],Drying[5]});
        const int EastRun=Kit.Panel(Part::Masonry);
        Breast(EastRun,V(452,-1872,DeckZ),V(480,-1350,456));
        Merlon(EastRun,V(464,-1884,0),28,DeckZ,504);
        Rest(EastRun,{Drying[4],Drying[5]});
        const int SouthA=Kit.Panel(Part::Masonry);
        Breast(SouthA,V(-316,-1900,DeckZ),V(60,-1872,456));
        Kit.RestOn(SouthA,Drying[2]);
        const int SouthB=Kit.Panel(Part::Masonry);
        Breast(SouthB,V(60,-1900,DeckZ),V(452,-1872,456));
        Kit.RestOn(SouthB,Drying[4]);
        const int WestRun=Kit.Panel(Part::Masonry);
        Breast(WestRun,V(-720,-1470,DeckZ),V(-692,-1210,456));
        Kit.RestOn(WestRun,Drying[1]);

        constexpr double VX[]={-600.,-600.,-420.},VY[]={-1370.,-1180.,-1270.},VZ[]={492.,492.,520.};
        int Still[3]={};
        for(int J=0;J<3;++J)
        {
            Still[J]=Kit.Panel(Part::Glass,150);
            Vat(Still[J],V(VX[J],VY[J],0),46,DeckZ,VZ[J]);
            Kit.RestOn(Still[J],Drying[1]);
        }
        for(int J:{0,1})
        {
            const int Light=Kit.Panel(Part::Glass,130);
            Skylight(Light,V(J?270.:-130.,-1395,0),108,54,DeckZ);
            Kit.RestOn(Light,Drying[J?5:3]);
        }
        const int Tray=Kit.Panel(Part::Timber,110);
        Mass(Tray,V(110,-1156,DeckZ),V(390,-1094,406),Plank);
        Kit.RestOn(Tray,Drying[5]);
        if(!Ornate)return;

        const FQuat Level=FQuat::Identity;
        for(int I:{0,1})for(int J:{0,1})Dressing(Loggia[I*2+J],V(PX[I],PY[J],0),34,DeckZ,696);
        Joists(Loft,-738,-326,696,{-1800.,-1690.,-1580.});
        Boards(Loft,V(-710,-1890,0),V(-326,-1490,0),CrownZ,9,true,271);
        Lip(Loft,FBay(V(0,-1920,0),-Pi*.5),-740,-324,CrownZ);
        Lip(Loft,FBay(V(0,-1460,0),Pi*.5),324,740,CrownZ);
        Lip(Loft,FBay(V(-740,0,0),Pi),1460,1920,CrownZ);
        Lip(Loft,FBay(V(-324,0,0),0.),-1920,-1460,CrownZ);
        Lamp(Loft,V(-520,-1700,696),8,16,true);
        Surround(Hand,V(252,-1661,486),FQuat::Identity,20.,19.,{Cushion,4.,4.,InGold},3.,true);
        Crystal(Hand,V(252,-1661,488),V::UpVector,16,54,Gem(.35),GemPale);
        for(int I:{0,1})for(double Y:{-1896.,-1484.})
        {
            const V Base(I?-348.:-716.,Y,0);
            Surround(Mast[I],Base+Lift(823),Spin(Eighth),15.,15.,{Bead,4.,4.4,InGold});
            Surround(Mast[I],Base+Lift(966),Spin(Eighth),15.,15.,{Capital,6.,14.,InGold});
            const V In(I?-1.:1.,Y<-1690.?1.:-1.,0);
            Kit.Rod(Mast[I],Base+Lift(880),Base+V(In.X*78.,0,982),4,Beam,5);
            Kit.Rod(Mast[I],Base+Lift(880),Base+V(0,In.Y*78.,982),4,Beam,5);
        }
        for(int J=0;J<4;++J)
        {
            const double Out=J%2?258.:236.,Along=J%2?236.:258.;
            const FBay F(Eye+Compass(J*Pi*.5)*Out,J*Pi*.5);
            Lip(Canopy,F,-Along,Along,1004);
            // A cut-cloth valance, pointed like the bastions.
            for(int I=0;I<6;++I)
            {
                Lappet(Canopy,F,(I-2.5)*Along/3.,981,Along/6.4,43,I%2?Silk:Coral);
            }
        }
        for(int J:{0,1})
        {
            Kit.Box(Canopy,Eye+Lift(1064),V(154,154,4),Gold,Spin(J*Eighth));
            Kit.Box(Canopy,Eye+Lift(1067),V(147,147,3),Dusk,Spin(J*Eighth));
            Kit.Box(Canopy,Eye+Lift(1128),V(98,98,4),Gold,Spin(J*Eighth));
            Kit.Box(Canopy,Eye+Lift(1131),V(91,91,3),Dusk,Spin(J*Eighth));
        }
        Cut(Canopy,Eye,Level,8,1005,1061,171,171,Gem(.15),Gem(.62),Eighth*.5);
        Cut(Canopy,Eye,Level,8,1070,1125,108,108,Gem(.3),Gem(.8),Eighth*.5);
        Lamp(Canopy,V(-532,-1690,980),4,14,true);
        Cut(Finial,Eye,Level,6,1132,1150,50,44,Gold,Gold,Pi/6.);
        Crystal(Finial,Eye+Lift(1132),V::UpVector,40,240,Gem(.35),GemPale);
        Sprouts(Finial,Eye+Lift(1130),42,112,6,272);
        Kit.Kindle(Finial,Kit.At(Eye+Lift(1240)),20,0xb884ff);

        const FBay YardFace(V(0,-1060,0),Pi*.5),EastFace(V(480,0,0),0.),SouthFace(V(0,-1900,0),-Pi*.5),WestFace(V(-720,0,0),Pi);
        for(double X:{-590.,-400.})Stud(NorthA,YardFace,V(1,-X,406),50,28,11,4,0.,Gem(.3),GemPale);
        for(double X:{60.,220.,380.})Stud(NorthB,YardFace,V(1,-X,406),44,28,11,4,0.,Gem(.3),GemPale);
        for(double Y:{-1766.,-1610.,-1454.})Stud(EastRun,EastFace,V(1,Y,406),44,28,11,4,0.,Gem(.3),GemPale);
        for(double X:{-220.,-36.})Stud(SouthA,SouthFace,V(1,X,406),48,28,11,4,0.,Gem(.3),GemPale);
        for(double X:{158.,354.})Stud(SouthB,SouthFace,V(1,X,406),48,28,11,4,0.,Gem(.3),GemPale);
        Stud(WestRun,WestFace,V(1,1340,406),60,28,11,4,0.,Gem(.3),GemPale);
        for(double X:{-566.,-478.})Stud(Sill,SouthFace,V(3,X,402),32,26,10,4,0.,Gem(.3),GemPale);
        for(double X:{-600.,-464.})Stud(Seaward,FBay(V(0,-1920,0),-Pi*.5),V(1,X,766),42,28,11,4,0.,Gem(.3),GemPale);
        for(double Y:{1580.,1790.})Stud(Seaward,FBay(V(-740,0,0),Pi),V(1,Y,766),48,28,11,4,0.,Gem(.3),GemPale);
        for(double X:{440.,620.})Stud(Landward,FBay(V(0,-1460,0),Pi*.5),V(1,X,766),46,28,11,4,0.,Gem(.3),GemPale);

        // Glass necks rise from the stills and bend over to one gold valve overhead.
        const V Valve(-540,-1273,620);
        const FSection Pipe=Oval(1.,1.,8);
        for(int J=0;J<3;++J)
        {
            const V Low(VX[J],VY[J],VZ[J]+24.);
            V Neck[9];
            for(int I=0;I<9;++I)Neck[I]=Arc(Low,V(Low.X,Low.Y,626),Valve,I/8.);
            Wire(Still[J],Neck,(Valve-Low)^V::UpVector,5.,5.,Pipe,Aqua(.3),AquaLit);
        }
        Boss(Still[2],Valve,15,8,18);
        Crystal(Still[2],Valve+Lift(6),V::UpVector,9,34,Aqua(.4),AquaPale);
        Kit.Kindle(Still[2],Kit.At(V(-420,-1270,470)),24,0xa468ff);
        // Drying salt, raked into little pyramids.
        Dress(Tray,FBay(V(250,-1125,0),0.),V(-144,-35,400),V(144,35,410),Beam);
        for(int J=0;J<5;++J)Cut(Tray,V(146.+J*52.,-1125,0),Level,4,409,430.+8.*Grain(J,1,273),27,0,Crust,Salt,Eighth);
    }

    // The railed bridge from the drying deck to the south bastion.
    void SouthLink()
    {
        const int Span=Slab(V(478,-1350,0),V(908,-1130,0),DeckZ,Board,{Eastside[0],StarWall[0][1]});
        const int Rail=Kit.Panel(Part::Masonry,180);
        for(double Y:{-1350.,-1152.})Breast(Rail,V(480,Y,DeckZ),V(908,Y+22.,456));
        Kit.RestOn(Rail,Span);
        if(!Ornate)return;
        Boards(Span,V(484,-1326,0),V(904,-1154,0),DeckZ,9,true,281);
        Joists(Span,482,904,336,{-1316.,-1240.,-1164.});
        Lamp(Span,V(694,-1240,336),6,14);
        for(int K:{0,1})
        {
            const FBay Side(V(0,K?-1130.:-1350.,0),Way(K)*Pi*.5);
            Lip(Span,Side,-Way(K)*478.,-Way(K)*908.,DeckZ);
            for(double X:{560.,694.,828.})Stud(Rail,Side,V(1,-Way(K)*X,406),40,28,10,4,0.,Gem(.3),GemPale);
            for(double X:{492.,908.})
                Kit.Box(X<600.?Eastside[0]:StarWall[0][1],V(X,-1240.+Way(K)*76.,312),V(20,12,24),Carved);
        }
    }

    // ---- The glass and the brass of the signal tower ---------------------------------------------
    // Everything from here down to SignalTower is ornament for that one tower. None of it makes a
    // panel, a body, a lamp, a socket or a walk, and none of it draws on a server.

    // Whatever comes off a lathe, turned about the line From one point To another. Heights in its
    // outline count from the first of them.
    void Spindle(int Id,V From,V To,int Steps,const FSection& Line,const Paint& Low=Bronze,const Paint& High=Gold)
    {
        Turnery(Id,From,FQuat::FindBetweenNormals(V::UpVector,(To-From).GetSafeNormal()),Steps,0.,Line,false,Low,High);
    }
    // A moulding round any flat figure, cut in a true mitre at every corner, however sharp. The
    // corners go counterclockwise about Up. Each side is lit on its own, so the mitres stay crisp,
    // and both ends of the section lie in whatever carries it.
    void Girt(int Id,TConstArrayView<V> Corners,V Up,TConstArrayView<FLobe> Section,const Paint& Low=Bronze,const Paint& High=Gold)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Turn=Kit.Turn();
        const int Sides=Corners.Num(),Count=Section.Num();
        // The way that a side looks, out of the figure.
        auto Facing=[&](int J)
        {
            return ((Corners[(J+1)%Sides]-Corners[J%Sides]).GetSafeNormal()^Up).GetSafeNormal();
        };
        for(int J=0;J<Sides;++J)
        {
            const V Own=Facing(J);
            const int First=Mesh.P.Num();
            for(int End:{0,1})
            {
                const V Other=Facing(J+(End?1:Sides-1)),Mitre=(Own+Other)/(1.+(Own|Other));
                for(const FLobe& Lobe:Section)
                    Mesh.Vertex(Kit.At(Corners[(J+End)%Sides]+Mitre*Lobe.Out+Up*Lobe.Up),
                        Turn.RotateVector((Own*cos(Lobe.Way)+Up*sin(Lobe.Way)).GetSafeNormal()),Mixed(Low,High,Lobe.Tone));
            }
            for(int K=First;K+1<First+Count;++K)
            {
                Mesh.Tri(K,K+Count+1,K+Count);
                Mesh.Tri(K,K+1,K+Count+1);
            }
        }
    }
    // A low ridge filed out of a face that looks Up, from one point on it to another. It is as broad
    // as twice Half, and both of its ends are closed.
    void Ridge(int Id,V From,V To,V Up,double Half,double Proud,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const V Aside=((To-From)^Up).GetSafeNormal()*Half,Crest=Up*Proud;
        Pane(Id,From+Aside,To+Aside,To+Crest,From+Crest,Low,High);
        Pane(Id,To-Aside,From-Aside,From+Crest,To+Crest,Low,High);
        Shard(Id,To+Aside,To-Aside,To+Crest,Low,High);
        Shard(Id,From-Aside,From+Aside,From+Crest,Low,High);
    }
    // A six-sided nut with its flats left crisp. It sits on Seat and looks along Axis.
    void Nut(int Id,V Seat,V Axis,double R,double Tall,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Axis.GetSafeNormal());
        Cut(Id,Seat,Pose,6,0.,Tall*.82,R,R,Low,High);
        Cut(Id,Seat,Pose,6,Tall*.82,Tall,R,R*.8,High,High);
        Cut(Id,Seat,Pose,6,Tall,Tall,R*.8,0.,High,Mixed(High,Carved,.25));
        // Its back is closed as well, for whoever looks along the thread.
        Cut(Id,Seat,Pose*FQuat(V::ForwardVector,Pi),6,0.,0.,R,0.,Low,Low);
    }
    // A flat instrument ring with its four edges rolled over, and one raised bead round the
    // outside. It is twice as broad as Half and twice as thick as Deep.
    static FSection Banded(double R,double Half,double Deep)
    {
        constexpr double Nip=1.3;
        const double Far=R+Half,Near=R-Half,Side=Deep-Nip;
        const FLobe Lobes[]={{Far,-Side,0.,.7},{Far,-1.5,-.5,.6},{Far+1.1,-.7,-.5,.95},{Far+1.1,.7,.5,1.},{Far,1.5,.5,.75},{Far,Side,0.,.9},
            {Far-Nip,Deep,Pi*.5,1.},{Near+Nip,Deep,Pi*.5,.95},{Near,Side,Pi,.6},{Near,-Side,Pi,.45},{Near+Nip,-Deep,Pi*1.5,.3},{Far-Nip,-Deep,Pi*1.5,.4}};
        return FSection(Lobes,UE_ARRAY_COUNT(Lobes));
    }
    // A crystal cut like the great ones, however small it is: ground edges that glint, and a star
    // in every side of its tip. Its root goes into whatever it grows from.
    void Spear(int Id,V Foot,V Aim,double R,double Long,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Aim.GetSafeNormal());
        const V Up=Pose.GetAxisZ();
        FGem Stone;
        const int Root=Stone.Ring(Foot,Pose,6,R*.8),Neck=Stone.Ring(Foot+Up*(Long*.56),Pose,6,R),Tip=Stone.Node(Foot+Up*Long);
        for(int J=0;J<6;++J)
        {
            const int Q=(J+1)%6;
            Stone.Quad(Root+J,Root+Q,Neck+Q,Neck+J,0.,.5);
            Stone.Star(Neck+J,Neck+Q,Tip,Foot+Up*(Long*.7)+Pose.RotateVector(Compass((J+.5)*Pi/3.))*(R*.63),.5,1.,.56);
        }
        Polish(Id,Stone,FMath::Clamp(.07*R,.5,3.4),[&](double T,const V&){return Mixed(Low,High,T);},0.,.16);
    }
    // A lozenge stone on a wall, as broad and as tall as a Stud, but step cut: a steep bevel all
    // round, and a low point on that. Its edges are ground. A gold mount laps over its girdle and
    // closes on the wall behind the stone. Band is how heavy the mount is, and 1 suits a Stud.
    void Jewel(int Id,const FBay& F,V Middle,double Wide,double Tall,double Proud,double Band,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        FGem Stone;
        V Girdle[4];
        for(int J=0;J<4;++J)
        {
            Girdle[J]=F.At(Middle+V(0.,Wide*cos(J*Pi*.5),Tall*sin(J*Pi*.5)));
            Stone.Node(Girdle[J]);
        }
        for(int J=0;J<4;++J)Stone.Node(F.At(Middle+V(.56*Proud,.6*Wide*cos(J*Pi*.5),.6*Tall*sin(J*Pi*.5))));
        const int Tip=Stone.Node(F.At(Middle+V(Proud,0.,0.)));
        for(int J=0;J<4;++J)
        {
            const int Q=(J+1)%4;
            Stone.Quad(J,Q,4+Q,4+J,0.,.6);
            Stone.Tri(4+J,4+Q,Tip,.6,.6,1.);
        }
        Polish(Id,Stone,FMath::Clamp(.05*FMath::Min(Wide,Tall),.7,2.),[&](double T,const V&){return Mixed(Low,High,T);},0.,.16);
        const double Seat=FMath::Max(Middle.X,0.)+.5;
        const FLobe Setting[]={{3.4*Band,-Seat,-.15,.35},{3.3*Band,.9*Band,.5,.85},{1.9*Band,2.3*Band,1.15,1.},{.1*Band,2.1*Band,1.9,.9},
            {-1.3*Band,.3*Band,2.7,.45}};
        Girt(Id,Girdle,F.Turn.GetAxisX(),Setting);
    }
    // A round rail between two legs of the frame, with a flange where it leaves each of them and
    // a knop in the middle. Both of its ends lie inside the legs.
    void Stay(int Id,V From,V To)
    {
        const double Long=V::Distance(From,To),Mid=Long*.5;
        Spindle(Id,From,To,12,Contour({{3.4,0.,.6},{3.4,17.6,.8},{5.4,18.4,.7},{5.9,19.8,1.},{5.4,21.2,.9},{3.4,22.,.6},{3.4,Mid-5.4,.8},
            {4.7,Mid-3.8,.8},{5.2,Mid,1.},{4.7,Mid+3.8,.9},{3.4,Mid+5.4,.6},{3.4,Long-22.,.8},{5.4,Long-21.2,.7},{5.9,Long-19.8,1.},
            {5.4,Long-18.4,.9},{3.4,Long-17.6,.6},{3.4,Long,.8}}));
    }

    // The signal lens is one stone with a point at either end, cut as a brilliant on both sides of
    // its girdle. From each point eight long kites run down to eight broader ones, which stand on
    // the girdle between pairs of small triangles. Every ring of corners is set half a step round
    // from the last, so no edge runs straight from top to bottom. The kites are flat because their
    // rings are worked out for it, and each broad one has a low star ground into it. The stone is
    // dark at its foot and pale at its head, and no cut strays far from that.
    void Brilliant(int Id,V Eye)
    {
        if(!Ornate)return;
        constexpr int Mains=8;
        constexpr double Girth=67.,Waist=6.;
        const double Step=Pi/Mains,Chord=cos(Step);
        // The paint of a corner, by its height. These are the levels that the lens always had.
        auto Level=[](double Z)
        {
            return Z<-72.?FMath::Lerp(.04,.2,(Z+124.)/52.):Z<4.?FMath::Lerp(.2,.5,(Z+72.)/76.):
                Z<80.?FMath::Lerp(.5,.76,(Z-4.)/76.):FMath::Lerp(.76,1.,(Z-80.)/52.);
        };
        FGem Stone;
        TArray<double,TInlineAllocator<96>> Pale;
        auto Ringful=[&](double Z,int Sides,double R,double Phase)
        {
            const int First=Stone.Ring(Eye+Lift(Z),FQuat::Identity,Sides,R,Phase);
            for(int J=0;J<Sides;++J)Pale.Add(Level(Z));
            return First;
        };
        // Any facet. Chance moves its paint a little, the same at all of its corners.
        auto Facet=[&](std::initializer_list<int> Corners,int Key)
        {
            FGem::FFacet Cleft={};
            const double Chance=.09*(Grain(Key,Stone.Facets.Num(),401)-.5);
            for(int Each:Corners)
            {
                Cleft.At[Cleft.Count]=Each;
                Cleft.Tone[Cleft.Count++]=Pale[Each]+Chance;
            }
            for(int J=Cleft.Count;J<4;++J)
            {
                Cleft.At[J]=Cleft.At[Cleft.Count-1];
                Cleft.Tone[J]=Cleft.Tone[Cleft.Count-1];
            }
            Stone.Facets.Add(Cleft);
        };
        int Rim[2]={};
        for(int Half:{0,1})
        {
            // Below the girdle everything is the other way up, and so it is wound the other way.
            const bool Over=Half==1;
            const double End=Over?132.:-124.,Near=Over?90.:-80.,Far=Over?44.:-40.,Edge=Over?Waist:-Waist;
            // A kite is flat when the middle of its cross lies on the line between its two points.
            const double Short=(Near-End)/(Far-End),Rise=(Far-Near)/(Edge-Near);
            const double Broad=Girth*Rise/(Chord-Short*(1.-Rise)/Chord),Slim=Broad*Short/Chord;
            const int Tip=Stone.Node(Eye+Lift(End));
            Pale.Add(Level(End));
            const int Q=Ringful(Near,Mains,Slim,Step),L=Ringful(Far,Mains,Broad,0.),G=Ringful(Edge,2*Mains,Girth,0.);
            Rim[Half]=G;
            for(int J=0;J<Mains;++J)
            {
                const int Last=(J+Mains-1)%Mains,Next=(J+1)%Mains;
                const int Before=G+(2*J+2*Mains-1)%(2*Mains),On=G+2*J,After=G+2*J+1;
                if(Over)
                {
                    Facet({Tip,Q+Last,L+J,Q+J},J);
                    Facet({Before,On,L+J},J+20);
                    Facet({On,After,L+J},J+40);
                }
                else
                {
                    Facet({Tip,Q+J,L+J,Q+Last},J);
                    Facet({On,Before,L+J},J+20);
                    Facet({After,On,L+J},J+40);
                }
                // The broad kite, from the girdle up to the slim ring, in four round a low eye.
                const int Kite[]={After,Over?L+Next:L+J,Q+J,Over?L+J:L+Next};
                const V Foot=Stone.Nodes[Kite[0]],Head=Stone.Nodes[Kite[2]];
                const V Out=((Stone.Nodes[Kite[1]]-Foot)^(Head-Foot)).GetSafeNormal();
                const int Knot=Stone.Node((Foot+Head)*.5+Out*2.2);
                Pale.Add(Level((Edge+Near)*.5)-.1);
                for(int K=0;K<4;++K)Facet({Kite[K],Kite[(K+1)%4],Knot},J+60+K);
            }
        }
        // The girdle is a band of sixteen upright flats.
        for(int J=0;J<2*Mains;++J)
        {
            const int Q=(J+1)%(2*Mains);
            Facet({Rim[0]+J,Rim[0]+Q,Rim[1]+Q,Rim[1]+J},J+80);
        }
        Polish(Id,Stone,2.6,[](double T,const V&){return Aqua(T);},.08,.18);
    }
    // The lens in its gimbal. A gold setting holds the stone by its girdle, with sixteen claws on
    // the glass. The setting turns on two pins in a level ring, and that on two more in the eyes
    // of a bail: half an oval that arches clear over the head of the stone and hangs by a swivel
    // and a rod from Hook. Nothing crosses the stone, and its lower point hangs free. Every pin
    // has a washer where it leaves one ring and a boss or a nut where it comes out of the next,
    // so nothing floats. The bail is filed with marks on both faces.
    void Beacon(int Id,V Eye,V Hook)
    {
        if(!Ornate)return;
        constexpr int Spans=64;
        constexpr double Wide=97.6,Tall=146.;
        const FQuat Flat=FQuat::Identity;
        Brilliant(Id,Eye);
        // Two beads and a channel between them. Both ends of the section lie in the glass.
        static constexpr FLobe Clasp[]={{63.8,-7.6,-1.75,.3},{68.6,-9.2,-1.3,.6},{72.8,-7.4,-.55,.95},{74.2,-3.6,.1,1.},{72.6,-2.2,1.,.45},
            {72.6,2.2,-1.,.4},{74.2,3.6,-.1,.9},{72.8,7.4,.55,1.},{68.6,9.2,1.3,1.},{63.8,7.6,1.75,.85}};
        Turnery(Id,Eye,Flat,72,0.,Clasp,false);
        // Each claw leaves a bead, bends over the lip and lies along one ridge of the stone.
        static constexpr double Grip[][2]={{71.,6.},{70.2,11.2},{66.4,14.2},{64.2,18.8},{61.7,24.3}};
        for(int J=0;J<8;++J)for(double S:{-1.,1.})
        {
            const V D=Compass(J*Eighth);
            V Line[5];
            for(int K=0;K<5;++K)Line[K]=Eye+D*Grip[K][0]+Lift(S*Grip[K][1]);
            Wire(Id,Line,D,2.3,1.4,Dowel(6),Bronze,Gold);
        }
        Turnery(Id,Eye,Flat,96,0.,Banded(85.6,5.,4.3),true);
        // The bail stands in the plane of X and Z, from one pin over the stone to the other. It is
        // the same band as the ring, and both of its ends are inside its eyes.
        TArray<FStop,TInlineAllocator<Spans+1>> Bail;
        for(int J=0;J<=Spans;++J)
        {
            const double A=J*Pi/Spans;
            Bail.Add({Eye+V(Wide*cos(A),0.,Tall*sin(A)),V(cos(A)/Wide,0.,sin(A)/Tall).GetSafeNormal(),V(0.,-1.,0.),1.});
        }
        Sweep(Id,Bail,Banded(0.,4.8,4.3),false,true,Bronze,Gold);
        for(double S:{-1.,1.})
        {
            // Across, from the setting through the level ring.
            const V Port(0.,S,0.),Fore(S,0.,0.);
            Spindle(Id,Eye+Port*72.,Eye+Port*100.,12,Contour({{2.6,0.,.5},{2.6,6.2,.7},{4.5,6.7,.9},{5.,7.6,1.},{4.6,8.5,.7},{2.4,8.9,.4}}));
            Spindle(Id,Eye+Port*90.6,Eye+Port*110.,12,Contour({{2.6,-.3,.4},{5.3,.5,.6},{5.8,1.7,1.},{5.3,2.9,.9},{3.5,3.7,.5},{3.5,5.1,.6},
                {4.7,5.9,1.},{4.9,8.1,1.},{3.6,9.7,.9},{0.,10.5,.8}}));
            // Along, from the level ring through an eye of the bail, and a nut to lock it. The eye
            // is a drum that is closed on both faces, and broad enough to take the end of the band.
            Spindle(Id,Eye+Fore*89.6,Eye+Fore*100.,12,Contour({{2.4,.6,.4},{4.6,1.3,.8},{5.1,2.2,1.},{4.6,3.1,.8},{2.4,3.8,.4}}));
            Spindle(Id,Eye+Fore*92.4,Eye+Fore*110.,16,Contour({{0.,0.,.4},{6.9,0.,.5},{8.3,1.3,.8},{8.3,10.1,1.},{6.9,11.4,.9},{4.2,11.4,.7},
                {3.4,13.,.6},{3.4,14.6,.6}}));
            Nut(Id,Eye+Fore*105.6,Fore,6.4,4.6,Bronze,Gold);
            // The marks stand on the flat of each face, a long one after every short one. There is
            // none under the clamp.
            for(int J=4;J<Spans;J+=4)
            {
                if(J==Spans/2)continue;
                const V Face=Bail[J].At+Port*4.3,Across=Bail[J].Out*(J%8?1.3:2.4);
                Ridge(Id,Face-Across,Face+Across,Port,.42,.5,Mixed(Bronze,Gold,.2),Mixed(Bronze,Gold,.7));
            }
        }
        // A clamp grips the crown of the bail, and the rod above it has a swivel and a bottle
        // screw. Its upper end is in the head of the frame.
        const double Reach=V::Distance(Eye,Hook)-10.;
        Spindle(Id,Eye,Hook,12,Contour({{0.,142.,.4},{5.6,142.,.45},{6.6,143.6,.7},{6.6,151.8,.9},{5.6,153.8,1.},{3.,155.,.9},{2.4,157.6,.6},
            {3.8,159.2,1.},{3.8,161.6,1.},{2.3,163.,.8},{1.9,166.4,.6},{4.2,168.6,.9},{4.8,171.8,1.},{4.2,175.,1.},{2.2,177.,.8},{1.7,179.4,.6},
            {1.7,214.,.7},{3.3,216.,.9},{3.6,221.,1.},{2.3,223.4,.7},{2.3,234.6,.7},{3.6,237.,1.},{3.3,242.,.9},{1.7,244.,.6},{1.7,Reach,.7}}));
    }
    // One leg of the frame, on the body of a Girder. All four sides hold a sunken strip of darker
    // metal between two bright lands, and the edges between them are taken off. Cuffs go round it
    // at the places in Joints, which count along it from Low, and each has a rivet in every side.
    // Both ends lie inside something else.
    void Rafter(int Id,V Low,V High,std::initializer_list<double> Joints)
    {
        if(!Ornate)return;
        constexpr double Half=10.;
        static constexpr double Along[]={-.7,-.48,-.4,.4,.48,.7},Reach[]={1.,1.,.93,.93,1.,1.},Shade[]={1.,.9,.3,.38,.9,1.};
        const V Run=(High-Low).GetSafeNormal();
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,Run);
        const V Out=Pose.GetAxisX(),Side[]={Pose.GetAxisX(),Pose.GetAxisY(),-Pose.GetAxisX(),-Pose.GetAxisY()};
        FLobe Section[24];
        for(int J=0;J<4;++J)for(int K=0;K<6;++K)
        {
            const double A=J*Pi*.5;
            Section[6*J+K]={Reach[K]*cos(A)-Along[K]*sin(A),Reach[K]*sin(A)+Along[K]*cos(A),A,Shade[K]};
        }
        const FStop Path[]={{Low,Out,Out^Run,Half},{High,Out,Out^Run,Half}};
        Sweep(Id,Path,Section,false,true,Bronze,Gold);
        for(double Far:Joints)
        {
            // The cuff starts under the floor of the strips, and each rivet under the cuff.
            const V Middle=Low+Run*Far;
            Surround(Id,Middle,Pose,Half-.4,Half-.4,{Cuff,2.6,6.5,InGold},3.);
            for(const V& Look:Side)
                Spindle(Id,Middle+Look*(Half+.1),Middle+Look*(Half+2.),8,Contour({{1.7,0.,.5},{1.6,.9,.9},{1.,1.6,1.},{0.,1.9,1.}}));
        }
    }
    // A glass drop on a gold stalk, under a rail. Its cap closes over the root of the stone.
    void Chime(int Id,V Hook,double Cord,double R,double Long,const Paint& Low,const Paint& High)
    {
        if(!Ornate)return;
        const V Down(0.,0.,-1.);
        Spindle(Id,Hook,Hook+Down,12,Contour({{.9,-1.,.5},{.9,Cord,.7},{.55*R,Cord+.5,.6},{1.12*R,Cord+2.,1.},{1.1*R,Cord+3.6,1.},
            {.8*R,Cord+4.4,.7},{.5*R,Cord+4.5,.4}}));
        Spear(Id,Hook+Down*(Cord+2.6),Down,R,Long,Low,High);
    }
    // The head of the frame, where its four legs meet: a turned drum of two rolls, a neck, and a
    // cup that flares out to hold the crown stone. Six claws close on the stone, and a ferrule
    // caps its tip for the staff of the pennant.
    void Diadem(int Id,V Apex)
    {
        if(!Ornate)return;
        Turnery(Id,Apex,FQuat::Identity,48,0.,Contour({{0.,-15.5,.3},{16.,-15.5,.35},{24.5,-13.2,.6},{27.4,-8.4,.9},{26.,-3.6,.8},{22.8,-1.9,.4},
            {22.8,1.9,.45},{26.,3.6,.9},{27.4,8.4,1.},{24.5,13.2,1.},{19.,15.4,.9},{13.6,16.4,.7},{11.,18.8,.55},{10.4,23.,.6},{12.6,26.4,.8},
            {17.2,29.2,.95},{19.6,33.4,1.},{18.4,35.2,1.},{15.4,34.6,.8},{10.2,30.8,.4}}),false);
        Spear(Id,Apex+Lift(28.),V::UpVector,15.5,64.,Aqua(.4),AquaPale);
        static constexpr double Hold[][2]={{17.6,33.2},{17.2,39.},{15.6,44.5},{14.2,49.}};
        for(int J=0;J<6;++J)
        {
            const V D=Compass(J*Pi/3.);
            V Line[4];
            for(int K=0;K<4;++K)Line[K]=Apex+D*Hold[K][0]+Lift(Hold[K][1]);
            Wire(Id,Line,D,1.9,1.1,Dowel(5),Bronze,Gold);
        }
        Turnery(Id,Apex,FQuat::Identity,12,0.,Contour({{4.4,81.,.5},{4.8,83.,1.},{3.4,87.6,.9},{2.4,91.,.7},{2.4,93.2,.8},{0.,93.2,.8}}),false);
    }

    // The signal cabin stands on four legs over the salt with a lookout on its
    // roof. A wide switchback outside serves both floors.
    void SignalTower()
    {
        constexpr double LX[]={-1055.,-725.},LY[]={1235.,1585.};
        for(int I:{0,1})for(int J:{0,1})
            Leg[I*2+J]=Wall(V(LX[I]-45.,LY[J]-45.,Below),V(LX[I]+45.,LY[J]+45.,336));
        Cabin=Slab(V(-1098,1192,0),V(-680,1628,0),DeckZ,Board,{Leg[0],Leg[1],Leg[2],Leg[3]});
        // Walls in the order -Y, +Y, +X with the door, and -X.
        CabinWall[0]=Wall(V(-1100,1190,336),V(-682,1226,696),{Leg[0],Leg[2],Cabin});
        CabinWall[1]=Wall(V(-1100,1594,336),V(-682,1630,458),{Leg[1],Leg[3],Cabin});
        Mass(CabinWall[1],V(-1100,1594,458),V(-990,1630,612),Ivory);
        Mass(CabinWall[1],V(-810,1594,458),V(-682,1630,612),Ivory);
        Mass(CabinWall[1],V(-1100,1594,612),V(-682,1630,696),Ivory);
        CabinWall[2]=Wall(V(-716,1400,DeckZ),V(-680,1594,696),{Cabin});
        Mass(CabinWall[2],V(-716,1226,612),V(-680,1400,696),Ivory);
        CabinWall[3]=Wall(V(-1100,1226,336),V(-1064,1594,458),{Leg[0],Leg[1],Cabin});
        Mass(CabinWall[3],V(-1100,1226,458),V(-1064,1320,612),Ivory);
        Mass(CabinWall[3],V(-1100,1500,458),V(-1064,1594,612),Ivory);
        Mass(CabinWall[3],V(-1100,1226,612),V(-1064,1594,696),Ivory);
        Lookout[0]=Slab(V(-1116,1174,0),V(-680,1410,0),CrownZ,Weathered,{CabinWall[0],CabinWall[2],CabinWall[3]});
        Lookout[1]=Slab(V(-1116,1410,0),V(-680,1646,0),CrownZ,Weathered,{CabinWall[1],CabinWall[2],CabinWall[3]});

        // Parapets leave the stair head and the end of the sky bridge open.
        const int Yardward=Kit.Panel(Part::Masonry);
        Breast(Yardward,V(-1088,1174,CrownZ),V(-1010,1202,816));
        Breast(Yardward,V(-790,1174,CrownZ),V(-708,1202,816));
        Breast(Yardward,V(-708,1174,CrownZ),V(-680,1400,816));
        Kit.RestOn(Yardward,Lookout[0]);
        const int Seaward=Kit.Panel(Part::Masonry);
        Breast(Seaward,V(-1088,1618,CrownZ),V(-700,1646,816));
        Kit.RestOn(Seaward,Lookout[1]);
        const int Leeward=Kit.Panel(Part::Masonry);
        Breast(Leeward,V(-1116,1174,CrownZ),V(-1088,1646,816));
        Rest(Leeward,{Lookout[0],Lookout[1]});
        int Post[2]={};
        for(int K:{0,1})
        {
            Post[K]=Kit.Panel(Part::Masonry);
            for(double X:{-1098.,-698.})Upright(Post[K],V(X,K?1632.:1188.,0),18,CrownZ,900,Eighth,Carved);
            Kit.RestOn(Post[K],Lookout[K]);
        }
        const V Apex(-898,1410,1420);
        const int Frame=Kit.Panel(Part::Timber,220);
        // The same bodies as four Girders, in the same order. A Rafter draws each of them below.
        for(double X:{-1098.,-698.})for(double Y:{1188.,1632.})Body(Frame,V(X,Y,888),Apex,10);
        Rest(Frame,{Post[0],Post[1]});
        const int Lens=Kit.Panel(Part::Glass,150);
        Kit.Block(Lens,V(-898,1410,1120),V(44,44,62));
        Kit.RestOn(Lens,Frame);

        const V Start(-680,1730,0),Turn(-104,1510,DeckZ);
        const int Climb=Flight(Start,0.,220,{});
        Undercroft(Climb,Start,0.,106,Below,2);
        const int Hand=Kit.Panel(Part::Masonry);
        Balustrade(Hand,V(-680,1851,0),0.,11);
        Mass(Hand,V(-700,1832,Below),V(-660,1872,124),Carved);
        Kit.RestOn(Hand,Climb);
        const int Piles=Kit.Panel(Part::Timber,240);
        for(double X:{-74.,106.})for(double Y:{1430.,1806.})Stake(Piles,V(X,Y,0),18,Below,336,3.4,Beam);
        Turning=Slab(V(-104,1400,0),V(136,1840,0),DeckZ,Board,{Piles});
        const int Guard=Kit.Panel(Part::Masonry,180);
        Breast(Guard,V(114,1400,DeckZ),V(136,1818,456));
        Breast(Guard,V(-104,1818,DeckZ),V(136,1840,456));
        Merlon(Guard,V(124,1828,0),26,DeckZ,504);
        Kit.RestOn(Guard,Turning);
        const int Upper=Flight(Turn,Pi,220,{Turning});
        const int Banister=Kit.Panel(Part::Masonry);
        Balustrade(Banister,V(-104,1389,DeckZ),Pi,11);
        Mass(Banister,V(-124,1370,DeckZ),V(-84,1400,484),Carved);
        Kit.RestOn(Banister,Upper);
        if(!Ornate)return;

        const FBay Yard(V(0,1190,0),-Pi*.5),Outer1(V(0,1630,0),Pi*.5),Dock(V(-680,0,0),0.),Lee(V(-1100,0,0),Pi);
        for(int I:{0,1})for(int J:{0,1})
        {
            const int Id=Leg[I*2+J];
            const V Base(LX[I],LY[J],0);
            Kit.Box(Id,Base+Lift(3),V(52,52,43),Slate);
            Surround(Id,Base+Lift(48.8),FQuat::Identity,45.,45.,{Bead,4.,3.,InGold});
            Surround(Id,Base+Lift(318),FQuat::Identity,45.,45.,{Capital,8.,14.,InIvory});
            Surround(Id,Base+Lift(301),FQuat::Identity,45.,45.,{Bead,4.,3.4,InGold});
            for(double A:{I?0.:Pi,J?Pi*.5:-Pi*.5})
                Facets(Id,FBay(Base+Compass(A)*45.,A),V(0,-29,74),V(0,29,280),2,4,15,301+I*2+J);
            // Knee braces under the floor, well over any head.
            Baulk(Id,Base+V(I?-40.:40.,0,236),Base+V(I?-118.:118.,0,340),V::RightVector,6.6,6.6,2.2,Beam,1);
            Baulk(Id,Base+V(0,J?-40.:40.,236),Base+V(0,J?-118.:118.,340),V::ForwardVector,6.6,6.6,2.2,Beam,1);
        }
        Joists(Cabin,-1096,-684,336,{1330.,1410.,1490.});
        Boards(Cabin,V(-1062,1230,0),V(-682,1592,0),DeckZ,8,true,311);
        Belt(CabinWall[0],Yard,-1100,-682,DeckZ);
        Belt(CabinWall[1],Outer1,682,1100,DeckZ);
        Belt(CabinWall[3],Lee,-1190,-1630,DeckZ);
        Belt(CabinWall[0],Yard,-1100,-682,696);
        Belt(CabinWall[1],Outer1,682,1100,696);
        Belt(CabinWall[2],Dock,1190,1400,696);
        Belt(CabinWall[3],Lee,-1190,-1630,696);
        for(double X:{-1058.,-822.})Facets(CabinWall[0],Yard,V(0,X,392),V(0,X+100.,644),2,4,24,int(X)+2000);
        Rose(CabinWall[0],Yard,V(1,-890,526),62,Gold,Bronze);
        Casing(CabinWall[1],Outer1,810,990,458,612);
        Casing(CabinWall[3],Lee,-1500,-1320,458,612);
        for(double X:{744.,1046.})Banner(CabinWall[1],Outer1,X,650,25,210);
        for(double Y:{-1252.,-1562.})Banner(CabinWall[3],Lee,Y,650,25,210);
        Jewel(CabinWall[1],Outer1,V(1,900,410),70,28,13,1.,Gem(.25),GemPale);
        Jewel(CabinWall[3],Lee,V(1,-1410,410),70,28,13,1.,Gem(.25),GemPale);
        Portal(CabinWall[0],CabinWall[2],CabinWall[2],Dock,1313,87,DeckZ,612);
        Sconce(CabinWall[2],Dock,1436,574);
        Quoins(CabinWall[0],V(-1100,1190,0),-1,-1,362,664,6);
        Quoins(CabinWall[0],V(-682,1190,0),1,-1,362,664,6);
        Quoins(CabinWall[1],V(-1100,1630,0),-1,1,362,664,6);
        Quoins(CabinWall[1],V(-682,1630,0),1,1,362,664,6);
        Wainscot(CabinWall[0],FBay(V(0,1226,0),Pi*.5),698,1064,DeckZ);
        Wainscot(CabinWall[1],FBay(V(0,1594,0),-Pi*.5),-1064,-716,DeckZ);
        Wainscot(CabinWall[2],FBay(V(-716,0,0),Pi),-1594,-1416,DeckZ);
        Wainscot(CabinWall[3],FBay(V(-1064,0,0),0.),1226,1594,DeckZ);
        Lamp(Lookout[0],V(-900,1322,696),6,14);

        for(int K:{0,1})
        {
            const double Y0=K?1410.:1174.,Y1=K?1646.:1410.;
            Lip(Lookout[K],FBay(V(-1116,0,0),Pi),-Y0,-Y1,CrownZ);
            Lip(Lookout[K],Dock,Y0,Y1,CrownZ);
            Lip(Lookout[K],FBay(V(0,K?1646.:1174.,0),Way(K)*Pi*.5),Way(K)*680.,Way(K)*1116.,CrownZ);
            Diamonds(Lookout[K],V(-1080,Y0+(K?6.:32.),0),V(-712,Y1-(K?32.:6.),0),CrownZ,5,3);
            for(double X:{-1098.,-698.})
            {
                const V Base(X,K?1632.:1188.,0);
                Surround(Post[K],Base+Lift(734),Spin(Eighth),18.,18.,{Plinth,4.,14.,InSlate});
                Surround(Post[K],Base+Lift(898),Spin(Eighth),18.,18.,{Cushion,5.,7.,InGold},4.,true);
                // A gold line over the foot, and an ivory roll over another one under the head.
                Surround(Post[K],Base+Lift(752.6),Spin(Eighth),18.,18.,{Bead,2.4,2.6,InGold});
                Surround(Post[K],Base+Lift(866.4),Spin(Eighth),18.,18.,{Bead,2.4,2.6,InGold});
                Surround(Post[K],Base+Lift(880.),Spin(Eighth),18.,18.,{Nosing,4.,6.,InIvory});
                for(int J=0;J<4;++J)
                {
                    const double A=Eighth+J*Pi*.5;
                    Jewel(Post[K],FBay(Base+Compass(A)*18.,A),V(.6,0,812),11,21,5,.6,Aqua(.2),AquaPale);
                }
                // Lens glass grows out of the head on the side away from the leg of the frame,
                // and goes with the post. The leg has a shoe just over them.
                const V Away=V(X+898.,Base.Y-1410.,0.).GetSafeNormal();
                Spear(Post[K],Base+Away*7.+Lift(901),Away*.42+Lift(1.),8.5,42,Aqua(.2),AquaPale);
                for(double S:{-1.,1.})
                {
                    const V Aside=Spin(S*1.25).RotateVector(Away);
                    Spear(Post[K],Base+Aside*10.5+Lift(901),Aside*.6+Lift(1.),5.6,27,Aqua(.3),AquaPale);
                }
                const V Shoe=Base+Lift(888);
                const double Long=V::Distance(Shoe,Apex);
                Rafter(Frame,Shoe,Apex,{36.,.36*Long,.7*Long,Long-60.});
            }
        }
        // The stones of the parapet keep their places and their size. Each is step cut now, in a
        // gold mount. Smaller ones of lens glass look in at whoever stands on the lookout.
        const FBay South(V(0,1174,0),-Pi*.5),Within0(V(0,1202,0),Pi*.5),Within1(V(0,1618,0),-Pi*.5),Within2(V(-708,0,0),Pi),Within3(V(-1088,0,0),0.);
        for(double Y:{-1310.,-1510.})Jewel(Leeward,FBay(V(-1116,0,0),Pi),V(1,Y,768),54,28,11,1.,Gem(.3),GemPale);
        for(double X:{790.,990.})Jewel(Seaward,FBay(V(0,1646,0),Pi*.5),V(1,X,768),54,28,11,1.,Gem(.3),GemPale);
        Jewel(Yardward,Dock,V(1,1300,768),54,28,11,1.,Gem(.3),GemPale);
        for(double X:{-1049.,-749.})
        {
            Jewel(Yardward,South,V(1,X,768),26,22,9,.8,Gem(.3),GemPale);
            Jewel(Yardward,Within0,V(1,-X,768),24,20,7,.8,Aqua(.25),AquaPale);
        }
        for(double Y:{1292.,1410.,1528.})Jewel(Leeward,Within3,V(1,Y,768),30,20,7,.8,Aqua(.25),AquaPale);
        for(double X:{-991.,-894.,-797.})Jewel(Seaward,Within1,V(1,X,768),30,20,7,.8,Aqua(.25),AquaPale);
        Jewel(Yardward,Within2,V(1,-1301,768),30,20,7,.8,Aqua(.25),AquaPale);
        // A dark skirting runs along the foot of every inner face.
        const FMould Skirting{Plinth,3.,6.,InSlate};
        Gild(Leeward,Within3,1204,1616,CrownZ+6.,Skirting);
        Gild(Seaward,Within1,-1086,-712,CrownZ+6.,Skirting);
        Gild(Yardward,Within2,-1400,-1204,CrownZ+6.,Skirting);
        Gild(Yardward,Within0,1010,1086,CrownZ+6.,Skirting);
        Gild(Yardward,Within0,708,790,CrownZ+6.,Skirting);
        // Round gold rails square the frame at two heights. Glass drops hang from the lower ones,
        // well clear of the rings of the lens.
        for(double T:{.36,.7})
        {
            const double X=200.*(1.-T),Y=222.*(1.-T),Z=FMath::Lerp(888.,1420.,T);
            for(double S:{-1.,1.})
            {
                Stay(Frame,V(-898-X,1410+S*Y,Z),V(-898+X,1410+S*Y,Z));
                Stay(Frame,V(-898+S*X,1410-Y,Z),V(-898+S*X,1410+Y,Z));
                if(T<.5)for(int E:{0,1})
                {
                    const double Luck=Grain(E,S>0.?1:0,411),Fate=Grain(E,S>0.?3:2,412);
                    Chime(Frame,V(-898+Way(E)*X/3.,1410+S*Y,Z),9.+6.*Luck,4.6,20.+9.*Fate,Aqua(.25+.2*Luck),AquaPale);
                    Chime(Frame,V(-898+S*X,1410+Way(E)*Y/3.,Z),9.+6.*Fate,4.6,20.+9.*Luck,Aqua(.25+.2*Fate),AquaPale);
                }
            }
        }
        Diadem(Frame,Apex);
        Pennant(Frame,Apex+Lift(112),190,17,Silk);
        const V Heart2(-898,1410,1120);
        Beacon(Lens,Heart2,Apex);
        Kit.Kindle(Lens,Kit.At(Heart2-Lift(90)),26,0x55fff0);

        Boards(Turning,V(-100,1404,0),V(112,1816,0),DeckZ,10,false,312);
        Lip(Turning,FBay(V(136,0,0),0.),1400,1840,DeckZ);
        Lip(Turning,FBay(V(0,1840,0),Pi*.5),-136,104,DeckZ);
        Lip(Turning,FBay(V(-104,0,0),Pi),-1840,-1400,DeckZ);
        for(double Y:{1500.,1650.})Stud(Guard,FBay(V(136,0,0),0.),V(1,Y,406),48,28,10,4,0.,Gem(.3),GemPale);
        Crystal(Hand,V(-680,1851,124),V::UpVector,17,58,Gem(.35),GemPale);
        Surround(Banister,V(-104,1385,486),FQuat::Identity,20.,15.,{Cushion,4.,4.,InGold},3.,true);
        Crystal(Banister,V(-104,1385,488),V::UpVector,15,52,Gem(.35),GemPale);
        PileDress(Piles,18,-74,106,1430,1806);
    }
    // What a pile under a deck wears: a stone shoe as wide as Shoe, rope in three places, and a
    // knee brace up to the beam on the side of the other pile, which lies In from it.
    void PileTrim(int Id,V Base,double Half,double Shoe,double In)
    {
        Eased(Id,FBay(Base,Eighth),V(-Shoe,-Shoe,-26),V(Shoe,Shoe,34),Slate,3.);
        for(double Z:{38.,176.,292.})Wound(Id,Base+Lift(Z),Half,2,2.3,3.2,Z<200.);
        Baulk(Id,Base+V(0,In*14.,238),Base+V(0,In*84.,318),V::ForwardVector,5.8,5.8,2.,Beam);
    }
    // The beam that a pair of piles carries. Its ends stand out past both of them.
    void PileBeam(int Id,double X,double Y0,double Y1)
    {
        Baulk(Id,V(X,Y0,320.5),V(X,Y1,320.5),V::ForwardVector,9,14.5,2.4,Plank,2);
    }
    // All of that on a square of four mooring piles.
    void PileDress(int Id,double Half,double X0,double X1,double Y0,double Y1)
    {
        if(!Ornate)return;
        for(double X:{X0,X1})
        {
            PileBeam(Id,X,Y0-26.,Y1+26.);
            for(double Y:{Y0,Y1})PileTrim(Id,V(X,Y,0),Half,22,Y<(Y0+Y1)*.5?1.:-1.);
        }
    }

    // Timber quays on piles. One railed link runs out to a square dock, and a
    // second carries on to the north bastion.
    void Docks()
    {
        constexpr double BX[]={-640.,-272.,104.};
        int Bent[3]={};
        for(int J=0;J<3;++J)
        {
            Bent[J]=Kit.Panel(Part::Timber,240);
            for(double Y:{1094.,1366.})Stake(Bent[J],V(BX[J],Y,0),19,Below,336,3.4,Beam);
        }
        Quay[0]=Slab(V(-680,1060,0),V(-272,1400,0),DeckZ,Board,{Bent[0],Bent[1]});
        Quay[1]=Slab(V(-272,1060,0),V(136,1400,0),DeckZ,Board,{Bent[1],Bent[2]});
        const int RailA=Kit.Panel(Part::Masonry,180);
        Breast(RailA,V(-658,1060,DeckZ),V(-270,1082,456));
        Breast(RailA,V(-680,1060,DeckZ),V(-658,1190,456));
        Kit.RestOn(RailA,Quay[0]);
        const int RailB=Kit.Panel(Part::Masonry,180);
        Breast(RailB,V(-30,1060,DeckZ),V(136,1082,456));
        for(double Y:{1102.,1358.})Stake(RailB,V(118,Y,0),15,DeckZ,446,2.6,Slate);
        Kit.RestOn(RailB,Quay[1]);
        // A crane swings salt over the yard, high enough to walk under.
        const int Crane=Kit.Panel(Part::Timber,200);
        Stake(Crane,V(-470,1071,0),13,DeckZ,650,2.8,Beam);
        Strut(Crane,V(-470,1100,612),V(-470,792,704),8,Beam);
        Mass(Crane,V(-504,776,430),V(-436,844,506),Salt);
        Kit.RestOn(Crane,Quay[0]);

        const int Stilts=Kit.Panel(Part::Timber,240);
        for(double X:{432.,628.})for(double Y:{1032.,1428.})Stake(Stilts,V(X,Y,0),20,Below,336,3.4,Beam);
        Patio=Slab(V(400,1000,0),V(660,1460,0),DeckZ,Board,{Stilts});
        const int LinkA=Slab(V(136,1120,0),V(400,1340,0),DeckZ,Board,{Bent[2],Stilts});
        const int LinkB=Slab(V(660,1120,0),V(908,1340,0),DeckZ,Board,{Stilts,StarWall[1][1]});
        int Railing[2]={};
        for(int J:{0,1})
        {
            Railing[J]=Kit.Panel(Part::Timber);
            for(double Y:{1120.,1322.})Breast(Railing[J],V(J?660.:138.,Y,DeckZ),V(J?908.:400.,Y+18.,446),Plank);
            Kit.RestOn(Railing[J],J?LinkB:LinkA);
        }
        // The gap in the yard side of the square dock is the head of the block route.
        int Fender[2]={};
        for(int K:{0,1})
        {
            Fender[K]=Kit.Panel(Part::Masonry,180);
            const double Y0=K?1340.:1022.,Y1=K?1438.:1120.;
            Breast(Fender[K],V(400,Y0,DeckZ),V(422,Y1,456));
            Breast(Fender[K],V(638,Y0,DeckZ),V(660,Y1,456));
            if(K)Breast(Fender[K],V(400,1438,DeckZ),V(660,1460,456));
            else
            {
                Breast(Fender[K],V(400,1000,DeckZ),V(470,1022,456));
                Breast(Fender[K],V(590,1000,DeckZ),V(660,1022,456));
            }
            Kit.RestOn(Fender[K],Patio);
        }
        // Four quarried blocks climb from the yard to that gap.
        constexpr double Rise[]={40.,120.,200.,280.};
        int Quarry[4]={};
        for(int J=0;J<4;++J)
        {
            Quarry[J]=Kit.Panel(Part::Masonry,200);
            Mass(Quarry[J],V(470,505+J*110,Below),V(590,615+J*110,Rise[J]),Salt);
        }
        if(!Ornate)return;

        for(int J:{0,1})
        {
            Boards(Quay[J],V(J?-270.:-656.,1084,0),V(J?134.:-274.,1398,0),DeckZ,9,true,321+J);
            Lip(Quay[J],FBay(V(0,1060,0),-Pi*.5),J?-272.:-680.,J?136.:-272.,DeckZ);
            Lip(Quay[J],FBay(V(0,1400,0),Pi*.5),J?-136.:272.,J?272.:680.,DeckZ);
            Joists(Quay[J],J?-270.:-678.,J?134.:-274.,336,{1164.,1230.,1296.});
            Lamp(Quay[J],V(J?-68.:-476.,1230,336),6,14);
            const int Id=J?LinkB:LinkA;
            const double X0=J?660.:136.,X1=J?908.:400.;
            Boards(Id,V(X0+4.,1140,0),V(X1-4.,1320,0),DeckZ,6,true,323+J);
            Joists(Id,X0+2.,X1-2.,336,{1160.,1230.,1300.});
            for(double S:{-1.,1.})
            {
                const FBay Side(V(0,S<0.?1120.:1340.,0),S*Pi*.5);
                Lip(Id,Side,-S*X0,-S*X1,DeckZ);
                // Heavy chain from bank to bank, one flat link and one on edge. It hangs in a curve,
                // and the links are longer where it is steep, so that each has hold of the next.
                // The first and the last go into the banks.
                constexpr int Rings=9;
                constexpr double Gauge=3.;
                auto Hang=[&](int L)
                {
                    const double T=(L+.5)/Rings;
                    return V(FMath::Lerp(X0,X1,T),(S<0.?1120.:1340.)+S*13.,344.-168.*T*(1.-T));
                };
                for(int L=0;L<Rings;++L)
                {
                    const V Span=Hang(L+1)-Hang(L-1),Run=Span.GetSafeNormal();
                    Link(Id,Hang(L),Run,L%2?V::RightVector^Run:V::RightVector,.25*Span.Size()+2.*Gauge,9.4,Gauge,
                        L%3?Slate:Bronze,L%3?Mixed(Slate,Dusk,.35):Mixed(Bronze,Gold,.3));
                }
            }
            for(int L=0;L<3;++L)Stud(Railing[J],FBay(V(0,1120,0),-Pi*.5),V(1,FMath::Lerp(X0,X1,(L+.5)/3.),402),30,26,9,4,0.,Aqua(.3),AquaPale);
        }
        for(int J=0;J<3;++J)PileBent(Bent[J],BX[J]);
        PileDress(Stilts,20,432,628,1032,1428);
        const FBay YardSide(V(0,1060,0),-Pi*.5);
        for(double X:{-584.,-356.})Stud(RailA,YardSide,V(1,X,406),52,28,10,4,0.,Gem(.3),GemPale);
        Stud(RailB,YardSide,V(1,52,406),50,28,10,4,0.,Gem(.3),GemPale);
        for(double Y:{1102.,1358.})
        {
            Surround(RailB,V(118,Y,440),Spin(Eighth),15.,15.,{Cushion,5.,8.,InGold},3.,true);
            // Made fast where people come by from the quay.
            Moored(RailB,V(118,Y,391),15,(Y<1230.?3.:5.)*Eighth);
        }
        Boards(Patio,V(424,1024,0),V(636,1436,0),DeckZ,11,false,325);
        Inlay(Patio,V(530,1230,DeckZ+1.2),78,Gold,Dusk);
        const FBay PatioSide[]={FBay(V(660,0,0),0.),FBay(V(0,1460,0),Pi*.5),FBay(V(400,0,0),Pi),FBay(V(0,1000,0),-Pi*.5)};
        Lip(Patio,PatioSide[0],1000,1460,DeckZ);
        Lip(Patio,PatioSide[1],-660,-400,DeckZ);
        Lip(Patio,PatioSide[2],-1460,-1000,DeckZ);
        Lip(Patio,PatioSide[3],400,660,DeckZ);
        Stud(Fender[1],PatioSide[1],V(1,-530,406),66,28,10,4,0.,Gem(.3),GemPale);
        for(double X:{435.,625.})Stud(Fender[0],PatioSide[3],V(1,X,406),24,26,9,4,0.,Gem(.3),GemPale);

        // Stay, sling and lantern of the crane. All four legs of the sling end under the ropes
        // that go round the salt, where those bend over its edges.
        Hawser(Crane,V(-470,1071,646),V(-470,838,694),2.4);
        Surround(Crane,V(-470,1071,652),Spin(Eighth),13.,13.,{Cushion,5.,6.,InGold},3.,true);
        Hawser(Crane,V(-470,810,566),V(-470,810,700),2.2);
        for(double S:{-1.,1.})
        {
            for(double E:{-1.,1.})Hawser(Crane,V(-470+S*18,810+E*32,505),V(-470,810,568),2.);
            Lash(Crane,V(-470+S*18,810,468),FQuat::Identity,5.,36.,40.,true);
        }
        Crystal(Crane,V(-470,810,504),V(.1,0,1),9,34,Gem(.4),GemPale);
        Lamp(Crane,V(-470,900,668),6,13);
        for(int J=0;J<4;++J)
        {
            const V Low(470,505.+J*110.,0),High(590,615.+J*110.,Rise[J]);
            Kit.Box(Quarry[J],V(530,(Low.Y+High.Y)*.5,Rise[J]-3.),V(62,57,4),Crust);
            Drift(Quarry[J],V(530,(Low.Y+High.Y)*.5,Rise[J]+1.4),44,331+J);
            for(double S:{-1.,1.})
                if(J)Stud(Quarry[J],FBay(V(S>0.?590.:470.,(Low.Y+High.Y)*.5,0),S>0.?0.:Pi),V(1,0,Rise[J]*.5),24,30,8,4,0.,Gem(.4),GemPale);
        }
        Sprouts(Quarry[3],V(598,934,-6),11,48,4,335);
    }
    // The same dressing for one pair of piles under a quay.
    void PileBent(int Id,double X)
    {
        PileBeam(Id,X,1066,1394);
        for(double Y:{1094.,1366.})PileTrim(Id,V(X,Y,0),19,23,Y<1230.?1.:-1.);
    }

    // From the crown of the keep straight across to the signal lookout.
    void SkyBridge()
    {
        const V Foot(-900,845,0);
        const int Pier=Kit.Panel(Part::Masonry,420);
        Pillar(Pier,Foot,50,Below,696,Ivory);
        for(int J:{0,1})
        {
            const double Y0=J?845.:516.,Y1=J?1174.:845.;
            const int Span=Slab(V(-1010,Y0,0),V(-790,Y1,0),CrownZ,Weathered,{Pier,J?CabinWall[0]:UpSide[1]});
            const int Rail=Kit.Panel(Part::Masonry,180);
            for(double X:{-1010.,-810.})Breast(Rail,V(X,Y0,CrownZ),V(X+20.,Y1,816));
            Kit.RestOn(Rail,Span);
            if(!Ornate)continue;
            Diamonds(Span,V(-988,Y0+4.,0),V(-812,Y1-4.,0),CrownZ,2,4);
            Joists(Span,-1006,-794,696,{Y0+70.,Y0+165.,Y0+260.});
            for(int K:{0,1})
            {
                const FBay Side(V(K?-790.:-1010.,0,0),K?0.:Pi);
                Lip(Span,Side,Way(K)*Y0,Way(K)*Y1,CrownZ);
                for(double Y:{Y0+90.,Y0+240.})Stud(Rail,Side,V(1,Way(K)*Y,768),46,28,10,4,0.,Gem(.3),GemPale);
                // Two pairs of raking struts share the load on the pier.
                const double E=J?1.:-1.;
                Bar(Pier,Foot+V(Way(K)*44.,E*44.,520),Foot+V(Way(K)*82.,E*176.,694),9,Carved,6);
                // A corbel on the wall at each end closes the joint from below.
                Kit.Box(J?CabinWall[0]:UpSide[1],V(-900.+Way(K)*66.,J?1178.:512.,675),V(14,26,21),Carved);
            }
            Lamp(Span,V(-900,(Y0+Y1)*.5,696),6,14,true);
        }
        Dressing(Pier,Foot,50,0,696);
        if(!Ornate)return;
        for(int J:{0,1})Surround(Pier,Foot+Lift(352),Spin(J*Eighth),50.,50.,{Nosing,6.,10.,InGold});
    }

    // Furniture for the rooms. Every piece stands clear of the walks, of the
    // chests and of the floor where a chest from above would come to rest.
    void Furnish()
    {
        const int Counter=Kit.Panel(Part::Timber,130);
        Mass(Counter,V(-1240,250,Below),V(-1130,430,88),Plank);
        const int Sacks=Kit.Panel(Part::Prop);
        Kit.Block(Sacks,V(-849,422,22),V(32,41,62));
        const int Table=Kit.Panel(Part::Timber,130);
        Kit.Block(Table,V(-1005,280,401),V(76,66,41));
        Kit.RestOn(Table,Survey[1]);
        const int Cabinet=Kit.Panel(Part::Timber,130);
        Mass(Cabinet,V(-1284,418,DeckZ),V(-1168,462,440),Beam);
        Kit.RestOn(Cabinet,Survey[3]);
        const int Bed=Kit.Panel(Part::Masonry,150);
        Mass(Bed,V(-1076,-466,CrownZ),V(-944,-398,756),Lilac);
        Kit.RestOn(Bed,Crown[0]);
        int Rack[2]={},Cover[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            Rack[K]=Kit.Panel(Part::Timber,110);
            Mass(Rack[K],V(1488,S*180,Below),V(1530,S*330,52),Plank);
            Cover[K]=Kit.Panel(Part::Masonry,180);
            SaltStack(Cover[K],V(1060,S*1450,0),46,DeckZ,424,478,351+K);
            Kit.RestOn(Cover[K],StarDeck[K][0]);
        }
        const int Crate=Kit.Panel(Part::Timber,110);
        Mass(Crate,V(1362,1034,Below),V(1436,1104,58),Plank);
        const int Bench=Kit.Panel(Part::Timber,110);
        Mass(Bench,V(1062,-1426,Below),V(1204,-1370,80),Plank);
        const int Desk=Kit.Panel(Part::Timber,110);
        Mass(Desk,V(-862,1534,DeckZ),V(-728,1592,436),Plank);
        Kit.RestOn(Desk,Cabin);
        const int Scope=Kit.Panel(Part::Prop);
        Kit.Block(Scope,V(-660,-1838,786),V(17,17,66));
        Kit.RestOn(Scope,Loft);
        if(!Ornate)return;

        const FQuat Level=FQuat::Identity;
        // Assay counter: drawers, scales, a ledger and the morning's samples.
        Kit.Box(Counter,V(-1185,340,91),V(60,95,4),Board);
        const FBay Till(V(-1130,0,0),0.);
        for(int J=0;J<3;++J)for(int L:{0,1})
        {
            const double Y=284.+J*56.,Z=24.+L*36.;
            Dress(Counter,Till,V(-1,Y-24.,Z-14.),V(3,Y+24.,Z+14.),Beam);
            Dress(Counter,Till,V(2,Y-6.,Z-2.),V(6,Y+6.,Z+2.),Gold);
        }
        Kit.Rod(Counter,V(-1180,298,95),V(-1180,298,138),2.4,Gold,6);
        Kit.Rod(Counter,V(-1180,270,136),V(-1180,326,136),1.6,Gold,5);
        for(double S:{-1.,1.})
        {
            Kit.Rod(Counter,V(-1180,298+S*27,136),V(-1180,298+S*27,110),.8,Bronze,4);
            Puck(Counter,V(-1180,298+S*27,109),Level,12,1.6,Bronze,Gold,10);
        }
        Cut(Counter,V(-1180,325,111),Level,4,0,9,9,0,Salt,Crust);
        Crystal(Counter,V(-1180,271,110),V(0,.2,1),4,17,Gem(.4),GemPale);
        Kit.Box(Counter,V(-1196,372,98),V(17,13,3),Silk,Spin(.3));
        Kit.Box(Counter,V(-1196,372,101.6),V(15.6,11.6,1),SilkPale,Spin(.3));
        for(int J=0;J<4;++J)Crystal(Counter,V(-1152.-J*13.,404.-9.*(J%2),94),V(.1*J,.2,1),5.+J%3,18.+J*5.,J%2?Aqua(.3):Gem(.3),J%2?AquaPale:GemPale);
        for(int J=0;J<5;++J)
        {
            const V At[]={V(-861,402,13),V(-835,444,13),V(-852,428,38),V(-841,400,60),V(-846,436,62)};
            Kit.Box(Sacks,At[J],V(20,26,12.5),J%2?SilkPale:Rope,Spin(.24*J-.5));
            Kit.Box(Sacks,At[J],V(20.8,3,13.2),J%2?Silk:Coral,Spin(.24*J-.5));
        }

        // Survey table. The island is inlaid in salt on an aqua sea.
        Kit.Box(Table,V(-1005,280,436),V(76,66,6),Board);
        Kit.Box(Table,V(-1005,280,428),V(70,60,3),Gold);
        for(int J:{0,1})Kit.Box(Table,V(-1005,280,394),V(26,26,34),J?Beam:Plank,Spin(J*Eighth));
        Kit.Box(Table,V(-1005,280,365),V(44,40,5),Beam);
        Flag(Table,-1069,-941,226,334,442.8,AquaDeep);
        Drift(Table,V(-1008,282,443.4),46,361);
        for(int J=0;J<5;++J)
        {
            const V Pin=V(-1008,282,443)+Compass(J*1.26+.4)*(14.+5.*J);
            Crystal(Table,Pin,V::UpVector,2.6,11.+J%2*5.,J%2?Coral:Gem(.4),J%2?Amber:GemPale);
        }
        Band(Table,V(-954,318,444),Level,7,11,1.2,Gold,14);
        Kit.Rod(Table,V(-1062,240,445),V(-1000,232,445),2.2,Rope,6);
        const FBay Doors(V(0,418,0),-Pi*.5);
        for(double X:{-1254.,-1198.})
        {
            Dress(Cabinet,Doors,V(-1,X-24.,DeckZ+10.),V(3,X+24.,432),Inset);
            Dress(Cabinet,Doors,V(2,X-5.,398),V(6,X+5.,402),Gold);
        }
        Kit.Box(Cabinet,V(-1226,440,442),V(61,25,3),Board);
        for(int J=0;J<3;++J)Kit.Rod(Cabinet,V(-1276,432.+J*9.,449.+J%2*5.),V(-1226,430.+J*10.,449.+J%2*5.),4,J?SilkPale:Rope,7);
        // This lamp stands in a turned cup instead of hanging, and so does the one on the desk.
        Lamp(Cabinet,V(-1192,440,478),0,11,false,true);
        Turnery(Cabinet,V(-1192,440,445),Level,12,0.,Contour({{7.6,0.,.3},{7.8,1.6,.95},{4.4,3.6,.85},{3.8,6.2,.6},{6.2,9.6,1.},{4.9,10.6,.8}}),false);

        // Crystals on the terrace, and one planted sill for the gardeners.
        Dress(Bed,FBay(V(0,0,0),0.),V(-1080,-470,748),V(-940,-394,758),Carved);
        Flag(Bed,-1068,-952,-458,-406,758.6,Crust);
        for(int J=0;J<7;++J)
            Crystal(Bed,V(-1058.+J*16.4,-432.+15.*(Grain(J,1,363)-.5),756),V(.4*(Grain(J,2,363)-.5),.4*(Grain(J,3,363)-.5),1),
                7.+3.*Grain(J,4,363),36.+44.*Grain(J,5,363),J%3?Gem(.3):Aqua(.3),J%3?GemPale:AquaPale);

        for(int K:{0,1})
        {
            const double S=Way(K);
            Kit.Box(Rack[K],V(1509,S*255,54),V(24,79,4),Board);
            for(double Y:{192.,318.})
            {
                // Survey rods in violet and salt bands, left where they are handy.
                const V Low(1500,S*Y,56),High(1526,S*Y,238);
                Kit.Rod(Rack[K],Low,High,2.6,SilkPale,6);
                for(int J=0;J<4;++J)Kit.Rod(Rack[K],FMath::Lerp(Low,High,.12+J*.22),FMath::Lerp(Low,High,.23+J*.22),3.2,Silk,6);
                Crystal(Rack[K],High,V(.1,0,1),4,17,Gold,Amber);
            }
            Kit.Box(Rack[K],V(1504,S*240,66),V(13,18,8),Bronze,Spin(.2));
            Puck(Rack[K],V(1506,S*282,62),Level,11,4,Gold,AquaLit,10);
        }
        for(double Z:{12.,46.})Kit.Box(Crate,V(1399,1069,Z),V(38.4,36.4,4),Bronze);
        Kit.Box(Crate,V(1399,1069,59),V(33,31,1.6),Salt);
        for(int J=0;J<4;++J)Crystal(Crate,V(1380.+J*13.,1066.+9.*(J%2),58),V(.3*(J-1.5),.2,1),6,22.+J*4.,Gem(.3),GemPale);
        Kit.Box(Bench,V(1133,-1398,82),V(74,31,4),Board);
        for(int J=0;J<3;++J)
        {
            Jar(Bench,V(1086.+J*24.,-1408,86),8.,20.+J*5.,Aqua(.2+.2*J),AquaPale,false);
        }
        Kit.Box(Bench,V(1176,-1394,92),V(15,12,6),Bronze);
        Kit.Rod(Bench,V(1150,-1388,88),V(1192,-1414,88),2,Beam,5);
        Kit.Box(Desk,V(-795,1563,438),V(70,32,4),Board);
        Kit.Box(Desk,V(-820,1556,444),V(16,12,2.6),SilkPale,Spin(-.24));
        const V Lantern(-762,1568,442);
        Turnery(Desk,Lantern,Level,12,0.,Contour({{8.4,0.,.3},{8.6,1.8,.95},{4.6,4.2,.85},{2.8,9.,.6},{3.2,15.,.7},{7.2,20.2,1.},{5.6,22.,.85}}),false);
        FGem Light;
        const int Sole=Light.Ring(Lantern+Lift(20),Level,6,6),Waist=Light.Ring(Lantern+Lift(37),Level,6,12),Tip=Light.Node(Lantern+Lift(50));
        for(int J=0;J<6;++J)
        {
            const int Q=(J+1)%6;
            Light.Quad(Sole+J,Sole+Q,Waist+Q,Waist+J,.3,.8);
            Light.Tri(Waist+J,Waist+Q,Tip,.8,.8,1.);
        }
        Polish(Desk,Light,1.1,[](double T,const V&){return Aqua(T);},0.,.2);
        Kit.Kindle(Desk,Kit.At(V(-762,1568,478)),12,0x55fff0);
        for(int J=0;J<3;++J)Kit.Rod(Desk,V(-852.+J*9.,1546,446),V(-846.+J*9.,1586,446),3.6,J%2?Rope:SilkPale,7);

        // A brass spotting glass on the loft, trained on the southern flats.
        const V Hub2(-660,-1838,830);
        for(int J=0;J<3;++J)Kit.Rod(Scope,Hub2,V(-660,-1838,722)+Compass(J*2.*Pi/3.+.5)*22.,2.2,Beam,5);
        Boss(Scope,Hub2,7,5,10);
        // One turning from the eyepiece to the hood, and the glass set back behind its lip.
        const V Barrel=Hub2+Lift(11);
        const FQuat Aim=FQuat::FindBetweenNormals(V::UpVector,V(-.45,-.85,.2).GetSafeNormal());
        Turnery(Scope,Barrel,Aim,12,0.,Contour({{0.,-28.,.6},{4.6,-27.2,.95},{4.2,-22.,.35},{6.,-17.,.7},{5.8,20.,.15}}),false);
        Turnery(Scope,Barrel,Aim,12,0.,Contour({{5.4,18.,.3},{8.,20.,.95},{7.4,26.,.75},{8.6,38.4,1.},{8.2,40.8,1.},{6.6,40.4,.4}}),false);
        Turnery(Scope,Barrel,Aim,12,0.,Contour({{7.,39.4,0.},{0.,40.6,1.}}),false,AquaDeep,AquaLit);
    }

    // One runner of a sled, sawn to its bend out of a single board. It is 10 cm broad and as high,
    // and Y is how far it lies from the middle. Both flanks are flat sheets, so the grain goes on
    // through the bend. Between them runs one worn edge, over the top, round the tip and back
    // along the ground.
    void Runner(int Id,const FBay& F,double Y)
    {
        if(!Ornate)return;
        constexpr int Bend=12,Round=7;
        constexpr double Half=5.,Nip=1.3,Flat=Half-Nip;
        const V From=F.At(V(66,Y,2)),Bow=F.At(V(117,Y,2)),Tip=F.At(V(100,Y,44)),Side=F.Turn.GetAxisY();
        // The middle line, from the stern to the tip. Out is the way to its upper side.
        TArray<FStop,TInlineAllocator<16>> Line;
        Line.Add({F.At(V(-84,Y,2)),V::UpVector,Side,1.});
        for(int J=0;J<=Bend;++J)
        {
            const double T=double(J)/Bend;
            Line.Add({Arc(From,Bow,Tip,T),((Bow-From)*(1.-T)+(Tip-Bow)*T).GetSafeNormal()^Side,Side,1.});
        }
        const V Up=Line.Last().Out,Ahead=Side^Up;
        for(double S:{-1.,1.})
        {
            TArray<FStop,TInlineAllocator<24>> Face;
            for(const FStop& Stop:Line)Face.Add({Stop.At+Side*(S*Half),Stop.Out,Side*S,1.});
            for(int J=1;J<=Round/2;++J)
                Face.Add({Tip+Side*(S*Half)+Ahead*(Flat*sin(J*Pi/Round)),Up,Side*S,cos(J*Pi/Round)});
            const FLobe Flank[]={{S*Flat,0.,Pi*.5,0.},{-S*Flat,0.,Pi*.5,0.}};
            Sweep(Id,Face,Flank,false,false,Beam,Beam);
        }
        // The saw cut at the stern, with its corners taken off by the same edge.
        const V Stern=Line[0].At,Back=-F.Turn.GetAxisX();
        const FStop Butt[]={{Stern-Side*Half,V::UpVector,Back,Flat/Half},{Stern-Side*Flat,V::UpVector,Back,1.},
            {Stern+Side*Flat,V::UpVector,Back,1.},{Stern+Side*Half,V::UpVector,Back,Flat/Half}};
        constexpr FLobe Sawn[]={{Half,0.,Pi*.5,0.},{-Half,0.,Pi*.5,0.}};
        Sweep(Id,Butt,Sawn,false,false,Beam,Beam);

        TArray<FStop,TInlineAllocator<40>> Edge;
        for(const FStop& Stop:Line)Edge.Add({Stop.At+Stop.Out*Half,Stop.Out,Side,1.});
        for(int J=1;J<Round;++J)
        {
            const V Out=Up*cos(J*Pi/Round)+Ahead*sin(J*Pi/Round);
            Edge.Add({Tip+Out*Half,Out,Side,1.});
        }
        for(int J=Line.Num()-1;J>=0;--J)Edge.Add({Line[J].At-Line[J].Out*Half,-Line[J].Out,Side,1.});
        constexpr FLobe Worn[]={{-Nip,-Half,-Pi*.5,0.},{0.,-Flat,0.,1.},{0.,Flat,0.,1.},{-Nip,Half,Pi*.5,0.}};
        Sweep(Id,Edge,Worn,false,false,Beam,Mixed(Beam,Board,.3));
    }
    // A loaded sled, parked where it gives some cover.
    void Sled(V Foot,double Yaw,int Seed)
    {
        const int Id=Kit.Panel(Part::Timber,150);
        const FBay F(Foot,Yaw);
        // One body for the sled, and one for the block of salt on it.
        Kit.Block(Id,F.At(V(0,0,6)),V(88,46,46),F.Turn);
        Kit.Block(Id,F.At(V(-4,0,80)),V(52,34,28),F.Turn);
        if(!Ornate)return;
        Eased(Id,F,V(-56,-34,52),V(48,34,108),Salt,2.2);
        for(double S:{-1.,1.})
        {
            Runner(Id,F,S*38.);
            for(double X:{-62.,0.,60.})Dress(Id,F,V(X-5,S*38-4,6),V(X+5,S*38+4,38),Plank);
        }
        // The bar that it is hauled by goes into the tips of both runners, with a rolled shoulder
        // at each joint.
        constexpr FLobe Hitch[]={{4.4,-34.4,0.,.35},{4.4,-32.2,.35,1.},{3.6,-30.8,0.,1.},{3.6,30.8,0.,1.},{4.4,32.2,-.35,1.},{4.4,34.4,0.,.35}};
        Turnery(Id,F.At(V(100,0,44)),FQuat::FindBetweenNormals(V::UpVector,F.Turn.GetAxisY()),12,0.,Hitch,false);
        for(int J=0;J<6;++J)Eased(Id,F,V(-88.+J*29.5,-46,38),V(-61.+J*29.5,46,52),Grain(J,1,Seed)>.7?Weathered:Board);
        for(double X:{-34.,22.})
        {
            Lash(Id,F.At(V(X,0,77)),F.Turn,3.,36.,33.,false);
            // The buckle is as deep as the rope, so its rim lies on the salt.
            const FBay Buckle(F.At(V(X,-36,80)),Yaw-Pi*.5);
            Cut(Id,Buckle.Base,Buckle.Turn*Outward(),4,-2.4,0.,6.,6.,Bronze,Gold);
            Stud(Id,Buckle,V(0,0,0),6,6,4,4,0.,Gold,Amber);
        }
        const V Load=F.At(V(-4,0,106));
        for(int J=0;J<5;++J)
        {
            const V D=Compass(J*1.257+Seed);
            Crystal(Id,Load+D*(8.+12.*Grain(J,2,Seed)),D*.34+Lift(1.),7.+4.*Grain(J,3,Seed),30.+30.*Grain(J,4,Seed),Gem(.2),GemPale);
        }
    }

    // Loose cover for the yard and the open flats before the gate.
    void YardProps()
    {
        const int StackA=Kit.Panel(Part::Masonry,180);
        SaltStack(StackA,V(-480,570,0),70,Below,62,122,371);
        const int StackB=Kit.Panel(Part::Masonry,150);
        SaltStack(StackB,V(-340,450,0),44,Below,46,84,372);
        Sled(V(60,650,0),Pi*.5,373);
        Sled(V(70,-590,0),-Pi*.42,374);
        const V Mirror(-470,-560,0);
        const int Pool=Kit.Panel(Part::Masonry,200);
        Star(Pool,Mirror,96,Below,32,Carved);
        Kit.Block(Pool,Mirror+Lift(62),V(14,14,32));
        int Low[2]={},Crag[2]={};
        for(int K:{0,1})
        {
            const double S=Way(K);
            Low[K]=Kit.Panel(Part::Masonry,200);
            Breast(Low[K],V(850,S*(K?380.:620.)-15.,Below),V(980,S*(K?380.:620.)+15.,108));
            Mass(Low[K],V(980,S*(K?380.:620.)-15.,Below),V(1052,S*(K?380.:620.)+15.,62),Weathered);
            Crag[K]=Kit.Panel(Part::Glass,200);
            Kit.Block(Crag[K],V(2060,S*540,48),V(38,38,88),Spin(Eighth));
            Kit.Block(Crag[K],V(2075,S*558,160),V(19,19,24),Spin(Eighth));
        }
        if(!Ornate)return;

        const FQuat Level=FQuat::Identity;
        for(int J:{0,1})Surround(Pool,Mirror+Lift(31),Spin(J*Eighth),96.,96.,{Cushion,3.,3.,InGold});
        for(int J:{0,1})Kit.Box(Pool,Mirror+Lift(33),V(93,93,3),Carved,Spin(J*Eighth));
        // The gold ring is half round, and the water goes in under it.
        Turned(Pool,Mirror,Level,36.8,36.8,88,3,AquaPale,AquaDeep,32);
        Turnery(Pool,Mirror+Lift(36),Level,32,89.,Contour({{4.4,-.4,.4},{3.6,2.,.95},{.2,3.2,1.},{-3.2,.4,.6}}),false);
        Crystal(Pool,Mirror+Lift(34),V::UpVector,17,72,Aqua(.3),AquaPale);
        for(int J=0;J<5;++J)
        {
            const V D=Compass(J*2.*Pi/5.+.3);
            Crystal(Pool,Mirror+D*17.+Lift(34),D*.5+Lift(1.),6,26.+J%2*8.,Gem(.4),GemPale);
        }
        Kit.Kindle(Pool,Kit.At(Mirror+Lift(70)),18,0x55fff0);
        for(int K:{0,1})
        {
            const double S=Way(K),Y=S*(K?380.:620.);
            for(double E:{-1.,1.})
            {
                const FBay F(V(0,Y+E*15.,0),E*Pi*.5);
                Footing(Low[K],F,-E*846.,-E*1056.,381+K);
                Stud(Low[K],F,V(1,-E*915,78),38,20,8,4,0.,Gem(.3),GemPale);
            }
            Kit.Box(Low[K],V(1018,Y,63),V(38,18,3),Dusk);
            Sprouts(Low[K],V(1052,Y,-6),14,50,4,383+K);
            const V Base(2060,S*540,0);
            Crystal(Crag[K],Base-Lift(26),V(.08,S*.1,1),50,224,Gem(.04),Gem(.86));
            Sprouts(Crag[K],Base-Lift(16),44,118,7,385+K);
        }
    }

    // Nine rooms and lookouts, each followed at once by its own walk in from
    // the flats. The four walks at the end prove the other ways round.
    void Sockets()
    {
        constexpr double D=DeckZ,C=CrownZ;
        // Assay hall, straight up the main approach.
        Kit.Chest(V(-980,392,0),-Pi*.5,INDEX_NONE,TEXT("Keep"));
        Kit.Walk({V(3100,0,0),V(1700,0,0),V(1200,0,0),V(420,0,0),V(80,235,0),V(-380,235,0),V(-640,0,0),V(-798,0,0),V(-900,20,0),V(-980,250,0)});
        // North guard room, in under the dock chain.
        Kit.Chest(V(1250,1372,0),-Pi*.5,INDEX_NONE,TEXT("North bastion"));
        Kit.Walk({V(790,2600,0),V(790,1500,0),V(790,800,0),V(1140,740,0),V(1140,970,0),V(1140,1090,0),V(1250,1230,0)});
        // South guard room, in under the bridge from the saltworks.
        Kit.Chest(V(1382,-1230,0),Pi,INDEX_NONE,TEXT("South bastion"));
        Kit.Walk({V(700,-2600,0),V(700,-1800,0),V(700,-1230,0),V(980,-1230,0),V(1240,-1230,0)});
        // Boiling hall, by the east door.
        Kit.Chest(V(250,-1800,0),Pi*.5,INDEX_NONE,TEXT("Saltworks"));
        Kit.Walk({V(760,-2500,0),V(700,-1600,0),V(600,-1485,0),V(462,-1485,0),V(340,-1485,0),V(250,-1658,0)});
        // Survey room, in at the north door and up the keep stair.
        Kit.Chest(V(-900,-392,D),Pi*.5,Survey[0],TEXT("Keep"));
        Kit.Walk({V(-1800,1500,0),V(-1375,800,0),V(-1375,482,0),V(-1375,330,0),V(-1400,-300,0),V(-1480,-376,0),V(-1604,-376,0),V(-1604,-288,0),
            V(-1604,288,D),V(-1604,376,D),V(-1368,376,D),V(-1368,-200,D),V(-1230,-270,D),V(-900,-250,D)});
        // Signal cabin, by the switchback and along the quay.
        Kit.Chest(V(-1000,1313,D),0.,Cabin,TEXT("Signal tower"));
        Kit.Walk({V(-1500,2300,0),V(-900,1960,0),V(-820,1730,0),V(-680,1730,0),
            V(-104,1730,D),V(16,1730,D),V(16,1313,D),V(-600,1313,D),V(-698,1313,D),V(-858,1313,D)});
        // Crown terrace, in at the south door and up both keep stairs.
        Kit.Chest(V(-1300,-410,C),Pi*.5,Crown[2],TEXT("Keep"));
        Kit.Walk({V(-1700,-1300,0),V(-1055,-900,0),V(-1055,-482,0),V(-1055,-330,0),V(-1300,-376,0),V(-1604,-376,0),V(-1604,-288,0),
            V(-1604,288,D),V(-1604,376,D),V(-1368,376,D),V(-1368,-376,D),V(-1604,-376,D),V(-1604,-288,D),
            V(-1604,288,C),V(-1604,390,C),V(-1334,390,C),V(-1334,-150,C),V(-1300,-268,C)});
        // Signal lookout, up both flights of the switchback.
        Kit.Chest(V(-1000,1536,C),-Pi*.5,Lookout[1],TEXT("Signal tower"));
        Kit.Walk({V(-1500,2300,0),V(-900,1960,0),V(-820,1730,0),V(-680,1730,0),
            V(-104,1730,D),V(16,1730,D),V(16,1510,D),V(-104,1510,D),
            V(-680,1510,C),V(-800,1480,C),V(-1000,1394,C)});
        // Refinery loft, by the west stair, the loggia and the deck stair.
        Kit.Chest(V(-580,-1560,C),0.,Loft,TEXT("Saltworks"));
        Kit.Walk({V(-1700,-900,0),V(-830,-940,0),V(-830,-1080,0),
            V(-830,-1656,D),V(-830,-1766,D),V(-640,-1766,D),V(-440,-1766,D),V(-250,-1590,D),V(380,-1590,D),V(380,-1772,D),V(252,-1772,D),
            V(-324,-1772,C),V(-430,-1772,C),V(-460,-1700,C),V(-438,-1560,C)});

        // Gate stair and the south half of the ring, over the bridge to the survey room.
        Kit.Walk({V(3100,-300,0),V(1700,0,0),V(1180,0,0),V(560,-60,0),V(560,-255,0),V(702,-255,0),
            V(1278,-255,D),V(1440,-255,D),V(1440,-640,D),V(1440,-960,D),V(1240,-1240,D),V(700,-1240,D),V(400,-1240,D),V(-150,-1240,D),
            V(-150,-640,D),V(-150,0,D),V(-560,0,D),V(-798,0,D),V(-900,-60,D),V(-900,-250,D)});
        // The north half, along the dock chain to the signal cabin.
        Kit.Walk({V(270,2600,0),V(270,800,0),V(560,100,0),V(560,-255,0),V(702,-255,0),
            V(1278,-255,D),V(1440,-255,D),V(1440,0,D),V(1440,640,D),V(1440,960,D),V(1240,1230,D),V(530,1230,D),V(16,1230,D),
            V(-560,1270,D),V(-698,1313,D),V(-858,1313,D)});
        // Over the sky bridge from the signal lookout to the crown.
        Kit.Walk({V(-1500,2300,0),V(-900,1960,0),V(-820,1730,0),V(-680,1730,0),
            V(-104,1730,D),V(16,1730,D),V(16,1510,D),V(-104,1510,D),
            V(-680,1510,C),V(-800,1440,C),V(-900,1300,C),V(-900,845,C),V(-900,560,C),V(-900,400,C),V(-1160,400,C),V(-1334,390,C),V(-1334,-150,C),V(-1300,-268,C)});
        // Boiling hall by its yard door.
        Kit.Walk({V(2600,300,0),V(1700,0,0),V(1180,0,0),V(560,-60,0),V(420,-600,0),V(245,-900,0),V(245,-1078,0),V(245,-1250,0),V(250,-1658,0)});
    }

    // Supports always come before the things they carry.
    void Build()
    {
        KeepHall();
        KeepSurvey();
        KeepCrown();
        OpalSetting();
        Catwalks();
        Gatehouse();
        Ramparts();
        Bastions();
        Saltworks();
        SaltDeck();
        SouthLink();
        SignalTower();
        Docks();
        SkyBridge();
        CatwalkEnds();
        Furnish();
        YardProps();
        Sockets();
    }
};
}

void Opalguard(FNightLandscape& Site,FVector Origin,double Yaw)
{
    OpalguardArt::FOpalguard(Site,Origin,Yaw).Build();
}
}
