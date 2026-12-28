#include "NightLandscape.h"
#include "NightStructure.h"
#include "Misc/App.h"
#include <initializer_list>

// The cobalt pottery of the Saffron Dunes. A potter's studio stands on the
// street, a guest house behind it and a chimney kiln at its shoulder.
//
//             +Y  one open stair lane: flight, landing, flight
//                 (a shaded loggia lies under the landing)
//   -X   guest house, veranda on top  |  studio, patio on top  |  porch   +X
//             -Y  crates up to the patio,   chimney kiln,   rug stall
//
// Walking levels are 0, 330 and 648. Both flights climb away from the street,
// so their tiled risers face whoever comes along the path. The crates are the
// second way up. No stair is roofed, and each deck has one patch of shade.
//
// What holds what. Ground walls, piers and the foot of the kiln reach into the
// earth. Slabs lie on the walls under them, upper walls on their slab and on
// the wall below, roofs on upper walls, and furniture on its floor. A panel
// lists what it bears on and falls with the last of it.
//
// Editions change the clay, glaze, brushwork, cloth, crests, kiln coat and canopy crown.
// Every panel, collider, support, chest and walk is the same in all three.
namespace ShoalArt
{
namespace CobaltArt
{
using V=FVector;
using Tone=Reef::FPaint;
using Part=ENightPart;

constexpr double Quarter=UE_DOUBLE_PI*.5,Eighth=UE_DOUBLE_PI*.25,Whole=UE_DOUBLE_TWO_PI;
// Which way a face looks. The stair is on the +Y side and the kiln on the -Y side.
constexpr double ToStreet=0.,ToDunes=UE_DOUBLE_PI,ToStair=Quarter,ToKiln=-Quarter;
// Finished floors, the undersides of their slabs, and how deep every root goes.
constexpr double One=330.,Two=648.,Soffit=One-24.,Ceiling=Two-24.,Sunk=-30.,Wall=32.;
// Outer faces. The stair lane lies between YNorth and YRail.
constexpr double XBack=-870.,XMid=-150.,XFront=480.,YSouth=-430.,YNorth=300.,YRail=484.,YOuter=508.;
// Where slabs and walls meet. The studio's pillar stands under its joint.
constexpr double XGuest=-510.,YGuest=-65.,XWork=165.,YWork=-130.;
// Two flights in one line. Each starts at a foot and ends at a head, on its centreline.
constexpr double Lane=392.,Breadth=184.,XFoot=560.,XHead=20.,XFoot2=-170.,XHead2=-682.;
static_assert(One/(XFoot-XHead)<.63 && (Two-One)/(XFoot2-XHead2)<.63);
static_assert(Lane-Breadth*.5==YNorth && Lane+Breadth*.5==YRail && Breadth>=180.);
// The poles under every slab take 13 cm.
static_assert(Soffit-13.>=255. && Ceiling-13.-One>=255.);
// Half the width of a door between rooms. The steps in its shoulders leave 265 cm
// for 58 cm each way, which is a player and 20 cm of margin.
constexpr double Door=94.;
static_assert(.62*Door>=58. && 162.+.88*118.>=255.);

// Limewash keeps some warmth in the shade, and the glazes stay blue there.
struct FBatch{uint32 Clay,Trim,Foot,Paver,Blue,Ink,Sea,Cloth,Thread,Petal;};
constexpr FBatch Firings[]={
    {0xf8dcae,0xfff1d8,0xd98f5c,0xeebd90,0x1d5fea,0x1a3db4,0x1fbcc6,0xffb12e,0xf2573c,0xe23f92},
    {0xf7c7a2,0xfff0dc,0xc96f4e,0xf0c3a0,0x2a72f2,0x2146bd,0x36cdb6,0xff6c50,0xffc445,0xff6aa2},
    {0xfff1da,0xffdfae,0xcb8b66,0xf2cfa4,0x2650da,0x1d309e,0x2aa9dc,0x8c5ce4,0xff9b3c,0xc14fda}};
const Tone Cedar(0x9c5a42,.82f),Plum(0x5a3244,.78f),Soot(0x35202e,.92f),Terra(0xc96f45,.88f,0.f,.05f),Slip(0xead9bf,.9f,0.f,.08f);
const Tone Brass(0xffb84f,.34f,.5f,.14f),Amber(0xffb54c,.31f,.2f,.66f),Ember(0xff5a1f,.6f,0.f,1.5f),Flame(0xffc24a,.6f,0.f,2.4f);
const Tone Linen(0xfff1d6,.92f,0.f,.11f),Frond(0x3f9a63,.8f,0.f,.05f),Sprig(0x93c45c,.8f,0.f,.06f),Citrus(0xff8a2a,.55f,0.f,.16f);

// The skin of the kiln by radius and height. Its panels part at rows 2, 6 and 10. The rows
// are closest where it draws in, because the patio looks at that shoulder from a metre away.
constexpr double Flue[][2]={{214,-20},{207,70},{212,170},{210,220},{204,270},{192,320},{176,370},{155.5,420},{134,470},{114.5,514},{98,560},
    {86.4,617},{78,680},{68,820},{66,960},{92,1030},{92,1056}};
constexpr int Brim=int(UE_ARRAY_COUNT(Flue))-1;
// Thrown ware by girth and height, from the foot up to the lip: an amphora, a round
// jar, a bottle and a bowl.
constexpr double Thrown[][6][2]={
    {{.36,0.},{.74,.2},{1.,.52},{.8,.76},{.36,.9},{.52,1.}},
    {{.52,0.},{.92,.24},{1.,.5},{.7,.8},{.46,.9},{.6,1.}},
    {{.62,0.},{1.,.2},{.88,.44},{.3,.64},{.22,.9},{.36,1.}},
    {{.42,0.},{.46,.1},{.7,.36},{.88,.64},{.97,.86},{1.,1.}}};

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static double Way(int K){return K?1.:-1.;}
// Brightness without touching alpha, which carries the glow.
static Tone Tint(Tone Paint,double Gain)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=float(Gain);
    Paint.Color.A=Glow;
    return Paint;
}
static Tone Blend(Tone From,const Tone& To,double T)
{
    From.Color=FMath::Lerp(From.Color,To.Color,float(T));
    return From;
}
// Cloth in one of the glazes. It keeps the colour and loses the shine, which is for the ware.
static Tone Woven(Tone Dye)
{
    Dye.Rough=FMath::Max(Dye.Rough,.9f);
    Dye.Metal=0.f;
    return Dye;
}
// And the other way round: any colour as a glaze, about as glossy as the blue one. Only raw clay is dull.
static Tone Glassy(Tone Dye)
{
    Dye.Rough=FMath::Min(Dye.Rough,.26f);
    Dye.Metal=FMath::Max(Dye.Metal,.05f);
    return Dye;
}
static double Girth(double Z)
{
    int K=0;
    while(K+1<Brim && Flue[K+1][1]<Z)++K;
    return FMath::Lerp(Flue[K][0],Flue[K+1][0],(Z-Flue[K][1])/(Flue[K+1][1]-Flue[K][1]));
}
// A smooth curve through the rows of a profile. T counts rows.
template<int Count>
static FVector2D Through(const double (&Marks)[Count][2],double T)
{
    const int K=FMath::Clamp(int(T),0,Count-2);
    const double F=T-K;
    auto Smooth=[&](int Axis)
    {
        const double P0=Marks[FMath::Max(K-1,0)][Axis],P1=Marks[K][Axis],P2=Marks[K+1][Axis],P3=Marks[FMath::Min(K+2,Count-1)][Axis];
        return P1+.5*F*(P2-P0+F*(2.*P0-5.*P1+4.*P2-P3+F*(3.*(P1-P2)+P3-P0)));
    };
    return FVector2D(Smooth(0),Smooth(1));
}
// The girth of a thrown shape at a share of its height.
static double Swell(int Shape,double Share)
{
    double Low=0.,High=5.;
    for(int K=0;K<16;++K)
    {
        const double Mid=.5*(Low+High);
        (Through(Thrown[Shape],Mid).Y<Share?Low:High)=Mid;
    }
    return Through(Thrown[Shape],Low).X;
}
// A thrown shape at its true size. It is a curve with X away from the axis and Y up, from
// T=0 at the crease over the foot to T=5, where the lip begins to turn over.
struct FThrown
{
    const double (&Marks)[6][2];
    const double Tall,R;
    // How high the foot lifts it, half the thickness of the lip, and the way that it flares.
    const double Stand,Half;
    const FVector2D Flare,Drawn;

    FThrown(int Shape,double Height,double Broad,double Foot)
        :Marks(Thrown[Shape]),Tall(Height),R(Broad),Stand(Foot),Half(.025*Broad+.12),
         Flare(FVector2D((Marks[5][0]-Marks[4][0])*R,(Marks[5][1]-Marks[4][1])*Tall).GetSafeNormal()),
         Drawn(Lip(0.)-FVector2D(Marks[5][0]*R,Tall)){}

    // The lip is half a circle, from its outer face at 0 over the top to its inner one at pi.
    // Brink is the way that it looks there.
    FVector2D Brink(double Turn) const {return FVector2D(Flare.Y,-Flare.X)*cos(Turn)+Flare*sin(Turn);}
    FVector2D Lip(double Turn) const {return FVector2D(Marks[5][0]*R-Half,Tall-Half)+Brink(Turn)*Half;}
    FVector2D At(double T) const
    {
        const FVector2D P=Through(Marks,T);
        return FVector2D(P.X*R,P.Y*Tall+Stand*FMath::Max(0.,1.-T))+Drawn*FMath::Max(0.,T-4.);
    }
    // The way that the true curve looks, whatever rings are laid on it.
    FVector2D Aim(double T) const
    {
        const FVector2D Run=At(T+.03)-At(T-.03);
        return FVector2D(Run.Y,-Run.X).GetSafeNormal();
    }
    // Where it gets its rings. They keep the outline within about 4 mm of the curve and let it
    // bend by about 40 degrees at a ring, so they crowd together in a neck and spread out over
    // a belly. The one that is nearest to Line moves on to it, because the glaze ends there.
    TArray<double,TInlineAllocator<24>> Rings(double Line,double Density=1.) const
    {
        constexpr int Fine=100;
        double Sum[Fine+1]={};
        for(int K=1;K<=Fine;++K)
        {
            const double T0=5.*(K-1)/Fine,T1=5.*K/Fine;
            const double Bend=FMath::Acos(FMath::Clamp(Aim(T0)|Aim(T1),-1.,1.));
            Sum[K]=Sum[K-1]+FMath::Max(FMath::Sqrt(Bend*FVector2D::Distance(At(T0),At(T1)))/1.7,Bend/.7);
        }
        const int Count=FMath::Max(4,FMath::RoundToInt(Sum[Fine]*Density));
        TArray<double,TInlineAllocator<24>> Rows;
        for(int J=0,K=0;J<Count;++J)
        {
            const double Goal=Sum[Fine]*J/Count;
            while(K<Fine-1 && Sum[K+1]<Goal)++K;
            Rows.Add(5.*(K+(Goal-Sum[K])/FMath::Max(Sum[K+1]-Sum[K],1.e-9))/Fine);
        }
        Rows.Add(5.);
        if(Line<=0.)return Rows;
        int Near=1;
        for(int J=2;J<Count;++J)if(FMath::Abs(Rows[J]-Line)<FMath::Abs(Rows[Near]-Line))Near=J;
        Rows[Near]=Line;
        return Rows;
    }
};

// How an edge of paint goes round a piece of ware: level, the way that a glaze has run, or in the
// petals, points and waves of a brush.
enum class EBeat : uint8 {Level,Run,Petals,Points,Waves};
// Such an edge at T on the outline, with the paint that begins there and how far it swings. Petals
// and points have their tips on the even columns, toward the lower end of the curve, or toward the
// upper one if Swing is negative.
struct FHem
{
    double T;
    Tone Above;
    double Swing=0.;
    EBeat Beat=EBeat::Level;

    double Sway(double Column,int Sides,double Phase) const
    {
        const double Off=FMath::Abs(Column-2.*FMath::RoundToDouble(.5*Column)),Around=Column*Whole/Sides;
        switch(Beat)
        {
        case EBeat::Run:return Swing*(.08*sin(2.*Around+Phase)+.045*sin(3.*Around-1.7*Phase));
        case EBeat::Petals:return Swing*(Off<.5?1.3*Off-1.:2.7*Off-1.7);
        case EBeat::Points:return Swing*(2.*Off-1.);
        case EBeat::Waves:return Swing*sin(FMath::RoundToDouble(.25*Sides)*Around);
        default:return 0.;
        }
    }
    // A curved edge has two corners to a side, and a straight one does with one.
    int Fold() const {return Beat==EBeat::Petals || Beat==EBeat::Waves?2:1;}
};
// One course of such a piece, at T on its outline, with Fold corners to a side. A course that is Cut
// begins a new paint on the very line where the last one ended. Proud is how far it stands out of the
// clay, and Lean how much its light is tipped up. One that is Set lies off the outline, with a spot
// and an aim of its own.
struct FCourse
{
    double T;
    Tone Paint;
    int Fold=1;
    bool Cut=false;
    double Proud=0.,Lean=0.;
    bool Set=false;
    FVector2D Spot=FVector2D::ZeroVector,Aim=FVector2D::ZeroVector;
};
// A piece of ware on its way to the mesh. Its courses and its edges both run along the outline.
struct FWare
{
    const int Sides;
    // Where the outline ends, and how far the piece has been turned round on its shelf.
    const double End,Phase;
    TArray<FHem,TInlineAllocator<6>> Hems;
    TArray<FCourse,TInlineAllocator<32>> Courses;

    FWare(int Around,double Far,double Turn):Sides(Around),End(Far),Phase(Turn){}

    void Put(const FVector2D& Where,const FVector2D& Faces,const Tone& Dye,int Fold=1)
    {
        FCourse Each{0.,Dye,Fold};
        Each.Set=true;
        Each.Spot=Where;
        Each.Aim=Faces;
        Courses.Add(Each);
    }
    // How far a course at T moves along the outline at a column. The edges on either side of it take
    // it with them, so that none is squeezed where one of them swings out.
    double Drift(double T,double Column) const
    {
        double Low=0.,High=End,From=0.,To=0.;
        for(const FHem& Each:Hems)
        {
            const double Here=Each.Sway(Column,Sides,Phase);
            if(Each.T>T)
            {
                High=Each.T;
                To=Here;
                break;
            }
            Low=Each.T;
            From=Here;
        }
        return FMath::Lerp(From,To,(T-Low)/(High-Low));
    }
};

// One ring of a turned piece: how far it is from the axis, how high, and its paint.
struct FRim
{
    double Reach,Rise;
    Tone Paint;
};
// 0 where ring K of an outline runs on into the next one. A ring that is listed twice is
// a hard edge, which is 1, or only the edge of a paint if the two differ, which is 2.
static int Seam(const FRim* Rims,int Count,int K)
{
    if(K<0 || K+1>=Count || Rims[K].Reach!=Rims[K+1].Reach || Rims[K].Rise!=Rims[K+1].Rise)return 0;
    return Rims[K].Paint.Color==Rims[K+1].Paint.Color?1:2;
}
// The way an outline looks at ring K. X is away from the axis and Y is up.
static FVector2D Slant(const FRim* Rims,int Count,int K)
{
    static constexpr int Hop[]={1,0,2};
    const FRim& Prior=Rims[FMath::Max(0,K-Hop[Seam(Rims,Count,K-1)])];
    const FRim& After=Rims[FMath::Min(Count-1,K+Hop[Seam(Rims,Count,K)])];
    return FVector2D(After.Rise-Prior.Rise,Prior.Reach-After.Reach).GetSafeNormal();
}
// A turned piece, listed from its foot to its head. The rings share their corners, so
// light bends over a belly or a lip, and it takes fewer than a stack of drums. The
// engraver looks for plain pairs of rings, which Turned still makes for timber.
static void Pour(Reef::FReefMesh& Mesh,V Foot,FQuat Lie,const FRim* Rims,int Count,int Sides)
{
    const V Axis=Lie.GetAxisZ();
    int Last=0;
    for(int J=0;J<Count;++J)
    {
        const FVector2D Bent=Slant(Rims,Count,J);
        const bool Joined=J>0 && !Seam(Rims,Count,J-1);
        const bool Tip=Rims[J].Reach<=0.,Shut=Joined && Rims[J-1].Reach<=0.;
        const int First=Mesh.P.Num();
        for(int K=0;K<(Tip?1:Sides);++K)
        {
            const V Spoke=Lie.RotateVector(Compass(K*Whole/Sides));
            const V Normal=Tip?Axis*(Bent.Y<0.?-1.:1.):Spoke*Bent.X+Axis*Bent.Y;
            Mesh.Vertex(Foot+Spoke*Rims[J].Reach+Axis*Rims[J].Rise,Normal,Rims[J].Paint);
        }
        for(int K=0;Joined && K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            if(!Shut)Mesh.Tri(Last+K,Tip?First:First+Next,Last+Next);
            if(!Tip)Mesh.Tri(Shut?Last:Last+K,First+K,First+Next);
        }
        Last=First;
    }
}
// The faces of a closed skin of rings around the corner Base, with one more at the far
// pole. All of its corners are in the mesh already.
static void Stitch(Reef::FReefMesh& Mesh,int Base,int Rings,int Sides)
{
    const int Pole=Base+1+Rings*Sides;
    for(int K=0;K<Sides;++K)
    {
        const int Next=(K+1)%Sides;
        Mesh.Tri(Base,Base+1+K,Base+1+Next);
        for(int J=1;J<Rings;++J)
        {
            const int High=Base+1+J*Sides,Low=High-Sides;
            Mesh.Tri(Low+K,High+Next,Low+Next);
            Mesh.Tri(Low+K,High+K,High+Next);
        }
        Mesh.Tri(Pole-Sides+K,Pole,Pole-Sides+Next);
    }
}

// A drawing surface. X leaves the wall, Y runs along it and Z is up.
struct FSide
{
    V Foot;
    FQuat Turn;
    FSide(V Base,double Yaw):Foot(Base),Turn(V::UpVector,Yaw){}
    V operator()(V Local) const {return Foot+Turn.RotateVector(Local);}
    V operator()(double Out,double Along,double Up) const {return (*this)(V(Out,Along,Up));}
    FSide Slide(double Along) const
    {
        FSide F=*this;
        F.Foot=(*this)(0.,Along,0.);
        return F;
    }
    // The far face of a wall this thick. Along runs the other way there.
    FSide Behind(double Depth) const
    {
        FSide F=*this;
        F.Foot=(*this)(-Depth,0.,0.);
        F.Turn=Turn*FQuat(V::UpVector,UE_DOUBLE_PI);
        return F;
    }
};

// A pointed opening by half its width, the top of its jambs and the rise of its
// curve, then the wall it is cut from: Lo to Hi along it, and Low to Top.
struct FBay
{
    double Half,Spring,Rise,Lo,Hi,Low,Top;
    double Sill=-1000.,Depth=Wall;
};

struct FPottery
{
    FNightBuild Kit;
    // 0, 1 or 2. It picks paint and ornament, and nothing that anyone can touch.
    const int Look;
    // Ornament only. No panel, collider, support, chest or walk reads this.
    const bool Ornate;
    // The street gate, the workroom and its own roof terrace get the
    // potter's best ware. The other rooms share the same basic shapes.
    bool InStudio=false;
    // Uneven glazes and blossom. Never a size or a place that matters.
    FRandomStream Grain;
    const Tone Lime,Pale,Earth,Tile,Blue,Ink,Sea,Cloth,Thread,Petal;

    FPottery(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Look(((Edition%3)+3)%3),Ornate(FApp::CanEverRender()),Grain(40961+Look*97),
         Lime(Firings[Look].Clay,.9f,0.f,.13f),Pale(Firings[Look].Trim,.86f,0.f,.12f),
         Earth(Firings[Look].Foot,.9f,0.f,.07f),Tile(Firings[Look].Paver,.84f,0.f,.08f),
         Blue(Firings[Look].Blue,.24f,.06f,.17f),Ink(Firings[Look].Ink,.28f,.06f,.15f),Sea(Firings[Look].Sea,.24f,.06f,.16f),
         Cloth(Firings[Look].Cloth,.9f,0.f,.12f),Thread(Firings[Look].Thread,.9f,0.f,.12f),Petal(Firings[Look].Petal,.8f,0.f,.16f){}

    int Panel(Part Type,std::initializer_list<int> Under={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(const int Base:Under)Kit.RestOn(Id,Base);
        return Id;
    }

    // Boxes by two opposite corners, in the plan or on a face. Stop collides,
    // Trim is seen and Mass is both. Corners may arrive mirrored.
    void Stop(int Id,V Lo,V Hi){Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());}
    void Trim(int Id,V Lo,V Hi,Tone Paint)
    {
        if(Ornate)Kit.Box(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Paint);
    }
    void Mass(int Id,V Lo,V Hi,Tone Paint){Stop(Id,Lo,Hi);Trim(Id,Lo,Hi,Paint);}
    void Stop(int Id,const FSide& F,V Lo,V Hi){Kit.Block(Id,F((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),F.Turn);}
    void Trim(int Id,const FSide& F,V Lo,V Hi,Tone Paint)
    {
        if(Ornate)Kit.Box(Id,F((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Paint,F.Turn);
    }

    // Flat work. (P1-P0)^(P2-P0) points to the side that is seen first.
    void Leaf(int Id,V P0,V P1,V P2,V P3,Tone Paint)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Paint);
    }
    void Facet(int Id,V P0,V P1,V P2,Tone Paint)
    {
        if(!Ornate)return;
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Mesh.Vertex(P0,Normal,Paint);Mesh.Vertex(P1,Normal,Paint);Mesh.Vertex(P2,Normal,Paint);
        Mesh.Tri(First,First+2,First+1);
    }
    // A curved piece of glaze. The direction down a row crossed with the
    // direction along it points out of the clay. Keep the light continuous
    // across the seam on a turned piece.
    template<class FPoint,class FCoat>
    void Patch(int Id,int Rows,int Cols,FPoint&& Point,FCoat&& Coat,bool Round=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Wide=Cols+1;
        for(int J=0;J<=Rows;++J)for(int K=0;K<=Cols;++K)
        {
            const V Down=Point(FMath::Min(J+1,Rows),K)-Point(FMath::Max(J-1,0),K);
            const V Across=Point(J,K==Cols?(Round?1:Cols):K+1)-Point(J,K==0?(Round?Cols-1:0):K-1);
            const int End=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Point(J,K)),Kit.Heading.RotateVector((Down^Across).GetSafeNormal()),Coat(J,K));
            if(!J || !K)continue;
            Mesh.Tri(End-Wide-1,End,End-1);
            Mesh.Tri(End-Wide-1,End-Wide,End);
        }
    }
    void Plate(int Id,const FSide& F,double Out,double S0,double S1,double Z0,double Z1,Tone Paint)
    {
        const double L=FMath::Min(S0,S1),R=FMath::Max(S0,S1),B=FMath::Min(Z0,Z1),T=FMath::Max(Z0,Z1);
        Leaf(Id,F(Out,L,B),F(Out,R,B),F(Out,R,T),F(Out,L,T),Paint);
    }
    void Gem(int Id,const FSide& F,double Out,double S,double Z,double Wide,double Tall,Tone Paint)
    {
        Leaf(Id,F(Out,S-Wide,Z),F(Out,S,Z-Tall),F(Out,S+Wide,Z),F(Out,S,Z+Tall),Paint);
    }
    // A little cushion of enamel in a brass socket. The glaze lies high
    // in the middle and darkens where it pools at the setting.
    void Inlay(int Id,const FSide& F,double Out,double S,double Z,double Wide,double Tall,Tone Paint)
    {
        if(!Ornate)return;
        constexpr double Reach[]={1.,.965,.83,.71,.2};
        constexpr double Height[]={-.72,.34,.77,.99,1.53};
        Patch(Id,4,12,[&](int J,int K)
        {
            const double A=-K*Whole/12.,U=cos(A),W=sin(A);
            const double Scale=Reach[J]/(.13+.87*(FMath::Abs(U)+FMath::Abs(W)));
            return F(Out+Height[J],S+Scale*Wide*U,Z+Scale*Tall*W);
        },[&](int J,int K)
        {
            if(J<2)return J?Brass:Ink;
            return Tint(Glassy(Paint),.62+.13*J-.056*sin(K*Whole/12.));
        },true);
        auto& Mesh=Kit.Art(Id);
        const int Middle=Mesh.P.Num(),Last=Middle-13;
        Mesh.Vertex(Kit.At(F(Out+1.66,S,Z)),Kit.Turn(F.Turn).GetAxisX(),Tint(Glassy(Paint),1.12));
        for(int K=0;K<12;++K)Mesh.Tri(Middle,Last+K,Last+K+1);
    }
    // Two crossed squares, the mark of the house.
    void Star(int Id,const FSide& F,double Out,double S,double Z,double R,Tone Paint)
    {
        const double Half=R*.7071;
        Gem(Id,F,Out,S,Z,R,R,Paint);
        Plate(Id,F,Out+.25,S-Half,S+Half,Z-Half,Z+Half,Paint);
    }
    // The large tile of each edition: a star, a flower or a quilt of lozenges.
    void Rosette(int Id,const FSide& F,double Out,double S,double Z,double R,Tone Eye)
    {
        if(InStudio)
        {
            // A pressed eight-lobed plaque, with the edition's angular
            // star, rounded flower or four-pointed outline. The relief is
            // deepest where the petals turn in to the central cabochon.
            constexpr double Size[]={.95,1.,.98,.905,.86,.79,.68,.47,.32,.22,.135};
            constexpr double Lifted[]={-1.4,.28,1.04,1.57,1.46,1.89,2.44,2.56,3.3,3.82,3.95};
            const Tone Dyes[]={Ink,Sea,Pale,Pale,Ink,Sea,Glassy(Pale),Glassy(Pale),Sea,Ink,Brass};
            Patch(Id,10,64,[&](int J,int K)
            {
                const double A=-K*Whole/64.,Beat=.5+.5*cos(8.*A);
                const double Outline=Look==1?.812+.188*Beat:Look==2?.75+.25*FMath::Square(cos(2.*A)):
                    .775+.225*FMath::Square(Beat);
                const double Fold=J>4 && J<9?1.:0.;
                const double Radius=R*Size[J]*FMath::Lerp(1.,Outline,FMath::SmoothStep(.2,.78,Size[J]));
                return F(Out+Lifted[J]+Fold*1.53*Beat,S+Radius*cos(A),Z+Radius*sin(A));
            },[&](int J,int K)
            {
                const bool BlueLeaf=J>=6 && J<=8 && (K+4)%16>=8;
                return Tint(BlueLeaf?Blue:Dyes[J],.89+.19*FMath::Square(cos(K*Whole/16.)));
            },true);
            Spun(Id,F,V(Out,S,Z),{{.23*R,3.26,Ink},{.226*R,4.8,Brass},{.17*R,5.5,Brass},
                {.16*R,5.6,Glassy(Eye)},{.106*R,7.2,Glassy(Eye)},{0.,7.9,Tint(Glassy(Eye),1.12)}},24);
            return;
        }
        if(Look==0)
        {
            Star(Id,F,Out,S,Z,R,Pale);
            Star(Id,F,Out+.6,S,Z,R*.68,Sea);
        }
        else if(Look==1)
        {
            auto Petals=[&](double A,double Reach){return F(Out,S+cos(A)*Reach,Z+sin(A)*Reach);};
            for(int K=0;K<8;++K)
            {
                const double A=K*Eighth;
                Leaf(Id,F(Out,S,Z),Petals(A-.36,R*.68),Petals(A,R),Petals(A+.36,R*.68),K%2?Sea:Pale);
            }
        }
        else
        {
            Gem(Id,F,Out,S,Z,R,R,Pale);
            for(const double D:{-.46,.46})
            {
                Gem(Id,F,Out+.6,S+D*R,Z,R*.4,R*.4,Sea);
                Gem(Id,F,Out+.6,S,Z+D*R,R*.4,R*.4,Sea);
            }
        }
        Star(Id,F,Out+1.2,S,Z,R*.32,Eye);
    }
    // A tile on the wall beside a flight, at the height of a hand.
    void Waymark(int Id,double X,double Tread,Tone Paint)
    {
        const FSide F(V(0,YNorth,0),ToStair);
        Star(Id,F,.9,-X,Tread+96.,24,Paint);
        Star(Id,F,1.5,-X,Tread+96.,14,Pale);
    }
    // A face that looks straight up. Along keeps the bearing it has on a wall.
    static FSide Flat(V Center,double Yaw=0.)
    {
        FSide F(Center,Yaw);
        F.Turn=F.Turn*FQuat(V::RightVector,-Quarter);
        return F;
    }

    // Turned work, about the vertical or out of a face.
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,Tone Paint,int Sides,double From=0.)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Paint,Sides,From,From+Whole,Kit.Turn());
    }
    // Smooth turned work in one piece, listed upward about any axis, the vertical or the
    // way that a face looks.
    void Spun(int Id,V Foot,FQuat Lie,std::initializer_list<FRim> Outline,int Sides)
    {
        if(Ornate)Pour(Kit.Art(Id),Kit.At(Foot),Kit.Turn(Lie),Outline.begin(),int(Outline.size()),Sides);
    }
    void Spun(int Id,V Foot,std::initializer_list<FRim> Outline,int Sides)
    {
        Spun(Id,Foot,FQuat::Identity,Outline,Sides);
    }
    void Spun(int Id,const FSide& F,V Hub,std::initializer_list<FRim> Outline,int Sides)
    {
        Spun(Id,F(Hub),F.Turn*FQuat(.5,.5,.5,.5),Outline,Sides);
    }
    void Pole(int Id,V From,V To,double R,Tone Paint,int Sides=4)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Paint,Sides);
    }
    // A cord along any path, lit all round in one piece. Both ends are closed.
    void Strand(int Id,TConstArrayView<V> Path,double R,const Tone& Paint,int Sides)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Last=Path.Num()-1,Base=Mesh.P.Num();
        V Ahead=(Path[1]-Path[0]).GetSafeNormal(),Side=FMath::Abs(Ahead.Z)<.9?V::UpVector:V::ForwardVector;
        Mesh.Vertex(Kit.At(Path[0]-Ahead*(.3*R)),Kit.Heading.RotateVector(-Ahead),Paint);
        for(int J=0;J<=Last;++J)
        {
            Ahead=(Path[FMath::Min(J+1,Last)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
            Side=(Side-Ahead*(Side|Ahead)).GetSafeNormal();
            const V Over=Ahead^Side;
            for(int K=0;K<Sides;++K)
            {
                const V Out=Side*cos(K*Whole/Sides)+Over*sin(K*Whole/Sides);
                Mesh.Vertex(Kit.At(Path[J]+Out*R),Kit.Heading.RotateVector(Out),Paint);
            }
        }
        Mesh.Vertex(Kit.At(Path[Last]+Ahead*(.3*R)),Kit.Heading.RotateVector(Ahead),Paint);
        Stitch(Mesh,Base,Last+1,Sides);
    }
    // A ball or an egg, a little lighter toward the sky.
    void Ball(int Id,V Center,V Size,Tone Paint,int Steps=8)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Rows=Steps/2,Base=Mesh.P.Num();
        auto Put=[&](double Around,double Rise)
        {
            const V D(cos(Around)*cos(Rise),sin(Around)*cos(Rise),sin(Rise)),Normal=(D/Size).GetSafeNormal();
            Mesh.Vertex(Kit.At(Center+D*Size),Kit.Heading.RotateVector(Normal),Tint(Paint,.97+.1*Normal.Z));
        };
        Put(0.,-Quarter);
        for(int J=1;J<Rows;++J)for(int K=0;K<Steps;++K)Put(K*Whole/Steps,UE_DOUBLE_PI*(double(J)/Rows-.5));
        Put(0.,Quarter);
        Stitch(Mesh,Base,Rows-1,Steps);
    }
    // A stuffed cushion, thin along its smallest side and squared off across the others,
    // with the seam round its edge in a little shade.
    void Cushion(int Id,V Center,V Size,Tone Paint)
    {
        if(!Ornate)return;
        Paint=Woven(Paint);
        constexpr int Steps=12;
        auto& Mesh=Kit.Art(Id);
        const int Thin=Size.X<=Size.Y && Size.X<=Size.Z?0:Size.Y<=Size.Z?1:2,Base=Mesh.P.Num();
        auto Put=[&](double Around,double Reach,double Rise,double Gain)
        {
            // Three corners round off each quarter, and the sides between them are flat.
            const double C=cos(Around),S=sin(Around),Full=Reach*pow(pow(FMath::Abs(C),3.)+pow(FMath::Abs(S),3.),-1./3.);
            V D;
            D[Thin]=Rise;
            D[(Thin+1)%3]=C*Full;
            D[(Thin+2)%3]=S*Full;
            const V Normal=(D/Size).GetSafeNormal();
            Mesh.Vertex(Kit.At(Center+D*Size),Kit.Heading.RotateVector(Normal),Tint(Paint,Gain+.08*Normal.Z));
        };
        static constexpr double Rows[][3]={{.72,-.74,1.},{1.,0.,.78},{.72,.74,1.}};
        Put(0.,0.,-1.,1.04);
        for(const auto& Row:Rows)for(int K=0;K<Steps;++K)Put((K+.5)*Whole/Steps,Row[0],Row[1],Row[2]);
        Put(0.,0.,1.,1.04);
        Stitch(Mesh,Base,3,Steps);
    }
    // The stuffed pad of a seat or a bed, between two corners like Trim. Its edge bulges over the seam at
    // its foot and rolls on to the top, as far in as Roll says. Full is how much higher the middle is.
    // Nobody sees it from below.
    void Pad(int Id,V Lo,V Hi,Tone Paint,double Roll=7.,double Full=.5)
    {
        if(!Ornate)return;
        Paint=Woven(Paint);
        // How far in each ring lies by shares of Roll, how high by shares of the whole, how much it looks
        // up, and its light.
        static constexpr double Rows[][4]={{.2,0.,-.5,.7},{0.,.4,-.05,.94},{.22,.8,.8,1.03},{1.,1.,6.,1.05}};
        constexpr int Sides=12;
        auto& Mesh=Kit.Art(Id);
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        const int Base=Mesh.P.Num();
        for(const auto& Row:Rows)for(int K=0;K<Sides;++K)
        {
            // Three corners round off each quarter of the plan, and the sides between them are straight.
            const int Turn=K/3;
            const V Ray=Compass((Turn+.5*(K%3))*Quarter);
            const V Spot((Turn%3?-1.:1.)*(Half.X-Roll-1.),(Turn<2?1.:-1.)*(Half.Y-Roll-1.),(2.*Row[1]-1.)*Half.Z);
            Mesh.Vertex(Kit.At(Mid+Spot+Ray*(1.+Roll*(1.-Row[0]))),Kit.Heading.RotateVector((Ray+Lift(Row[2])).GetSafeNormal()),Tint(Paint,Row[3]));
        }
        for(int J=1;J<int(UE_ARRAY_COUNT(Rows));++J)for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides,High=Base+J*Sides,Low=High-Sides;
            Mesh.Tri(Low+K,High+Next,Low+Next);
            Mesh.Tri(Low+K,High+K,High+Next);
        }
        const int Hub=Mesh.P.Num(),Rim=Hub-Sides;
        Mesh.Vertex(Kit.At(Mid+Lift(Half.Z+Full)),V::UpVector,Tint(Paint,1.05));
        for(int K=0;K<Sides;++K)Mesh.Tri(Rim+K,Hub,Rim+(K+1)%Sides);
    }
    // Joinery that people stand close to, between two corners like Trim. Its four long arrises are planed
    // off, so that each of them catches the light. The faces stay flat, because grain is carved into them.
    void Planed(int Id,V Lo,V Hi,Tone Paint,double Cut=.9)
    {
        if(!Ornate)return;
        // Eight corners, anticlockwise as seen from the far end, and across which axis each is drawn in.
        static constexpr double Section[][4]={{1,-1,0,1},{1,1,0,1},{1,1,1,0},{-1,1,1,0},{-1,1,0,1},{-1,-1,0,1},{-1,-1,1,0},{1,-1,1,0}};
        auto& Mesh=Kit.Art(Id);
        const V Mid=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        const int L=Half.X>=Half.Y && Half.X>=Half.Z?0:Half.Y>=Half.Z?1:2,M=(L+1)%3,N=(L+2)%3;
        auto Spot=[&](int K,double Far)
        {
            const double* Lie=Section[K%8];
            V P=V::ZeroVector;
            P[L]=Far*Half[L];
            P[M]=Lie[0]*(Half[M]-Lie[2]*Cut);
            P[N]=Lie[1]*(Half[N]-Lie[3]*Cut);
            return Kit.At(Mid+P);
        };
        auto Long=[&](int K,const Tone& Each){Mesh.Quad(Spot(K,-1.),Spot(K+1,-1.),Spot(K+1,1.),Spot(K,1.),Each);};
        auto End=[&](double Far)
        {
            const int First=Mesh.P.Num();
            V Axis=V::ZeroVector;
            Axis[L]=Far;
            for(int J=0;J<8;++J)
            {
                Mesh.Vertex(Spot(J,Far),Kit.Heading.RotateVector(Axis),Paint);
                if(J>1)Mesh.Tri(First,First+(Far>0.?J:J-1),First+(Far>0.?J-1:J));
            }
        };
        // The engraver looks for the rest of a board right next to each of its faces.
        End(-1.);
        Long(0,Paint);
        Long(2,Paint);
        End(1.);
        Long(4,Paint);
        Long(6,Paint);
        for(const int K:{1,3,5,7})Long(K,Tint(Paint,1.2));
    }
    Tone Fired(Tone Glaze){return Tint(Glaze,Grain.FRandRange(.88f,1.13f));}

    // Point K of 2N along a pointed arch, from its left foot over the tip. Each
    // half is an arc struck from the opposite springing.
    static FVector2D Ogive(int K,int N,double Half,double Spring,double Rise)
    {
        const double A=FMath::Min(K,2*N-K)*UE_DOUBLE_PI/(3.*N),Off=Half*(2.*cos(A)-1.);
        return FVector2D(K<N?-Off:Off,Spring+Rise*1.1547*sin(A));
    }
    int Facets(double Half) const {return (Half>80.?5:4)*(InStudio?4:1);}
    // A filled pointed shape.
    void Blade(int Id,const FSide& F,double Out,double Half,double Sill,double Spring,double Rise,Tone Paint)
    {
        const int N=Facets(Half);
        Plate(Id,F,Out,-Half,Half,Sill,Spring,Paint);
        for(int K=0;K<2*N;++K)
        {
            const FVector2D A=Ogive(K,N,Half,Spring,Rise),B=Ogive(K+1,N,Half,Spring,Rise);
            Facet(Id,F(Out,0,Spring),F(Out,B.X,B.Y),F(Out,A.X,A.Y),Paint);
        }
    }
    // Everything over a pointed arch, up to a level top and out to S0 and S1.
    void Spandrel(int Id,const FSide& F,double Out,double Half,double Spring,double Rise,double S0,double S1,double Top,Tone Paint)
    {
        const int N=Facets(Half);
        if(S0<-Half)Plate(Id,F,Out,S0,-Half,Spring,Top,Paint);
        if(S1>Half)Plate(Id,F,Out,Half,S1,Spring,Top,Paint);
        for(int K=0;K<2*N;++K)
        {
            const FVector2D A=Ogive(K,N,Half,Spring,Rise),B=Ogive(K+1,N,Half,Spring,Rise);
            Leaf(Id,F(Out,A.X,A.Y),F(Out,B.X,B.Y),F(Out,B.X,Top),F(Out,A.X,Top),Paint);
        }
    }

    // The curved edge of something cut out of a wall, from Line(0) at its left foot to
    // Line(Count) at its right. Light bends along it and only breaks at a point in the
    // middle, if it has one. Inward is the soffit of a hole.
    template<class FLine>
    void Rind(int Id,const FSide& F,double Out,double In,int Count,bool Pointed,bool Inward,FLine&& Line,Tone Paint)
    {
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        for(int K=0;K<=Count;++K)
        {
            const bool Tip=Pointed && 2*K==Count;
            for(int Half=0;Half<(Tip?2:1);++Half)
            {
                const FVector2D Here=Line(K),Run=Line(Tip && !Half?K:FMath::Min(K+1,Count))-Line(Half?K:FMath::Max(K-1,0));
                const V Normal=Pose.RotateVector(V(0.,-Run.Y,Run.X).GetSafeNormal()*(Inward?-1.:1.));
                const int A=Mesh.P.Num();
                Mesh.Vertex(Kit.At(F(Out,Here.X,Here.Y)),Normal,Paint);
                Mesh.Vertex(Kit.At(F(In,Here.X,Here.Y)),Normal,Paint);
                if(!K || Half)continue;
                Mesh.Tri(A-2,Inward?A:A+1,Inward?A+1:A);
                Mesh.Tri(A-2,Inward?A+1:A-1,Inward?A-1:A+1);
            }
        }
    }

    // One face of a wall from S0 to S1, with the opening of a bay left out of it.
    void Pierced(int Id,const FSide& F,double Out,const FBay& B,double S0,double S1,Tone Paint)
    {
        if(S0<-B.Half)Plate(Id,F,Out,S0,-B.Half,B.Low,B.Top,Paint);
        if(S1>B.Half)Plate(Id,F,Out,B.Half,S1,B.Low,B.Top,Paint);
        if(B.Sill>B.Low)Plate(Id,F,Out,-B.Half,B.Half,B.Low,B.Sill,Paint);
        Spandrel(Id,F,Out,B.Half,B.Spring,B.Rise,-B.Half,B.Half,B.Top,Paint);
    }
    // Both ends and the top of such a wall, which is this Thick.
    void Ends(int Id,const FSide& F,const FBay& B,double Thick,Tone Paint)
    {
        Leaf(Id,F(-Thick,B.Lo,B.Low),F(0,B.Lo,B.Low),F(0,B.Lo,B.Top),F(-Thick,B.Lo,B.Top),Paint);
        Leaf(Id,F(0,B.Hi,B.Low),F(-Thick,B.Hi,B.Low),F(-Thick,B.Hi,B.Top),F(0,B.Hi,B.Top),Paint);
        Leaf(Id,F(-Thick,B.Lo,B.Top),F(0,B.Lo,B.Top),F(0,B.Hi,B.Top),F(-Thick,B.Hi,B.Top),Paint);
    }
    // A hollow behind the opening of a bay, as deep as that says. Its sides draw in a little and
    // round off into a flat back. Its paint goes from Rim at the front to Core at the heart of
    // the back. What it is cut from still stops a shot at the face.
    void Hollow(int Id,const FSide& F,double Out,const FBay& B,Tone Rim,Tone Core)
    {
        if(!Ornate)return;
        // How deep each ring lies, its size, how far it has turned to the front, and its share of Core.
        static constexpr double Rows[][4]={{0.,1.,.06,0.},{.66,.97,.3,.3},{1.,.87,1.5,.7}};
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        // A ring goes from one foot over the point to the other. The point is there twice, because
        // light breaks along it.
        const int N=Facets(B.Half),Tip=N+1,Last=2*N+3,Base=Mesh.P.Num();
        for(const auto& Row:Rows)
        {
            const double Half=B.Half*Row[1];
            auto Line=[&](int K)
            {
                if(K==0 || K==Last)return FVector2D(K?Half:-Half,B.Sill);
                return Ogive(K<=Tip?K-1:K-2,N,Half,B.Spring,B.Rise*Row[1]);
            };
            for(int K=0;K<=Last;++K)
            {
                const FVector2D Here=Line(K),Run=Line(K==Tip || K==Last?K:K+1)-Line(K==Tip+1 || K==0?K:K-1);
                const FVector2D In=FVector2D(Run.Y,-Run.X).GetSafeNormal();
                const V Normal=Pose.RotateVector(V(Row[2],In.X,In.Y).GetSafeNormal());
                Mesh.Vertex(Kit.At(F(Out-B.Depth*Row[0],Here.X,Here.Y)),Normal,Blend(Rim,Core,Row[3]));
            }
        }
        for(int J=0;J<2;++J)for(int K=0;K<Last;++K)
        {
            if(K==Tip)continue;
            const int A=Base+J*(Last+1)+K,D=A+Last+1;
            Mesh.Tri(A,D+1,D);
            Mesh.Tri(A,A+1,D+1);
        }
        const int Rear=Base+2*(Last+1),Hub=Mesh.P.Num();
        Mesh.Vertex(Kit.At(F(Out-B.Depth,0,.5*(B.Sill+B.Spring))),Pose.RotateVector(V::ForwardVector),Core);
        for(int K=0;K<=Last;++K)
            if(K!=Tip)Mesh.Tri(Hub,Rear+K,Rear+(K+1)%(Last+1));
        Leaf(Id,F(Out-B.Depth,-B.Half,B.Sill),F(Out,-B.Half,B.Sill),F(Out,B.Half,B.Sill),F(Out-B.Depth,B.Half,B.Sill),Blend(Rim,Core,.25));
    }

    // One bay of wall with a pointed opening through it. Three boxes step up
    // each shoulder. All of them lie inside the clay that is seen, so nothing
    // is ever stopped by thin air.
    void Bay(int Id,const FSide& F,const FBay& B)
    {
        static constexpr double Cuts[][3]={{.86,1.,.43},{.62,.86,.68},{.3,.62,.88}};
        if(B.Lo<-B.Half)Stop(Id,F,V(-B.Depth,B.Lo,B.Low),V(0,-B.Half,B.Top));
        if(B.Hi>B.Half)Stop(Id,F,V(-B.Depth,B.Half,B.Low),V(0,B.Hi,B.Top));
        if(B.Sill>B.Low)Stop(Id,F,V(-B.Depth,-B.Half,B.Low),V(0,B.Half,B.Sill));
        Stop(Id,F,V(-B.Depth,-.3*B.Half,B.Spring+B.Rise),V(0,.3*B.Half,B.Top));
        for(const double S:{-1.,1.})for(const auto& C:Cuts)
            Stop(Id,F,V(-B.Depth,S*C[0]*B.Half,B.Spring+C[2]*B.Rise),V(0,S*C[1]*B.Half,B.Top));
        if(!Ornate)return;

        const double Rear=-B.Depth,Foot=FMath::Max(B.Low,B.Sill);
        for(const bool Far:{false,true})
        {
            Pierced(Id,Far?F.Behind(B.Depth):F,0,B,Far?-B.Hi:B.Lo,Far?-B.Lo:B.Hi,Lime);
        }
        const int N=Facets(B.Half);
        Rind(Id,F,0,Rear,2*N,true,true,[&](int K){return Ogive(K,N,B.Half,B.Spring,B.Rise);},Ink);
        if(Foot<B.Spring)
        {
            Leaf(Id,F(0,-B.Half,Foot),F(Rear,-B.Half,Foot),F(Rear,-B.Half,B.Spring),F(0,-B.Half,B.Spring),Pale);
            Leaf(Id,F(Rear,B.Half,Foot),F(0,B.Half,Foot),F(0,B.Half,B.Spring),F(Rear,B.Half,B.Spring),Pale);
        }
        // Ends, top and underside show once a neighbour has been shot away.
        Ends(Id,F,B,B.Depth,Lime);
        if(B.Low>0.)
        {
            if(B.Lo<-B.Half)Leaf(Id,F(0,B.Lo,B.Low),F(Rear,B.Lo,B.Low),F(Rear,-B.Half,B.Low),F(0,-B.Half,B.Low),Lime);
            if(B.Hi>B.Half)Leaf(Id,F(0,B.Half,B.Low),F(Rear,B.Half,B.Low),F(Rear,B.Hi,B.Low),F(0,B.Hi,B.Low),Lime);
        }
        if(B.Sill>B.Low)Ledge(Id,F,-B.Half-10.,B.Half+10.,Rear-7.,7,B.Sill-7.,B.Sill+.8,Blue);
    }
    // A glazed ledge that shows both of its long edges, from Rear to Nose. They are rolled over like the
    // lip of a jar. Its top is flat between them, for whatever stands there. Nobody sees it from below.
    void Ledge(int Id,const FSide& F,double S0,double S1,double Rear,double Nose,double Low,double Top,Tone Paint)
    {
        if(!Ornate)return;
        // One edge from its foot to the top: how far it is behind the nose and below the top, the way that
        // it looks, and its light. The other edge is the same thing backward.
        const double Edge[][5]={{1.3,Top-Low,.6,-.8,.72},{0.,Top-Low-1.8,1.,-.15,.92},{0.,2.2,1.,.2,1.},{.7,.6,.7,.75,1.18},{2.6,0.,.06,1.,1.04}};
        constexpr int Half=UE_ARRAY_COUNT(Edge),Corners=2*Half;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        const int Base=Mesh.P.Num();
        auto Row=[&](int K)->const double* {return Edge[K<Half?K:Corners-1-K];};
        auto Spot=[&](int K,double S){return Kit.At(F(K<Half?Nose-Row(K)[0]:Rear+Row(K)[0],S,Top-Row(K)[1]));};
        for(int K=0;K<Corners;++K)
        {
            const double* Each=Row(K);
            const V Normal=Pose.RotateVector(V(K<Half?Each[2]:-Each[2],0.,Each[3]).GetSafeNormal());
            Mesh.Vertex(Spot(K,S0),Normal,Tint(Paint,Each[4]));
            Mesh.Vertex(Spot(K,S1),Normal,Tint(Paint,Each[4]));
            if(!K)continue;
            const int A=Base+2*K-2;
            Mesh.Tri(A,A+3,A+1);
            Mesh.Tri(A,A+2,A+3);
        }
        for(const int End:{0,1})
        {
            const V Normal=Pose.RotateVector(V(0.,Way(End),0.));
            const int First=Mesh.P.Num();
            for(int K=0;K<Corners;++K)
            {
                Mesh.Vertex(Spot(K,End?S1:S0),Normal,Paint);
                if(K>1)Mesh.Tri(First,First+K-(End?1:0),First+K-(End?0:1));
            }
        }
    }

    // Glazed blocks round the head of an arch, 3 cm proud of the clay.
    void Ring(int Id,const FSide& F,double Half,double Spring,double Rise,double Wide)
    {
        if(!Ornate)return;
        constexpr double Proud=3.2;
        const int N=Facets(Half);
        if(InStudio)
        {
            // Keep the original number of firings. Each voussoir now
            // follows four arcs, with a rolled edge on either side and
            // a narrow shadow where the adjoining tiles turn away.
            constexpr double Reach[]={0.,0.,.045,.14,.5,.86,.955,1.,1.};
            constexpr double Height[]={-.46,2.64,3.94,4.51,4.62,4.51,3.94,2.64,-.46};
            const int Pieces=N/4;
            for(int K=0;K<2*Pieces;++K)
            {
                const int Index=FMath::Min(K,2*Pieces-1-K);
                const Tone Glaze=Glassy(Fired(Index==Pieces-1?Sea:Index%2?Pale:Blue));
                auto Arc=[&](int Step,double Offset)
                {
                    return Ogive(4*K+Step,N,Half+Offset,Spring,Rise+1.3*Offset);
                };
                Patch(Id,4,8,[&](int J,int L)
                {
                    const FVector2D P=Arc(J,Reach[L]*Wide);
                    const double Sink=J==0 || J==4?.68:0.;
                    return F(Height[L]-Sink,P.X,P.Y);
                },[&](int J,int L)
                {
                    if(!L || L==8)return Tint(Ink,.74);
                    const double Light=J==0 || J==4?.7:L==2 || L==6?1.17:1.;
                    return Tint(Glaze,Light);
                });
                if(Half>=80. && Index%2==0)
                {
                    const FVector2D P=Arc(2,.5*Wide);
                    const double R=.194*Wide;
                    Spun(Id,F,V(4.,P.X,P.Y),{{R,-.55,Ink},{R,.97,Brass},{.77*R,1.38,Brass},{0.,1.74,Pale}},12);
                }
            }
            return;
        }
        for(int K=0;K<2*N;++K)
        {
            const FVector2D A=Ogive(K,N,Half,Spring,Rise),B=Ogive(K+1,N,Half,Spring,Rise);
            const FVector2D D=Ogive(K+1,N,Half+Wide,Spring,Rise+1.3*Wide),E=Ogive(K,N,Half+Wide,Spring,Rise+1.3*Wide);
            const int J=FMath::Min(K,2*N-1-K);
            const Tone Paint=Fired(J==N-1?Sea:J%2?Pale:Blue);
            Leaf(Id,F(Proud,A.X,A.Y),F(Proud,B.X,B.Y),F(Proud,D.X,D.Y),F(Proud,E.X,E.Y),Paint);
            Leaf(Id,F(Proud,E.X,E.Y),F(Proud,D.X,D.Y),F(0,D.X,D.Y),F(0,E.X,E.Y),Paint);
            Leaf(Id,F(0,A.X,A.Y),F(0,B.X,B.Y),F(Proud,B.X,B.Y),F(Proud,A.X,A.Y),Paint);
        }
    }
    // The tiles below it. They belong to whichever panel holds that jamb.
    void Jamb(int Id,const FSide& F,double S,double Half,double Wide,double Z0,double Z1)
    {
        if(!Ornate)return;
        Trim(Id,F,V(-1,S*Half,Z0),V(3.2,S*(Half+Wide),Z1),Blue);
        if(InStudio && Half>80. && Z1-Z0>100.)
        {
            // A blue-glazed staff set into the jamb, with fine twisting
            // flutes and an ivory capital just under the spring of the arch.
            const V Base=F(3.,S*(Half+Wide*.5),Z0);
            const double H=Z1-Z0,R=.338*Wide;
            Spun(Id,Base,{{1.33*R,-.4,Ink},{1.41*R,10.,Blue},{1.4*R,24.,Blue},{1.51*R,25.5,Pale},
                {1.46*R,28.,Pale},{1.2*R,31.,Sea},{R,32.,Ink}},24);
            Patch(Id,12,32,[&](int J,int K)
            {
                const double U=J/12.,A=-K*Whole/32.;
                const double Roll=1.+.067*cos(8.*A+S*7.*U)+.056*sin(UE_DOUBLE_PI*U);
                return Base+Compass(A)*(R*Roll)+Lift(FMath::Lerp(31.,H-14.,U));
            },[&](int J,int K)
            {
                const double Flute=cos(-K*Quarter+S*7.*J/12.);
                return Tint(Blend(Blue,Sea,.33+.26*Flute),.9+.16*Flute);
            },true);
            Spun(Id,Base+Lift(H),{{.94*R,-16.,Ink},{1.2*R,-14.,Brass},{1.24*R,-12.,Brass},{1.05*R,-10.,Blue},
                {1.17*R,-7.,Glassy(Pale)},{1.47*R,-3.,Glassy(Pale)},{1.48*R,-.42,Sea},{0.,0.,Ink}},24);
            return;
        }
        const int Count=FMath::Max(1,FMath::RoundToInt((Z1-Z0)/(Wide*1.7)));
        const double Pitch=(Z1-Z0)/Count;
        for(int K=0;K<Count;++K)
        {
            const double Here=S*(Half+Wide*.5),H=Z0+(K+.5)*Pitch;
            if(InStudio)Inlay(Id,F,3.36,Here,H,Wide*.36,Pitch*.37,K%2?Pale:Sea);
            else Gem(Id,F,3.9,Here,H,Wide*.36,Pitch*.37,K%2?Pale:Sea);
        }
    }
    void Surround(int Id,const FSide& F,const FBay& B,double Wide)
    {
        if(!Ornate)return;
        const double Foot=FMath::Max3(B.Low,B.Sill,0.);
        for(const FSide& Face:{F,F.Behind(B.Depth)})
        {
            Ring(Id,Face,B.Half,B.Spring,B.Rise,Wide);
            for(const double S:{-1.,1.})Jamb(Id,Face,S,B.Half,Wide,Foot,B.Spring);
        }
    }
    // A pierced screen over a lit room. It is a wall, and reads as one. Lit
    // lozenges in staggered rows leave a diagonal lattice between them.
    void Screen(int Id,const FSide& Face,double Along,double Sill,double Half,double Spring)
    {
        if(!Ornate)return;
        const FSide F=Face.Slide(Along);
        const double Rise=Half*1.2;
        Blade(Id,F,.8,Half,Sill,Spring,Rise,Ink);
        const int Rows=FMath::Max(2,FMath::RoundToInt((Spring-Sill)/(Half*.72)));
        const double Pitch=(Spring-Sill)/Rows;
        for(int K=0;K<Rows;++K)
        {
            for(const int J:{-1,0,1})Gem(Id,F,1.5,J*Half*.667,Sill+(K+.5)*Pitch,Half*.28,Pitch*.42,Amber);
            if(K+1<Rows)for(const double S:{-.333,.333})Gem(Id,F,1.5,S*Half,Sill+(K+1.)*Pitch,Half*.28,Pitch*.42,Amber);
        }
        Gem(Id,F,1.5,0,Spring+Rise*.38,Half*.4,Rise*.4,Amber);
        Ring(Id,F,Half,Spring,Rise,11);
        for(const double S:{-1.,1.})Jamb(Id,F,S,Half,11,Sill,Spring);
        Trim(Id,F,V(-1,-Half-16.,Sill-8.),V(11,Half+16.,Sill),Pale);
    }
    // A tongue of fire. It swells over its root, sways to one side and back, and comes to a
    // point. It is wide and thin, so that it fits into a shallow hollow.
    void Tongue(int Id,const FSide& F,V Root,double Half,double Tall,double Sway)
    {
        static constexpr double Rows[][2]={{.02,.72},{.24,1.},{.52,.74},{.78,.36}};
        constexpr int Sides=5;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        const int Base=Mesh.P.Num();
        auto Put=[&](double Rise,V Off,V Normal)
        {
            const V Spot=Root+V(0.,Sway*Half*sin(4.4*Rise),Rise*Tall)+Off;
            Mesh.Vertex(Kit.At(F(Spot)),Pose.RotateVector(Normal),Blend(Flame,Ember,.85*Rise*Rise));
        };
        Put(0.,V::ZeroVector,-V::UpVector);
        for(const auto& Row:Rows)for(int K=0;K<Sides;++K)
        {
            const double C=cos(K*Whole/Sides),S=sin(K*Whole/Sides);
            Put(Row[0],V(.4*C,S,0.)*(Row[1]*Half),V(C,.4*S,.3).GetSafeNormal());
        }
        Put(1.,V::ZeroVector,V::UpVector);
        Stitch(Mesh,Base,int(UE_ARRAY_COUNT(Rows)),Sides);
    }
    // A slab along the foot of a wall, as far out as Nose, with a rounded front edge.
    void Hearth(int Id,const FSide& F,double S0,double S1,double Nose,double Low,double Top,Tone Paint)
    {
        // How far each corner of its section is behind the nose and below the top, and how it looks.
        // It ends at the face of the wall, where the floor of a hollow can go on from it.
        const double Section[][4]={{0.,Top-Low,1.,0.},{0.,4.5,1.,.2},{1.4,1.3,.7,.7},{5.,0.,.2,1.},{Nose,0.,0.,1.}};
        constexpr int Corners=UE_ARRAY_COUNT(Section);
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        const int Base=Mesh.P.Num();
        auto Spot=[&](int K,double S){return Kit.At(F(Nose-Section[K][0],S,Top-Section[K][1]));};
        for(int K=0;K<Corners;++K)
        {
            const V Normal=Pose.RotateVector(V(Section[K][2],0.,Section[K][3]).GetSafeNormal());
            Mesh.Vertex(Spot(K,S0),Normal,Paint);
            Mesh.Vertex(Spot(K,S1),Normal,Paint);
            if(!K)continue;
            const int A=Base+2*K-2;
            Mesh.Tri(A,A+3,A+1);
            Mesh.Tri(A,A+2,A+3);
        }
        for(const int End:{0,1})
        {
            const V Normal=Pose.RotateVector(V(0.,Way(End),0.));
            const int Hub=Mesh.P.Num();
            Mesh.Vertex(Kit.At(F(0.,End?S1:S0,Low)),Normal,Paint);
            for(int K=0;K<Corners;++K)
            {
                Mesh.Vertex(Spot(K,End?S1:S0),Normal,Paint);
                if(K)Mesh.Tri(Hub,Hub+K+(End?0:1),Hub+K+(End?1:0));
            }
        }
    }
    // The mouth of the kiln. It is hollow, and three tongues of fire stand in it over a bed of
    // coals. A roll of clay goes round the opening and lies on the edge of the tiles. Whoever
    // draws the wall has to leave the opening of the bay in it.
    void Mouth(int Id,const FSide& F,const FBay& B)
    {
        if(!Ornate)return;
        const double Half=B.Half,Spring=B.Spring,Rise=B.Rise;
        Hollow(Id,F,0,B,Soot,Ember);
        // Where each coal lies, across and into the mouth, its size, and how hot it is.
        static constexpr double Coals[][4]={{-.64,.5,.2,.55},{-.22,.42,.24,1.},{.24,.56,.22,.8},{.64,.44,.19,.65}};
        for(const auto& C:Coals)
        {
            const double R=C[2]*Half;
            Ball(Id,F(-C[1]*B.Depth,C[0]*Half,B.Sill+.35*R),F.Turn.RotateVector(V(.6,1.,.7)*R).GetAbs(),Blend(Soot,Ember,C[3]),6);
        }
        Tongue(Id,F,V(-.5*B.Depth,0.,B.Sill+2.),.36*Half,.62*Spring+.8*Rise-7.,.34);
        for(const double S:{-1.,1.})Tongue(Id,F,V(-.58*B.Depth,.43*S*Half,B.Sill+2.),.28*Half,.4*Spring+.62*Rise-7.,-.4*S);
        Ring(Id,F,Half,Spring,Rise,13);
        for(const double S:{-1.,1.})Jamb(Id,F,S,Half,13,0,Spring);
        const int N=Facets(Half);
        TArray<V,TInlineAllocator<16>> Path;
        Path.Add(F(1.8,.8-Half,B.Sill));
        for(int K=0;K<=2*N;++K)
        {
            const FVector2D P=Ogive(K,N,Half-.8,Spring,Rise-1.);
            Path.Add(F(1.8,P.X,P.Y));
        }
        Path.Add(F(1.8,Half-.8,B.Sill));
        Strand(Id,Path,2.8,Earth,5);
        Hearth(Id,F,-Half-18.,Half+18.,24,-6,B.Sill,Earth);
        Kit.Kindle(Id,Kit.At(F(30,0,Spring*.8)),Half*.6,0xff6a24);
    }

    // A clay shape cut from the thickness of a wall, by its outline over a bed.
    template<class FOutline>
    void Cutout(int Id,const FSide& F,double Out,double In,double S,double Z,int Count,bool Pointed,FOutline&& Outline,Tone Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        for(const bool Far:{false,true})
        {
            const double X=Far?In:Out;
            const V Normal=Kit.Turn(F.Turn).RotateVector(V(Far?-1.:1.,0.,0.));
            const int Hub=Mesh.P.Num();
            Mesh.Vertex(Kit.At(F(X,S,Z)),Normal,Paint);
            for(int K=0;K<=Count;++K)
            {
                const FVector2D P=Outline(K);
                Mesh.Vertex(Kit.At(F(X,S+P.X,Z+P.Y)),Normal,Paint);
                if(K)Mesh.Tri(Hub,Hub+K+(Far?1:0),Hub+K+(Far?0:1));
            }
        }
        Rind(Id,F,Out,In,Count,Pointed,false,[&](int K){return FVector2D(S,Z)+Outline(K);},Paint);
    }
    // Stepped, scalloped or pointed, by edition. The slots are 12 cm wide, too
    // narrow to aim through, and share the wall's collider.
    void Merlons(int Id,const FSide& F,double S0,double S1,double Z)
    {
        if(!Ornate)return;
        const int Count=FMath::Max(1,FMath::RoundToInt((S1-S0)/92.));
        const double Pitch=(S1-S0)/Count,Half=Pitch*.5-6.;
        for(int K=0;K<Count;++K)
        {
            const double S=S0+(K+.5)*Pitch;
            if(InStudio)
            {
                Inlay(Id,F,-.78,S,Z+10.6,FMath::Min(10.,.36*Half),7.2,K%3?Sea:Blue);
                Inlay(Id,F.Behind(24),-.78,-S,Z+10.6,FMath::Min(10.,.36*Half),7.2,K%3?Blue:Sea);
            }
            if(Look==0)
            {
                Trim(Id,F,V(-23,S-Half,Z),V(-1,S+Half,Z+11.),Lime);
                Trim(Id,F,V(-23,S-Half*.52,Z+11.),V(-1,S+Half*.52,Z+23.),Pale);
                continue;
            }
            const int Stops=InStudio?16:6;
            Cutout(Id,F,-1,-23,S,Z,Stops,Look!=1,[&](int J)
            {
                return Look==1?FVector2D(-cos(J*UE_DOUBLE_PI/Stops)*Half,sin(J*UE_DOUBLE_PI/Stops)*23.):Ogive(J,Stops/2,Half,0.,23.);
            },Look==1?Pale:Lime);
        }
    }
    // A roof edge behind its outer face. All of it stops a shot up to 96 cm.
    void Parapet(int Id,const FSide& F,double S0,double S1,double Bed)
    {
        Stop(Id,F,V(-24,S0,Bed),V(0,S1,Bed+96.));
        Trim(Id,F,V(-24,S0,Bed),V(0,S1,Bed+66.),Lime);
        if(InStudio)
        {
            Ledge(Id,F,S0,S1,-27.,3.,Bed+66.,Bed+73.,Blue);
            for(const FSide& Face:{F,F.Behind(24.)})
            {
                const bool Back=(Face.Turn.GetAxisX()|F.Turn.GetAxisX())<0.;
                const double L=Back?-S1:S0,R=Back?-S0:S1;
                Trim(Id,Face,V(-1,L+.4,Bed+54.),V(1.6,R-.4,Bed+61.),Sea);
                Pole(Id,Face(1.4,L+.9,Bed+61.),Face(1.4,R-.9,Bed+61.),1.24,Brass,9);
            }
        }
        else Trim(Id,F,V(-27,S0,Bed+66.),V(3,S1,Bed+73.),Blue);
        Merlons(Id,F,S0,S1,Bed+73.);
    }
    // A corner post over the parapet, with a glazed cap.
    void Pinnacle(int Id,V Foot)
    {
        Trim(Id,Foot+V(-15,-15,60),Foot+V(15,15,104),Lime);
        Trim(Id,Foot+V(-19,-19,100),Foot+V(19,19,106),Pale);
        const double Tip=Look==0?138.:Look==1?130.:152.;
        const Tone Low=Tint(Blue,.8),High=Tint(Blue,1.12);
        if(InStudio)
        {
            const double Tall=Tip-106.;
            Spun(Id,Foot+Lift(106.),{{16.,-.8,Ink},{18.3,1.2,Low},{18.5,3.,High},{17.3,5.,Sea},
                {15.8,6.5,Brass},{16.7,.38*Tall,Sea},{16.2,.51*Tall,Blue},{12.4,.69*Tall,Blue},
                {7.5,.8*Tall,High},{4.2,.89*Tall,Sea},{3.3,Tall,Brass},{0.,Tall+1.,Brass}},32);
            Spun(Id,Foot+Lift(Tip),{{2.8,-3.,Amber},{5.3,-.3,Brass},{5.,2.6,Brass},{3.1,5.2,Amber},{0.,6.3,Pale}},20);
            return;
        }
        if(Look==1)Spun(Id,Foot,{{17.,106.,Low},{15.4,118.,Blue},{10.,126.,Blue},{0.,Tip,High}},12);
        else Spun(Id,Foot,{{17.,106.,Low},{16.,109.,Blue},{7.8,.5*(106.+Tip),Blue},{0.,Tip,High}},12);
        Ball(Id,Foot+Lift(Tip+1.),V(4.6),Brass,8);
    }
    // A round corner of thick clay that leans into the house, with a domed head.
    void Buttress(int Id,V Foot)
    {
        Spun(Id,Foot,{{38,-20,Tint(Lime,.95)},{25,284,Lime},{25,284,Pale},{21.6,294,Pale},{14,300.4,Pale},{0,302.6,Pale}},20);
    }
    // The wall that climbs beside a flight, a merlon to each stride. It guards
    // from 66 cm above the upper tread of a stride to more than a metre below.
    void Climber(int Id,double Start,double Stride,int From,int To,double Bed,double Level,double Gain)
    {
        const FSide Outer(V(0,YOuter,0),ToStair);
        for(int K=From;K<To;++K)
        {
            const double X=Start-K*Stride,Top=Level+(K+1)*Gain+66.;
            Stop(Id,V(X-Stride,YRail,Bed),V(X,YOuter,Top));
            Trim(Id,V(X-Stride,YRail,Bed),V(X,YOuter,Top-30.),Lime);
            Trim(Id,V(X-Stride-2.,YRail-3.,Top-30.),V(X+2.,YOuter+3.,Top-23.),Blue);
            Merlons(Id,Outer,-X,Stride-X,Top-23.);
        }
    }

    // A glazed course along every floor line, in the pattern of the edition.
    void Frieze(int Id,const FSide& F,double S0,double S1,double Z)
    {
        if(!Ornate)return;
        constexpr double Tall=24.;
        Trim(Id,F,V(-1,S0+.4,Z+.4),V(3,S1-.4,Z+Tall-.4),Fired(Blue));
        const int Count=FMath::Max(1,FMath::RoundToInt((S1-S0)/46.));
        const double Pitch=(S1-S0)/Count,Mid=Z+Tall*.5;
        if(InStudio)
        {
            for(double H:{Z+2.1,Z+Tall-2.1})
                Pole(Id,F(3.,S0+1.,H),F(3.,S1-1.,H),1.06,Glassy(Pale),9);
        }
        for(int K=0;K<Count;++K)
        {
            const double S=S0+(K+.5)*Pitch;
            const Tone Mark=K%2?Pale:Sea;
            if(InStudio)
            {
                const double Width=FMath::Min(17.,Pitch*(Look==2?.26:.37));
                Inlay(Id,F,3.26,S,Mid,Width,8.,Mark);
                if(K+1<Count)
                    Spun(Id,F,V(3.2,S+.5*Pitch,Mid),{{3.9,-.6,Ink},{4.,.76,Brass},{2.8,1.4,Brass},{0.,1.8,Amber}},12);
            }
            else if(Look==0)Gem(Id,F,3.7,S,Mid,17,8,Mark);
            else if(Look==1)
            {
                const double Flip=Way(K%2);
                Facet(Id,F(3.7,S-20.,Mid-Flip*8.),F(3.7,S+20.,Mid-Flip*8.),F(3.7,S,Mid+Flip*8.),Mark);
            }
            else Star(Id,F,3.7,S,Mid,9,Mark);
        }
    }
    void Plinth(int Id,const FSide& F,double S0,double S1)
    {
        Trim(Id,F,V(-2,S0,Sunk),V(6,S1,24),Earth);
        Trim(Id,F,V(-2,S0,24),V(4,S1,30),Pale);
    }
    // Glazed tiles to the height of a table.
    void Dado(int Id,const FSide& F,double S0,double S1)
    {
        if(!Ornate)return;
        Plate(Id,F,.8,S0,S1,2,84,Blue);
        Trim(Id,F,V(-1,S0,84),V(3,S1,91),Pale);
        const int Count=FMath::Max(1,FMath::RoundToInt((S1-S0)/56.));
        const double Pitch=(S1-S0)/Count;
        for(int K=0;K<Count;++K)Gem(Id,F,1.5,S0+(K+.5)*Pitch,43,Pitch*.36,30,K%2?Sea:Pale);
    }
    // The floor above rests on round poles, which run out through the wall.
    void Poles(int Id,const FSide& F,double S0,double S1,int Count,double Z)
    {
        for(int K=0;K<Count;++K)
        {
            const double S=FMath::Lerp(S0,S1,(K+.5)/Count);
            Pole(Id,F(-6,S,Z),F(23,S,Z),7.5,Cedar,6);
        }
    }
    // One of the slabs that share a ceiling, with its poles and floor tiles.
    int Slab(double X0,double X1,double Y0,double Y1,double Top,std::initializer_list<int> Under)
    {
        const int Id=Panel(Part::Floor,Under);
        Mass(Id,V(X0,Y0,Top-24.),V(X1,Y1,Top),Tile);
        if(!Ornate)return Id;
        const int Beams=FMath::Max(2,FMath::RoundToInt((X1-X0)/112.));
        for(int K=0;K<Beams;++K)
        {
            const double X=FMath::Lerp(X0,X1,(K+.5)/Beams);
            Trim(Id,V(X-7.,Y0+2.,Top-37.),V(X+7.,Y1-2.,Top-23.5),Cedar);
        }
        const int Rows=FMath::Max(2,FMath::RoundToInt((X1-X0)/76.)),Cols=FMath::Max(2,FMath::RoundToInt((Y1-Y0)/76.));
        const FSide Deck=Flat(V(X0,Y0,Top));
        const double DX=(X1-X0)/Rows,DY=(Y1-Y0)/Cols;
        // Up runs toward -X on a flat face.
        for(int I=0;I<Rows;++I)for(int J=I%2;J<Cols;J+=2)
            Plate(Id,Deck,.8,J*DY+1.,(J+1)*DY-1.,-I*DX-1.,-(I+1)*DX+1.,Pale);
        return Id;
    }

    // How many sides a turned piece gets, by its girth. That leaves the flat of each only a few
    // millimetres off the true curve. A great jar gets a few more than the ware on a shelf. The
    // number is even, because a painted edge goes down on one corner and up again on the next.
    static bool Great(double Tall){return Tall>60.;}
    static int Spokes(double R,bool Fine=false){return 2*FMath::Clamp(int((Fine?1.9:1.75)*FMath::Sqrt(R)+.5),4,11);}

    // Lays a piece of ware from its courses, round the axis of Lie. Curve is its outline at any T.
    // Every course takes its light from the curve that it lies on and not from its neighbours, so
    // nothing jumps where a long one meets a short one. Paint changes on the clay itself, where two
    // courses share one line, so no pattern can stand off from what it is painted on.
    template<class FCurve>
    void Throw(int Id,V Foot,FQuat Lie,const FWare& Ware,FCurve&& Curve)
    {
        auto& Mesh=Kit.Art(Id);
        const V Hub=Kit.At(Foot);
        const FQuat Pose=Kit.Turn(Lie);
        int Last=0,Before=0;
        for(const FCourse& Each:Ware.Courses)
        {
            // The number of strokes around a pot is independent of the
            // fineness of its curve. Keep the broad hand of the brush.
            const int Samples=Each.Fold*(InStudio?2:1);
            const int First=Mesh.P.Num(),Corners=Each.Set && Each.Spot.X<=0.?1:Ware.Sides*Samples;
            for(int K=0;K<Corners;++K)
            {
                const double Column=double(K)/Samples;
                FVector2D Spot=Each.Spot,Aim=Each.Aim;
                if(!Each.Set)
                {
                    const double T=Each.T+Ware.Drift(Each.T,Column);
                    const FVector2D Run=Curve(T+.03)-Curve(T-.03);
                    Aim=FVector2D(Run.Y,-Run.X).GetSafeNormal();
                    Spot=Curve(T)+Aim*Each.Proud;
                    Aim.Y+=Each.Lean;
                }
                const double A=Column*Whole/Ware.Sides+Ware.Phase;
                const V Ray=Compass(A);
                Tone Painted=Each.Paint;
                if(InStudio && Corners>1)
                {
                    // Slip gathers in faint rings left by the thumb. In
                    // the glaze it runs down the face and goes translucent
                    // at the shoulder, following the same streak across
                    // the sharp edge of a painted petal.
                    const double Run=sin(3.*A+.075*Spot.Y+Ware.Phase);
                    const double Wash=cos(7.*A+.23*Run-.043*Spot.Y);
                    const double Bands=sin(.92*Spot.Y+.31*Run+.11*Wash);
                    const bool Wet=Painted.Rough<.48f;
                    Painted=Tint(Painted,.98+.046*Run+.041*Wash+Bands*(Wet?.023:.065));
                    if(Wet)
                    {
                        const double Glint=FMath::SmoothStep(.62,1.,Wash)*FMath::SmoothStep(-.34,.96,Run);
                        Painted=Blend(Painted,Glassy(Pale),.14*Glint*(.7+.3*Aim.Y));
                        Painted.Rough*=float(.94+.12*Bands-.24*Glint);
                    }
                }
                Mesh.Vertex(Hub+Pose.RotateVector(Ray*Spot.X+Lift(Spot.Y)),Pose.RotateVector(Ray*Aim.X+Lift(Aim.Y)).GetSafeNormal(),Painted);
            }
            // The corners of a plain course are shared out over those of a finer one.
            const int Fine=FMath::Max(Corners,Before);
            auto Corner=[Fine](int Start,int Count,int Step){return Start+Step*Count/Fine%Count;};
            for(int K=0;Before>0 && !Each.Cut && K<Fine;++K)
            {
                const int A=Corner(Last,Before,K),B=Corner(Last,Before,K+1),D=Corner(First,Corners,K+1),E=Corner(First,Corners,K);
                if(A!=B)Mesh.Tri(A,D,B);
                if(D!=E)Mesh.Tri(A,E,D);
            }
            Last=First;
            Before=Corners;
        }
    }
    // Reeds that the potter has pressed into the raw clay of a great jar, from the ground up to row
    // Top, where they run out under its belly. Each has a round back, and light breaks only in the
    // groove between two of them. They stand under the even columns of the ware above.
    void Reeds(int Id,V Foot,const FThrown& Clay,double Top,double Line,const FWare& Ware,const Tone& Body)
    {
        // How far up each ring lies, and how deep the grooves are there.
        static constexpr double Rings[][2]={{0.,0.},{.14,.7},{.36,1.},{.6,1.},{.82,.7},{1.,0.}};
        const int Cuts=InStudio?9:5;
        auto& Mesh=Kit.Art(Id);
        const int Count=Ware.Sides/2,Around=Count*Cuts,Base=Mesh.P.Num();
        for(int J=0;J<int(UE_ARRAY_COUNT(Rings));++J)
        {
            const double T=Top*Rings[J][0],Deep=.075*Rings[J][1];
            const FVector2D Spot=Clay.At(T),Aim=Clay.Aim(T);
            for(int K=0;K<Around;++K)
            {
                // From -1 in one groove over the back of a reed to 1 in the next.
                const double U=2.*(K%Cuts)/(Cuts-1.)-1.,A=(K/Cuts+.5*U)*Whole/Count+Ware.Phase;
                const V Ray=Compass(A),Normal=(Ray+Compass(A+Quarter)*(.45*Deep*U*Count))*Aim.X+Lift(Aim.Y);
                Mesh.Vertex(Kit.At(Foot+Ray*(Spot.X*(1.-Deep*U*U))+Lift(Spot.Y)),Kit.Heading.RotateVector(Normal.GetSafeNormal()),
                    Tint(Body,(.8+.2*T/Line)*(1.03-2.6*Deep*U*U)));
                if(!J || K%Cuts==Cuts-1)continue;
                const int High=Base+J*Around+K,Low=High-Around;
                Mesh.Tri(Low,High+1,Low+1);
                Mesh.Tri(Low,High,High+1);
            }
        }
    }

    // One handle of an amphora. It is a flat strap that is pulled out of the neck, bent over and
    // pressed on to the shoulder. That of a great jar keeps the groove of the thumb down its back.
    // Both of its ends follow the clay round, a little below the surface, so no gap shows at their
    // sides and nothing comes out into the throat. Skin gives the reach of the pot at any height.
    template<class FSkin>
    void Ear(int Id,V Foot,double Tall,double R,double Bearing,Tone Glaze,bool Fine,const FWare& Ware,FSkin&& Skin)
    {
        static constexpr double Loop[][2]={{.36,.907},{.55,.946},{.78,.937},{.905,.879},{.89,.81},{.79,.768}};
        // Its section, by shares of the half width to the side and of the thickness over the middle.
        static constexpr double Grooved[][2]={{1.,0.},{.62,.92},{0.,.42},{-.62,.92},{-1.,0.},{-.5,-.9},{.5,-.9}};
        static constexpr double Plain[][2]={{1.,0.},{.52,.9},{-.52,.9},{-1.,0.},{0.,-1.}};
        static constexpr double Rolled[][2]={{1.,0.},{.95,.46},{.73,.92},{.42,.95},{.19,.58},{0.,.47},
            {-.19,.58},{-.42,.95},{-.73,.92},{-.95,.46},{-1.,0.},{-.87,-.6},{-.48,-.92},{0.,-1.},{.48,-.92},{.87,-.6}};
        const double (*Section)[2]=InStudio?Rolled:Fine?Grooved:Plain;
        auto& Mesh=Kit.Art(Id);
        const V Ray=Compass(Bearing),Side=Compass(Bearing+Quarter);
        const int Rings=InStudio?(Fine?20:14):Fine?10:8;
        const int Cuts=InStudio?int(UE_ARRAY_COUNT(Rolled)):Fine?int(UE_ARRAY_COUNT(Grooved)):int(UE_ARRAY_COUNT(Plain)),Base=Mesh.P.Num();
        const double Slice=Whole/(Ware.Sides*(InStudio?2:1)),Sink=.018*R+.04;
        for(int J=0;J<Rings;++J)
        {
            // It is widest and thickest where the thumb has pressed it on.
            const double T=5.*J/(Rings-1),Press=FMath::Square(.4*T-1.),Broad=.095*R*(1.+.5*Press),Thick=.052*R*(1.+.3*Press);
            const FVector2D Here=Through(Loop,T),Run=Through(Loop,T+.1)-Through(Loop,T-.1);
            const V Ahead=(Ray*(Run.X*R)+Lift(Run.Y*Tall)).GetSafeNormal(),Over=Ahead^Side;
            for(int K=0;K<Cuts;++K)
            {
                const double C=Section[K][0],S=Section[K][1];
                V Spot=Ray*(Here.X*R)+Lift(Here.Y*Tall)+Side*(C*Broad)+Over*(S*Thick),Out=Side*(.55*C)+Over*S;
                if(J==0 || J==Rings-1)
                {
                    // On the flat of the pot that lies there, and lit half like the clay.
                    const double Reach=Skin(Spot.Z),A=Bearing+FMath::Asin(FMath::Clamp(C*Broad/Reach,-.9,.9));
                    const double Off=A-Ware.Phase-Slice*(FMath::FloorToDouble((A-Ware.Phase)/Slice)+.5);
                    Spot=Compass(A)*(Reach*cos(.5*Slice)/cos(Off)-Sink)+Lift(Spot.Z);
                    Out=Out.GetSafeNormal()+Compass(A)*.8;
                }
                const Tone Coat=InStudio && K==5?Blend(Glaze,Pale,Fine?.62:.33):Glaze;
                Mesh.Vertex(Kit.At(Foot+Spot),Kit.Heading.RotateVector(Out.GetSafeNormal()),Tint(Coat,.96+.14*S));
                if(!J)continue;
                const int Next=(K+1)%Cuts,Low=Base+(J-1)*Cuts,High=Low+Cuts;
                Mesh.Tri(Low+K,High+Next,Low+Next);
                Mesh.Tri(Low+K,High+K,High+Next);
            }
        }
    }
    // Thrown ware: 0 amphora, 1 round jar, 2 bottle, 3 bowl. The glaze runs from the lip
    // down to row Dip, where it pools along a wandering edge, and raw clay shows below
    // it. A Dip of 5 is a jar that is still on the wheel, all in one clay, with the soft
    // ridges that the potter's fingers leave. An amphora has a handle at Ears and another
    // across from it. Blue ware, pale ware and every large jar have a band of brushwork. Any other
    // glazed piece has its lip dipped in a second paint, and raw ware has a groove turned into it.
    void Pot(int Id,V Foot,double Tall,double R,int Shape,Tone Body,Tone Glaze,int Dip=2,double Ears=Quarter)
    {
        if(!Ornate)return;
        const bool Bowl=Shape==3,Wet=Dip==5,Huge=Great(Tall),Fine=Huge || Wet;
        // What is all clay and slip still dries on its rack, and waits for the fire and the brush.
        const bool Raw=!Fine && (Body.Color==Slip.Color || Glaze.Color==Slip.Color);
        const bool Painted=!Wet && !Raw && R>=8. && (Tall>50. || Glaze.Color==Blue.Color || Glaze.Color==Pale.Color);
        // A pot on the wheel has no foot yet, a cup is too small for one, and a jar that is let
        // into the ground does not show it. A great one of those has reeds instead, up to row Reed.
        const bool Footed=Foot.Z>=0. && !Wet && !(Bowl && R<8.),Reeded=Huge && Foot.Z<0.;
        constexpr double Reed=1.7;
        const Tone Coat=Wet?Body:Raw?Glaze:Glassy(Glaze);
        // The row where the glaze ends on the ware of a shelf, for each shape and every Dip.
        static constexpr double Pools[][4]={{0.,1.,2.3,3.},{0.,1.2,2.,3.2},{0.,1.2,2.,3.2},{0.,1.,2.,3.}};
        const double Line=Wet?0.:Huge?Dip:Pools[Shape][Dip],Base=Thrown[Shape][0][0]*R;
        const FThrown Clay(Shape,Tall,R,Footed && !Bowl?.028*Tall+.45:0.);
        FWare Ware(Spokes(R,Fine)+(Wet?2:0),5.,.13*Foot.X+.21*Foot.Y);
        // Glaze is so thick where it ends that it stands out of the clay: on a great jar in a bead, as far
        // up as row Crest, and on the ware of a shelf in a thin roll. Thick is how far it stands out, and
        // Up how much higher that is, in cm. Pace is how many of those the outline has to a row. Slip
        // soaks in and leaves no edge.
        const bool Rolled=Line>0. && (Fine || (!Raw && R>=8.));
        const double Thick=Fine?.85:.014*R+.08,Up=Fine?1.5:2.4*Thick;
        const double Pace=10.*FVector2D::Distance(Clay.At(Line),Clay.At(Line+.1)),Crest=Fine && Line>0.?Line+3.4/Pace:-1.;

        // A brush carries cobalt on a light ground and pale clay on a dark one, which is as glossy as the
        // glaze it goes on. Where that only covers the shoulder, it paints on the raw clay below.
        auto Brush=[&](const Tone& Ground)->Tone {return Ground.Color.G>.2f?Ink:Ground.Rough<.5f?Glassy(Pale):Pale;};
        const bool Below=Line>2.5;
        double Between=0.;
        auto Band=[&]
        {
            // The rows that have room for it on each shape.
            static constexpr double Zones[][2]={{2.62,3.72},{2.42,3.5},{2.3,3.2},{2.7,4.2}};
            const Tone Ground=Below?Body:Coat,Stroke=Brush(Ground);
            const double From=Below?1.85:Zones[Shape][0],Span=(Below?2.7:Zones[Shape][1])-From,Mid=From+.5*Span;
            // Every shape, shelf and edition has another turn of petals, lozenges and waves.
            const int Kind=(Shape+Look+int(Foot.Z/50.))%3;
            if(Kind==0 && Shape==2)
            {
                // On a bottle the petals climb up the neck.
                Ware.Hems.Add({From,Stroke});
                Ware.Hems.Add({From+.64*Span,Ground,-.36*Span,EBeat::Petals});
            }
            else if(Kind==0)
            {
                Ware.Hems.Add({From+.36*Span,Stroke,.36*Span,EBeat::Petals});
                Ware.Hems.Add({From+Span,Ground});
            }
            else if(Kind==1)
            {
                // The lozenges hang together by a thin line.
                Ware.Hems.Add({Mid-.21*Span-.035,Stroke,.21*Span,EBeat::Points});
                Ware.Hems.Add({Mid+.21*Span+.035,Ground,-.21*Span,EBeat::Points});
            }
            else
            {
                Ware.Hems.Add({Mid-.15*Span,Stroke,.3*Span,EBeat::Waves});
                Ware.Hems.Add({Mid+.15*Span,Ground,.3*Span,EBeat::Waves});
            }
            // Petals and lozenges are tall enough to need a course between their edges.
            const int Upper=Ware.Hems.Num()-1;
            if(Kind<2)Between=.5*(Ware.Hems[Upper-1].T+Ware.Hems[Upper].T);
        };
        if(Reeded)Ware.Hems.Add({Reed,Body});
        if(Painted && Below)Band();
        if(Line>0.)Ware.Hems.Add({Line,Coat,1.,EBeat::Run});
        if(Crest>0.)Ware.Hems.Add({Crest,Coat,1.,EBeat::Run});
        if(Painted && !Below)Band();
        if(!Painted && !Raw && !Wet && R>=8.)Ware.Hems.Add({Bowl?4.2:4.45,Brush(Coat)});

        auto Rows=Clay.Rings(Line,InStudio?1.56:1.);
        if(Wet)
        {
            // Below the shoulder they are evenly spaced, one to each side of a ridge.
            for(int J=Rows.Num()-1;J>=0;--J)if(Rows[J]<3.)Rows.RemoveAt(J);
            for(int J=7;J>=0;--J)Rows.Insert(.4*J,0);
        }
        // Every other edge takes the place of the rows that are close to it.
        auto Slot=[&](double T,double Clear)
        {
            Rows.RemoveAll([&](double Old){return Old>0. && Old<5. && Old!=Line && FMath::Abs(Old-T)<Clear;});
            Rows.Add(T);
        };
        for(const FHem& Each:Ware.Hems)if(Each.T!=Line)Slot(Each.T,.2);
        if(Between>0.)Slot(Between,.12);
        // Where the groove runs on each shape of raw ware.
        static constexpr double Grooves[]={2.6,2.6,1.5,3.4};
        const double Groove=Raw && Dip<3?Grooves[Shape]:-1.;
        if(Groove>0.)
        {
            Slot(Groove,.3);
            Rows.Add(Groove-.1);
            Rows.Add(Groove+.1);
        }
        if(Reeded)Rows.RemoveAll([&](double T){return T<Reed;});
        Rows.Sort();
        // An edge that swings far out, or that has pushed a row aside, can leave the outline cutting
        // a corner, above all in a neck. One more course brings it back to its curve.
        for(int J=Rows.Num()-2;J>=0 && !Wet;--J)
        {
            double Sag=0.;
            for(const double Column:{0.,1.,3.})
            {
                const double A=Rows[J]+Ware.Drift(Rows[J],Column),B=Rows[J+1]+Ware.Drift(Rows[J+1],Column);
                const FVector2D Start=Clay.At(A),Run=(Clay.At(B)-Start).GetSafeNormal(),Off=Clay.At(.5*(A+B))-Start;
                Sag=FMath::Max(Sag,FMath::Abs(Off.X*Run.Y-Off.Y*Run.X));
            }
            if(Sag>(InStudio?.19:.5))Rows.Insert(.5*(Rows[J]+Rows[J+1]),J+1);
        }

        if(Footed)Ware.Put(FVector2D((Bowl?.93:1.1)*Base,0.),Bowl?FVector2D(.6,-.8):FVector2D(.97,.24),Tint(Line>0.?Body:Coat,.78));
        if(Reeded)Reeds(Id,Foot,Clay,Reed,Line,Ware,Body);
        Tone Paint=Line>0.?Body:Coat;
        bool Glazed=Line<=0.;
        for(int J=0,Next=0;J<Rows.Num();++J)
        {
            const double T=Rows[J],Ridge=Wet && T<3.?J%2-.5:0.,Deep=Groove>0.?FMath::Max(0.,1.-10.*FMath::Abs(T-Groove)):0.;
            // Clay is paler as it leaves the foot, and glaze thins toward the lip.
            auto Gain=[&]{return Glazed?.84+.056*T:.8+.2*T/Line;};
            if(!J && Footed)
            {
                // A jar draws in over its foot. That of a bowl is upright and rounded off below.
                Ware.Put(Bowl?FVector2D(1.03*Base,.3+.015*Tall):Clay.At(T),
                    Bowl?FVector2D(.99,-.14):(Clay.Aim(T)+FVector2D(.97,.24)).GetSafeNormal(),Tint(Paint,Gain()));
                continue;
            }
            const FHem* Hem=Next<Ware.Hems.Num() && Ware.Hems[Next].T==T?&Ware.Hems[Next++]:nullptr;
            // Reeds and the lip of a bowl are finer than the body, and this course joins on to them.
            const int Fold=(Bowl && T==5.) || (Reeded && T==Reed)?2:Hem?Hem->Fold():1;
            FCourse Each{T,Tint(Paint,Gain()+.09*Ridge-.26*Deep),Fold};
            Each.Proud=T==Crest?.15:.7*Ridge-.42*Deep;
            Each.Lean=T==Crest?.2:Groove>0. && FMath::Abs(T-Groove)<.15?4.*(Groove-T):0.;
            Ware.Courses.Add(Each);
            // From here on it is glazed, even if that is the same clay once more.
            if(T==Line)Glazed=true;
            if(!Hem || Hem->Above.Color==Paint.Color)continue;
            const bool Bead=T==Line && Rolled;
            Paint=Hem->Above;
            // The edge curls under, so light breaks only where the clay ends.
            Ware.Courses.Add({T,Tint(Paint,Bead?.7:Gain()),Fold,true,0.,Bead?-.6:0.});
            if(Bead)
            {
                // Allow the raised edge to finish before the next turn of the wheel.
                const double Roll=InStudio && J+1<Rows.Num()?FMath::Min(Up/Pace,.78*(Rows[J+1]-T)):Up/Pace;
                Ware.Courses.Add({T+Roll,Tint(Paint,Fine?1.08:1.04),1,false,Thick,-.05});
            }
        }
        // The lip turns over in a roll, which catches the light on top. Its outline is rounder than the
        // body, because people look down on most of these.
        static constexpr double Slight[]={1.1,2.2},Full[]={.8,1.6,2.5};
        static constexpr double Curled[]={.46,.95,1.47,2.,2.51,2.83};
        TConstArrayView<double> Turns=Slight;
        if(InStudio)Turns=Curled;
        else if(Fine)Turns=Full;
        for(const double Turn:Turns)
        {
            Tone Rim=Tint(Paint,Bowl?1.14:1.1);
            if(InStudio && !Raw && !Wet)
            {
                const double Shine=FMath::Square(sin(Turn));
                Rim=Blend(Rim,Glassy(Pale),Shine*(Painted?.48:.24));
                if(Painted && Turn==Curled[1])Rim=Brass;
            }
            Ware.Put(Clay.Lip(Turn),Clay.Brink(Turn),Rim,Bowl || Turn==Turns[0]?2:1);
        }
        const double Over=Turns[Turns.Num()-1];
        const FVector2D Edge=Clay.Lip(Over);
        if(!Bowl)
        {
            const double Pit=(Fine?.6:Shape==2?.78:.68)*Tall;
            // Behind the lip of a jar the neck goes on down. That of a bottle is too narrow to show.
            if(Shape<2)Ware.Put(FVector2D(.8*Thrown[Shape][4][0]*R,.9*Tall),FVector2D(Pit-Edge.Y,Edge.X).GetSafeNormal(),Tint(Paint,Wet?.74:.5));
            // Whoever looks into a jar sees no lid, but a throat that is lost in the dark.
            Ware.Put(FVector2D(0.,Pit),FVector2D(0.,1.),Wet?Blend(Body,Soot,.8):Soot);
        }
        Throw(Id,Foot,FQuat::Identity,Ware,[&](double T){return Clay.At(T);});
        if(Bowl)
        {
            // The inside goes on from the edge of the lip, and a painted bowl has a star on its floor.
            static constexpr double Inner[][2]={{.95,.92},{.8,.62},{.44,.28},{0.,.19}};
            const Tone Floored=Painted?Brush(Coat):Coat;
            FWare Within(Ware.Sides,3.,Ware.Phase);
            Within.Put(Edge,Clay.Brink(Over),Tint(Coat,1.1),2);
            Within.Courses.Add({1.,Tint(Coat,.84)});
            if(Painted)
            {
                Within.Hems.Add({1.72,Floored,.5,EBeat::Points});
                Within.Courses.Add({1.72,Tint(Coat,.74)});
                Within.Courses.Add({1.72,Tint(Floored,.88),1,true});
            }
            else if(R>=8.)Within.Courses.Add({2.,Tint(Coat,.68)});
            Within.Put(FVector2D(0.,.19*Tall),FVector2D(0.,1.),Tint(Floored,Painted?.8:.62));
            Throw(Id,Foot,FQuat::Identity,Within,[&](double T){return Through(Inner,T)*FVector2D(Thrown[Shape][5][0]*R,Tall);});
        }
        if(Shape)return;
        for(const int K:{0,1})
        {
            const double Bearing=Ears+K*UE_DOUBLE_PI,Column=(Bearing-Ware.Phase)*Ware.Sides/Whole;
            // How far out the clay is there at a height, between the courses that it really has.
            auto Skin=[&](double Z)
            {
                FVector2D Low=Clay.At(0.);
                for(const FCourse& Each:Ware.Courses)
                {
                    if(Each.Set)continue;
                    const FVector2D High=Clay.At(Each.T+Ware.Drift(Each.T,Column));
                    if(High.Y>Z)return FMath::Lerp(Low.X,High.X,FMath::Clamp((Z-Low.Y)/FMath::Max(High.Y-Low.Y,.01),0.,1.));
                    Low=High;
                }
                return Low.X;
            };
            Ear(Id,Foot,Tall,R,Bearing,Coat,Fine,Ware,Skin);
        }
    }
    // A raised band round such a pot, between two heights over its foot. It is thick enough to
    // lie over the edge of the glaze, and both of its edges run into the clay.
    void Girdle(int Id,V Foot,double Tall,double R,int Shape,double Lo,double Hi,Tone Paint)
    {
        auto Skin=[&](double Z){return Swell(Shape,Z/Tall)*R;};
        Spun(Id,Foot,{{Skin(Lo)-1.,Lo,Tint(Paint,.8)},{Skin(Lo+1.6)+1.8,Lo+1.6,Paint},{Skin(Hi-1.6)+1.8,Hi-1.6,Tint(Paint,1.04)},
            {Skin(Hi)-1.,Hi,Tint(Paint,1.06)}},Spokes(R,Great(Tall))*(InStudio?2:1));
    }
    // A glazed plate hung on a wall, with a rolled rim, a broad flange and a floor that lies one soft
    // step deeper. The second paint fills the floor and shines out over the flange in rays or petals,
    // and a star of the first lies in the middle of it. It is seen face on and gets more sides than a
    // jar of that girth. Its back runs into the wall.
    void Dish(int Id,const FSide& F,double S,double Z,double R,Tone Glaze,Tone Mark)
    {
        if(!Ornate)return;
        Glaze=Glassy(Glaze);
        Mark=Glassy(Mark);
        // Its face from the rim to the middle, by shares of the radius and in cm off the wall.
        static constexpr double Face[][2]={{.95,4.65},{.8,3.85},{.64,3.3},{.5,2.1},{.26,1.55},{0.,1.45}};
        const EBeat Beat=Look==1?EBeat::Petals:EBeat::Points;
        // The quarter turn puts the tip of a ray at the top.
        FWare Ware(2*FMath::Clamp(int(2.4*FMath::Sqrt(R)+.5),8,11),5.,Quarter);
        Ware.Hems.Add({1.3,Mark,.68,Beat});
        Ware.Hems.Add({2.5,Mark});
        Ware.Hems.Add({3.74,Glaze,.6,Beat});
        const int Fold=Ware.Hems[0].Fold();
        Ware.Put(FVector2D(.7*R,-.4),FVector2D(.6,-.8),Tint(Glaze,.7));
        Ware.Put(FVector2D(R,4.1),FVector2D(.99,.1),Glaze);
        Ware.Put(FVector2D(.975*R,4.8),FVector2D(.12,.99),Tint(Glaze,1.14));
        Ware.Courses.Add({1.3,Tint(Glaze,.93),Fold});
        Ware.Courses.Add({1.3,Tint(Mark,.98),Fold,true});
        Ware.Courses.Add({2.5,Tint(Mark,.84)});
        Ware.Courses.Add({3.74,Mark,Fold});
        Ware.Courses.Add({3.74,Tint(Glaze,1.04),Fold,true});
        Ware.Put(FVector2D(0.,1.45),FVector2D(0.,1.),Tint(Glaze,1.12));
        Throw(Id,F(0.,S,Z),F.Turn*FQuat(.5,.5,.5,.5),Ware,[&](double T){return Through(Face,T)*FVector2D(R,1.);});
    }
    // Every lamp hangs from a hook on the panel that holds it. Its tassel ends
    // Drop+3.2*R below the hook. It has the paints and the light of the lantern in every
    // town, but is turned in smooth pieces that take fewer corners.
    void Lantern(int Id,V Hook,double Drop,double R)
    {
        if(!Ornate)return;
        constexpr uint32 Hue=0xff8f3a;
        constexpr int Sides=10;
        const V Heart=Hook-Lift(Drop+1.3*R),Cord[]={Hook,Heart+Lift(1.3*R)};
        Strand(Id,Cord,1.4,Plum,4);
        const Reef::C Red=Reef::Dye(Hue,.62f);
        const Tone Husk(Red),Warm(FMath::Lerp(Red,Reef::Dye(0xffb840,1.f),.66f)),Crest(FMath::Lerp(Red,Reef::Dye(0xffce6a,1.f),.43f));
        const Tone Gold(0xfbd67d,.26f,.58f,1.f),Frame(0x552837,.44f,.49f);
        if(InStudio)
        {
            // Eight blown-glass lights in one pierced case. Each pane
            // swells between its copper ribs and darkens under the hat.
            const Tone Glow(0xffda72,.32f,.04f,2.85f),Ruby(0xc43428,.29f,.07f,.81f);
            Patch(Id,16,48,[&](int J,int K)
            {
                const double A=-K*Whole/48.,U=J/16.,T=2.*U-1.,Full=sin(UE_DOUBLE_PI*U);
                const double Rad=.55+.43*pow(FMath::Max(0.,Full),.69)+.071*Full*FMath::Square(sin(4.*A));
                return Heart+Compass(A)*(Rad*R)+Lift(1.16*T*R);
            },[&](int J,int K)
            {
                if(K%6==0)return J%4==0?Gold:Frame;
                const double High=sin(J*UE_DOUBLE_PI/16.),Flute=FMath::Square(sin(K*Whole/12.));
                const Tone Belly=Blend(Ruby,Crest,.15+.8*High);
                return Blend(Belly,Glow,High*High*(.27+.69*Flute));
            },true);
            for(double S:{-1.,1.})
            {
                const double Z=.88*S*R;
                Spun(Id,Heart+Lift(Z),{{.73*R,-.082*R,Frame},{.836*R,-.058*R,Frame},{.863*R,-.016*R,Gold},
                    {.863*R,.026*R,Gold},{.829*R,.064*R,Brass},{.73*R,.086*R,Frame}},32);
            }
            Spun(Id,Heart,{{0.,-1.28*R,Frame},{.42*R,-1.27*R,Ink},{.61*R,-1.19*R,Brass},
                {.677*R,-1.1*R,Gold},{.686*R,-1.034*R,Frame},{.61*R,-.985*R,Ruby}},32);
            Spun(Id,Heart,{{0.,-1.86*R,Gold},{.116*R,-1.8*R,Gold},{.174*R,-1.67*R,Sea},
                {.149*R,-1.57*R,Blue},{.064*R,-1.46*R,Brass},{.193*R,-1.31*R,Gold},{.12*R,-1.21*R,Frame}},18);
            Spun(Id,Heart,{{.54*R,1.04*R,Frame},{.99*R,1.027*R,Tint(Brass,.62)},
                {1.041*R,1.08*R,Brass},{1.024*R,1.144*R,Gold},{.83*R,1.19*R,Blue},
                {.57*R,1.27*R,Sea},{.36*R,1.38*R,Ink},{.29*R,1.46*R,Brass},
                {.21*R,1.58*R,Gold},{0.,1.61*R,Frame}},32);
        }
        else
        {
            Spun(Id,Heart,{{.54*R,-1.19*R,Husk},{.93*R,-.84*R,Blend(Husk,Warm,.5)},{R,-.05*R,Warm},{.93*R,.78*R,Blend(Husk,Crest,.6)},{.5*R,1.14*R,Husk}},Sides);
            Spun(Id,Heart,{{0.,-1.25*R,Frame},{.6*R,-1.21*R,Frame},{.61*R,-1.06*R,Tint(Frame,1.3)}},Sides);
            Spun(Id,Heart,{{.61*R,1.05*R,Tint(Frame,.8)},{.6*R,1.2*R,Frame}},Sides);
            for(const double S:{-1.,1.})Spun(Id,Heart,{{.95*R,(.86*S-.05)*R,Gold},{.95*R,(.86*S+.05)*R,Gold}},Sides);
            Spun(Id,Heart,{{0.,-1.86*R,Gold},{.13*R,-1.74*R,Gold},{.07*R,-1.42*R,Gold},{.11*R,-1.22*R,Gold}},6);
            Spun(Id,Heart,{{1.02*R,1.1*R,Tint(Brass,.8)},{.99*R,1.16*R,Brass},{.46*R,1.35*R,Brass},{.16*R,1.62*R,Tint(Brass,1.1)}},Sides);
        }
        Kit.Kindle(Id,Kit.At(Heart),R,Hue);
    }
    // A woven rug on any face, with its medallions along the longer way.
    void Weave(int Id,const FSide& F,double Out,double S0,double S1,double Z0,double Z1,Tone Field,Tone Border)
    {
        if(!Ornate)return;
        Field=Woven(Field);
        Border=Woven(Border);
        const double S=(S0+S1)*.5,Z=(Z0+Z1)*.5,A=(S1-S0)*.5,B=(Z1-Z0)*.5;
        Plate(Id,F,Out,S-A,S+A,Z-B,Z+B,Border);
        Plate(Id,F,Out+.5,S-A+6.,S+A-6.,Z-B+6.,Z+B-6.,Linen);
        Plate(Id,F,Out+1.,S-A+9.,S+A-9.,Z-B+9.,Z+B-9.,Field);
        const bool Tall=B>A;
        const double Long=Tall?B:A,Short=Tall?A:B,R=FMath::Min(Short*.6,Long*.27);
        for(const int K:{-1,0,1})
        {
            const double Q=K*Long*.56,Sq=S+(Tall?0.:Q),Zq=Z+(Tall?Q:0.);
            Gem(Id,F,Out+1.5,Sq,Zq,R,R,K?Border:Linen);
            Gem(Id,F,Out+2.,Sq,Zq,R*.62,R*.62,K?Linen:Border);
            Gem(Id,F,Out+2.5,Sq,Zq,R*.28,R*.28,Field);
        }
        const int Knots=FMath::Max(4,FMath::RoundToInt(Short/6.));
        for(const double End:{-1.,1.})for(int K=0;K<Knots;++K)
        {
            const double Q=((K+.5)/Knots*2.-1.)*(Short-2.);
            if(Tall)Plate(Id,F,Out,S+Q-1.7,S+Q+1.7,Z+End*B,Z+End*(B+7.),Linen);
            else Plate(Id,F,Out,S+End*A,S+End*(A+7.),Z+Q-1.7,Z+Q+1.7,Linen);
        }
    }
    // One round lobe of a hem, hung from L to R. Brow is how the light falls along its
    // top, where it rolls over from the cloth above.
    void Scallop(int Id,V L,V R,double Drop,V Brow,Tone Paint)
    {
        auto& Mesh=Kit.Art(Id);
        const V Along=(R-L).GetSafeNormal(),Ahead=Along^V::UpVector;
        const int Base=Mesh.P.Num();
        auto Put=[&](double S,double Down,V Normal,double Gain)
        {
            Mesh.Vertex(Kit.At(FMath::Lerp(L,R,S)-Lift(Down*Drop)),Kit.Heading.RotateVector((Normal+Along*(.8*(S-.5))).GetSafeNormal()),Tint(Paint,Gain));
        };
        for(const double S:{0.,.5,1.})Put(S,0.,Brow,1.);
        Put(.15,.68,Ahead,.94);
        Put(.5,1.,Ahead,.98);
        Put(.85,.68,Ahead,.94);
        Mesh.Tri(Base,Base+1,Base+3);
        Mesh.Tri(Base+3,Base+1,Base+4);
        Mesh.Tri(Base+1,Base+5,Base+4);
        Mesh.Tri(Base+1,Base+2,Base+5);
    }
    // Striped cloth from a high edge to a low one, with a scalloped hem. Each stripe
    // swells a little between its seams and rolls over the edge into its own lobe.
    void Awning(int Id,V HighA,V HighB,V LowA,V LowB,double Sag,int Stripes,double Hem,Tone Odd,Tone Even)
    {
        if(!Ornate)return;
        auto On=[&](double S,double T)
        {
            return FMath::Lerp(FMath::Lerp(HighA,HighB,S),FMath::Lerp(LowA,LowB,S),T)-Lift(4.*Sag*T*(1.-T));
        };
        const V Along=(HighB-HighA).GetSafeNormal(),Sky=((LowA-HighA)^Along).GetSafeNormal(),Brow=(Sky+(Along^V::UpVector)*1.2).GetSafeNormal();
        const double Puff=.06*(HighB-HighA).Size()/Stripes;
        auto& Mesh=Kit.Art(Id);
        for(int J=0;J<Stripes;++J)
        {
            // How far down it is, and how full. It is drawn flat along both rails.
            static constexpr double Rows[][2]={{0.,0.},{.5,1.},{.94,.8},{1.,0.}};
            const Tone Paint=J%2?Even:Odd;
            const int Base=Mesh.P.Num();
            for(int Row=0;Row<4;++Row)for(int K=0;K<3;++K)
            {
                const V Normal=(Row==3?Brow:Sky)+Along*(.26*(K-1));
                const V Spot=On((J+.5*K)/Stripes,Rows[Row][0])+Sky*(K==1?Puff*Rows[Row][1]:0.);
                Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector(Normal.GetSafeNormal()),Tint(Paint,K==1?1.03:.93));
                if(!Row || !K)continue;
                const int Here=Base+Row*3+K,Above=Here-3;
                Mesh.Tri(Above-1,Here,Here-1);
                Mesh.Tri(Above-1,Above,Here);
            }
            Scallop(Id,On(double(J)/Stripes,1.),On(double(J+1)/Stripes,1.),Hem,Brow,Paint);
        }
    }
    // A paper flower: three bracts round a deep throat, cupped, with tips that curl back.
    // It looks along Aim. Out is the way that the climber bulges there.
    void Bloom(int Id,V Heart,V Aim,V Out,double R,double Spin,Tone Paint,bool Fine)
    {
        auto& Mesh=Kit.Art(Id);
        const V Side=(Aim^(FMath::Abs(Aim.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal(),Over=Aim^Side;
        const int Base=Mesh.P.Num(),Points=Fine?12:6;
        auto Put=[&](double Around,double Reach,double Rise,double Lean,double Gain)
        {
            const V Spoke=Side*cos(Around)+Over*sin(Around);
            Mesh.Vertex(Kit.At(Heart+(Spoke*Reach+Aim*Rise)*R),Kit.Heading.RotateVector((Aim+Spoke*Lean+Out*.4).GetSafeNormal()),Tint(Paint,Gain));
        };
        Put(0.,0.,-.17,0.,.64);
        for(int J=0;J<3;++J)
        {
            // No two bracts are quite as long.
            const double A=Spin+J*Whole/3.,Long=1.+.09*sin(2.3*Spin+2.*J);
            Put(A-Whole/6.,Fine?.36:.5,-.03,-.5,Fine?.8:.9);
            if(Fine)Put(A-.56,.8*Long,.17,-.14,1.12);
            Put(A,1.06*Long,Fine?.08:.14,.3,1.26);
            if(Fine)Put(A+.56,.8*Long,.17,-.14,1.05);
        }
        for(int J=0;J<Points;++J)Mesh.Tri(Base,Base+1+(J+1)%Points,Base+1+J);
    }
    // A leaf folded along its midrib, which bows over toward the tip.
    void Vane(int Id,V Heart,V Along,V Aim,V Out,double R,Tone Paint,bool Fine)
    {
        auto& Mesh=Kit.Art(Id);
        const V Left=Aim^Along;
        const int Base=Mesh.P.Num();
        // U runs from the stalk at -1 to the tip at 1, and S from hem to hem.
        auto Put=[&](double U,double S,double Half,double Gain)
        {
            const V Spot=Along*U+Left*(S*Half)+Aim*(.16-.2*U*U+.14*FMath::Abs(S));
            Mesh.Vertex(Kit.At(Heart+Spot*R),Kit.Heading.RotateVector((Aim+Along*(.4*U)-Left*(.42*S)+Out*.4).GetSafeNormal()),Tint(Paint,Gain));
        };
        Put(-1.,0.,0.,.76);
        for(int J=0;J<(Fine?2:1);++J)
        {
            const double U=Fine?(J?.32:-.4):-.12,Half=Fine?(J?.46:.56):.6;
            Put(U,1.,Half,1.);
            Put(U,0.,Half,1.2);
            Put(U,-1.,Half,.84);
        }
        Put(1.,0.,0.,1.08);
        const int Tip=Mesh.P.Num()-1,Rib=Tip-2;
        Mesh.Tri(Base,Base+1,Base+2);
        Mesh.Tri(Base,Base+2,Base+3);
        if(Fine)
        {
            Mesh.Tri(Base+2,Base+1,Base+4);
            Mesh.Tri(Base+2,Base+4,Base+5);
            Mesh.Tri(Base+2,Base+5,Base+6);
            Mesh.Tri(Base+2,Base+6,Base+3);
        }
        Mesh.Tri(Rib,Rib-1,Tip);
        Mesh.Tri(Rib,Tip,Rib+1);
    }
    // Paper blossom and leaves, scattered along a line. They look more or less away from
    // it, so light falls on the whole climber as one soft mass. What hangs out of reach
    // over the nearest floor is cut more simply.
    void Blossom(int Id,V From,V To,V Spread,int Count)
    {
        if(!Ornate)return;
        for(int K=0;K<Count;++K)
        {
            const double T=Grain.FRand(),Loose=Grain.FRandRange(.25f,1.f);
            const V Stray=Grain.GetUnitVector()*Spread*Loose,Spot=FMath::Lerp(From,To,T)+Stray;
            const V Face=Grain.GetUnitVector(),Out=Stray.GetSafeNormal(),Aim=(Out*.9+Face*.75+Lift(.2)).GetSafeNormal();
            const bool Green=K%3==0;
            const double R=Green?Grain.FRandRange(11.f,18.f):Grain.FRandRange(8.f,14.f);
            const Tone Paint=Green?(K%2?Frond:Sprig):Tint(Petal,Grain.FRandRange(.78f,1.22f));
            const bool Fine=Spot.Z-(Spot.Z<One?0.:Spot.Z<Two?One:Two)<225.;
            if(!Green)
            {
                Bloom(Id,Spot,Aim,Out,R,2.4*K,Paint,Fine);
                continue;
            }
            // Leaves trail outward and down.
            const V Side=(Aim^V(.31,.53,.79)).GetSafeNormal();
            Vane(Id,Spot,(Side|(Out-Lift(.5)))<0.?-Side:Side,Aim,Out,R,Paint,Fine);
        }
    }
    // Pennants and small lamps on a cord. It is cut when either end breaks, and
    // it never gets in anybody's way.
    void Garland(int First,int Second,V From,V To,double Sag,int Count)
    {
        const int Id=Kit.Tether(First,Second);
        if(!Ornate)return;
        auto Cord=[&](double T){return FMath::Lerp(From,To,T)-Lift(4.*Sag*T*(1.-T));};
        V Path[17];
        for(int K=0;K<17;++K)Path[K]=Cord(K/16.);
        Strand(Id,Path,1.1,Plum,3);
        const Tone Dyes[]={Cloth,Linen,Blue,Thread,Sea};
        const V Run=(To-From).GetSafeNormal2D()*9.;
        auto& Silk=Kit.Ribbon(Id);
        for(int K=0;K<Count;++K)
        {
            const V Hook=Cord((K+1.)/(Count+1.));
            if(K%4==3)
            {
                Spun(Id,Hook,{{0.,-17.4,Tint(Amber,.9)},{4.2,-15.,Tint(Amber,.94)},{6.,-9.,Amber},{4.2,-3.,Tint(Amber,1.06)},{1.4,-.6,Amber}},8);
                continue;
            }
            const V P0=Kit.At(Hook-Run),P1=Kit.At(Hook+Run),P2=Kit.At(Hook-Lift(25));
            const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal();
            const int Base=Silk.P.Num();
            for(const V& P:{P0,P1,P2})Silk.Vertex(P,Normal,Dyes[K%5]);
            Silk.Tri(Base,Base+2,Base+1);
            // Fast to the cord, and loose at the tip.
            Silk.UV[Base].X=Silk.UV[Base+1].X=0.;
            Silk.UV[Base+2].X=.42;
        }
    }
    void Crate(int Id,V Lo,V Hi,Tone Board)
    {
        Stop(Id,Lo,Hi);
        if(!Ornate)return;
        Trim(Id,Lo+V(3,3,0),Hi-V(3,3,2),Board);
        for(const double Z:{FMath::Max(Lo.Z,0.)+1.,Hi.Z-12.})
        {
            for(const double Y:{Lo.Y,Hi.Y-6.})Trim(Id,V(Lo.X,Y,Z),V(Hi.X,Y+6.,Z+12.),Cedar);
            for(const double X:{Lo.X,Hi.X-6.})Trim(Id,V(X,Lo.Y+6.,Z),V(X+6.,Hi.Y-6.,Z+12.),Cedar);
        }
        for(const double X:{Lo.X,Hi.X-9.})for(const double Y:{Lo.Y+.6,Hi.Y-9.6})
            Trim(Id,V(X+.6,Y,FMath::Max(Lo.Z,0.)+13.),V(X+8.4,Y+9.,Hi.Z-12.),Cedar);
    }

    // Panels that something else leans on. Pairs run away from the dunes or the
    // kiln, so index 1 is the one nearer the street or the stair.
    int Shop[2]={},Lintel=INDEX_NONE,Flank[2]={},Cheek[2]={},Spine[2]={},Pillar=INDEX_NONE;
    int GuestS[2]={},GuestW[2]={},GuestN[2]={},Arcade[3]={},Endwall=INDEX_NONE;
    int Porch[2]={},Portal=INDEX_NONE,Balcony=INDEX_NONE,Landing=INDEX_NONE,Cover[2]={};
    int Patio[2][2]={},Floor[2][2]={},Roof[2][2]={};
    int EastUp[2]={},SouthUp[2]={},WestUp[2]={},NorthUp[2]={},Nook[3]={};
    int Kiln[4]={},Canopy=INDEX_NONE;

    void Studio()
    {
        const TGuardValue<bool> Workshop(InStudio,true);
        const FSide Street(V(XFront,0,0),ToStreet),Inside=Street.Behind(Wall),Hatch=Street.Slide(-304);
        const FSide Yard(V(0,YSouth,0),ToKiln),Kitchen(V(0,-398,0),ToStair);
        const FBay Counter{80,176,72,-126,192,Sunk,Soffit,104};

        // The hatch is a real opening, 104 cm to its sill, behind the rug stall.
        // It stands clear of the porch and ends below the beams of the trellis.
        Shop[0]=Panel(Part::Masonry);
        Bay(Shop[0],Hatch,Counter);
        Surround(Shop[0],Hatch,Counter,14);
        Plinth(Shop[0],Street,YSouth,-190);
        for(const int K:{0,1,2,3})
            Pot(Shop[0],V(464,-364.+K*40.,104.8),K%2?26:38,K%2?13:11,K%3,Terra,K%2?Sea:Blue,1+K%2);
        Shop[1]=Panel(Part::Masonry);
        Mass(Shop[1],V(448,112,Sunk),V(XFront,YNorth,Soffit),Lime);
        Plinth(Shop[1],Street,190,YNorth);
        Screen(Shop[1],Street,245,124,30,194);
        Screen(Shop[1],Inside,-206,124,30,194);

        // The door is 224 cm wide, and 270 cm high for the width of a shoulder.
        Lintel=Panel(Part::Masonry,{Shop[0],Shop[1]});
        Bay(Lintel,Street,{112,158,132,-112,112,158,Soffit});
        Ring(Lintel,Street,112,158,132,15);
        Ring(Lintel,Inside,112,158,132,15);
        for(const int K:{0,1})
        {
            Jamb(Shop[K],Inside,-Way(K),112,15,0,158);
            Jamb(Shop[K],Street,Way(K),112,11.5,0,158);
        }

        Flank[0]=Panel(Part::Masonry);
        Mass(Flank[0],V(XMid,YSouth,Sunk),V(XWork,-398,Soffit),Lime);
        Plinth(Flank[0],Yard,XMid,XWork);
        Poles(Flank[0],Yard,XMid,XWork,3,292);
        Dado(Flank[0],Kitchen,-XWork+1.,146);
        // The kiln is fed from the street and emptied from the studio.
        const FSide Draw=Kitchen.Slide(-285);
        const FBay Fire{50,92,64,285.-448.,285.-XWork,Sunk,Soffit,5,15};
        Flank[1]=Panel(Part::Masonry);
        Stop(Flank[1],V(XWork,YSouth,Sunk),V(448,-398,Soffit));
        Ends(Flank[1],Draw,Fire,Wall,Lime);
        Plate(Flank[1],Draw.Behind(Wall),0,-Fire.Hi,-Fire.Lo,Sunk,Soffit,Lime);
        Pierced(Flank[1],Draw,0,Fire,Fire.Lo,Fire.Hi,Lime);
        Plinth(Flank[1],Yard,XWork,XFront);
        Mouth(Flank[1],Draw,Fire);
        Dish(Flank[1],Kitchen,-196,190,17,Sea,Pale);
        Dish(Flank[1],Kitchen,-232,238,13,Pale,Blue);
        Dish(Flank[1],Kitchen,-196,252,11,Blue,Pale);

        // The stair lane runs along these two.
        Cheek[0]=Panel(Part::Masonry);
        Mass(Cheek[0],V(XMid,268,Sunk),V(XWork,YNorth,Soffit),Lime);
        Dado(Cheek[0],FSide(V(0,268,0),ToKiln),-148,XWork-1.);
        Cheek[1]=Panel(Part::Masonry);
        Mass(Cheek[1],V(XWork,268,Sunk),V(448,YNorth,Soffit),Lime);
        for(const double X:{415.,325.})Waymark(Cheek[1],X,(XFoot-X)*One/(XFoot-XHead),X>400.?Blue:Sea);

        const FSide Party(V(XMid,0,0),ToStreet);
        const FBay Through{Door,162,118,-168,165,Sunk,Soffit};
        Spine[0]=Panel(Part::Masonry);
        Bay(Spine[0],Party.Slide(-230),Through);
        Surround(Spine[0],Party.Slide(-230),Through,14);
        Spine[1]=Panel(Part::Masonry);
        Mass(Spine[1],V(XMid-Wall,YGuest,Sunk),V(XMid,268,Soffit),Lime);
        Dado(Spine[1],Party,YGuest+2.,266);
        Dado(Spine[1],Party.Behind(Wall),-266,-YGuest-2.);
        Weave(Spine[1],Party.Behind(Wall),1.2,-86,6,136,268,Thread,Ink);
        Dish(Spine[1],Party,20,196,19,Blue,Pale);
        Dish(Spine[1],Party,66,226,14,Sea,Pale);
        Dish(Spine[1],Party,62,176,11,Pale,Sea);

        const V Core(XWork,YWork,0);
        Pillar=Panel(Part::Masonry,{},320);
        Stop(Pillar,Core+V(-18,-18,Sunk),Core+V(18,18,Soffit));
        // A round stem: a foot of clay, four courses of tile, and a head that opens like a bowl.
        constexpr int Round=32;
        Spun(Pillar,Core,{{30,-8,Tint(Earth,.86)},{30,15,Earth},{27.4,20,Tint(Earth,1.05)},{27.4,20,Pale},{20.2,25,Tint(Pale,1.03)}},Round);
        for(int K=0;K<4;++K)
        {
            // A course is a little rounded, so that the joints between them show.
            const double Low=25.+K*49.,High=Low+49.;
            const Tone Glaze=K%2?Pale:K?Sea:Blue;
            Spun(Pillar,Core,{{20.4,Low,Tint(Glaze,.8)},{21.3,Low+2.4,Glaze},{21.3,High-2.4,Glaze},{20.4,High,Tint(Glaze,.9)}},Round);
            Spun(Pillar,Core+Lift(High),{{20.5,-1.7,Ink},{22.,-.65,Brass},{22.,.65,Brass},{20.2,1.7,Ink}},Round);
        }
        Spun(Pillar,Core,{{20.4,221,Lime},{20,262,Lime},{20,262,Blue},{23,274,Blue},{31,286,Blue},{42.6,293.6,Tint(Blue,1.08)},{42.6,293.6,Pale},
            {44.4,296.6,Pale},{44.4,Soffit,Tint(Pale,.92)}},Round);
    }

    void GuestHouse()
    {
        const FSide Yard(V(0,YSouth,0),ToKiln),Dunes(V(XBack,0,0),ToDunes),Stair(V(0,YNorth,0),ToStair);
        GuestS[0]=Panel(Part::Masonry);
        Mass(GuestS[0],V(XBack,YSouth,Sunk),V(XGuest,-398,Soffit),Lime);
        Plinth(GuestS[0],Yard,XBack,XGuest);
        Poles(GuestS[0],Yard,XBack,XGuest,3,292);
        Screen(GuestS[0],Yard,-690,122,37,198);
        Screen(GuestS[0],Yard.Behind(Wall),690,122,37,198);
        // A battered corner, as thick clay is built.
        Stop(GuestS[0],V(XBack-17.,YSouth-17.,Sunk),V(XBack+10.,YSouth+10.,300));
        Buttress(GuestS[0],V(XBack+4.,YSouth+4.,0));

        const FBay Casement{52,188,64,-180,180,Sunk,Soffit,112};
        GuestS[1]=Panel(Part::Masonry);
        Bay(GuestS[1],Yard.Slide(-330),Casement);
        Surround(GuestS[1],Yard.Slide(-330),Casement,13);
        Plinth(GuestS[1],Yard,XGuest,XMid);
        Poles(GuestS[1],Yard,XGuest,XMid,3,292);

        const FBay Rear{Door,162,118,-125,208,Sunk,Soffit};
        const FSide BackDoor=Dunes.Slide(190);
        GuestW[0]=Panel(Part::Masonry);
        Bay(GuestW[0],BackDoor,Rear);
        Surround(GuestW[0],BackDoor,Rear,15);
        Plinth(GuestW[0],Dunes,65,190.-Door-16.);
        Plinth(GuestW[0],Dunes,190.+Door+16.,-YSouth);
        Dish(GuestW[0],BackDoor,-107,232,14,Sea,Pale);
        Dish(GuestW[0],BackDoor,140,214,18,Blue,Pale);
        Dish(GuestW[0],BackDoor,178,250,13,Pale,Blue);
        GuestW[1]=Panel(Part::Masonry);
        Mass(GuestW[1],V(XBack,YGuest,Sunk),V(XBack+Wall,268,Soffit),Lime);
        Plinth(GuestW[1],Dunes,-YNorth,65);
        Poles(GuestW[1],Dunes,-YNorth,65,3,292);
        Screen(GuestW[1],Dunes,-118,122,37,198);
        Screen(GuestW[1],Dunes.Behind(Wall),118,122,37,198);

        // The parlour opens into the loggia as well as to the dunes.
        const FBay Side{Door,162,118,-160,310,Sunk,Soffit};
        GuestN[0]=Panel(Part::Masonry);
        Bay(GuestN[0],Stair.Slide(560),Side);
        Surround(GuestN[0],Stair.Slide(560),Side,15);
        GuestN[1]=Panel(Part::Masonry);
        Mass(GuestN[1],V(-400,268,Sunk),V(XMid,YNorth,Soffit),Lime);
        Dado(GuestN[1],Stair,152,398);
        for(const int K:{0,1,2})Dish(GuestN[1],Stair,214.+K*60.,190.+(K%2)*26.,17,K%2?Pale:Blue,K%2?Sea:Pale);
    }

    // The gate is a tall tiled panel on two piers. Its top is the front of the
    // balcony, 96 cm above that floor, with a crest in the middle.
    void StreetPorch()
    {
        const TGuardValue<bool> Workshop(InStudio,true);
        const FSide Face(V(640,0,0),ToStreet);
        for(const int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Porch[K]=Panel(Part::Masonry);
            Mass(Id,V(XFront,S*124.,Sunk),V(608,S*190.,Soffit),Lime);
            Mass(Id,V(608,S*124.,Sunk),V(640,S*190.,158),Lime);
            Jamb(Id,Face,S,124,17,0,158);
            Plate(Id,Face,.9,S*147.,S*184.,34,148,Blue);
            for(const int J:{0,1,2})Inlay(Id,Face,1.25,S*165.5,53.+J*38.,15,17,J%2?Sea:Pale);
            Trim(Id,V(604,S*122.,-8),V(646,S*194.,26),Earth);
            Dado(Id,FSide(V(546,S*124.,0),-S*Quarter),-64,64);
            Plinth(Id,FSide(V(560,S*190.,0),S*Quarter),-80,80);
            Screen(Id,FSide(V(546,S*190.,0),S*Quarter),0,112,24,176);
        }

        Portal=Panel(Part::Masonry,{Porch[0],Porch[1]},340);
        Bay(Portal,Face,{124,158,132,-190,190,158,One+96.});
        Stop(Portal,V(612,-60,One+96.),V(636,60,One+116.));
        Stop(Portal,V(612,-36,One+116.),V(636,36,One+146.));
        Ring(Portal,Face,124,158,132,17);
        Ring(Portal,Face.Behind(Wall),124,158,132,12);
        // Half, spring and rise of the ring's outer edge.
        Spandrel(Portal,Face,.9,141,158,154.1,-181,181,384,Blue);
        for(const double S:{-1.,1.})
        {
            Trim(Portal,Face,V(-1,S*181.,158),V(3,S*187.,390),Pale);
            Rosette(Portal,Face,1.6,S*134.,320,43,Cloth);
            Inlay(Portal,Face,1.25,S*162.,222,13,32,Sea);
            Spun(Portal,Face,V(.7,S*158.,270),{{10,-.4,Ink},{10,1.8,Sea},{7,3.2,Brass},{2,4.,Ink}},20);
            Pole(Portal,Face(-2,S*158.,270),Face(36,S*158.,270),2.2,Brass,12);
            const V Brace[]={Face(.3,S*158.,288),Face(7,S*158.,286),Face(12,S*158.,279),
                Face(16,S*158.,274),Face(22,S*158.,271),Face(30,S*158.,270)};
            Strand(Portal,Brace,1.5,Brass,9);
            Lantern(Portal,Face(33,S*158.,270),8,14);
        }
        Trim(Portal,Face,V(-1,-181,384),V(3,181,390),Pale);
        Rosette(Portal,Face,1.6,0,349,31,Cloth);
        Frieze(Portal,Face,-190,190,392);
        Ledge(Portal,Face,-193,193,-34,3,One+89.,One+96.6,Glassy(Pale));
        Leaf(Portal,V(607.3,-193,One+89.),V(607.3,193,One+89.),V(641.7,193,One+89.),V(641.7,-193,One+89.),Pale);
        if(Look==0)
        {
            Trim(Portal,V(612,-60,One+96.),V(636,60,One+114.),Lime);
            Trim(Portal,V(612,-41,One+114.),V(636,41,One+131.),Blue);
            Trim(Portal,V(612,-21,One+131.),V(636,21,One+148.),Pale);
        }
        else Cutout(Portal,Face,-4,-28,0,One+96.6,24,Look!=1,[&](int J)
        {
            return Look==1?FVector2D(-cos(J*UE_DOUBLE_PI/24.)*62.,sin(J*UE_DOUBLE_PI/24.)*52.):Ogive(J,12,62.,0.,60.);
        },Lime);
        Star(Portal,Face,-3.2,0,One+118.,15,Brass);
        Star(Portal,Face.Behind(28),.8,0,One+118.,15,Brass);
        Pole(Portal,V(624,0,One+140.),V(624,0,616),2.4,Brass,14);
        Ball(Portal,V(624,0,506),V(9),Brass,16);
        Spun(Portal,V(624,0,546),{{2,-22,Ink},{5,-19,Brass},{7,-17,Pale},{4,-13,Sea},
            {4,-10,Sea},{8,-5,Blue},{9,0,Sea},{8,4,Glassy(Pale)},{5,8,Blue},{6,10,Brass},{2,13,Brass}},24);
        for(int K=0;Ornate && K<2;++K)
            Kit.Box(Portal,V(624,0,622),V(2.6+.4*K,13,13),Brass,FQuat(V::ForwardVector,K*Eighth));
        for(const double Dir:{ToStreet,ToDunes})
            Spun(Portal,FSide(V(624,0,622),Dir),V(2.,0.,0.),{{10.5,0,Brass},{10,2.,Ink},{7,3.,Sea},{4,5.,Glassy(Blue)},{0.,5.9,Pale}},20);

        Balcony=Slab(XFront,608,-190,190,One,{Porch[0],Porch[1],Lintel});
        Lantern(Balcony,V(552,0,Soffit),4,14);
        const int Arms=Panel(Part::Masonry,{Balcony});
        for(const double S:{-1.,1.})
        {
            const FSide Edge(V(544,S*190.,0),S*Quarter);
            Parapet(Arms,Edge,-64,64,One);
            Frieze(Balcony,Edge,-64,64,Soffit);
        }
    }

    // Treads and the walking surface come from the kit. The risers are tiled.
    int Flight(V Foot,double Run,double Rise,std::initializer_list<int> Under)
    {
        const int Id=Kit.Stairs(Foot,UE_DOUBLE_PI,Run,Rise,Breadth,Pale,Earth);
        for(const int Base:Under)Kit.RestOn(Id,Base);
        if(!Ornate)return Id;
        const int Count=FMath::Max(2,FMath::CeilToInt(Rise/17.));
        const double Tread=Run/Count,Riser=Rise/Count;
        const FSide Face(Foot,ToStreet);
        for(int K=0;K<Count;++K)
        {
            const double Out=.9-K*Tread,Z=K*Riser;
            const bool Even=K%2==0;
            Plate(Id,Face,Out,-88,88,Z+1.5,Z+Riser-3.,Fired(Even?Blue:Ink));
            for(const int J:{-2,-1,0,1,2})
                Gem(Id,Face,Out+.6,J*35.,Z+Riser*.5-.7,Even?14:8,5.4,J%2?(Even?Pale:Sea):(Even?Sea:Pale));
        }
        return Id;
    }

    void Loggia()
    {
        const FSide Outer(V(0,YOuter,0),ToStair),Dunes(V(XBack,0,0),ToDunes);
        constexpr double Span=(XHead-XBack)/3.;
        const FBay Open{100,150,128,-.5*Span,.5*Span,Sunk,Soffit};
        for(int J=0;J<3;++J)
        {
            const FSide F=Outer.Slide((J+.5)*Span-XHead);
            Arcade[J]=Panel(Part::Masonry);
            Bay(Arcade[J],F,Open);
            Surround(Arcade[J],F,Open,16);
            Plinth(Arcade[J],F,-.5*Span,-117);
            Plinth(Arcade[J],F,117,.5*Span);
            for(const double S:{-1.,1.})Gem(Arcade[J],F,.9,S*132.,232,10,24,S>0.?Blue:Sea);
        }
        Stop(Arcade[2],V(XBack-17.,YOuter-10.,Sunk),V(XBack+10.,YOuter+17.,300));
        Buttress(Arcade[2],V(XBack+4.,YOuter-4.,0));

        Endwall=Panel(Part::Masonry);
        Mass(Endwall,V(XBack,YNorth,Sunk),V(XBack+Wall,476,Soffit),Lime);
        Plinth(Endwall,Dunes,-476,-YNorth);
        Screen(Endwall,Dunes,-392,122,34,192);
        Screen(Endwall,Dunes.Behind(Wall),392,122,34,192);
        Mass(Endwall,V(XBack+Wall,322,Sunk),V(-794,460,42),Lime);
        Trim(Endwall,V(XBack+Wall,318,36),V(-790,464,42.6),Blue);
        for(const double Y:{350.,392.,434.})Cushion(Endwall,V(-822,Y,54),V(10,19,14),Y==392.?Thread:Cloth);

        // Masonry fills the wedge below the first flight, so nobody can stand or
        // be dropped inside it. Each top is 21 cm or more below the slope.
        static constexpr double Fill[][3]={{20,140,235},{140,260,162},{260,380,88},{380,490,21}};
        const int Lower=Flight(V(XFoot,Lane,0),XFoot-XHead,One,{});
        for(const auto& B:Fill)Stop(Lower,V(B[0],YNorth+2.,Sunk),V(B[1],YRail,B[2]));
        Stop(Lower,V(XHead,YNorth+2.,235),V(XHead+24.,YRail,290));
        // Its end closes the loggia, with a niche for the water jar.
        const FSide Deep(V(XHead,Lane,0),ToDunes);
        const FBay Niche{46,150,58,-92,92,-12,Soffit,39.4,15};
        Pierced(Lower,Deep,.2,Niche,Niche.Lo,Niche.Hi,Lime);
        Hollow(Lower,Deep,.2,Niche,Tint(Ink,1.1),Tint(Ink,.8));
        Ring(Lower,Deep,46,150,58,12);
        for(const double S:{-1.,1.})Jamb(Lower,Deep,S,46,12,40,150);
        Star(Lower,Deep,1.-Niche.Depth,0,150,24,Sea);
        Star(Lower,Deep,1.6-Niche.Depth,0,150,12,Pale);
        Ledge(Lower,Deep,-62,62,-4,28,32,40,Pale);
        Stop(Lower,Deep,V(0,-24,32),V(28,24,100));
        Pot(Lower,Deep(17,0,40),62,16,0,Terra,Blue);
        // The first strides stand clear of the studio wall.
        Facet(Lower,V(XFoot,YNorth-1.4,-4),V(XFront,YNorth-1.4,-4),V(XFront,YNorth-1.4,30),Earth);

        for(const int K:{0,1})
        {
            const int Id=Panel(Part::Masonry);
            Climber(Id,XFoot,90,K*3,K*3+3,Sunk,0,55);
            Plinth(Id,Outer,-XFoot+K*270.,-XFoot+(K+1)*270.);
            // Three tiles grow with the wall. Each lies wholly on one panel.
            static constexpr double Suns[][3]={{345,118,25},{225,166,33},{85,230,46}};
            for(int J=K;J<K*2+1;++J)
            {
                const double S=-Suns[J][0],Z=Suns[J][1],R=Suns[J][2];
                Star(Id,Outer,.9,S,Z,R*1.3,Blue);
                Rosette(Id,Outer,1.5,S,Z,R,Cloth);
            }
        }

        Landing=Slab(XFoot2,XHead,YNorth,YOuter,One,{Arcade[0],Cheek[0],GuestN[1]});
        Cover[0]=Slab(-520,XFoot2,YNorth,YOuter,One,{Arcade[0],Arcade[1],GuestN[1]});
        Cover[1]=Slab(XBack,-520,YNorth,YOuter,One,{Arcade[1],Arcade[2],GuestN[0],Endwall});
        Frieze(Landing,Outer,-XHead,-XFoot2,Soffit);
        Frieze(Cover[0],Outer,-XFoot2,520,Soffit);
        Frieze(Cover[1],Outer,520,-XBack,Soffit);
        Frieze(Cover[1],Dunes,-YOuter,-YNorth,Soffit);
        Lantern(Cover[0],V(-277,388,Soffit),3,14);
        Lantern(Cover[1],V(-600,388,Soffit),3,14);

        Flight(V(XFoot2,Lane,One),XFoot2-XHead2,Two-One,{Landing,Cover[0],Cover[1]});
        constexpr double Stride=(XFoot2-XHead2)/5.,Gain=(Two-One)/5.;
        const int Low=Panel(Part::Masonry,{Landing,Cover[0]}),High=Panel(Part::Masonry,{Cover[0],Cover[1]});
        Parapet(Low,Outer,-XHead,-XFoot2,One);
        Climber(Low,XFoot2,Stride,0,2,One,One,Gain);
        Climber(High,XFoot2,Stride,2,5,One,One,Gain);
        for(int J=0;J<3;++J)Star(J?High:Low,Outer,.9,318.+J*132.,406.+J*56.,24.+J*6.,J%2?Sea:Blue);
    }

    // Four slabs over the studio and four over the parlour.
    void Decks()
    {
        const FSide Yard(V(0,YSouth,0),ToKiln),Dunes(V(XBack,0,0),ToDunes),Street(V(XFront,0,0),ToStreet);
        const FSide Stair(V(0,YNorth,0),ToStair);
        for(const int I:{0,1})for(const int J:{0,1})
        {
            Patio[I][J]=Slab(I?XWork:XMid,I?XFront:XWork,J?YWork:YSouth,J?YNorth:YWork,One,
                {J?Cheek[I]:Flank[I],I?Shop[J]:Spine[J],Pillar});
            Floor[I][J]=Slab(I?XGuest:XBack,I?XMid:XGuest,J?YGuest:YSouth,J?YNorth:YGuest,One,
                {J?GuestN[I]:GuestS[I],I?Spine[J]:GuestW[J]});
        }
        {
            const TGuardValue<bool> Workshop(InStudio,true);
            Frieze(Patio[0][0],Yard,XMid,XWork,Soffit);
            Frieze(Patio[1][0],Yard,XWork,XFront,Soffit);
            Frieze(Patio[1][0],Street,YSouth,-190,Soffit);
            Frieze(Patio[1][1],Street,190,YNorth,Soffit);
            Frieze(Patio[1][1],Stair,-XFront,-XWork,Soffit);
            Frieze(Patio[0][1],Stair,-XWork,-XHead,Soffit);
        }
        Frieze(Floor[0][0],Yard,XBack,XGuest,Soffit);
        Frieze(Floor[1][0],Yard,XGuest,XMid,Soffit);
        Frieze(Floor[0][0],Dunes,-YGuest,-YSouth,Soffit);
        Frieze(Floor[0][1],Dunes,-YNorth,-YGuest,Soffit);

        // A star that a glider can find the patio by.
        const FSide Dial=Flat(V(322,62,One));
        Star(Patio[1][1],Dial,1.4,0,0,132,Blue);
        Star(Patio[1][1],Dial,1.9,0,0,106,Pale);
        Star(Patio[1][1],Dial,2.4,0,0,82,Sea);
        Star(Patio[1][1],Dial,2.9,0,0,46,Pale);
        Star(Patio[1][1],Dial,3.4,0,0,24,Blue);

        // Two hang between the poles of the ceiling, and two from the middle one.
        {
            const TGuardValue<bool> Workshop(InStudio,true);
            Lantern(Patio[1][1],V(270,110,Soffit),5,15);
            Lantern(Patio[0][0],V(60,-290,Soffit),5,15);
        }
        Lantern(Floor[0][1],V(-690,104,Soffit-13.),4,14);
        Lantern(Floor[1][0],V(-330,-190,Soffit-13.),4,14);

        // The south parapet starts 120 cm from the guest house. That gap is the
        // way up from the crates.
        const TGuardValue<bool> Workshop(InStudio,true);
        const int SouthRim=Panel(Part::Masonry,{Patio[0][0]}),SouthEast=Panel(Part::Masonry,{Patio[1][0]});
        Parapet(SouthRim,Yard,-30,XWork,One);
        Parapet(SouthEast,Yard,XWork,XFront,One);
        const int StreetS=Panel(Part::Masonry,{Patio[1][0]}),StreetN=Panel(Part::Masonry,{Patio[1][1]});
        Parapet(StreetS,Street,-406,-166,One);
        Parapet(StreetN,Street,166,276,One);
        Pinnacle(StreetS,V(XFront-12.,YSouth+12.,One));
        Pinnacle(StreetN,V(XFront-12.,YNorth-12.,One));
        const int NorthRim=Panel(Part::Masonry,{Patio[0][1],Patio[1][1]});
        Parapet(NorthRim,FSide(V(0,YNorth,0),ToStair),-XFront,-XHead,One);
        Blossom(StreetN,V(478,182,One+84.),V(478,284,One+90.),V(17,22,26),70);
        Blossom(StreetN,V(488,262,One+66.),V(488,286,One-46.),V(9,16,30),60);
    }

    void Chamber()
    {
        const FSide Yard(V(0,YSouth,0),ToKiln),Dunes(V(XBack,0,0),ToDunes),Stair(V(0,YNorth,0),ToStair);
        const FSide Street(V(XMid,0,0),ToStreet),Inside=Street.Behind(Wall),Outer(V(0,YOuter,0),ToStair);

        // The face that looks over the patio to the street.
        const FBay Lookout{48,520,60,-148,150,One,Ceiling,One+98.};
        EastUp[0]=Panel(Part::Masonry,{Spine[0],Floor[1][0]});
        Bay(EastUp[0],Street.Slide(-250),Lookout);
        Surround(EastUp[0],Street.Slide(-250),Lookout,13);
        EastUp[1]=Panel(Part::Masonry,{Spine[1],Floor[1][1]});
        Mass(EastUp[1],V(XMid-Wall,100,One),V(XMid,268,Ceiling),Lime);
        Screen(EastUp[1],Street,208,One+104.,29,522);
        Screen(EastUp[1],Inside,-186,One+104.,29,522);
        Dish(EastUp[1],Street,146,One+142.,13,Sea,Pale);
        Dish(EastUp[1],Street,142,One+186.,16,Blue,Pale);
        const int Arch=Panel(Part::Masonry,{EastUp[0],EastUp[1]});
        Bay(Arch,Street,{100,488,118,-100,100,488,Ceiling});
        Ring(Arch,Street,100,488,118,11);
        Ring(Arch,Inside,100,488,118,11);
        for(const int K:{0,1})
        {
            Jamb(EastUp[K],Street,Way(K),100,11,One,488);
            Jamb(EastUp[K],Inside,-Way(K),100,11,One,488);
        }

        const FBay Vista{46,522,58,-180,180,One,Ceiling,One+100.};
        SouthUp[0]=Panel(Part::Masonry,{GuestS[0],Floor[0][0]});
        Bay(SouthUp[0],Yard.Slide(-690),Vista);
        Surround(SouthUp[0],Yard.Slide(-690),Vista,13);
        SouthUp[1]=Panel(Part::Masonry,{GuestS[1],Floor[1][0]});
        Mass(SouthUp[1],V(XGuest,YSouth,One),V(XMid,-398,Ceiling),Lime);
        for(const double X:{-404.,-256.})
        {
            Screen(SouthUp[1],Yard,X,One+104.,32,526);
            Screen(SouthUp[1],Yard.Behind(Wall),-X,One+104.,32,526);
        }
        Dish(SouthUp[1],Yard,-330,One+150.,20,Blue,Pale);
        Dish(SouthUp[1],Yard,-330,One+204.,14,Sea,Pale);
        for(const int I:{0,1})Poles(SouthUp[I],Yard,I?XGuest:XBack,I?XMid:XGuest,3,610);

        WestUp[0]=Panel(Part::Masonry,{GuestW[0],Floor[0][0]});
        Mass(WestUp[0],V(XBack,-398,One),V(XBack+Wall,YGuest,Ceiling),Lime);
        for(const double S:{170.,312.})
        {
            Screen(WestUp[0],Dunes,S,One+104.,32,526);
            Screen(WestUp[0],Dunes.Behind(Wall),-S,One+104.,32,526);
        }
        Dish(WestUp[0],Dunes,241,One+172.,20,Sea,Pale);
        const FBay Sunset{52,520,62,-168,165,One,Ceiling,One+98.};
        WestUp[1]=Panel(Part::Masonry,{GuestW[1],Floor[0][1]});
        Bay(WestUp[1],Dunes.Slide(-100),Sunset);
        Surround(WestUp[1],Dunes.Slide(-100),Sunset,13);
        Poles(WestUp[0],Dunes,-YGuest,398,3,610);
        Poles(WestUp[1],Dunes,-268,-YGuest,3,610);

        // An arch leads from the chamber into a bed alcove beneath the head of
        // the stair. The rest of this side is the wall of the second flight.
        const FBay Alcove{56,492,100,-266,94,One,Ceiling};
        NorthUp[0]=Panel(Part::Masonry,{GuestN[0],Floor[0][1]});
        Bay(NorthUp[0],Stair.Slide(776),Alcove);
        const FSide Within=Stair.Slide(776).Behind(Wall);
        Ring(NorthUp[0],Within,56,492,100,13);
        for(const double S:{-1.,1.})Jamb(NorthUp[0],Within,S,56,13,One,492);
        NorthUp[1]=Panel(Part::Masonry,{GuestN[1],Floor[1][1]});
        Mass(NorthUp[1],V(XGuest,268,One),V(XMid,YNorth,Ceiling),Lime);
        for(const int K:{0,1,2})
        {
            const double X=-206.-K*92.;
            Waymark(NorthUp[1],X,One+(XFoot2-X)*(Two-One)/(XFoot2-XHead2),K==1?Sea:Blue);
        }

        const FBay Dawn{44,510,58,-94,94,One,Ceiling,One+84.};
        Nook[0]=Panel(Part::Masonry,{Cover[1],Arcade[2]});
        Bay(Nook[0],Outer.Slide(776),Dawn);
        Surround(Nook[0],Outer.Slide(776),Dawn,13);
        Nook[1]=Panel(Part::Masonry,{Cover[1],Endwall});
        Mass(Nook[1],V(XBack,YNorth,One),V(XBack+Wall,476,Ceiling),Lime);
        Screen(Nook[1],Dunes,-392,One+92.,36,516);
        Screen(Nook[1],Dunes.Behind(Wall),392,One+92.,36,516);
        Nook[2]=Panel(Part::Masonry,{Cover[1]});
        Mass(Nook[2],V(-714,YNorth,One),V(XHead2,476,Ceiling),Lime);
        Weave(Nook[2],FSide(V(-714,0,0),ToDunes),1.2,-450,-326,One+70.,One+196.,Cloth,Ink);
    }

    void Veranda()
    {
        const FSide Yard(V(0,YSouth,0),ToKiln),Dunes(V(XBack,0,0),ToDunes),Stair(V(0,YNorth,0),ToStair);
        const FSide Street(V(XMid,0,0),ToStreet),Outer(V(0,YOuter,0),ToStair);
        for(const int I:{0,1})for(const int J:{0,1})
            Roof[I][J]=Slab(I?XGuest:XBack,I?XMid:XGuest,J?YGuest:YSouth,J?YNorth:YGuest,Two,
                {J?NorthUp[I]:SouthUp[I],I?EastUp[J]:WestUp[J]});
        const int Perch=Slab(XBack,XHead2,YNorth,YOuter,Two,{Nook[0],Nook[1],Nook[2],NorthUp[0]});
        Frieze(Roof[0][0],Yard,XBack,XGuest,Ceiling);
        Frieze(Roof[1][0],Yard,XGuest,XMid,Ceiling);
        Frieze(Roof[0][0],Dunes,-YGuest,-YSouth,Ceiling);
        Frieze(Roof[0][1],Dunes,-YNorth,-YGuest,Ceiling);
        Frieze(Roof[1][0],Street,YSouth,YGuest,Ceiling);
        Frieze(Roof[1][1],Street,YGuest,YNorth,Ceiling);
        Frieze(Roof[1][1],Stair,-XMid,-XGuest,Ceiling);
        Frieze(Roof[0][1],Stair,-XGuest,-XHead2,Ceiling);
        Frieze(Perch,Outer,-XHead2,-XBack,Ceiling);
        Frieze(Perch,Dunes,-YOuter,-YNorth,Ceiling);
        const FSide Dial=Flat(V(-690,110,Two));
        Star(Roof[0][1],Dial,1.4,0,0,120,Ink);
        Star(Roof[0][1],Dial,1.9,0,0,96,Pale);
        Star(Roof[0][1],Dial,2.4,0,0,70,Blue);
        Star(Roof[0][1],Dial,2.9,0,0,36,Sea);
        Lantern(Roof[0][0],V(-690,-150,Ceiling-13.),4,14);
        Lantern(Roof[1][1],V(-390,120,Ceiling),4,15);

        for(const int K:{0,1})
        {
            const int SouthRim=Panel(Part::Masonry,{Roof[K][0]});
            Parapet(SouthRim,Yard,K?XGuest:XBack,K?XMid:XGuest,Two);
            Pinnacle(SouthRim,V(K?XMid-12.:XBack+12.,YSouth+12.,Two));
            const int DuneRim=Panel(Part::Masonry,{Roof[0][K]});
            Parapet(DuneRim,Dunes,K?-YNorth:-YGuest,K?-YGuest:406.,Two);
            const int StreetRim=Panel(Part::Masonry,{Roof[1][K]});
            Parapet(StreetRim,Street,K?YGuest:-406.,K?276.:YGuest,Two);
            // A carpet airs below the rail, on a pole of its own.
            if(K)continue;
            Weave(StreetRim,Street,4.6,-182,-122,Two-84.,Two+69.,Thread,Ink);
            Pole(StreetRim,V(XMid+5.,-190,Two+69.),V(XMid+5.,-114,Two+69.),2.6,Plum,6);
        }
        // This one guards the open side of the second flight.
        const int LaneRim=Panel(Part::Masonry,{Roof[0][1],Roof[1][1]});
        Parapet(LaneRim,Stair,-XMid,-XHead2,Two);
        Pinnacle(LaneRim,V(XMid-12.,YNorth-12.,Two));
        Blossom(LaneRim,V(-158,284,Two+88.),V(-240,292,Two+88.),V(24,18,22),46);
        const int PerchRim=Panel(Part::Masonry,{Perch});
        Parapet(PerchRim,Outer,-XHead2,-XBack,Two);
        Parapet(PerchRim,Dunes,-YRail,-YNorth,Two);
        Pinnacle(PerchRim,V(XBack+12.,YOuter-12.,Two));
    }

    // Shade for the long view. All three crowns fill the same two steps.
    void Kiosk()
    {
        const V Hub(-385,-215,0);
        int Legs[2]={};
        for(const int K:{0,1})
        {
            const double Y=K?-45.:-385.;
            const int Id=Legs[K]=Panel(Part::Timber,{Roof[0][K],Roof[1][K]});
            for(const double X:{-565.,-205.})
            {
                Mass(Id,V(X-7.,Y-7.,Two),V(X+7.,Y+7.,908),Blue);
                Trim(Id,V(X-12.,Y-12.,Two),V(X+12.,Y+12.,Two+16.),Pale);
                Trim(Id,V(X-10.,Y-10.,828),V(X+10.,Y+10.,836),Brass);
            }
            // A pointed valance, sawn from one board.
            Spandrel(Id,FSide(V(Hub.X,Y,0),ToStair),0,173,838,62,-173,173,909,Blue);
        }
        Canopy=Panel(Part::Roof,{Legs[0],Legs[1]});
        Stop(Canopy,Hub+V(-205,-195,908),Hub+V(205,195,926));
        Stop(Canopy,Hub+V(-92,-88,926),Hub+V(92,88,960));
        Stop(Canopy,Hub+V(-56,-54,960),Hub+V(56,54,996));
        if(!Ornate)return;
        // The tent has no boards to hang a lamp on, so there it falls from the peak.
        const double Peg=Look==1?1026.:921.;
        Lantern(Canopy,Hub+Lift(Peg),Peg-906.,15);
        for(const double X:{-565.,-205.})Spandrel(Canopy,FSide(V(X,Hub.Y,0),ToStreet),0,163,838,62,-163,163,909,Ink);
        for(const double S:{-1.,1.})
        {
            // These beams cross on the heads of the posts and carry any crown.
            Trim(Canopy,Hub+V(-205,S*178.,908),Hub+V(205,S*162.,922),Ink);
            Trim(Canopy,Hub+V(S*188.,-195,908),Hub+V(S*172.,195,921.5),Ink);
        }
        if(Look==0)
        {
            // Laths, and two smaller trellises set on top of them.
            for(int K=0;K<17;++K)Trim(Canopy,Hub+V(-200.+K*24.,-199,921),Hub+V(-187.+K*24.,199,927),K%4==2?Sea:Blue);
            static constexpr double Tiers[][4]={{92,88,927,960},{56,54,960,996}};
            for(const auto& T:Tiers)
            {
                for(const double S:{-1.,1.})for(const double Z:{T[2],T[3]-9.})
                {
                    Trim(Canopy,Hub+V(-T[0],S*T[1],Z),Hub+V(T[0],S*(T[1]-9.),Z+9.),Pale);
                    Trim(Canopy,Hub+V(S*T[0],-T[1]+9.,Z),Hub+V(S*(T[0]-9.),T[1]-9.,Z+9.),Pale);
                }
                const int Bars=FMath::RoundToInt(T[0]/11.);
                for(int K=0;K<Bars;++K)
                {
                    const double X=FMath::Lerp(-T[0]+9.,T[0]-9.,(K+.5)/Bars);
                    Trim(Canopy,Hub+V(X-4.,-T[1]+3.,T[2]+6.),Hub+V(X+4.,T[1]-3.,T[3]-3.),K%2?Blue:Sea);
                }
            }
            Spun(Canopy,Hub,{{16,993,Tint(Brass,.84)},{14.6,997,Brass},{7.4,1004,Brass},{4.6,1012,Brass}},12);
            Ball(Canopy,Hub+Lift(1018),V(9),Brass);
        }
        else if(Look==1)
        {
            // A striped tent with four faces and a deep hem. The cloth hangs in a slight
            // curve from the peak and is only taut along the rafters.
            constexpr double Eave=927.,Peak=1034.;
            const V Tip=Hub+Lift(Peak);
            auto& Mesh=Kit.Art(Canopy);
            for(int K=0;K<4;++K)
            {
                const V Out=Compass(K*Quarter),Along=Compass(K*Quarter+Quarter);
                const double Reach=K%2?202.:212.,Half=K%2?212.:202.;
                for(int J=0;J<6;++J)
                {
                    const Tone Paint=J%2?Linen:Cloth;
                    const int Base=Mesh.P.Num();
                    V Rim[2];
                    for(int Row=0;Row<3;++Row)for(int S=0;S<2;++S)
                    {
                        const double X=(J+S)/3.-1.,T=.36*Row,Slack=24.*(1.-X*X);
                        const V Foot=Hub+Out*Reach+Along*(X*Half)+Lift(Eave),Climb=Tip-Foot;
                        const V Normal=(Along^(Climb-Lift(Slack*(1.-2.*T)))).GetSafeNormal()+Along*(.16*Way(S));
                        Mesh.Vertex(Kit.At(Foot+Climb*T-Lift(Slack*T*(1.-T))),Kit.Heading.RotateVector(Normal.GetSafeNormal()),Tint(Paint,.94+.1*T));
                        if(!Row)Rim[S]=Foot;
                    }
                    Mesh.Vertex(Kit.At(Tip),Kit.Heading.RotateVector((Out*.6+V::UpVector).GetSafeNormal()),Paint);
                    for(const int A:{Base,Base+2})
                    {
                        Mesh.Tri(A,A+2,A+1);
                        Mesh.Tri(A+1,A+2,A+3);
                    }
                    Mesh.Tri(Base+4,Base+6,Base+5);
                    Scallop(Canopy,Rim[0],Rim[1],24,(Out+Lift(.5)).GetSafeNormal(),Paint);
                }
            }
            // Four rafters hold the cloth up from below.
            for(const double X:{-180.,180.})for(const double Y:{-170.,170.})
                Pole(Canopy,Hub+V(X,Y,918),Tip-Lift(7),3,Plum,5);
            Spun(Canopy,Hub,{{14,Peak-9.,Tint(Brass,.84)},{12.6,Peak-5.,Brass},{6.4,Peak,Brass},{3.8,Peak+7.,Brass}},12);
            Ball(Canopy,Hub+Lift(Peak+13.),V(8),Brass);
        }
        else
        {
            // A ribbed cobalt dome on a limewashed deck.
            static constexpr double Shell[][2]={{124,926},{121,952},{103,981},{74,1004},{36,1021},{0,1028}};
            Trim(Canopy,Hub+V(-203,-193,918),Hub+V(203,193,926.5),Pale);
            Spun(Canopy,Hub,{{124,926,Tint(Sea,.86)},{121,952,Sea},{121,952,Blue},{103,981,Blue},{74,1004,Tint(Blue,1.04)},
                {36,1021,Tint(Blue,1.1)},{0,1028,Tint(Blue,1.1)}},24);
            auto& Mesh=Kit.Art(Canopy);
            for(int J=0;J<8;++J)
            {
                // Each rib is one strap over the corner of the dome, lit as if it were round.
                const V Ray=Compass(J*Eighth),Side=Compass(J*Eighth+Quarter);
                for(int K=0;K<6;++K)
                {
                    const auto &Low=Shell[FMath::Max(K-1,0)],&High=Shell[FMath::Min(K+1,5)];
                    const V Spot=Hub+Ray*(Shell[K][0]+1.8)+Lift(Shell[K][1]+.8);
                    const V Up=(Ray*(High[1]-Low[1])+Lift(Low[0]-High[0])).GetSafeNormal();
                    const int A=Mesh.P.Num();
                    for(const double S:{-1.,1.})
                        Mesh.Vertex(Kit.At(Spot+Side*(3.4*S)),Kit.Heading.RotateVector((Up+Side*(.6*S)).GetSafeNormal()),Brass);
                    if(!K)continue;
                    Mesh.Tri(A-2,A+1,A-1);
                    Mesh.Tri(A-2,A,A+1);
                }
            }
            Spun(Canopy,Hub,{{13,1025,Tint(Brass,.84)},{12,1030,Brass},{6,1037,Brass},{3.6,1044,Brass}},12);
            Ball(Canopy,Hub+Lift(1050),V(9),Brass);
        }
    }

    // The patio's own trellis, warm from the kiln behind it.
    void Pergola()
    {
        const TGuardValue<bool> Workshop(InStudio,true);
        int Legs[2]={};
        for(const int K:{0,1})
        {
            const double X=K?420.:80.;
            const int Id=Legs[K]=Panel(Part::Timber,{Patio[K][0]});
            for(const double Y:{-380.,-180.})
            {
                Mass(Id,V(X-7.,Y-7.,One),V(X+7.,Y+7.,598),Blue);
                Trim(Id,V(X-12.,Y-12.,One),V(X+12.,Y+12.,One+16.),Pale);
                Spun(Id,V(X,Y,One+16.),{{11.,-2.,Ink},{12.,1.,Glassy(Pale)},{10.1,4.,Sea},
                    {10.5,6.,Brass},{7.,8.,Ink}},20);
                Spun(Id,V(X,Y,567.),{{7.,0.,Ink},{10.4,1.6,Brass},{10.7,4.,Ink},{11.8,9.,Blue},
                    {15.,14.,Sea},{17.,16.,Glassy(Pale)},{17.,19.,Pale},{0.,19.,Ink}},24);
            }
            Planed(Id,V(X-6.,-406,585.6),V(X+6.,-154,598.5),Ink);
        }
        const int Shade=Panel(Part::Timber,{Legs[0],Legs[1]});
        Stop(Shade,V(48,-412,598),V(452,-148,614));
        for(const double Y:{-386.,-280.,-174.})Trim(Shade,V(48,Y-5.,598),V(452,Y+5.,608),Ink);
        for(int K=0;K<16;++K)Planed(Shade,V(54.+K*25.,-412,608),V(67.+K*25.,-148,614),K%5==2?Sea:Blue,1.2);
        Lantern(Shade,V(250,-280,598),8,16);
        Blossom(Shade,V(450,-404,614),V(300,-404,618),V(20,20,16),80);
        Blossom(Shade,V(430,-392,604),V(428,-388,One+70.),V(13,13,22),64);
        Blossom(Shade,V(448,-396,610),V(448,-250,604),V(12,20,18),56);
    }

    // The kiln and whatever is wrapped round it have this many sides, so that their
    // corners lie over each other.
    static constexpr int Staves=28;
    // Its skin from one row of Flue to another. The light follows the curve of the whole
    // chimney, on past the joints between its panels. Only the crown is cut square.
    void Chimney(int Id,V Hub,int From,int To)
    {
        if(!Ornate)return;
        constexpr int Neck=Brim-2;
        auto& Mesh=Kit.Art(Id);
        for(int Row=From;Row<To;)
        {
            const bool Body=Row<Neck;
            const int Upper=Body?FMath::Min(To,Neck):Row+1,Base=Mesh.P.Num();
            for(int J=Row;J<=Upper;++J)
            {
                const auto& Low=Flue[Body?FMath::Max(J-1,0):Row];
                const auto& High=Flue[Body?FMath::Min(J+1,Neck):Upper];
                const V Bent=V(High[1]-Low[1],0.,Low[0]-High[0]).GetSafeNormal();
                // Coats of lime that came out a little lighter and darker, a metre to each.
                const Tone Coat=Body?Tint(Lime,1.-.03*sin(.0314159*(Flue[J][1]-20.))):Pale;
                for(int K=0;K<Staves;++K)
                {
                    const V Ray=Compass(K*Whole/Staves);
                    Mesh.Vertex(Kit.At(Hub+Ray*Flue[J][0]+Lift(Flue[J][1])),Kit.Heading.RotateVector(Ray*Bent.X+Lift(Bent.Z)),Coat);
                    if(J==Row)continue;
                    const int Next=(K+1)%Staves,A=Base+(J-Row-1)*Staves;
                    Mesh.Tri(A+K,A+Staves+Next,A+Next);
                    Mesh.Tri(A+K,A+Staves+K,A+Staves+Next);
                }
            }
            Row=Upper;
        }
    }

    void ChimneyKiln()
    {
        const V Hub(285,-640,0);
        // Panel, bottom, top and radius of the shape that stops a shot.
        static constexpr double Core[][4]={{0,Sunk,170,208},{1,170,270,208},{1,270,370,190},{2,370,470,155},
            {2,470,560,116},{3,560,690,86},{3,690,1000,69},{3,1000,1056,90}};
        static constexpr int Rows[]={0,2,6,10,Brim};
        for(int J=0;J<4;++J)
        {
            const int Id=Kiln[J]=Panel(Part::Masonry,{},J==0?420:J==3?220:300);
            if(J)Kit.RestOn(Id,Kiln[J-1]);
            for(const auto& B:Core)
            {
                if(int(B[0])!=J)continue;
                // Four crossed boxes make eight sides. Two are enough for the neck.
                const bool Broad=B[3]>100.;
                const double Flat8=B[3]*(Broad?.97:.78),Side8=Broad?Flat8*.4142:Flat8;
                for(int K=0;K<(Broad?4:2);++K)
                    Kit.Block(Id,Hub+Lift((B[1]+B[2])*.5),V(Flat8,Side8,(B[2]-B[1])*.5),FQuat(V::UpVector,K*Eighth));
            }
            Chimney(Id,Hub,Rows[J],Rows[J+1]);
            // A broken kiln shows its thickness and a black throat.
            const double Lip=Flue[Rows[J+1]][0],Top=Flue[Rows[J+1]][1];
            Turned(Id,Hub,Top,Top,Lip,Lip*.72,J==3?Blue:Earth,Staves);
            Turned(Id,Hub,Top-1.,Top-14.,Lip*.72,0,Soot,Staves);
        }

        // A foot of brown clay goes round it, in line with the plinths of the house.
        Spun(Kiln[0],Hub,{{220,-8,Tint(Earth,.86)},{219.6,14,Earth},{213.4,24,Tint(Earth,1.05)},{213.4,24,Pale},{209.8,30.6,Tint(Pale,1.03)}},Staves);

        // The firebox faces the street, under a pointed hood. Its corners are rounded off, the way
        // that thick clay is.
        const FSide Stoke(V(560,Hub.Y,0),ToStreet);
        const FBay Fire{40,80,52,-55,55,Sunk,150,5,15};
        Stop(Kiln[0],V(462,Hub.Y-64.,Sunk),V(560,Hub.Y+64.,150));
        Stop(Kiln[0],V(470,Hub.Y-34.,150),V(560,Hub.Y+34.,180));
        Pierced(Kiln[0],Stoke,0,Fire,Fire.Lo,Fire.Hi,Lime);
        for(const int K:{0,1})
        {
            const double S=Way(K);
            const FSide Cheeks(V(0,Hub.Y+S*64.,0),S*Quarter);
            Plate(Kiln[0],Cheeks,0,-S*462.,-S*551.,Sunk,150,Lime);
            if(Ornate)Kit.Art(Kiln[0]).Lathe(Kit.At(Stoke(-9,S*55.,0)),Sunk,150,9,9,Lime,4,(K-1)*Quarter,K*Quarter,Kit.Turn());
            Plinth(Kiln[0],Cheeks,-S*478.,-S*551.);
        }
        Cutout(Kiln[0],Stoke,0,-92,0,150,8,true,[](int J){return Ogive(J,4,68.,0.,50.);},Pale);
        Trim(Kiln[0],V(466,Hub.Y-69.,149),V(564,Hub.Y+69.,155),Blue);
        Mouth(Kiln[0],Stoke,Fire);

        const int Fuel=Panel(Part::Prop,{},100);
        Stop(Fuel,V(474,-806,-10),V(566,-722,44));
        Stop(Fuel,V(474,-790,44),V(566,-738,72));
        static constexpr double Logs[][2]={{-792,13},{-764,13},{-736,13},{-778,37},{-750,37},{-764,60}};
        for(int K=0;K<6;++K)
        {
            Pole(Fuel,V(474,Logs[K][0],Logs[K][1]),V(566,Logs[K][0],Logs[K][1]),13.5,K%2?Cedar:Plum,9);
            Pole(Fuel,V(473,Logs[K][0],Logs[K][1]),V(567,Logs[K][0],Logs[K][1]),9.5,Tile,9);
        }
        if(!Ornate)return;

        auto Skin=[&](double A,double Z,double Proud){return Hub+Compass(A)*(Girth(Z)+Proud)+Lift(Z);};
        auto Keeper=[&](double Z){return Kiln[Z<170.?0:Z<370.?1:Z<560.?2:3];};
        if(Look==0)
        {
            // One ribbon of tile winds three times round, up to the crown. It
            // leans out, so that nobody below can see behind its lower edge.
            constexpr int Links=96;
            for(int K=0;K<Links;++K)
            {
                const double T0=double(K)/Links,T1=double(K+1)/Links;
                const double Z0=FMath::Lerp(196.,930.,T0),Z1=FMath::Lerp(196.,930.,T1);
                const double W0=FMath::Lerp(42.,20.,T0),W1=FMath::Lerp(42.,20.,T1),A0=T0*3.*Whole-.4,A1=T1*3.*Whole-.4;
                const int Id=Keeper(Z0);
                Leaf(Id,Skin(A0,Z0,2.2),Skin(A1,Z1,2.2),Skin(A1,Z1+W1,4.8),Skin(A0,Z0+W0,4.8),Fired(Blue));
                Leaf(Id,Skin(A0,Z0+W0+4.,3),Skin(A1,Z1+W1+4.,3),Skin(A1,Z1+W1*1.3+4.,4),Skin(A0,Z0+W0*1.3+4.,4),Sea);
            }
        }
        else if(Look==1)
        {
            // Four belts of glaze, each with a chain of lozenges.
            for(const double Z:{208.,392.,604.,846.})
            {
                const int Id=Keeper(Z),Count=Z<300.?16:Z<500.?12:8;
                const double Tall=Z<500.?46.:34.;
                // The lower edge turns in to the wall, because people look up at it.
                Spun(Id,Hub,{{Girth(Z-8.6)-.6,Z-8.6,Tint(Sea,.7)},{Girth(Z-7.)+3.,Z-7.,Sea},{Girth(Z-1.)+3.4,Z-1.,Sea},{Girth(Z)+2.4,Z,Tint(Sea,1.1)}},Staves);
                Turned(Id,Hub,Z,Z+Tall,Girth(Z)+2.4,Girth(Z+Tall)+2.4,Blue,Staves);
                for(int K=0;K<Count;++K)
                {
                    const double A=K*Whole/Count,Wide=Whole/Count*.34,Mid=Z+Tall*.5;
                    const V Low=Skin(A,Mid-Tall*.36,6),High=Skin(A,Mid+Tall*.36,6);
                    Facet(Id,Low,Skin(A+Wide,Mid,6),High,K%2?Cloth:Pale);
                    Facet(Id,High,Skin(A-Wide,Mid,6),Low,K%2?Cloth:Pale);
                }
            }
        }
        else
        {
            // Harlequin tiles, thinning out toward the neck.
            for(int J=0;J<7;++J)
            {
                const double Mid=214.+J*72.,Tall=30.-J*1.6;
                const int Id=Keeper(Mid-Tall),Count=J<4?12:8;
                for(int K=0;K<Count;++K)
                {
                    const double A=(K+(J%2)*.5)*Whole/Count,Wide=Whole/Count*.4;
                    const Tone Paint=Fired((K+J)%3==0?Sea:J%2?Ink:Blue);
                    Facet(Id,Skin(A,Mid-Tall,4),Skin(A+Wide,Mid,4),Skin(A,Mid+Tall,4),Paint);
                    Facet(Id,Skin(A,Mid+Tall,4),Skin(A-Wide,Mid,4),Skin(A,Mid-Tall,4),Paint);
                }
            }
            Turned(Kiln[3],Hub,880,902,Girth(880)+2.4,Girth(902)+2.4,Blue,Staves);
        }
        // The crown: a ring of teeth, a pierced dome or a pointed cowl.
        for(int K=0;K<8;++K)
        {
            const V Foot=Hub+Compass(K*Eighth)*81.;
            const FSide F(Foot,K*Eighth);
            if(Look==0)Trim(Kiln[3],F,V(-10,-17,1050),V(10,17,1078),K%2?Blue:Pale);
            else if(K%2==0)Trim(Kiln[3],F,V(-10,-9,1050),V(8,9,1086),Lime);
        }
        if(Look==1)
        {
            Spun(Kiln[3],Hub,{{92,1084,Blue},{92,1092,Blue},{92,1092,Pale},{83,1104,Pale},{62,1116,Pale},{32,1126,Pale},{0,1130,Pale}},20);
            Ball(Kiln[3],Hub+Lift(1134),V(9),Brass);
        }
        else if(Look==2)
        {
            Turned(Kiln[3],Hub,1084,1092,94,94,Pale,20);
            Spun(Kiln[3],Hub,{{94,1092,Tint(Blue,.86)},{46,1129,Blue},{0,1164,Tint(Blue,1.1)}},20);
            Ball(Kiln[3],Hub+Lift(1168),V(9),Brass);
        }
    }

    // A folded rug, soft along the folds at both ends of X. Without its sides it is a
    // ribbon tied round one.
    void Folded(int Id,const FSide& F,V Lo,V Hi,Tone Paint,bool Sides)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat Pose=Kit.Turn(F.Turn);
        // Its section by shares of the height, and the way each corner looks.
        static constexpr double Round[][4]={{.34,0.,-.2,-1.},{-.34,0.,.2,-1.},{0.,.3,1.,-.35},{0.,.7,1.,.35},
            {-.34,1.,.2,1.},{.34,1.,-.2,1.},{0.,.7,-1.,.35},{0.,.3,-1.,-.35}};
        constexpr int Corners=UE_ARRAY_COUNT(Round);
        const double Tall=Hi.Z-Lo.Z;
        auto Spot=[&](int K,double Y)
        {
            return Kit.At(F((K>0 && K<5?Hi.X:Lo.X)+Round[K][0]*Tall,Y,Lo.Z+Round[K][1]*Tall));
        };
        const int Base=Mesh.P.Num();
        for(int K=0;K<Corners;++K)
        {
            const V Normal=Pose.RotateVector(V(Round[K][2],0.,Round[K][3]).GetSafeNormal());
            Mesh.Vertex(Spot(K,Lo.Y),Normal,Tint(Paint,.94+.06*Round[K][3]));
            Mesh.Vertex(Spot(K,Hi.Y),Normal,Tint(Paint,.94+.06*Round[K][3]));
        }
        for(int K=0;K<Corners;++K)
        {
            const int A=Base+2*K,B=Base+2*((K+1)%Corners);
            Mesh.Tri(A,B,B+1);
            Mesh.Tri(A,B+1,A+1);
        }
        for(int End=0;Sides && End<2;++End)
        {
            const int Cap=Mesh.P.Num();
            for(int K=0;K<Corners;++K)Mesh.Vertex(Spot(K,End?Hi.Y:Lo.Y),Pose.RotateVector(V(0.,Way(End),0.)),Tint(Paint,.86));
            for(int K=1;K<Corners-1;++K)Mesh.Tri(Cap,Cap+K+(End?0:1),Cap+K+(End?1:0));
        }
    }
    // A low stall. X is toward the buyer. Rugs lie folded at one end of the
    // boards and rolled at the other.
    void Wares(V Spot,double Yaw,int Shift)
    {
        const int Id=Panel(Part::Prop,{},110);
        const FSide F(Spot,Yaw);
        Stop(Id,F,V(-56,-84,-10),V(56,84,30));
        Stop(Id,F,V(-30,-74,30),V(30,-16,68));
        Stop(Id,F,V(-44,12,30),V(44,62,72));
        if(!Ornate)return;
        const Tone Dyes[]={Cloth,Woven(Blue),Thread,Woven(Sea)};
        Trim(Id,F,V(-52,-80,-6),V(52,80,23),Lime);
        Trim(Id,F,V(-57,-85,23),V(57,85,30),Cedar);
        for(const int K:{-2,-1,0,1,2})Gem(Id,F,52.8,K*32.,10,13,9,K%2?Sea:Blue);
        Weave(Id,Flat(Spot+Lift(30),Yaw),.8,-80,8,-53,53,Dyes[(Shift+2)%4],Ink);
        for(int K=0;K<4;++K)
        {
            const double Z=33.+K*9.,Slack=K%2?2.:0.;
            Folded(Id,F,V(-30.+Slack,-74.+K*1.5,Z),V(30.-K,-16.-Slack,Z+8.4),Dyes[(K+Shift)%4],true);
            Folded(Id,F,V(-30.6+Slack,-60,Z-.4),V(30.6-K,-30,Z+8.8),Linen,false);
        }
        static constexpr double Rolls[][2]={{24.5,43},{50,43},{37,64.5}};
        for(int K=0;K<3;++K)
        {
            const double S=Rolls[K][0],Z=Rolls[K][1];
            // Each end shows the turns of the roll, and two cords hold it.
            const Tone Dye=Dyes[(K+Shift+1)%4],Dim=Tint(Dye,.66),Cord=Tint(Plum,.8);
            Spun(Id,F,V(0,S,Z),{{0,-44.4,Dim},{2.6,-44.8,Linen},{6.8,-44.8,Linen},{6.8,-44.8,Dim},{11.2,-44.2,Dye},{12.7,-42.4,Dye},
                {12.7,42.4,Dye},{11.2,44.2,Dye},{6.8,44.8,Dim},{6.8,44.8,Linen},{2.6,44.8,Linen},{0,44.4,Dim}},10);
            for(const double X:{-28.,28.})Spun(Id,F,V(X,S,Z),{{12.4,-2.6,Cord},{13.6,0,Plum},{12.4,2.6,Cord}},10);
        }
    }
    void Bazaar()
    {
        // A blue trellis leans on the shop and shades the first stall.
        const int Posts=Panel(Part::Timber);
        for(const double Y:{-448.,-230.})
        {
            Mass(Posts,V(785,Y-7.,Sunk),V(799,Y+7.,266),Blue);
            Trim(Posts,V(780,Y-12.,-6),V(804,Y+12.,16),Pale);
        }
        Mass(Posts,V(784,-472,266),V(800,-206,282),Ink);
        const int Shade=Panel(Part::Timber,{Posts,Shop[0]});
        Stop(Shade,V(XFront,-468,276),V(818,-210,288));
        for(const double Y:{-444.,-375.,-306.,-234.})Trim(Shade,V(XFront,Y-5.,268),V(818,Y+5.,282.5),Ink);
        for(int K=0;K<13;++K)Trim(Shade,V(490.+K*25.,-470,282),V(503.+K*25.,-208,288),K%4==2?Sea:Blue);
        // The lamp hangs from the sixth lath. The rug pole is tied under all of them.
        Lantern(Shade,V(621.5,-340,282),14,14);
        Blossom(Shade,V(500,-458,292),V(806,-458,294),V(22,20,15),100);
        Blossom(Shade,V(796,-452,280),V(794,-446,96),V(12,12,24),70);
        Blossom(Shade,V(806,-440,284),V(806,-330,276),V(12,22,20),60);

        // The rug leaves 144 cm beside the wall, a way in behind the stall.
        const int Hung=Panel(Part::Prop,{Shade});
        Stop(Hung,V(624,-463,92),V(764,-459,282));
        Weave(Hung,FSide(V(0,-458.5,0),ToStair),0,-764,-624,98,278,Cloth,Ink);
        Weave(Hung,FSide(V(0,-463.5,0),ToKiln),0,624,764,98,278,Thread,Blue);
        Pole(Hung,V(614,-461,279),V(774,-461,279),3.2,Plum,6);
        Wares(V(690,-368,0),ToStreet,0);

        // The second stall stands across the path, past the foot of the stair.
        const int Frame=Panel(Part::Timber);
        for(const double Y:{566.,734.})
        {
            Mass(Frame,V(700,Y-6.,Sunk),V(712,Y+6.,292),Blue);
            Mass(Frame,V(888,Y-6.,Sunk),V(900,Y+6.,261),Blue);
        }
        Trim(Frame,V(699,554,287),V(713,746,298),Ink);
        Trim(Frame,V(887,554,258),V(901,746,268),Ink);
        Stop(Frame,V(704,578,90),V(708,722,288));
        Weave(Frame,FSide(V(708.5,0,0),ToStreet),0,578,722,98,288,Blue,Thread);
        Weave(Frame,FSide(V(703.5,0,0),ToDunes),0,-722,-578,98,288,Cloth,Ink);
        const int Sail=Panel(Part::Prop,{Frame});
        Kit.Block(Sail,V(811,650,282),V(120.5,96,2),FQuat(V::RightVector,FMath::Atan2(38.,238.)));
        Awning(Sail,V(692,554,302),V(692,746,302),V(930,554,264),V(930,746,264),0,8,17,Cloth,Linen);
        Lantern(Sail,V(800,650,283),6,13);
        Wares(V(812,650,0),ToStreet,2);

        // Two great jars at the gate.
        for(const double S:{-1.,1.})
        {
            const TGuardValue<bool> Workshop(InStudio,true);
            const V Foot(670,S*224.,0);
            const int Jar=Panel(Part::Prop,{},110);
            Stop(Jar,Foot+V(-20,-20,-10),Foot+V(20,20,92));
            Pot(Jar,Foot-Lift(4),102,28,S>0.?1:0,Terra,Blue);
            Girdle(Jar,Foot-Lift(4),102,28,S>0.?1:0,50,58,Pale);
            Blossom(Jar,Foot+Lift(102),Foot+Lift(132),V(25,25,14),44);
        }

        // Packing crates, a step of 112, 110 and 108 cm up to the patio. More than
        // a metre lies open between them and the kiln, so no corner is sealed off.
        const int Base=Panel(Part::Prop,{},170),Upper=Panel(Part::Prop,{Base},130);
        Crate(Base,V(-266,-552,-10),V(-152,-437,112),Terra);
        Crate(Base,V(-150,-552,-10),V(-36,-437,112),Tile);
        Crate(Upper,V(-150,-552,112),V(-30,-437,222),Terra);
    }

    void StudioWare()
    {
        const TGuardValue<bool> Workshop(InStudio,true);
        // The wheel, with a jar half thrown and a stool behind it.
        const V Hub(82,-302,0);
        const int Wheel=Panel(Part::Prop);
        Stop(Wheel,Hub+V(-32,-32,-10),Hub+V(32,32,64));
        Stop(Wheel,Hub+V(-17,-84,-10),Hub+V(17,-50,44));
        Spun(Wheel,Hub,{{39,2,Tint(Earth,.8)},{39.4,5,Earth},{39.2,13,Earth},{37.4,15,Tint(Earth,1.06)},{37.4,15,Terra},{0,15,Terra}},36);
        Turned(Wheel,Hub,15,56,8,8,Plum,12);
        for(const double S:{-1.,1.})Planed(Wheel,Hub+V(S*32.,-6,-4),Hub+V(S*38.,6,54),Cedar);
        Planed(Wheel,Hub+V(-38,-9,46),Hub+V(38,9,53),Cedar);
        Spun(Wheel,Hub,{{29.6,56,Tint(Blue,.8)},{31.2,58,Blue},{31,61.4,Blue},{29.6,63,Tint(Blue,1.12)},
            {29.6,63,Slip},{26.,63,Slip},{25.6,63.45,Terra},{24.5,63.45,Terra},{24.,63,Slip},
            {18.,63,Slip},{17.,63.5,Tint(Terra,1.1)},{16.,63,Slip},{0,63,Slip}},36);
        Pot(Wheel,Hub+Lift(63),35,16,1,Slip,Slip,5);
        // The seat keeps a plain disc, on which the engraver draws the rings of the tree.
        Spun(Wheel,Hub+V(0,-67,0),{{15.6,37,Tint(Cedar,.8)},{17.6,40,Cedar},{18,43,Tint(Cedar,1.08)},{17,44,Tint(Cedar,1.16)}},18);
        Turned(Wheel,Hub+V(0,-67,0),44,44,17,0,Cedar,18);
        for(int K=0;K<3;++K)
        {
            const V Ray=Compass(K*Whole/3.+.5);
            Pole(Wheel,Hub+V(0,-67,38)+Ray*8.,Hub+V(0,-67,-4)+Ray*16.,2.6,Plum,6);
        }
        Weave(Wheel,Flat(V(70,-318,0)),1.,-70,78,-86,86,Cloth,Terra);

        // Glazing bench behind the hatch.
        const int Bench=Panel(Part::Timber);
        Stop(Bench,V(372,-384,-10),V(440,-166,84));
        Trim(Bench,V(377,-380,-6),V(438,-170,76),Lime);
        Planed(Bench,V(368,-388,76),V(444,-162,84.6),Cedar,1.4);
        const FSide Near(V(377,-275,0),ToDunes);
        for(const int K:{-2,-1,0,1,2})
        {
            Plate(Bench,Near,.8,K*41.-18.,K*41.+18.,10,68,K%2?Sea:Blue);
            Inlay(Bench,Near,1.16,K*41.,39,12,20,Pale);
        }
        static constexpr double Ware[][4]={{404,-352,34,17},{412,-304,20,22},{398,-262,42,13},{414,-220,18,20},{402,-186,32,14}};
        for(int K=0;K<5;++K)
            Pot(Bench,V(Ware[K][0],Ware[K][1],84.6),Ware[K][2],Ware[K][3],K%2?3:K/2,Terra,K==0?Sea:K==2?Blue:K==4?Cloth:Pale,1+K%2);
        // Three brushes left in the rinsing bowl, still tipped with glaze.
        for(const int K:{-1,0,1})
        {
            const V Toe(412.+3.*K,-304.,86.),Ferrule(409.+11.*K,-304.+5.*K,K<0?126.:K?130.:136.);
            const V Aim=(Ferrule-Toe).GetSafeNormal();
            Pole(Bench,Toe,Ferrule,1.1,Cedar,9);
            Spun(Bench,Ferrule,FQuat::FindBetweenNormals(V::UpVector,Aim),{{1.,-5.,Plum},{1.6,-4.5,Brass},
                {1.65,-.6,Brass},{1.45,.4,Plum},{1.91,3.,Linen},{1.58,5.,K?Sea:Blue},{0.,8.,K?Blue:Ink}},12);
        }

        // Three shelves of finished ware.
        const int Rack=Panel(Part::Timber);
        Stop(Rack,V(188,234,-10),V(432,266,212));
        for(const double X:{188.,306.,424.})Planed(Rack,V(X,236,-4),V(X+8.,266,212),Cedar);
        for(int K=0;K<4;++K)Planed(Rack,V(184,233,34.+K*56.),V(436,267,39.+K*56.),Plum);
        // Two to the left of the middle post and three to its right.
        static constexpr double Spots[]={224,278,333,369,405};
        const FSide Above(V(0,268,0),ToKiln);
        Dish(Cheek[1],Above,235.,247.,21.,Blue,Pale);
        Dish(Cheek[1],Above,306.,254.,27.,Pale,Sea);
        Dish(Cheek[1],Above,377.,247.,21.,Sea,Pale);
        for(int J=0;J<3;++J)for(int K=0;K<5;++K)
        {
            const int Mix=(J*2+K*3)%4;
            const double Tall=Mix==3?18.:28.+4.*((J+K)%4),R=Mix==3?17.:Mix==1?16.:13.;
            const Tone Glaze=(J+K)%4==0?Blue:(J+K)%4==1?Pale:(J+K)%4==2?Sea:Cloth;
            // Their handles point along the shelf.
            Pot(Rack,V(Spots[K],250,39.+J*56.),Tall,R,Mix,Terra,Glaze,1+(J+K)%2,0.);
        }

        // Clay and slip in the corner by the parlour wall.
        const int Store=Panel(Part::Prop,{},100);
        static constexpr double Jars[][4]={{-108,224,106,34},{-114,154,78,27},{-106,98,54,21}};
        for(int K=0;K<3;++K)
        {
            const V Foot(Jars[K][0],Jars[K][1],0);
            const double Tall=Jars[K][2],R=Jars[K][3];
            Stop(Store,Foot+V(-R*.76,-R*.76,-10),Foot+V(R*.76,R*.76,Tall*.94));
            Pot(Store,Foot-Lift(3),Tall,R,K%2,Terra,K==0?Blue:K==1?Slip:Sea,3-K%2);
        }
    }

    void Rooms()
    {
        // The parlour: a divan round the corner, tea, and a carpet on the sand.
        const int Divan=Panel(Part::Prop,{},120);
        Stop(Divan,V(-836,12,-10),V(-766,266,40));
        Stop(Divan,V(-766,196,-10),V(-672,266,40));
        Trim(Divan,V(-837,10,-6),V(-768,267,25),Lime);
        Trim(Divan,V(-768,198,-6),V(-670,267,25),Lime);
        Pad(Divan,V(-836,12,25),V(-765,266,40),Cloth);
        Pad(Divan,V(-765,195,25),V(-672,266,40),Cloth);
        const FSide Long(V(-768,0,0),ToStreet),Cross(V(0,198,0),ToKiln);
        for(int K=0;K<4;++K)Gem(Divan,Long,.8,36.+K*42.,10,16,10,K%2?Sea:Blue);
        for(int K=0;K<2;++K)Gem(Divan,Cross,.8,-741.+K*46.,10,18,10,K?Blue:Sea);
        for(int K=0;K<4;++K)Cushion(Divan,V(-824,42.+K*56.,56),V(10,25,17),K%2?Blue:Thread);
        for(int K=0;K<2;++K)Cushion(Divan,V(-741.+K*46.,254,56),V(23,10,17),K?Thread:Blue);

        const V Tea(-690,104,0);
        const int Tray=Panel(Part::Prop);
        Stop(Tray,Tea+V(-26,-26,-10),Tea+V(26,26,35));
        Spun(Tray,Tea,{{12,-4,Tint(Cedar,.8)},{12.6,8,Cedar},{16,21,Cedar},{22,31,Tint(Cedar,.9)}},12);
        Spun(Tray,Tea,{{37,31,Tint(Brass,.8)},{39.4,33.4,Brass},{40,35.8,Tint(Brass,1.06)},{38.6,36.4,Tint(Brass,1.1)},{36.8,35,Brass},{0,35,Tint(Brass,.96)}},22);
        Pot(Tray,Tea+V(-8,6,35),24,10,2,Blue,Blue,0);
        for(int K=0;K<3;++K)Pot(Tray,Tea+Compass(K*2.1+.4)*22.+Lift(35),7,5,3,Pale,K%2?Sea:Blue,1);
        Weave(Tray,Flat(V(-644,88,0)),1.,-94,94,-122,122,Thread,Ink);

        const int Jar=Panel(Part::Prop,{},100);
        Stop(Jar,V(-494,-388,-10),V(-450,-344,90));
        Pot(Jar,V(-472,-366,-3),100,29,0,Terra,Sea,2,.4);
        Girdle(Jar,V(-472,-366,-3),100,29,0,49,56,Pale);

        // The chamber: the bed fills its alcove.
        const int Bed=Panel(Part::Prop,{Cover[1]},110);
        Stop(Bed,V(-836,306,One),V(-716,474,One+40.));
        Planed(Bed,V(-837,304,One),V(-715,475,One+20.),Cedar,1.4);
        Pad(Bed,V(-834,308,One+20.),V(-718,472,One+36.),Linen,5);
        // The blanket is drawn flat under its spread.
        Pad(Bed,V(-836,304,One+22.),V(-716,412,One+40.),Blue,2.4,0.);
        Weave(Bed,Flat(V(-776,358,One+40.)),.6,-52,52,-54,54,Blue,Cloth);
        for(const double X:{-806.,-746.})Cushion(Bed,V(X,446,One+44.),V(25,17,11),X<-780.?Thread:Cloth);

        const int Settle=Panel(Part::Prop,{Floor[0][1]});
        Stop(Settle,V(-836,14,One),V(-784,186,One+42.));
        Trim(Settle,V(-837,12,One),V(-786,188,One+30.),Lime);
        Pad(Settle,V(-836,14,One+30.),V(-783,186,One+42.),Thread,6);
        const FSide Seat(V(-786,100,One),ToStreet);
        for(const int K:{-1,0,1})Gem(Settle,Seat,.8,K*54.,15,21,11,K?Blue:Sea);
        for(const double Y:{36.,164.})Cushion(Settle,V(-814,Y,One+54.),V(17,16,13),Cloth);

        // A loom, warped and half woven.
        const int Loom=Panel(Part::Timber,{Floor[1][1]},110);
        Stop(Loom,V(-472,226,One),V(-328,262,One+156.));
        for(const double X:{-472.,-340.})Planed(Loom,V(X,228,One),V(X+12.,260,One+156.),Cedar,1.4);
        Planed(Loom,V(-478,232,One+144.),V(-322,256,One+157.),Plum,1.4);
        Planed(Loom,V(-460,232,One+12.),V(-340,256,One+26.),Plum,1.4);
        Trim(Loom,V(-456,242,One+26.),V(-344,246,One+144.),Linen);
        Weave(Loom,FSide(V(0,241,One),ToKiln),0,-452,-348,28,96,Thread,Blue);
        for(int K=0;Ornate && K<3;++K)Ball(Loom,V(-318,238.,One+7.+K*.1)+V(K*17.,K%2*13.,0),V(8),K==0?Cloth:K==1?Woven(Blue):Thread);

        const int Stand=Panel(Part::Prop,{Floor[1][1]});
        Stop(Stand,V(-246,142,One),V(-190,230,One+72.));
        for(const double X:{-244.,-198.})for(const double Y:{144.,222.})Trim(Stand,V(X,Y,One),V(X+6.,Y+6.,One+66.),Plum);
        Planed(Stand,V(-248,140,One+66.),V(-188,232,One+72.),Cedar);
        Planed(Stand,V(-242,146,One+20.),V(-194,226,One+24.),Cedar);
        Pot(Stand,V(-220,170,One+72.),16,21,3,Terra,Blue,1);
        Pot(Stand,V(-214,212,One+72.),34,11,2,Terra,Sea,1);
        Pot(Stand,V(-220,184,One+24.),28,15,1,Terra,Cloth);

        // Rugs on boards belong to the boards.
        Weave(Floor[1][1],Flat(V(-392,124,One)),1.2,-82,82,-104,104,Cloth,Ink);
    }

    // A small table on one turned leg. Its top is a glazed tile in a rounded clay rim.
    void Table(int Id,V Foot,double Wide,double Slim,double R,Tone Glaze)
    {
        Spun(Id,Foot,{{Wide,0.,Tint(Cedar,.8)},{.5*(Wide+Slim)-1.,9.,Cedar},{Slim-.6,20.,Cedar},{Slim+1.,30.,Tint(Cedar,.86)}},12);
        Spun(Id,Foot,{{R-2.2,30.,Tint(Pale,.82)},{R-.2,32.2,Pale},{R,34.4,Pale},{R-1.2,35.,Tint(Pale,1.03)},{R-2.4,34.4,Tint(Pale,.92)},
            {R-2.4,34.4,Glaze},{0.,34.4,Glaze}},20);
    }

    void Terraces()
    {
        // The patio: a long seat under the trellis, and ware drying in the sun.
        const TGuardValue<bool> Workshop(InStudio,true);
        const int Lounge=Panel(Part::Prop,{Patio[0][0],Patio[1][0]},110);
        Stop(Lounge,V(112,-402,One),V(394,-346,One+40.));
        Stop(Lounge,V(232,-286,One),V(284,-234,One+34.));
        Trim(Lounge,V(110,-404,One),V(396,-348,One+26.),Lime);
        Pad(Lounge,V(112,-402,One+26.),V(394,-344,One+40.),Cloth);
        const FSide Sitting(V(253,-348,One),ToStair);
        for(int K=0;K<6;++K)Gem(Lounge,Sitting,.8,-118.+K*47.,13,18,10,K%2?Sea:Blue);
        for(int K=0;K<5;++K)Cushion(Lounge,V(143.+K*55.,-392,One+55.),V(23,10,16),K%2?Blue:Thread);
        const V Low(258,-260,One);
        Table(Lounge,Low,20,14,38,Blue);
        Pot(Lounge,Low+V(-8,4,34),25,10,2,Terra,Sea,1);
        for(const double S:{-1.,1.})Pot(Lounge,Low+V(S*19.,-S*12.,34),7,6,3,Pale,Blue,1);
        Weave(Lounge,Flat(Low),1.2,-72,56,-124,124,Thread,Ink);

        const int Drying=Panel(Part::Timber,{Patio[1][1]},100);
        Stop(Drying,V(206,214,One),V(424,266,One+72.));
        for(const double X:{208.,312.,416.})for(const double Y:{216.,258.})Trim(Drying,V(X,Y,One),V(X+6.,Y+6.,One+66.),Cedar);
        Planed(Drying,V(202,211,One+66.),V(428,268,One+72.),Cedar);
        Planed(Drying,V(208,218,One+24.),V(422,262,One+28.),Cedar);
        for(int K=0;K<8;++K)
            Pot(Drying,V(224.+K*26.,K%2?228:252,One+72.),K%3?22.+3.*(K%4):14.,K%3?10:12,K%3?K%3:3,Slip,K%4==1?Terra:Slip);
        for(int K=0;K<5;++K)Pot(Drying,V(232.+K*41.,240,One+28.),20,16,K%2?1:3,K%2?Terra:Slip,Slip,3);

        // The veranda: a long seat in the shade, and a glass for the view.
        const TGuardValue<bool> Guest(InStudio,false);
        const int Seat=Panel(Part::Prop,{Roof[1][0]},110);
        Stop(Seat,V(-470,-128,Two),V(-232,-74,Two+40.));
        Trim(Seat,V(-472,-126,Two),V(-230,-72,Two+26.),Lime);
        Pad(Seat,V(-470,-130,Two+26.),V(-232,-74,Two+40.),Thread);
        const FSide Shaded(V(-351,-126,Two),ToKiln);
        for(int K=0;K<5;++K)Gem(Seat,Shaded,.8,-94.+K*47.,13,18,10,K%2?Sea:Blue);
        for(int K=0;K<4;++K)Cushion(Seat,V(-438.+K*58.,-84,Two+55.),V(23,10,16),K%2?Cloth:Blue);
        Stop(Seat,V(-374,-200,Two),V(-326,-152,Two+34.));
        const V Board(-350,-176,Two);
        Table(Seat,Board,16,11,32,Sea);
        Pot(Seat,Board+V(4,2,34),22,9,2,Terra,Blue,1);
        Weave(Seat,Flat(V(-350,-180,Two)),1.2,-44,50,-112,112,Cloth,Ink);

        const V Eye(-798,-352,Two+118.);
        const V Aim=Compass(-2.45)*cos(.13)+Lift(sin(.13));
        const int Glass=Panel(Part::Prop,{Roof[0][0]});
        Stop(Glass,V(-812,-366,Two),V(-784,-338,Two+132.));
        for(int K=0;K<3;++K)Pole(Glass,Eye-Lift(6),V(Eye.X,Eye.Y,Two)+Compass(K*Whole/3.+.7)*31.,2.6,Cedar,5);
        Ball(Glass,Eye-Lift(5),V(7),Brass);
        // Eyepiece, draw tube, barrel and hood, all turned on the line of sight.
        const FQuat Sight=FQuat::FindBetweenNormals(V::UpVector,Aim);
        Spun(Glass,Eye,Sight,{{0,-47.4,Soot},{3,-48,Plum},{3.8,-46.8,Plum},{3.5,-39,Plum}},12);
        Spun(Glass,Eye,Sight,{{4,-40,Tint(Brass,.84)},{5.2,-38.6,Brass},{5,2.6,Brass}},12);
        Spun(Glass,Eye,Sight,{{6,1.6,Tint(Blue,.84)},{7.6,3.4,Blue},{7.5,45,Blue}},12);
        Spun(Glass,Eye,Sight,{{8.2,43.6,Tint(Brass,.84)},{9.6,45.4,Brass},{9.5,51,Brass},{8.6,52.2,Tint(Brass,1.08)},{7.8,50.4,Tint(Brass,.7)},{0,49.6,Ink}},12);

        // An orange tree looks over the rail at the street.
        const V Bed(-216,212,Two);
        const int Tree=Panel(Part::Prop,{Roof[1][1]});
        Stop(Tree,Bed+V(-23,-23,0),Bed+V(23,23,46));
        // The tub draws in over a foot, like the jars, and swells a little on its way up.
        Spun(Tree,Bed,{{23,0,Tint(Blue,.74)},{21.4,2.6,Tint(Blue,.8)},{25.6,16,Blue},{29,30,Blue},{30,40,Blue}},24);
        Spun(Tree,Bed,{{29.6,39.6,Tint(Pale,.8)},{33.2,41.2,Pale},{33.8,44,Pale},{33.2,46.8,Pale},{31.4,48,Tint(Pale,1.03)},{29.8,45.4,Tint(Pale,.8)},
            {29.8,45.4,Soot},{0,46.4,Soot}},24);
        Pole(Tree,Bed+Lift(44),Bed+V(3,2,128),4.6,Cedar,8);
        static constexpr double Leaves[][4]={{0,0,154,40},{25,9,136,29},{-23,14,140,30},{-4,-25,138,29}};
        for(int K=0;K<4;++K)Ball(Tree,Bed+V(Leaves[K][0],Leaves[K][1],Leaves[K][2]),V(Leaves[K][3],Leaves[K][3],Leaves[K][3]*.86),Tint(K%2?Sprig:Frond,.88),10);
        // Leaves break the outline of each ball. They hang down its sides and stand up
        // at the crown.
        for(int J=0;Ornate && J<44;++J)
        {
            const auto& Tuft=Leaves[J%4];
            const int Turn=J/4;
            const double A=2.399*Turn+1.7*(J%4),Z=1.-1.5*(Turn+.5)/11.;
            const V Out=Compass(A)*FMath::Sqrt(1.-Z*Z)+Lift(Z),Fall=(Compass(A+.9)*.7-Lift(1.)).GetSafeNormal();
            const V Heart=Bed+V(Tuft[0],Tuft[1],Tuft[2])+Out*V(Tuft[3],Tuft[3],Tuft[3]*.86);
            Vane(Tree,Heart,(Fall-Out*(Fall|Out)).GetSafeNormal(),Out,Out,9.+J%3,Tint(J%2?Sprig:Frond,.94+.1*Z),true);
        }
        for(int K=0;K<9;++K)
        {
            const double A=K*2.399;
            Ball(Tree,Bed+Compass(A)*(38.-6.*(K%2))+Lift(126.+K*5.),V(6.5),Citrus);
        }
    }

    // Four rooms, one walk each. Both upper walks share their points as far as
    // they share the way, so that a bot can change from one to the other.
    void Sockets()
    {
        // The studio, straight in at the gate.
        Kit.Chest(V(40,190,0),ToKiln);
        Kit.Walk({V(1620,0,0),V(700,0,0),V(260,0,0),V(40,50,0)});
        // The parlour, by the back door.
        Kit.Chest(V(-240,180,0),ToDunes);
        Kit.Walk({V(-1560,-190,0),V(-900,-190,0),V(-640,-190,0),V(-380,180,0)});
        // The chamber, by the first flight and across the patio.
        Kit.Chest(V(-690,-300,One),ToStreet,Floor[0][0]);
        Kit.Walk({V(1620,0,0),V(940,Lane,0),V(XFoot,Lane,0),V(XHead,Lane,One),V(-62,Lane,One),V(-62,0,One),
            V(-290,0,One),V(-550,-300,One)});
        // The veranda, by both flights.
        Kit.Chest(V(-300,-290,Two),ToDunes,Roof[1][0]);
        Kit.Walk({V(1620,0,0),V(940,Lane,0),V(XFoot,Lane,0),V(XHead,Lane,One),V(XFoot2,Lane,One),V(XHead2,Lane,Two),
            V(-764,Lane,Two),V(-764,190,Two),V(-640,-150,Two),V(-440,-290,Two)});
    }

    // From the ground up, because a support has to exist before it is named.
    void Build()
    {
        Studio();
        GuestHouse();
        StreetPorch();
        Loggia();
        Decks();
        Chamber();
        Veranda();
        Kiosk();
        Pergola();
        ChimneyKiln();
        Bazaar();
        StudioWare();
        Rooms();
        Terraces();
        // Both start at the ends of the canopy beams.
        Garland(Canopy,Portal,V(-182,-45,915),V(624,0,612),34,19);
        Garland(Canopy,Kiln[3],V(-182,-385,915),V(222,-606,986),46,11);
        Sockets();
    }
};
}

void Cobalt(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    CobaltArt::FPottery(Site,Origin,Yaw,Edition).Build();
}
}
