#include "NightStructure.h"
#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
void Coppergate(FNightLandscape& Site,FVector Origin,double Yaw);

// The old maple traders' fort, from the road inwards:
//   gatehouse    two drums with a guard room each, and a chamber over the passage
//   exchange     on the -Y side. Shops behind an arcade, with a restaurant on their roof
//   weigh hall   on the +Y side. A counting room above it, then a terrace at 720
//   plaza        open to both wings, the keep and a gate in each long wall
//   keep         great hall, upper hall with a balcony, and a door to either wall walk
//   cooperage    its flat roof carries the stair to the clock tower
// At 360 all of it is one ring that can be walked either way. The terrace and the room
// under the clock are the two high places. Neither is a dead end: both can be left over
// the parapet.
// What carries what: ground walls > slabs at 360 > upper walls > slabs at 720 > parapets,
// gables, clock and roofs. A panel stands while one support does.
namespace CoppergateArt
{
using V=FVector;
using Part=ENightPart;
using Tone=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI,Quarter=UE_DOUBLE_PI*.5,Eighth=UE_DOUBLE_PI*.25;
// Finished floors, the undersides of their slabs, and how deep a footing goes.
constexpr double One=360.,Two=720.,Slab=24.,Below=One-Slab,Above=Two-Slab,Root=-40.;
// The head of an opening, over its own floor. Arches spring lower but never below 220.
constexpr double Lintel=256.,Spring=232.,Crown=292.;
// Every flight climbs one floor on the same slope.
constexpr double Run=560.,Wide=210.;

const Tone Brick(0xc9613d,.9f),Rust(0xb14f34,.9f),Clinker(0x7f403b,.9f),Amber(0xeca751,.87f);
const Tone Honey(0xf6c77f,.87f),Lime(0xffeac6,.85f),Footing(0x71504f,.92f),Clay(0xcf7c52,.9f);
const Tone Verdigris(0x55bca3,.52f,.22f),Patina(0x85dec6,.55f,.18f),Deep(0x2e8b7e,.5f,.26f);
const Tone Copper(0xde8044,.34f,.55f),Penny(0xaa573b,.42f,.42f),Gilt(0xffc34f,.33f,.55f,.16f),Iron(0x434354,.5f,.35f);
const Tone Oak(0x8e5839,.8f),Plank(0xbb8151,.8f),Pine(0xd8a66d,.82f),Dusk(0x2d2637,.9f);
const Tone Linen(0xfff3da,.9f),Crimson(0xda4430,.84f),Teal(0x208b87,.82f),Saffron(0xffb834,.82f);
const Tone Glow(0xffb552,.34f,.08f,.8f),Ember(0xff8436,.38f,.05f,.95f),Syrup(0xb8561d,.16f,.1f,.35f);
const Tone Leafage(0x6b9a4c,.9f),Scarlet(0xdc3e2c,.85f),Flame(0xf27030,.85f),Gold(0xffb332,.85f);

static double Way(int K){return K?1.:-1.;}
static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
// The same paint in more or less light, and a wash from one paint to another. A lamp keeps
// its strength.
static Tone Toned(Tone Paint,double Light)
{
    const float Lamp=Paint.Color.A;
    Paint.Color*=float(Light);
    Paint.Color.A=Lamp;
    return Paint;
}
static Tone Wash(const Tone& A,const Tone& B,double T)
{
    const float S=float(FMath::Clamp(T,0.,1.));
    return Tone(FMath::Lerp(A.Color,B.Color,S),FMath::Lerp(A.Rough,B.Rough,S),FMath::Lerp(A.Metal,B.Metal,S));
}
// A point on the curve from A to D. It leaves towards B and arrives from C.
static V Bend(V A,V B,V C,V D,double T)
{
    const double S=1.-T;
    return A*(S*S*S)+B*(3.*S*S*T)+C*(3.*S*T*T)+D*(T*T*T);
}
// The steps that half a circle needs. A small one looks just as round with fewer.
static int Bends(double R){return FMath::Clamp(6+int(R/6.),8,14);}
// A triangle whose front is the side its corners are lit from, and a patch of two.
static void Facet(Reef::FReefMesh& Mesh,int A,int B,int D)
{
    const V Face=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
    if(Face.IsNearlyZero())return;
    const bool Back=(Face|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.;
    Mesh.Tri(A,Back?D:B,Back?B:D);
}
static void Patch(Reef::FReefMesh& Mesh,int A,int B,int D,int E)
{
    Facet(Mesh,A,B,D);
    Facet(Mesh,A,D,E);
}

/** One ring of a turned piece: how far it is from the axis, how high, and its paint. */
struct FRim
{
    double Reach,Rise;
    Tone Coat;
};
// 0 where ring J of an outline runs on into the next one. A ring that is listed twice is a
// hard edge, which is 1, or only the edge of a paint if its two coats differ, which is 2.
static int Broken(const FRim* Rims,int Count,int J)
{
    if(J<0 || J+1>=Count || Rims[J].Reach!=Rims[J+1].Reach || Rims[J].Rise!=Rims[J+1].Rise)return 0;
    return Rims[J].Coat.Color==Rims[J+1].Coat.Color?1:2;
}
// The way an outline looks at ring J. X is away from the axis and Y is up.
static FVector2D Facing(const FRim* Rims,int Count,int J)
{
    static constexpr int Hop[]={1,0,2};
    const FRim& Prior=Rims[FMath::Max(0,J-Hop[Broken(Rims,Count,J-1)])];
    const FRim& After=Rims[FMath::Min(Count-1,J+Hop[Broken(Rims,Count,J)])];
    return FVector2D(After.Rise-Prior.Rise,Prior.Reach-After.Reach).GetSafeNormal();
}

// One face of the fort. X points out of it, Y runs along it and Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    // The other face of a wall. Y runs the opposite way there.
    FBay Behind(double Depth) const
    {
        FBay F=*this;
        F.Base=At(V(-Depth,0.,0.));
        F.Turn=Turn*FQuat(V::UpVector,UE_DOUBLE_PI);
        return F;
    }
    // The line of a parapet on top of it.
    FBay Raised(double Z,double In) const
    {
        FBay F=*this;
        F.Base=At(V(-In,0.,Z));
        return F;
    }
};

struct FFort
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;

    FFort(FNightLandscape& Site,V Origin,double Yaw):Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()){}

    // ---- Structure ------------------------------------------------------

    int Panel(Part Type,std::initializer_list<int> Supports={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(const int Base:Supports)Kit.RestOn(Id,Base);
        return Id;
    }
    // Corners may arrive mirrored, so extents are always absolute.
    void Mass(int Id,V Lo,V Hi,Tone Paint)
    {
        Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Paint);
        Burnish(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Paint);
    }
    void Wall(int Id,const FBay& F,V Lo,V Hi,Tone Paint)
    {
        Kit.Solid(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Paint,F.Turn);
        Burnish(Id,F.At((Lo+Hi)*.5),((Hi-Lo)*.5).GetAbs(),Paint,F.Turn);
    }
    void Stop(int Id,V Lo,V Hi)
    {
        Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());
    }

    // ---- Ornament -------------------------------------------------------

    // Light that rolls over the edges of the metal box laid last, the more the narrower it is.
    // Copper and iron look forged that way, and the box keeps the corners and the triangles it
    // had. The engraver needs brick, plaster and timber flat, so those stay as they are.
    void Burnish(int Id,V Middle,V Half,const Tone& Paint,FQuat R=FQuat::Identity)
    {
        if(!Ornate || Paint.Metal<.15f)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(R);
        const V Heart=Kit.At(Middle);
        for(int K=Mesh.P.Num()-24;K<Mesh.P.Num();++K)
        {
            const V Spot=World.UnrotateVector(Mesh.P[K]-Heart);
            V Out=World.UnrotateVector(Mesh.N[K]);
            for(int A=0;A<3;++A)
                if(FMath::Abs(Out[A])<.5)Out[A]=FMath::Sign(Spot[A])*.36*FMath::Min(1.,5./FMath::Max(1.,Half[A]));
            Mesh.N[K]=World.RotateVector(Out.GetSafeNormal());
        }
    }
    // The same for a flight of metal steps that the kit has just laid. It is nothing but boxes
    // of 24 corners, and in each of them every eighth corner looks along another axis.
    void Burnish(int Id)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        for(int Base=0;Base+24<=Mesh.P.Num();Base+=24)
        {
            const V Axes[]={Mesh.N[Base],Mesh.N[Base+8],Mesh.N[Base+16]};
            V Heart=V::ZeroVector;
            for(int K=0;K<24;++K)Heart+=Mesh.P[Base+K]/24.;
            for(int K=0;K<24;++K)
            {
                const V Own=Mesh.N[Base+K],Spot=Mesh.P[Base+K]-Heart;
                V Out=Own;
                for(const V& Axis:Axes)
                {
                    const double Far=Spot|Axis;
                    if(FMath::Abs(Own|Axis)<.5)Out+=Axis*(FMath::Sign(Far)*.36*FMath::Min(1.,5./FMath::Max(1.,FMath::Abs(Far))));
                }
                Mesh.N[Base+K]=Out.GetSafeNormal();
            }
        }
    }
    void Fit(int Id,V Lo,V Hi,Tone Paint)
    {
        if(!Ornate)return;
        const V Middle=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        Kit.Box(Id,Middle,Half,Paint);
        Burnish(Id,Middle,Half,Paint);
    }
    void Trim(int Id,const FBay& F,V Lo,V Hi,Tone Paint,FQuat Lean=FQuat::Identity)
    {
        if(!Ornate)return;
        const V Middle=F.At((Lo+Hi)*.5),Half=((Hi-Lo)*.5).GetAbs();
        Kit.Box(Id,Middle,Half,Paint,F.Turn*Lean);
        Burnish(Id,Middle,Half,Paint,F.Turn*Lean);
    }
    void Pole(int Id,V From,V To,double R,Tone Paint,int Sides=10)
    {
        if(Ornate)Kit.Rod(Id,From,To,R,Paint,Sides);
    }
    void Ball(int Id,V At,V Size,Tone Paint,int Steps=10)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(At),Size,Paint,Steps,Kit.Turn());
    }
    void Turned(int Id,V At,double Lo,double Hi,double R0,double R1,Tone Paint,int Steps)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(At),Lo,Hi,R0,R1,Paint,Steps,0.,2.*Pi,Kit.Turn());
    }
    // Revolved about the way a face looks. Angle zero lies along the face.
    static FQuat Outward(){return FQuat(.5,.5,.5,.5);}
    void Disc(int Id,const FBay& F,V At,double Lo,double Hi,double R0,double R1,Tone Paint,int Steps,double From=0.,double To=2.*Pi)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(F.At(At)),Lo,Hi,R0,R1,Paint,Steps,From,To,Kit.Turn(F.Turn*Outward()));
    }
    void Ring(int Id,const FBay& F,V At,double R,double Gauge,Tone Paint,int Steps,int Cross,double From=0.,double To=2.*Pi)
    {
        if(Ornate)Kit.Art(Id).Hoop(Kit.At(F.At(At)),R,Gauge,Paint,Steps,Cross,Kit.Turn(F.Turn*Outward()),From,To);
    }
    // A turned piece with a curved outline, listed from its foot to its head. The rings share
    // their corners, so light bends over a belly or a lip. The engraver only lays courses and
    // grain around plain pairs of rings, so the broad faces of brick, stone, plaster and timber
    // stay with Turned.
    void Spun(int Id,V Foot,std::initializer_list<FRim> Outline,int Sides,FQuat Pose=FQuat::Identity)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FRim* Rims=Outline.begin();
        const int Count=int(Outline.size());
        const V Middle=Kit.At(Foot);
        const FQuat World=Kit.Turn(Pose);
        const V Up=World.GetAxisZ();
        int Last=0;
        for(int J=0;J<Count;++J)
        {
            const FVector2D Look=Facing(Rims,Count,J);
            const bool Joined=J>0 && !Broken(Rims,Count,J-1);
            const bool Tip=Rims[J].Reach<=0.,Shut=Joined && Rims[J-1].Reach<=0.;
            const int First=Mesh.P.Num();
            for(int K=0;K<(Tip?1:Sides);++K)
            {
                const V Spoke=World.RotateVector(Compass(K*2.*Pi/Sides));
                const V Out=Tip?Up*(Look.Y<0.?-1.:1.):Spoke*Look.X+Up*Look.Y;
                Mesh.Vertex(Middle+Spoke*Rims[J].Reach+Up*Rims[J].Rise,Out,Rims[J].Coat);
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
    // Such an outline around eight flat sides, with a crisp mitre at every corner. Its
    // distances are to the middle of a side.
    void Eightfold(int Id,V C,std::initializer_list<FRim> Outline)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FRim* Rims=Outline.begin();
        const int Count=int(Outline.size());
        const double Corner=1./cos(Eighth*.5);
        for(int K=0;K<8;++K)
        {
            const int Base=Mesh.P.Num();
            for(int J=0;J<Count;++J)
            {
                const FVector2D Look=Facing(Rims,Count,J);
                const V Out=Kit.Heading.RotateVector(Compass(K*Eighth)*Look.X+Lift(Look.Y));
                for(const double S:{-.5,.5})
                    Mesh.Vertex(Kit.At(C+Compass((K+S)*Eighth)*(Corner*Rims[J].Reach)+Lift(Rims[J].Rise)),Out,Rims[J].Coat);
                if(J && !Broken(Rims,Count,J-1))Patch(Mesh,Base+J*2,Base+J*2+1,Base+J*2-1,Base+J*2-2);
            }
        }
    }
    // A round tube along a line. Girth gives its radius from 0 to 1 along the way, and light
    // leans with the swell. The far end is a dome, or a dark mouth if Cap is negative. The
    // near one stays open, because it always starts inside something else.
    template<class FGirth>
    void Tube(int Id,TConstArrayView<V> Line,FGirth Girth,int Sides,Tone Low,Tone High,double Cap=.6)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Last=Line.Num()-1,Base=Mesh.P.Num();
        V Dir=(Line[1]-Line[0]).GetSafeNormal(),Side=FMath::Abs(Dir.Z)<.9?V::UpVector:V::ForwardVector;
        for(int I=0;I<=Last;++I)
        {
            const int Prior=FMath::Max(I-1,0),Next=FMath::Min(I+1,Last);
            const V Span=Line[Next]-Line[Prior];
            Dir=Span.GetSafeNormal();
            Side=(Side-Dir*(Side|Dir)).GetSafeNormal();
            const V Over=Dir^Side,Lean=Dir*((Girth(double(Next)/Last)-Girth(double(Prior)/Last))/Span.Size());
            const double R=Girth(double(I)/Last);
            const Tone Coat=Wash(Low,High,double(I)/Last);
            for(int J=0;J<Sides;++J)
            {
                const double A=J*2.*Pi/Sides;
                const V Out=Side*cos(A)+Over*sin(A);
                Mesh.Vertex(Kit.At(Line[I]+Out*R),Kit.Heading.RotateVector((Out-Lean).GetSafeNormal()),Coat);
                if(!I)continue;
                const int P0=Base+(I-1)*Sides+J,P1=Base+(I-1)*Sides+(J+1)%Sides;
                Mesh.Tri(P0,P1+Sides,P1);
                Mesh.Tri(P0,P0+Sides,P1+Sides);
            }
        }
        const int Tip=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Line[Last]+Dir*(Cap*Girth(1.))),Kit.Heading.RotateVector(Dir),Cap<0.?Toned(High,.2):High);
        for(int J=0;J<Sides;++J)Mesh.Tri(Tip,Tip-Sides+(J+1)%Sides,Tip-Sides+J);
    }
    // A sheet over the unit square, for a shape that has a formula. The light comes from that
    // and not from the facets. Coat gives the paint at each corner. Toward is on the side that
    // shows, or both of them do.
    template<class FForm,class FCoat>
    void Sheet(int Id,int Rows,int Columns,FForm Form,FCoat Coat,V Toward,bool Both=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        auto Lit=[&](double U,double W)
        {
            constexpr double Tiny=.004;
            U=FMath::Clamp(U,Tiny,1.-Tiny);
            W=FMath::Clamp(W,Tiny,1.-Tiny);
            return ((Form(U+Tiny,W)-Form(U-Tiny,W))^(Form(U,W+Tiny)-Form(U,W-Tiny))).GetSafeNormal();
        };
        const double Sense=(Lit(.5,.5)|Toward)<0.?-1.:1.;
        for(int Side=0;Side<(Both?2:1);++Side)
        {
            const int Base=Mesh.P.Num();
            for(int R=0;R<=Rows;++R)for(int J=0;J<=Columns;++J)
            {
                const double U=double(R)/Rows,W=double(J)/Columns;
                Mesh.Vertex(Kit.At(Form(U,W)),Kit.Heading.RotateVector(Lit(U,W)*(Side?-Sense:Sense)),Coat(U,W));
                const int P=Base+R*(Columns+1)+J;
                if(R && J)Patch(Mesh,P,P-1,P-Columns-2,P-Columns-1);
            }
        }
    }
    // A box with every edge rolled over, for copper that people stand next to. It takes no
    // more corners than a plain one, and light turns from face to face between them. With a
    // Splay its head is broader than its middle by that share, and its foot is narrower.
    void Rolled(int Id,const FBay& F,V Lo,V Hi,Tone Paint,double Ease=1.6,FQuat Lean=FQuat::Identity,double Splay=0.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Half=((Hi-Lo)*.5).GetAbs(),Middle=Kit.At(F.At((Lo+Hi)*.5));
        const FQuat World=Kit.Turn(F.Turn*Lean);
        const V Inner=Half-V(FMath::Min(Ease,.7*Half.GetMin()));
        const int Base=Mesh.P.Num();
        // Three points stand at each corner, one for every face that meets there.
        for(int K=0;K<8;++K)for(int A=0;A<3;++A)
        {
            const V Sense(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
            V Spot=Inner*Sense,Out=V::ZeroVector;
            Spot[A]=Half[A]*Sense[A];
            Out[A]=Sense[A];
            if(A==1)Out.Z=-Splay*Half.Y/Half.Z;
            Spot.Y*=1.+Splay*Spot.Z/Half.Z;
            Mesh.Vertex(Middle+World.RotateVector(Spot),World.RotateVector(Out.GetSafeNormal()),Paint);
        }
        auto At=[Base](int K,int A){return Base+K*3+A;};
        for(int A=0;A<3;++A)
        {
            const int B=(A+1)%3,D=(A+2)%3,U=1<<B,W=1<<D;
            for(const int S:{0,1<<A})Patch(Mesh,At(S,A),At(S|U,A),At(S|U|W,A),At(S|W,A));
            // The four edges along this axis.
            for(const int S:{0,U,W,U|W})Patch(Mesh,At(S,B),At(S|(1<<A),B),At(S|(1<<A),D),At(S,D));
        }
        for(int K=0;K<8;++K)Facet(Mesh,At(K,0),At(K,1),At(K,2));
    }
    void Rolled(int Id,V Lo,V Hi,Tone Paint,double Ease=1.6)
    {
        Rolled(Id,FBay(V::ZeroVector,0.),Lo,Hi,Paint,Ease);
    }
    // One place along a handrail: its middle, the way its back looks, and half of its breadth
    // and of its depth there.
    struct FHold
    {
        V At,Back;
        double Broad,Thick;
    };
    // A copper handrail with a round back and a flat sole. It may be bent and drawn thin along
    // the way, and light follows it. Both of its ends are beaten over.
    void Grip(int Id,TConstArrayView<FHold> Line)
    {
        if(!Ornate)return;
        // Across and up, in shares of the breadth and the depth. The sole comes first.
        static constexpr double Section[][2]={{-.66,-1.},{.66,-1.},{1.,-.36},{.9,.36},{.55,.83},{0.,1.},{-.55,.83},{-.9,.36},{-1.,-.36}};
        constexpr int Sides=int(UE_ARRAY_COUNT(Section));
        auto& Mesh=Kit.Art(Id);
        const int Base=Mesh.P.Num(),Last=Line.Num()-1;
        auto Ahead=[&](int I){return (Line[FMath::Min(I+1,Last)].At-Line[FMath::Max(I-1,0)].At).GetSafeNormal();};
        auto Spot=[&](int I,int J)
        {
            const FHold& Hold=Line[I];
            const double* Mark=Section[(J+Sides)%Sides];
            const V Dir=Ahead(I),Side=(Hold.Back^Dir).GetSafeNormal();
            return Hold.At+Side*(Mark[0]*Hold.Broad)+(Dir^Side)*(Mark[1]*Hold.Thick);
        };
        for(int I=0;I<=Last;++I)for(int J=0;J<Sides;++J)
        {
            const V Around=Spot(I,J+1)-Spot(I,J-1),Along=Spot(FMath::Min(I+1,Last),J)-Spot(FMath::Max(I-1,0),J);
            Mesh.Vertex(Kit.At(Spot(I,J)),Kit.Heading.RotateVector((Around^Along).GetSafeNormal()),Toned(Copper,.92+.16*Section[J][1]));
        }
        for(int I=1;I<=Last;++I)for(int J=0;J<Sides;++J)
        {
            const int Here=Base+I*Sides,Next=(J+1)%Sides;
            Patch(Mesh,Here+J,Here+Next,Here+Next-Sides,Here+J-Sides);
        }
        for(const int I:{0,Last})
        {
            const int Tip=Mesh.P.Num(),Rim=Base+I*Sides;
            const V Out=Ahead(I)*(I?1.:-1.);
            Mesh.Vertex(Kit.At(Line[I].At+Out*(.4*Line[I].Thick)),Kit.Heading.RotateVector(Out),Copper);
            for(int J=0;J<Sides;++J)Facet(Mesh,Tip,Rim+J,Rim+(J+1)%Sides);
        }
    }
    // A moulding with a round back that follows an arc on a wall. Broad is half its width, and
    // it stands Proud of its foot, which lies in a little shade.
    void Hood(int Id,const FBay& F,V At,double R,double Broad,double Proud,Tone Paint,int Steps,double From=0.,double To=Pi)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        constexpr int Across=5;
        const int Base=Mesh.P.Num();
        for(int K=0;K<=Steps;++K)
        {
            const double A=FMath::Lerp(From,To,double(K)/Steps);
            const V D(0.,cos(A),sin(A));
            for(int J=0;J<Across;++J)
            {
                const double B=Pi*J/(Across-1),Flank=cos(B),Crest=sin(B);
                const V Spot=At+D*(R+Broad*Flank)+V(Proud*Crest,0.,0.);
                const V Out=(D*(Flank/Broad)+V(Crest/Proud,0.,0.)).GetSafeNormal();
                Mesh.Vertex(Kit.At(F.At(Spot)),Kit.Heading.RotateVector(F.Turn.RotateVector(Out)),Toned(Paint,.8+.24*Crest));
                const int P=Base+K*Across+J;
                if(K && J)Patch(Mesh,P,P-1,P-Across-1,P-Across);
            }
        }
    }
    // The field of a blind arch or a window: a flat sheet with a round head. Heart is the paint
    // in the middle of it.
    void Field(int Id,const FBay& F,double X,double Y,double Half,double Lo,double Shoulder,Tone Heart,Tone Edge,int Fine=0)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Out=Kit.Heading.RotateVector(F.Turn.GetAxisX());
        const int Middle=Mesh.P.Num(),Steps=Fine?Fine:Bends(Half),Count=Steps+3;
        Mesh.Vertex(Kit.At(F.At(V(X,Y,FMath::Lerp(Lo,Shoulder,.6)))),Out,Heart);
        for(const double S:{-1.,1.})Mesh.Vertex(Kit.At(F.At(V(X,Y+S*Half,Lo))),Out,Edge);
        for(int K=0;K<=Steps;++K)
        {
            const double A=K*Pi/Steps;
            Mesh.Vertex(Kit.At(F.At(V(X,Y+Half*cos(A),Shoulder+Half*sin(A)))),Out,Edge);
        }
        for(int K=0;K<Count;++K)Mesh.Tri(Middle,Middle+1+(K+1)%Count,Middle+1+K);
    }
    // The visible side is the one that (P1-P0)^(P2-P0) points to.
    void Leaf(int Id,V P0,V P1,V P2,V P3,Tone Paint)
    {
        if(Ornate)Kit.Art(Id).Quad(Kit.At(P0),Kit.At(P1),Kit.At(P2),Kit.At(P3),Paint);
    }
    // The same for three corners. With a Swell it is lit as if the wind stood in it.
    void Shard(int Id,V P0,V P1,V P2,Tone Paint,double Swell=0.)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        P0=Kit.At(P0);P1=Kit.At(P1);P2=Kit.At(P2);
        const V Normal=((P1-P0)^(P2-P0)).GetSafeNormal(),Middle=(P0+P1+P2)/3.;
        const int K=Mesh.P.Num();
        for(const V& P:{P0,P1,P2})Mesh.Vertex(P,(Normal+(P-Middle).GetSafeNormal()*Swell).GetSafeNormal(),Paint);
        Mesh.Tri(K,K+2,K+1);
    }
    // A lozenge beaten out of sheet. A soft bevel runs round the edge, and inside that it is full
    // like a cushion. It faces the way that At stands off its wall.
    void Boss(int Id,const FBay& F,V At,double Half,double Proud,Tone Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Out(At.X<0.?-1.:1.,0,0);
        const int Middle=Mesh.P.Num();
        auto Put=[&](V Spot,V Look,double Light)
        {
            Mesh.Vertex(Kit.At(F.At(At+Spot)),Kit.Heading.RotateVector(F.Turn.RotateVector(Look.GetSafeNormal())),Toned(Paint,Light));
        };
        Put(Out*Proud,Out,1.1);
        for(int K=0;K<8;++K)
        {
            const bool Edge=K>3;
            const V D(0,cos(K*Quarter),sin(K*Quarter));
            Put(D*(Edge?Half:.8*Half)+Out*(Edge?0.:.62*Proud),Out+D*(Edge?.95:.34),Edge?.8:1.02);
        }
        for(int K=0;K<4;++K)
        {
            const int Here=Middle+1+K,Next=Middle+1+(K+1)%4;
            Facet(Mesh,Middle,Here,Next);
            Patch(Mesh,Here,Next,Next+4,Here+4);
        }
    }
    // Paint on a wall, X in front of it.
    void Plate(int Id,const FBay& F,double X,double Y0,double Y1,double Z0,double Z1,Tone Paint)
    {
        Leaf(Id,F.At(V(X,Y0,Z0)),F.At(V(X,Y1,Z0)),F.At(V(X,Y1,Z1)),F.At(V(X,Y0,Z1)),Paint);
    }
    // Paint on a floor.
    void Flag(int Id,double X0,double X1,double Y0,double Y1,double Z,Tone Paint)
    {
        Leaf(Id,V(X0,Y0,Z),V(X1,Y0,Z),V(X1,Y1,Z),V(X0,Y1,Z),Paint);
    }
    // Every other tile of a chequered floor. The slab shows between them.
    void Tiles(int Id,double X0,double X1,double Y0,double Y1,double Z,double Size,Tone Paint)
    {
        if(!Ornate)return;
        const int NX=FMath::Max(1,FMath::RoundToInt32((X1-X0)/Size)),NY=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/Size));
        for(int I=0;I<NX;++I)for(int J=0;J<NY;++J)
            if((I+J)%2)Flag(Id,FMath::Lerp(X0,X1,double(I)/NX),FMath::Lerp(X0,X1,(I+1.)/NX),
                FMath::Lerp(Y0,Y1,double(J)/NY),FMath::Lerp(Y0,Y1,(J+1.)/NY),Z,Paint);
    }
    // Half of a tapered roll, laid over a joint from its low end to its high end.
    void Roll(int Id,V Low,V High,V Out,double R0,double R1,Tone Paint,int Steps=4)
    {
        if(!Ornate)return;
        const FQuat Lie=FRotationMatrix::MakeFromZX(High-Low,Out).ToQuat();
        Kit.Art(Id).Lathe(Kit.At(Low),0.,(High-Low).Size(),R0,R1,Paint,Steps,-Quarter,Quarter,Kit.Turn(Lie));
    }
    // A crisp eight-sided band. A0 and A1 are distances to the middle of a face.
    void Octagon(int Id,V C,double Lo,double Hi,double A0,double A1,Tone Paint,bool Lid=true)
    {
        if(!Ornate)return;
        V Low[8],High[8];
        const double Corner=1./cos(Eighth*.5);
        for(int K=0;K<8;++K)
        {
            const V D=Compass((K+.5)*Eighth)*Corner;
            Low[K]=C+D*A0+Lift(Lo);
            High[K]=C+D*A1+Lift(Hi);
        }
        for(int K=0;K<8;++K)Leaf(Id,Low[K],Low[(K+1)%8],High[(K+1)%8],High[K],Paint);
        if(!Lid)return;
        Leaf(Id,High[0],High[1],High[2],High[3],Paint);
        Leaf(Id,High[0],High[3],High[4],High[7],Paint);
        Leaf(Id,High[4],High[5],High[6],High[7],Paint);
        Leaf(Id,Low[3],Low[2],Low[1],Low[0],Paint);
        Leaf(Id,Low[7],Low[4],Low[3],Low[0],Paint);
        Leaf(Id,Low[7],Low[6],Low[5],Low[4],Paint);
    }

    // ---- Old brickwork --------------------------------------------------

    // Stray bricks from other kilns, set on the courses. A stream of its own keeps it
    // away from everything that has to be the same on every machine.
    void Bricks(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,int Count,int Seed)
    {
        if(!Ornate)return;
        FRandomStream Mason(Seed);
        const int Rows=FMath::Max(1,int((Z1-Z0)/13.));
        for(int K=0;K<Count;++K)
        {
            const double Half=Mason.FRandRange(11.f,23.f),Y=FMath::Lerp(Y0+Half,Y1-Half,double(Mason.FRand()));
            const double Z=Z0+13.*Mason.RandRange(0,Rows-1);
            Plate(Id,F,1.1,Y-Half,Y+Half,Z,Z+10.5,K%4==0?Amber:K%4==1?Clinker:K%4==2?Rust:Honey);
        }
    }
    // Plinth, and the string course that covers the edge of the slab at 360.
    void Courses(int Id,const FBay& F,double Y0,double Y1)
    {
        Trim(Id,F,V(-2,Y0,Root),V(9,Y1,42),Footing);
        Trim(Id,F,V(-2,Y0,42),V(6,Y1,50),Clinker);
        Trim(Id,F,V(-2,Y0,318),V(9,Y1,335),Lime);
    }
    // A row of corbels under an eave.
    void Corbels(int Id,const FBay& F,double Y0,double Y1,double Z,Tone Paint)
    {
        if(!Ornate)return;
        const int Count=FMath::Max(2,FMath::RoundToInt32((Y1-Y0)/52.));
        for(int K=0;K<Count;++K)
        {
            const double Y=FMath::Lerp(Y0,Y1,(K+.5)/Count);
            Trim(Id,F,V(-2,Y-10.,Z),V(13,Y+10.,Z+22.),Paint);
        }
    }
    // Long and short stones up one side of an opening or a corner.
    void Jamb(int Id,const FBay& F,double Edge,double Toward,double Lo,double Hi)
    {
        constexpr int Rows=5;
        const double Pitch=(Hi-Lo)/Rows;
        for(int K=0;K<Rows;++K)
            Trim(Id,F,V(-2,Edge,Lo+K*Pitch+1.),V(5,Edge+Toward*(K%2?20.:34.),Lo+(K+1)*Pitch-1.),K%2?Honey:Lime);
    }
    // The cross of an iron tie rod.
    void Anchor(int Id,const FBay& F,double Y,double Z)
    {
        for(const double S:{-1.,1.})
            Trim(Id,F,V(0,Y-3.5,Z-27.),V(4.+S*.4,Y+3.5,Z+27.),Iron,FQuat(V::ForwardVector,S*Eighth));
    }
    // A shallow blind arch in lime wash, as on any brick church of the north. A Fine one has so
    // many steps in its head, for the few that people walk right up to.
    void Niche(int Id,const FBay& F,double Y,double Half,double Lo,double Top,Tone Paint,int Fine=0)
    {
        if(!Ornate)return;
        const double Shoulder=Top-Half;
        const int Steps=Fine?Fine:Bends(Half);
        Field(Id,F,1.6,Y,Half,Lo,Shoulder,Paint,Paint,Steps);
        Hood(Id,F,V(0,Y,Shoulder),Half+4.,5.5,6.6,Rust,Steps);
        for(const double S:{-1.,1.})Trim(Id,F,V(-1,Y+S*(Half-1.),Lo),V(6,Y+S*(Half+9.),Shoulder),Rust);
        Trim(Id,F,V(-1,Y-Half-12.,Lo-9.),V(9,Y+Half+12.,Lo),Clinker);
    }
    // Leaded glass with a lamp behind it.
    void Window(int Id,const FBay& F,double Y,double Sill,double Half,double Tall,bool Shutters=false)
    {
        if(!Ornate)return;
        const double Shoulder=Sill+Tall;
        Field(Id,F,1.6,Y,Half,Sill,Shoulder,Glow,Wash(Glow,Ember,.5));
        Hood(Id,F,V(0,Y,Shoulder),Half+6.,7.,9.5,Lime,Bends(Half));
        Trim(Id,F,V(-1,Y-Half-16.,Sill-11.),V(15,Y+Half+16.,Sill),Lime);
        Trim(Id,F,V(1,Y-2.5,Sill),V(6,Y+2.5,Shoulder+Half-2.),Iron);
        for(const double T:{.42,1.})Trim(Id,F,V(1,Y-Half,Sill+Tall*T-2.5),V(5.6,Y+Half,Sill+Tall*T+2.5),Iron);
        for(const double S:{-1.,1.})
        {
            // As broad as the foot of the arch, which ends on it.
            Trim(Id,F,V(-1,Y+S*Half,Sill),V(9,Y+S*(Half+12.6),Shoulder+2.),Rust);
            if(!Shutters)continue;
            const double Near=Half+14.,Far=Near+Half*.95;
            Trim(Id,F,V(0,Y+S*Near,Sill+1.),V(7,Y+S*Far,Shoulder+Half*.35),Deep);
            for(const double Z:{Sill+16.,Shoulder-14.})Trim(Id,F,V(6,Y+S*(Near+3.),Z),V(9,Y+S*(Far-3.),Z+8.),Patina);
        }
    }
    // Cut bricks over an opening. The structural header is flat and starts at the crown,
    // and this fills the corners below it on both faces of a wall Thick deep.
    void Arch(int Id,const FBay& F,double Y,double Half,double Low,double Peak,double Thick,Tone Fill,int Stones=9)
    {
        if(!Ornate)return;
        const double Rise=Peak-Low,R=(Half*Half+Rise*Rise)/(2.*Rise),Swing=asin(FMath::Min(1.,Half/R));
        auto& Mesh=Kit.Art(Id);
        auto Put=[&](double X,double Along,double Up,V Out,const Tone& Paint)
        {
            Mesh.Vertex(Kit.At(F.At(V(X,Along,Up))),Kit.Heading.RotateVector(F.Turn.RotateVector(Out)),Paint);
        };
        constexpr int Steps=16;
        auto Lean=[&](int K){return Swing*(2.*K/Steps-1.);};
        for(const double S:{-1.,1.})
        {
            const int Base=Mesh.P.Num();
            const double X=S>0.?0.:-Thick;
            for(int K=0;K<=Steps;++K)
            {
                const double A=Lean(K),Along=Y+sin(A)*R;
                Put(X,Along,Peak-R+cos(A)*R,V(S,0,0),Fill);
                Put(X,Along,Peak+1.,V(S,0,0),Fill);
                if(K)Patch(Mesh,Base+K*2,Base+K*2+1,Base+K*2-1,Base+K*2-2);
            }
        }
        // Underneath and at the back the colour changes in eight courses. Each is bent in the
        // middle, and light runs on from one to the next.
        for(int J=0;J<8;++J)for(int Side=0;Side<2;++Side)
        {
            const int Base=Mesh.P.Num();
            const Tone Paint=Side?(J%2?Honey:Rust):(J%2?Rust:Clinker);
            for(int K=0;K<3;++K)
            {
                const double A=Lean(J*2+K),U=sin(A),W=cos(A);
                const V Out=Side?V(-1,0,0):V(0,-U,-W);
                Put(Side?-Thick-1.2:0.,Y+U*R,Peak-R+W*R,Out,Paint);
                const double Far=Side?R+25.:R;
                Put(Side?-Thick-1.2:-Thick,Y+U*Far,Peak-R+W*Far,Out,Paint);
                if(K)Patch(Mesh,Base+K*2,Base+K*2+1,Base+K*2-1,Base+K*2-2);
            }
        }
        const double Pitch=2.*Swing/Stones;
        for(int K=0;K<Stones;++K)
        {
            const double A=(K+.5)*Pitch-Swing;
            if(K==Stones/2)
            {
                // A wedge of copper. Its sides point to the middle of the arc, like every other joint.
                const double Broad=(R+23.)*Pitch*.5-.8;
                Rolled(Id,F,V(-4,Y-Broad,Peak),V(12,Y+Broad,Peak+46.),Copper,2.2,FQuat::Identity,23./(R+23.));
                continue;
            }
            const double Mid=R+14.5;
            Kit.Box(Id,F.At(V(1.5,Y+sin(A)*Mid,Peak-R+cos(A)*Mid)),V(5.5,Mid*Pitch*.5-.8,14.5),
                K%2?Rust:Honey,F.Turn*FQuat(V::ForwardVector,-A));
        }
    }

    // ---- Fittings -------------------------------------------------------

    // The maple leaf on every flag and sign of the fort. A keel runs up the middle of each lobe
    // and parts its two paints, and light turns from there down into the hollow on either side.
    // The edge bows in between a point and a hollow, so the one is sharp and the other round.
    // On puts a point of the leaf in its place. X stands out of the leaf, which is about twice
    // Size across.
    template<class FOn>
    void Foil(int Id,const FBay& F,FOn On,double Size,Tone Paint,Tone Vein)
    {
        if(!Ornate)return;
        // Tips and hollows in turn, from the top round to the end of the stalk.
        static constexpr double Edge[][2]={{0.,1.},{.17,.6},{.36,.74},{.33,.3},{.66,.52},{.72,.34},{1.,.26},{.78,0.},
            {.86,-.14},{.42,-.36},{.46,-.54},{.075,-.46},{0.,-1.}};
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K+1<int(UE_ARRAY_COUNT(Edge));++K)for(const double S:{-1.,1.})
        {
            const double* Peak=Edge[K%2?K+1:K];
            const double* Dip=Edge[K%2?K:K+1];
            const V Heart(.1,0,-.05),Tip(0,S*Peak[0],Peak[1]),Hollow(0,S*Dip[0],Dip[1]);
            // Down from the keel, in the plane of the leaf.
            const V Along=V(0,Tip.Y,Tip.Z-Heart.Z).GetSafeNormal(),Gap(0,Hollow.Y,Hollow.Z-Heart.Z),Down=(Gap-Along*(Gap|Along)).GetSafeNormal();
            // It never bows in as far as the keel, or the stalk would have no width.
            const V Edging=FMath::Lerp(Tip,Hollow,.55);
            const V Bight=Edging-Down*FMath::Min(.085*(Tip-Hollow).Size(),.4*((Edging-Heart)|Down));
            const Tone& Coat=K%2?Vein:Paint;
            const int First=Mesh.P.Num();
            auto Put=[&](V Spot,double Tilt,double Light)
            {
                Mesh.Vertex(Kit.At(On(Spot*Size)),Kit.Heading.RotateVector(F.Turn.RotateVector((V(1,0,0)+Down*Tilt).GetSafeNormal())),Toned(Coat,Light));
            };
            Put(Heart,.25,1.);
            Put(FMath::Lerp(Heart,Tip,.52)+V(.1,0,0),.62,1.08);
            Put(Tip,.45,1.05);
            Put(Bight,.26,.95);
            Put(Hollow,0.,.8);
            Facet(Mesh,First,First+1,First+4);
            Facet(Mesh,First+1,First+3,First+4);
            Facet(Mesh,First+1,First+2,First+3);
        }
    }
    void MapleLeaf(int Id,const FBay& F,V At,double Size,Tone Paint,Tone Vein)
    {
        Foil(Id,F,[&](V Spot){return F.At(At+Spot);},Size,Paint,Vein);
    }
    // The leaf on a round sign or a shield, which is beaten out into a shallow bowl and
    // enamelled. The leaf follows the bowl. R, Broad and Proud are those of the Hood round it.
    void Blazon(int Id,const FBay& F,double Z,double R,double Broad,double Proud,double Swell,double Size,Tone Enamel)
    {
        if(!Ornate)return;
        Enamel.Rough=.5f;
        const int Steps=R>60.?40:28;
        const double Edge=R-.4*Broad;
        auto Bowl=[&](double Far){return 3.+Swell*(1.-FMath::Square(FMath::Min(1.,Far/Edge)));};
        Spun(Id,F.At(V(0,0,Z)),{{Edge,Bowl(Edge),Toned(Enamel,.72)},{.75*Edge,Bowl(.75*Edge),Toned(Enamel,.92)},
            {.42*Edge,Bowl(.42*Edge),Enamel},{0.,Bowl(0.),Toned(Enamel,1.1)}},Steps,F.Turn*Outward());
        Hood(Id,F,V(0,0,Z),R,Broad,Proud,Copper,Steps,0.,2.*Pi);
        Foil(Id,F,[&](V Spot)
        {
            return F.At(V(Bowl(FMath::Sqrt(Spot.Y*Spot.Y+Spot.Z*Spot.Z))+1.1+.7*Spot.X,Spot.Y,Z+Spot.Z));
        },Size,Gilt,Honey);
    }
    // A round copper rod with gilt knobs, on two iron arms, and a cloth that hangs from it in
    // soft folds.
    void Banner(int Id,const FBay& F,double Y,double Top,double Half,double Drop,Tone Cloth)
    {
        if(!Ornate)return;
        // Rougher than any paint, which is how the engraver tells yarn from boards.
        Cloth.Rough=.95f;
        static constexpr double Lanes[]={-1.,-.82,.82,1.};
        auto Depth=[](double T,double Lane){return 15.+4.*T*sin(4.7*T+1.6*Lane)+2.*FMath::Sqrt(FMath::Max(0.,T))*sin(6.6*Lane+2.2*T);};
        auto Hem=[&](double T,double Lane)
        {
            // The middle is shorter, which cuts a swallow tail.
            const double Fall=Drop*T*(1.-.16*T*(1.-FMath::Abs(Lane)));
            return F.At(V(Depth(T,Lane),Y+Lane*Half,Top-Fall));
        };
        const double End=Half+4.;
        Spun(Id,F.At(V(15,Y,Top+1.6)),{{0.,-End-10.,Gilt},{3.8,-End-8.8,Gilt},{5.8,-End-5.2,Toned(Gilt,1.08)},{4.2,-End-1.2,Gilt},{3.4,-End,Toned(Gilt,.7)},
            {3.4,-End,Copper},{3.4,End,Copper},{3.4,End,Toned(Gilt,.7)},{4.2,End+1.2,Gilt},{5.8,End+5.2,Toned(Gilt,1.08)},{3.8,End+8.8,Gilt},{0.,End+10.,Gilt}},
            10,F.Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector));
        for(const double S:{-1.,1.})
            Trim(Id,F,V(-1,Y+S*(Half-7.)-2.2,Top-.6),V(15,Y+S*(Half-7.)+2.2,Top+3.8),Iron);
        // A gilt braid on either side of the cloth. The rod throws a little shade on both.
        for(int K=0;K<3;++K)
            Sheet(Id,8,K==1?8:1,[&](double T,double W){return Hem(T,FMath::Lerp(Lanes[K],Lanes[K+1],W));},
                [&](double T,double){return Toned(K==1?Cloth:Gilt,FMath::Min(1.,.7+2.4*T));},F.Turn.GetAxisX());
        // The leaf is sewn on, so it lies in the same folds.
        Foil(Id,F,[&](V Spot)
        {
            const double Fall=Drop*.42-Spot.Z,Lane=Spot.Y/Half,Share=Fall/Drop;
            return F.At(V(Depth(Share*(1.+.16*Share*(1.-FMath::Abs(Lane))),Lane)+1.3+.6*Spot.X,Y+Spot.Y,Top-Fall));
        },Half*.62,Linen,Honey);
    }
    // A coppersmith's lantern. It hangs from its own panel and ends 3.4 R under the hook. Many of
    // them hang beside a doorway, at the height of a face.
    void Lantern(int Id,V Hook,double R)
    {
        if(!Ornate)return;
        const V Heart=Hook-Lift(R*2.4);
        // The bars stand on corners of the glass, so this has to be a multiple of eight.
        constexpr int Sides=16;
        Kit.Kindle(Id,Kit.At(Heart),R);
        Spun(Id,Hook,{{1.6,-1.1*R,Iron},{1.6,0.,Iron},{0.,.6,Iron}},6);
        // The lit glass, from inside the cup to inside the hood, in shares of R. It is a little
        // darker where it goes into the metal.
        static constexpr double Bulb[][2]={{.46,-.82},{.78,-.42},{.87,0.},{.8,.42},{.55,.9}};
        auto Blown=[&](int J,Tone Coat){return FRim{Bulb[J][0]*R,Bulb[J][1]*R,Coat};};
        Spun(Id,Heart,{Blown(0,Toned(Ember,.75)),Blown(1,Ember),Blown(2,Wash(Ember,Glow,.5)),Blown(3,Glow),Blown(4,Toned(Glow,.8))},Sides);
        // It sits in a copper cup with a beaten lip, and a drop closes that below.
        Spun(Id,Heart,{{.06*R,-.92*R,Toned(Copper,.55)},{.4*R,-.885*R,Toned(Copper,.8)},{.6*R,-.77*R,Toned(Copper,1.1)},
            {.55*R,-.735*R,Toned(Copper,.7)}},Sides);
        Spun(Id,Heart,{{0.,-R,Toned(Copper,1.1)},{.11*R,-.955*R,Copper},{.07*R,-.905*R,Toned(Copper,.6)}},6);
        // Four half-round bars are soldered into the lip and follow the glass up under the hood.
        // Their edges lie just within it, and none of them hides the middle from the front.
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<4;++K)
        {
            const int Base=Mesh.P.Num();
            const V D=Compass((K+.5)*Quarter),Aside=Compass((K+1.5)*Quarter);
            for(int J=0;J<5;++J)
            {
                const double* Under=Bulb[FMath::Max(J-1,0)];
                const double* Over=Bulb[FMath::Min(J+1,4)];
                const V Seat=D*Bulb[J][0]+Lift(Bulb[J][1]),Out=(D*(Over[1]-Under[1])+Lift(Under[0]-Over[0])).GetSafeNormal();
                for(int S=0;S<3;++S)
                {
                    const double Flank=S-1.;
                    Mesh.Vertex(Kit.At(Heart+(Seat+Aside*(.06*Flank)+Out*(S==1?.045:-.025))*R),
                        Kit.Heading.RotateVector((Out*(S==1?1.:.3)+Aside*Flank).GetSafeNormal()),Toned(Copper,S==1?1.12:.72));
                    const int P=Base+J*3+S;
                    if(J && S)Patch(Mesh,P,P-1,P-4,P-3);
                }
            }
        }
        // A hood with a rolled brim shuts tight on the glass, and a collar closes it round the rod.
        Spun(Id,Heart,{{.56*R,.86*R,Toned(Verdigris,.4)},{1.03*R,.69*R,Toned(Verdigris,.6)},{1.09*R,.75*R,Patina},
            {.86*R,.9*R,Verdigris},{.36*R,1.13*R,Verdigris},{.2*R,1.27*R,Patina}},Sides);
        Spun(Id,Heart,{{.28*R,1.18*R,Toned(Copper,.6)},{.27*R,1.29*R,Toned(Copper,1.1)},{.16*R,1.37*R,Copper},{0.,1.4*R,Copper}},8);
    }
    void Sconce(int Id,const FBay& F,double Y,double Z,double R)
    {
        if(!Ornate)return;
        // The arm leaves a boss on the wall and bows over to its hook.
        V Arm[8];
        for(int K=0;K<8;++K)
            Arm[K]=F.At(Bend(V(-1,Y,Z-8.),V(R*.9,Y,Z-10.),V(R*1.1,Y,Z+13.),V(R*1.86,Y,Z+4.5),K/7.));
        Tube(Id,Arm,[](double S){return 2.7-S;},6,Iron,Iron);
        Spun(Id,F.At(V(0,Y,Z-8.)),{{5.6,-.5,Iron},{5.2,1.5,Iron},{3.,2.8,Toned(Iron,1.3)},{0.,3.4,Iron}},14,F.Turn*Outward());
        Lantern(Id,F.At(V(R*1.8,Y,Z+5.)),R);
    }
    // Firing gaps between broad teeth with copper caps. The bay sits on the walk, and its
    // line runs down the middle of the parapet.
    void Battlement(int Id,const FBay& F,double Y0,double Y1,int Count,double Broad,Tone Paint)
    {
        Wall(Id,F,V(-14,Y0,0),V(14,Y1,56),Paint);
        Trim(Id,F,V(-17,Y0,49),V(17,Y1,57),Lime);
        for(int K=0;K<Count;++K)
        {
            const double Y=FMath::Lerp(Y0,Y1,(K+.5)/Count),Half=Broad*.5;
            Wall(Id,F,V(-14,Y-Half,56),V(14,Y+Half,138),Paint);
            Rolled(Id,F,V(-19,Y-Half-5.,130),V(19,Y+Half+5.,140),Verdigris,2.8);
            Plate(Id,F,14.8,Y-3.,Y+3.,72,116,Dusk);
            Plate(Id,F,15.2,Y-13.,Y+13.,91,97,Dusk);
        }
    }
    // Waist-high sheet copper in an iron frame. It stops a shot, so it is solid.
    void Rail(int Id,const FBay& F,double Y0,double Y1,Tone Board)
    {
        Wall(Id,F,V(-5,Y0,0),V(5,Y1,90),Board);
        if(!Ornate)return;
        // The grip is as broad as a hand and rounded off at both ends.
        FHold Hold[4];
        for(int K=0;K<4;++K)
        {
            const bool Tip=K==0 || K==3;
            const double In=Tip?-1.:1.4;
            Hold[K]={F.At(V(0,K<2?Y0+In:Y1-In,90)),V::UpVector,Tip?5.4:8.,Tip?2.7:4.};
        }
        Grip(Id,Hold);
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/104.));
        for(int K=0;K<=Count;++K)
        {
            const double Post=FMath::Lerp(Y0+4.,Y1-4.,double(K)/Count);
            Trim(Id,F,V(-7,Post-4.,0),V(7,Post+4.,88),Iron);
            if(K==Count)break;
            // The rim of each lozenge lies a hair inside the board, so that no light shows under it.
            const double Y=FMath::Lerp(Y0,Y1,(K+.5)/Count);
            for(const double X:{-4.95,4.95})Boss(Id,F,V(X,Y,45),21,2.35,Gilt);
        }
    }

    // ---- Stairs ---------------------------------------------------------

    // The same, up one side of a flight. From and To are fractions of the way. Where a landing
    // has a rail of its own at the top, that one stands Shift to the side of this.
    void Banister(int Id,V Start,double Yaw,double Side,Tone Board,double From=0.,double To=1.,double Shift=0.)
    {
        const FQuat Plan(V::UpVector,Yaw),Lie=Plan*FQuat(V::RightVector,-atan2(One,Run));
        const double Mid=(From+To)*.5,Long=FMath::Sqrt(Run*Run+One*One)*(To-From);
        const V Line=Start+Plan.RotateVector(V(Run*Mid,Side,One*Mid)),Up=Lie.GetAxisZ();
        Kit.Solid(Id,Line+Up*38.,V(Long*.5,4,38),Board,Lie);
        if(!Ornate)return;
        // How the grip ends, from the rail outwards: how far past the end of the sheet it is and
        // how far over the foot of it, where its back looks, and half its breadth and depth. It
        // bends down over the sheet and lies on the end of that like a tongue, or else it eases
        // off the slope and runs on into the rail of the landing.
        static constexpr double Tongue[][5]={{-9.,77.,Quarter,7.,4.},{-4.4,76.1,1.178,7.,4.},{-.5,73.5,.785,6.9,3.95},{2.1,69.6,.393,6.7,3.85},
            {2.7,64.4,0.,6.4,3.7},{1.9,51.,0.,5.2,2.9},{1.,38.,0.,3.8,2.},{.2,28.5,0.,2.2,1.2}};
        static constexpr double Neck[][5]={{39.6,77.,Quarter,7.,4.},{46.4,76.,1.285,7.,3.9},{52.6,73.2,1.,7.,3.7}};
        TArray<FHold,TInlineAllocator<16>> Holds;
        auto Put=[&](double S,const double (&Row)[5],double Aside)
        {
            const V Along=Lie.GetAxisX()*S;
            Holds.Add({Line+Along*(Long*.5+Row[0])+Up*Row[1]+Lie.GetAxisY()*Aside,Along*cos(Row[2])+Up*sin(Row[2]),Row[3],Row[4]});
        };
        for(int K=7;K>=0;--K)Put(-1.,Tongue[K],0.);
        if(Shift==0.)for(int K=0;K<8;++K)Put(1.,Tongue[K],0.);
        else for(int K=0;K<3;++K)Put(1.,Neck[K],Shift*K*.5);
        Grip(Id,Holds);
        for(int K=0;K<7;++K)
        {
            const double U=FMath::Lerp(From+.02,To-.02,K/6.);
            const V Post=Start+Plan.RotateVector(V(Run*U,Side,One*U+45.)),Half(3.5,6,45);
            Kit.Box(Id,Post,Half,Iron,Plan);
            Burnish(Id,Post,Half,Iron,Plan);
        }
    }
    // A heavy sloping bed under the treads. Upstairs it starts higher, or its foot would
    // come through the ceiling of the room below.
    void Carriage(int Id,V Start,double Yaw,Tone Paint,double From=0.)
    {
        const FQuat Plan(V::UpVector,Yaw),Lie=Plan*FQuat(V::RightVector,-atan2(One,Run));
        const double Long=FMath::Sqrt(Run*Run+One*One)*(1.-From),Mid=(1.+From)*.5;
        Kit.Solid(Id,Start+Plan.RotateVector(V(Run*Mid,0,One*Mid))-Lie.GetAxisZ()*44.5,V(Long*.5,Wide*.5-4.,29.5),Paint,Lie);
    }
    // Solid masonry from the bed down, for the flights that stand in the open.
    void Causeway(int Id,V Start,double Yaw,double Bottom,Tone Paint)
    {
        const FBay F(Start,Yaw);
        constexpr double Half=Wide*.5-4.;
        Carriage(Id,Start,Yaw,Paint,Bottom<0.?0.:.2);
        Wall(Id,F,V(180,-Half,Bottom),V(300,Half,76),Paint);
        Wall(Id,F,V(300,-Half,Bottom),V(440,Half,150),Paint);
        Wall(Id,F,V(440,-Half,Bottom),V(Run,Half,240),Paint);
        // Sheer sides hide the steps in between.
        for(const double S:{-1.,1.})
        {
            const V Foot=F.At(V(34,S*(Half+.8),0)),Back=F.At(V(Run,S*(Half+.8),0)),Top=F.At(V(Run,S*(Half+.8),One-22.));
            if(S>0.)Shard(Id,Back,Foot,Top,Paint);
            else Shard(Id,Back,Top,Foot,Paint);
            Bricks(Id,FBay(F.At(V(0,S*(Half+1.),0)),Yaw+S*Quarter),S>0.?-Run:360.,S>0.?-360.:Run,14,170,12,6100+int(Yaw*10.)+int(S));
        }
    }

    // ---- Copper roofs ---------------------------------------------------

    // One slope with standing seams. Low and High are the middles of its eave and ridge,
    // and it reaches Half to either side of them along the ridge.
    void Slope(int Id,V Low,V High,V Ridge,double Half,int Seams)
    {
        const V Rise=High-Low,Mid=(Low+High)*.5;
        const double Hand=(Ridge^Rise).Z>0.?1.:-1.,Long=Rise.Size();
        const V Up=(Ridge^Rise).GetSafeNormal()*Hand;
        const FQuat Lie=FRotationMatrix::MakeFromXZ(Ridge,Up).ToQuat();
        Kit.Solid(Id,Mid-Up*7.,V(Half,Long*.5,7),Verdigris,Lie);
        if(!Ornate)return;
        for(int K=0;K<Seams;++K)
        {
            const double A=Half*(2.*K/Seams-1.),B=Half*(2.*(K+1)/Seams-1.);
            const V Near=Ridge*(Hand>0.?A:B)+Up*.8,Far=Ridge*(Hand>0.?B:A)+Up*.8;
            // Each sheet is in two lengths, and the older ones are paler.
            const V Lap=Low+Rise*(K%2?.44:.58);
            const int Age=(K*5+int(Long))%4;
            Leaf(Id,Low+Near,Low+Far,Lap+Far,Lap+Near,Age==0?Patina:Age==1?Deep:Verdigris);
            Leaf(Id,Lap+Near,Lap+Far,High+Far,High+Near,Age==2?Patina:Age==3?Deep:Verdigris);
            Roll(Id,Low+Ridge*A+Up*1.2,High+Ridge*A+Up*1.2,Up,4.4,4.4,Patina);
        }
        Kit.Rod(Id,Low-Ridge*Half,Low+Ridge*Half,5.5,Copper,12);
    }
    // A crow-stepped gable on top of a wall. Each row is half a width and the height where
    // that step ends. The bay's X=0 is the outer face, and the wall is 40 thick.
    template<int Count>
    void Gable(int Id,const FBay& F,double Bottom,const double (&Steps)[Count][2],Tone Paint)
    {
        double Lo=Bottom;
        for(int K=0;K<Count;++K)
        {
            const double Half=Steps[K][0],Hi=Steps[K][1],Next=K+1<Count?Steps[K+1][0]:0.;
            Wall(Id,F,V(-40,-Half,Lo),V(0,Half,Hi),Paint);
            for(const double S:{-1.,1.})
                Rolled(Id,F,V(-46,S*(Next-4.),Hi-3.),V(6,S*(Half+6.),Hi+8.),Verdigris,3.);
            Lo=Hi;
        }
    }
    // Each slice is a ring of tilted plates. The long axis climbs the
    // roof and the short one points out of the sheet. Cover the wider
    // edge of each trapezoid so even the corner folds stop a capsule.
    // The first 2 cm cover raised seams. The rest lies behind the paint.
    void RoofCourse(int Id,V C,V Low,V High,int Faces)
    {
        const V Rise=High-Low;
        const double Arc=Pi/Faces;
        const double Breadth=FMath::Max(Low.X,High.X)*tan(Arc)+.8;
        const FQuat Climb(V::RightVector,atan2(Rise.X,Rise.Z));
        const V Size(9.,Breadth,Rise.Size()*.5+1.4);
        const V Inside=(Low+High)*.5-Climb.GetAxisX()*7.;
        for(int K=0;K<Faces;++K)
        {
            const FQuat Face(V::UpVector,K*Arc*2.);
            Kit.Block(Id,C+Face.RotateVector(Inside),Size,Face*Climb);
        }
    }

    // An eight-sided copper hat with a curve in it. Rows are distance to a face and height.
    template<int Count>
    void Helm(int Id,V C,const double (&Rows)[Count][2])
    {
        const double Corner=1./cos(Eighth*.5);
        // One curve through all of the rows. X is the distance to a face, and U goes from row J
        // to the next one.
        auto Taper=[&Rows](int J)
        {
            const int P=FMath::Max(J-1,0),Q=FMath::Min(J+1,Count-1);
            return (Rows[Q][0]-Rows[P][0])/(Rows[Q][1]-Rows[P][1]);
        };
        auto Curve=[&](int J,double U)
        {
            const double Rise=Rows[J+1][1]-Rows[J][1],Gain=Rows[J+1][0]-Rows[J][0];
            const double M=Taper(J)*Rise,N=Taper(J+1)*Rise;
            return V(Rows[J][0]+U*(M+U*(3.*Gain-2.*M-N+U*(M+N-2.*Gain))),0.,Rows[J][1]+U*Rise);
        };
        // Collision and rendering share the exact three chords per sheet,
        // including headless worlds. These all belong to the same roof HP.
        constexpr int Cuts=3;
        for(int J=0;J+1<Count;++J)for(int I=0;I<Cuts;++I)
            RoofCourse(Id,C,Curve(J,double(I)/Cuts),Curve(J,double(I+1)/Cuts),8);
        Kit.Block(Id,C+Lift(Rows[Count-1][1]),V(9.,9.,12.));
        if(!Ornate)return;
        for(int J=0;J+1<Count;++J)for(int K=0;K<8;++K)
        {
            // Every sheet bends with the curve, and is darker where the next one laps over it.
            const V D=Compass((K-.5)*Eighth)*Corner,E=Compass((K+.5)*Eighth)*Corner;
            const Tone Coat=(J*3+K)%4==0?Patina:(J+K)%3==0?Deep:Verdigris;
            Sheet(Id,Cuts,1,[&](double U,double W)
            {
                const V P=Curve(J,U);
                return C+FMath::Lerp(D,E,W)*P.X+Lift(P.Z);
            },[&](double U,double){return Toned(Coat,1.05-.2*U*U);},Compass(K*Eighth));
        }
        // A single roll covers each corner, all the way from the eave to the top. Three rows go to
        // each sheet, and the first of all rounds off its lower end, which hangs over the eave.
        const int Laps=(Count-1)*Cuts+1;
        for(int K=0;K<8;++K)
        {
            const V D=Compass((K+.5)*Eighth),Out=(D+Lift(.45)).GetSafeNormal(),Flank=Compass((K+.5)*Eighth+Quarter);
            const V Fall=(D*(-Taper(0)*Corner)-Lift(1.)).GetSafeNormal();
            Sheet(Id,Laps,4,[&](double U,double W)
            {
                const double Row=U*Laps-1.,Nose=FMath::Max(0.,-Row),Place=FMath::Max(0.,Row)/Cuts,A=(W-.5)*Pi*1.1;
                const int J=FMath::Min(int(Place),Count-2);
                const V P=Curve(J,Place-J);
                const double R=FMath::Lerp(6.,4.4,Place/(Count-1))*FMath::Sqrt(FMath::Max(0.,1.-Nose*Nose));
                return C+D*(P.X*Corner)+Lift(P.Z)+Fall*(5.*Nose)+(Out*cos(A)+Flank*sin(A))*R;
            },[](double,double W){return Toned(Patina,.8+.26*sin(Pi*W));},Out);
        }
        // The eave is rolled over a soffit that goes back to the wall.
        const double A0=Rows[0][0],Z0=Rows[0][1];
        Eightfold(Id,C,{{A0-27.,Z0-9.,Toned(Copper,.5)},{A0-4.,Z0-9.,Toned(Copper,.7)},{A0+1.,Z0-7.,Copper},
            {A0+3.,Z0-3.5,Toned(Copper,1.1)},{A0+1.,Z0+.5,Copper},{A0-5.,Z0+2.,Toned(Copper,.8)}});
    }
    // Ball, spike and a small gilded leaf above a roof.
    void Finial(int Id,V Foot,double Tall,double Bearing)
    {
        if(!Ornate)return;
        Spun(Id,Foot,{{4.,-4.,Toned(Copper,.5)},{16.,-4.,Toned(Copper,.7)},{14.4,1.,Copper},{9.4,6.,Toned(Copper,1.08)},{6.4,11.,Copper}},12);
        Spun(Id,Foot,{{6.2,8.6,Toned(Gilt,.7)},{11.,13.1,Toned(Gilt,.85)},{13.,20.,Gilt},{11.,26.9,Toned(Gilt,1.06)},{6.2,31.4,Gilt},
            {3.6,32.8,Toned(Gilt,.8)},{3.6,32.8,Copper},{2.9,41.,Copper},{1.8,Tall,Copper},{0.,Tall+2.,Copper}},12);
        for(const double A:{0.,Pi})MapleLeaf(Id,FBay(Foot+Lift(Tall),Bearing+A),V(1,0,0),26,Gilt,Copper);
    }

    // ---- Goods and greenery ---------------------------------------------

    // A round tongue of cloth that hangs between A and B, seen from either side. Head is the
    // straight part above them. It is rougher than paint, so the engraver leaves it alone.
    void Scallop(int Id,V A,V B,double Head,double Drop,Tone Cloth)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        Cloth.Rough=.95f;
        // The broad ones hang from a parasol, just over people's heads.
        const int Steps=(B-A).Size()>60.?10:8;
        const V Out=((B-A)^V::UpVector).GetSafeNormal();
        for(const double S:{-1.,1.})
        {
            const int Base=Mesh.P.Num();
            auto Put=[&](V Spot,double Light)
            {
                Mesh.Vertex(Kit.At(Spot+Out*(.5*S)),Kit.Heading.RotateVector(Out*S),Toned(Cloth,Light));
            };
            if(Head>0.)
            {
                Put(B+Lift(Head),.86);
                Put(A+Lift(Head),.86);
            }
            for(int K=0;K<=Steps;++K)
            {
                const double T=K*Pi/Steps;
                Put(FMath::Lerp(A,B,.5-.5*cos(T))-Lift(Drop*sin(T)),1.);
            }
            for(int K=Base+2;K<Mesh.P.Num();++K)Facet(Mesh,Base,K-1,K);
        }
    }
    // Striped canvas over an opening. It leaves the wall at Z and falls as it goes out.
    int Awning(int Support,const FBay& F,double Y0,double Y1,double Z,double Reach,double Fall,Tone Stripe)
    {
        const int Id=Panel(Part::Prop,{Support},70);
        const double Long=FMath::Sqrt(Reach*Reach+Fall*Fall);
        Kit.Block(Id,F.At(V(Reach*.5,(Y0+Y1)*.5,Z-Fall*.5)),V(Long*.5,(Y1-Y0)*.5,2.5),
            F.Turn*FQuat(V::RightVector,atan2(Fall,Reach)));
        if(!Ornate)return Id;
        const int Count=FMath::Max(3,FMath::RoundToInt32((Y1-Y0)/38.));
        const double Hem=Z-Fall;
        for(int K=0;K<Count;++K)
        {
            const double A=FMath::Lerp(Y0,Y1,double(K)/Count),B=FMath::Lerp(Y0,Y1,(K+1.)/Count);
            // Each stripe is full between its seams and sags on its way out, but lies straight
            // along both edges. Its shaded side is a second skin.
            Tone Cloth=K%2?Linen:Stripe;
            Cloth.Rough=.95f;
            for(const double Low:{0.,2.6})
                Sheet(Id,3,2,[&](double U,double W)
                {
                    return F.At(V(Reach*U,FMath::Lerp(A,B,W),FMath::Lerp(Z,Hem,U)+2.-Low+sin(Pi*U)*(6.4*W*(1.-W)-3.)));
                },[&](double,double W){return Toned(Cloth,(Low>0.?.8:.94)+.36*W*(1.-W));},Lift(Low>0.?-1.:1.));
            // The hem.
            Scallop(Id,F.At(V(Reach,A,Hem-11.)),F.At(V(Reach,B,Hem-11.)),13.,11.,Cloth);
        }
        for(const double Y:{Y0+5.,Y1-5.})Kit.Rod(Id,F.At(V(0,Y,Hem-26.)),F.At(V(Reach-5.,Y,Hem-2.)),2.2,Iron,8);
        return Id;
    }
    // Crockery. R is the radius at the rim.
    void Dish(int Id,V Foot,double R,Tone Paint)
    {
        Spun(Id,Foot,{{.72*R,0.,Toned(Paint,.72)},{R,1.7,Paint},{.62*R,.9,Toned(Paint,.9)},{0.,.8,Paint}},16);
    }
    void Cup(int Id,V Foot,double R,double Tall,Tone Paint)
    {
        Spun(Id,Foot,{{.64*R,0.,Toned(Paint,.72)},{.86*R,.4*Tall,Paint},{R,Tall,Paint},{.84*R,.96*Tall,Toned(Paint,.8)},
            {0.,.3*Tall,Toned(Paint,.5)}},12);
    }
    // Syrup in glass, with a cloth tied over it.
    void Jar(int Id,V Foot,double R,double Tall,Tone Paint)
    {
        const int Sides=R<9.?10:R<12.?14:18;
        Spun(Id,Foot,{{.86*R,0.,Toned(Paint,.55)},{R,.1*Tall,Toned(Paint,.8)},{.98*R,.6*Tall,Paint},{.62*R,.82*Tall,Toned(Paint,1.2)}},Sides);
        Spun(Id,Foot,{{.76*R,.8*Tall,Toned(Linen,.7)},{.72*R,.95*Tall,Linen},{0.,Tall,Linen}},Sides);
    }
    // A full sack on its side. It is tied off short of its mouth, which points along Aim. Long
    // is half its length.
    void Sack(int Id,V At,double Aim,double R,double Long,Tone Cloth)
    {
        Cloth.Rough=.95f;
        Spun(Id,At,{{0.,-Long,Toned(Cloth,.8)},{.62*R,-.95*Long,Toned(Cloth,.86)},{.95*R,-.68*Long,Cloth},{R,-.2*Long,Toned(Cloth,1.05)},{.93*R,.3*Long,Cloth},
            {.6*R,.7*Long,Toned(Cloth,.92)},{.25*R,.9*Long,Toned(Cloth,.7)},{.25*R,.9*Long,Oak},{.25*R,.98*Long,Oak},{.25*R,.98*Long,Toned(Cloth,.7)},
            {.44*R,1.17*Long,Toned(Cloth,1.05)},{.32*R,1.15*Long,Toned(Cloth,.75)},{0.,1.02*Long,Toned(Cloth,.5)}},
            14,FQuat(V::UpVector,Aim)*FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
    }
    // A ripe pumpkin. Its ribs run up into a hollow, where a dry stalk stands. Nobody sees what
    // it sits on, so it is open underneath.
    void Pumpkin(int Id,V At,V Size,double Spin,Tone Skin)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        constexpr int Ribs=7,Sides=Ribs*3;
        // Where the outline turns, in degrees from the middle: up to the crown and into the hollow.
        static constexpr double Rows[]={-64.,-30.,2.,34.,64.,84.};
        auto Swell=[](double A){return FMath::Abs(sin(.5*Ribs*A));};
        auto Form=[&](double A,double B)
        {
            const double Far=cos(B);
            return (Compass(A+Spin)*(Far*(.86+.14*Swell(A)))+Lift(sin(B)-.3*exp(-13.*Far*Far)))*Size;
        };
        int Last=0;
        for(int J=0;J<int(UE_ARRAY_COUNT(Rows));++J)
        {
            constexpr double Tiny=.01;
            const double B=Rows[J]*Pi/180.;
            const int First=Mesh.P.Num();
            for(int K=0;K<Sides;++K)
            {
                const double A=K*2.*Pi/Sides;
                const V Out=((Form(A+Tiny,B)-Form(A-Tiny,B))^(Form(A,B+Tiny)-Form(A,B-Tiny))).GetSafeNormal();
                Mesh.Vertex(Kit.At(At+Form(A,B)),Kit.Heading.RotateVector(Out),Toned(Skin,(.72+.3*Swell(A))*(.88+.14*sin(B))));
            }
            for(int K=0;J && K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                Mesh.Tri(Last+K,First+Next,Last+Next);
                Mesh.Tri(Last+K,First+K,First+Next);
            }
            Last=First;
        }
        const V Heel=At+Lift(.68*Size.Z),Lean=Compass(2.*Spin+1.)*(.14*Size.X);
        const V Stalk[]={Heel,Heel+Lean*.25+Lift(.3*Size.Z),Heel+Lean+Lift(.56*Size.Z)};
        Tube(Id,Stalk,[&](double S){return Size.X*(.17-.09*S);},5,Toned(Leafage,.55),Toned(Leafage,.95),.2);
    }
    // A cask for a table with a parasol through it.
    void Parasol(V Foot,int Support,Tone Stripe,double Angle)
    {
        const int Id=Panel(Part::Prop,{Support},70);
        const FQuat Lie(V::UpVector,Angle);
        Kit.Block(Id,Foot+Lift(38),V(37,37,38),Lie);
        Kit.Block(Id,Foot+Lift(262),V(92,92,9),Lie);
        if(!Ornate)return;
        Cask(Id,Foot,33,68,true);
        // The top is copper with a rolled rim, and worn dark in the middle.
        Spun(Id,Foot,{{24.,66.5,Toned(Copper,.5)},{46.,67.,Toned(Copper,.65)},{49.6,69.,Copper},{50.2,72.5,Toned(Copper,1.1)},
            {48.4,75.4,Copper},{45.,76.,Copper},{45.,76.,Penny},{0.,76.,Penny}},24);
        Pole(Id,Foot+Lift(70),Foot+Lift(302),3.2,Oak);
        for(int K=0;K<8;++K)
        {
            // The ribs arch from the rim to the top, and the canvas sags a little between them.
            const V D=Compass(Angle+K*Eighth),E=Compass(Angle+(K+1)*Eighth);
            const Tone Cloth=K%2?Linen:Stripe;
            Sheet(Id,4,2,[&](double U,double W)
            {
                const V Far=FMath::Lerp(D,E,W);
                return Foot+Bend(Far*126.+Lift(246),Far*92.+Lift(268),Far*40.+Lift(297),Lift(301),U)-Lift(12.*W*(1.-W)*sin(Pi*U));
            },[&](double,double W){return Toned(Cloth,1.04-.5*W*(1.-W));},V::UpVector);
            Shard(Id,Foot+E*125.+Lift(244),Foot+D*125.+Lift(244),Foot+Lift(296),Cloth);
            Scallop(Id,Foot+D*126.+Lift(246),Foot+E*126.+Lift(246),0.,17.,Cloth);
        }
        Ball(Id,Foot+Lift(306),V(6.),Gilt,14);
        // Somebody has just left.
        Kettle(Id,Foot+Compass(Angle+.9)*24.+Lift(76),9,Angle,Gilt);
        for(const double A:{2.4,4.6})
        {
            const V Seat=Foot+Compass(Angle+A)*32.+Lift(76);
            Dish(Id,Seat,10,Linen);
            Cup(Id,Seat+Lift(1),5,8,Linen);
        }
    }
    // Five lengths of staves with a copper hoop over each bend between them, and a head that is
    // let in below their ends. Its bung looks along Aim. Nobody sees the head of a cask that is
    // Laden with a table, so it has none, and makes do with fewer corners.
    void Cask(int Id,V Foot,double R,double Tall,bool Laden=false,double Aim=0.)
    {
        if(!Ornate)return;
        const int Steps=Laden?16:R>40.?22:20;
        // Shares of the height and of R. The staves run straight in between, which is how the
        // engraver knows that they are planks.
        static constexpr double Bow[][2]={{0.,.84},{.13,.93},{.35,.985},{.65,.985},{.87,.93},{1.,.84}};
        for(int K=0;K<5;++K)Turned(Id,Foot,Tall*Bow[K][0],Tall*Bow[K+1][0],R*Bow[K][1],R*Bow[K+1][1],Plank,Steps);
        // Where a hoop lies on the staves, at a share of the height and so far out from them. It
        // goes along with their taper, so neither of its edges stands off.
        auto Hoop=[&](double Share,double Proud,Tone Coat)
        {
            int J=0;
            while(J<4 && Share>Bow[J+1][0])++J;
            return FRim{R*FMath::Lerp(Bow[J][1],Bow[J+1][1],(Share-Bow[J][0])/(Bow[J+1][0]-Bow[J][0]))+Proud,Tall*Share,Coat};
        };
        for(int K=1;K<5;++K)
        {
            constexpr double Half=.034;
            const double Mid=Bow[K][0];
            if(Laden)Spun(Id,Foot,{Hoop(Mid-Half,-.6,Toned(Copper,.72)),Hoop(Mid,1.5,Toned(Copper,1.08)),Hoop(Mid+Half,-.6,Toned(Copper,.86))},Steps);
            else Spun(Id,Foot,{Hoop(Mid-Half,-.6,Toned(Copper,.7)),Hoop(Mid-.5*Half,1.4,Copper),Hoop(Mid+.5*Half,1.4,Toned(Copper,1.08)),
                Hoop(Mid+Half,-.6,Toned(Copper,.86))},Steps);
        }
        if(Laden)return;
        // The ends of every hoop lap over each other, and two rivets hold them.
        for(int K=1;K<5;++K)for(const double S:{-1.,1.})
        {
            const double Far=R*Bow[K][1]+.65;
            const V Look=Compass(Aim+.6+S*1.9/Far);
            Spun(Id,Foot+Look*Far+Lift(Tall*Bow[K][0]),{{1.2,0.,Toned(Copper,.7)},{0.,1.5,Toned(Copper,1.2)}},6,FQuat::FindBetweenNormals(V::UpVector,Look));
        }
        // The bung is of oak, in a copper bush.
        const V Belly=Compass(Aim);
        Spun(Id,Foot+Belly*(.985*R)+Lift(.5*Tall),{{4.2,-.9,Toned(Copper,.7)},{3.9,.6,Copper},{2.4,1.,Toned(Copper,1.1)},{2.4,1.,Toned(Oak,.6)},
            {2.1,3.,Oak},{0.,3.6,Toned(Oak,1.2)}},10,FQuat::FindBetweenNormals(V::UpVector,Belly));
        const double Rim=R*.84;
        Spun(Id,Foot,{{Rim,Tall-.6,Plank},{Rim-.5,Tall+.2,Toned(Plank,1.25)},{Rim-2.6,Tall+.2,Toned(Plank,1.2)},{Rim-2.6,Tall+.2,Toned(Plank,1.2)},
            {Rim-3.2,Tall-3.2,Toned(Plank,.6)}},Steps);
        Turned(Id,Foot,Tall-2.8,Tall-2.8,Rim-3.,0,Oak,Steps);
    }
    void Crate(int Id,V Foot,double Half,double Tall,double Angle,Tone Paint)
    {
        if(!Ornate)return;
        const FBay F(Foot,Angle);
        Trim(Id,F,V(-Half+2.,-Half+2.,0),V(Half-2.,Half-2.,Tall-2.),Paint);
        for(const double Z:{0.,Tall-9.})Trim(Id,F,V(-Half,-Half,Z),V(Half,Half,Z+9.),Oak);
        for(const double S:{-1.,1.})for(const double T:{-1.,1.})
            Trim(Id,F,V(S*Half,T*Half,8.5),V(S*(Half-9.),T*(Half-9.),Tall-8.5),Oak);
    }
    // The house trade. R is the widest radius and the spout points along Angle.
    void Kettle(int Id,V Foot,double R,double Angle,Tone Body)
    {
        if(!Ornate)return;
        const bool Large=R>30.;
        const int Sides=Large?30:R>12.?18:14;
        const Tone Soot=Toned(Body,.62),Worn=Toned(Body,1.1);
        if(Large)
        {
            Spun(Id,Foot,{{.6*R,0.,Soot},{.79*R,.05*R,Toned(Body,.72)},{.915*R,.145*R,Toned(Body,.85)},{.98*R,.28*R,Toned(Body,.94)},
                {R,.45*R,Body},{.978*R,.63*R,Body},{.905*R,.81*R,Toned(Body,1.05)},{.78*R,.965*R,Worn},{.62*R,1.08*R,Worn},
                {.47*R,1.15*R,Body},{.37*R,1.19*R,Toned(Body,.8)}},Sides);
            // A rolled belt with rivets.
            Spun(Id,Foot,{{.985*R,.395*R,Toned(Copper,.68)},{1.03*R,.42*R,Copper},{1.037*R,.46*R,Toned(Copper,1.12)},{1.03*R,.5*R,Copper},
                {.98*R,.525*R,Toned(Copper,.68)}},Sides);
            for(int K=0;K<12;++K)
            {
                const V Out=Compass(K*Pi/6.);
                Spun(Id,Foot+Out*(1.03*R)+Lift(.46*R),{{.042*R,0.,Toned(Gilt,.7)},{.034*R,.024*R,Gilt},{0.,.038*R,Gilt}},8,
                    FQuat::FindBetweenNormals(V::UpVector,Out));
            }
        }
        else Spun(Id,Foot,{{.62*R,0.,Soot},{.93*R,.16*R,Toned(Body,.84)},{R,.46*R,Body},{.9*R,.82*R,Toned(Body,1.05)},{.62*R,1.08*R,Worn},
            {.36*R,1.2*R,Toned(Body,.8)}},Sides);
        // The lid and its knob.
        Spun(Id,Foot,{{.43*R,1.15*R,Toned(Verdigris,.5)},{.42*R,1.21*R,Patina},{.29*R,1.29*R,Verdigris},{.07*R,1.335*R,Toned(Verdigris,.8)}},Sides);
        Spun(Id,Foot,{{.06*R,1.32*R,Toned(Gilt,.7)},{.115*R,1.4*R,Gilt},{0.,1.5*R,Gilt}},Large?16:10);
        // The spout swells out of the belly, bows upwards and opens in a small lip.
        const V D=Compass(Angle);
        auto On=[&](double Out,double Up){return Foot+D*(Out*R)+Lift(Up*R);};
        TArray<V,TInlineAllocator<24>> Line;
        const int Steps=Large?10:R>12.?6:5,Bow=Large?20:R>12.?12:10;
        for(int K=0;K<=Steps;++K)Line.Add(Bend(On(.84,.42),On(1.3,.5),On(1.36,1.02),On(1.62,1.22),double(K)/Steps));
        Tube(Id,Line,[R](double S){const double Flare=S*S*S;return R*(.23-.19*S+.105*Flare*Flare);},Large?14:R>12.?10:8,
            Toned(Body,.86),Worn,-.9);
        // The handle stands in the same plane, and is thickest where it is held. Both of its feet
        // go down through the shoulder, because the tube is open where it starts.
        Line.Reset();
        for(int K=0;K<=Bow;++K)Line.Add(On(.74*cos(K*Pi/Bow),K%Bow?1.02+.74*sin(K*Pi/Bow):.9));
        Tube(Id,Line,[R](double S){return R*(.055+.03*FMath::Square(sin(Pi*S)));},Large?8:R>12.?6:5,Iron,Iron);
        if(!Large)return;
        // A rolled collar covers the seam where the spout leaves the belly. That is very nearly an
        // upright oval, and the ends of the collar meet at the bottom of it.
        Line.Reset();
        const V Aside=Compass(Angle+Quarter)*(.21*R);
        for(int K=0;K<=16;++K)
        {
            const double A=K*Pi/8.-Quarter,Flank=cos(A);
            Line.Add(On(.958+.019*Flank*Flank,.446+.227*sin(A))+Aside*Flank);
        }
        Tube(Id,Line,[R](double){return .036*R;},6,Toned(Body,1.06),Toned(Body,1.06));
        // A beaten plate lies on the shoulder round either foot of the handle.
        for(const double S:{-1.,1.})
            Spun(Id,On(.736*S,.996),{{.13*R,-.03*R,Toned(Copper,.68)},{.125*R,.006*R,Copper},{.093*R,.03*R,Toned(Copper,1.1)},
                {.045*R,.042*R,Toned(Copper,.8)}},14,FQuat::FindBetweenNormals(V::UpVector,(D*(.584*S)+Lift(.812)).GetSafeNormal()));
    }
    // A number from 0 to 1 that belongs to a key. Nothing is drawn from a stream for it.
    static double Chance(double Key){return FMath::Frac(FMath::Abs(sin(Key*12.9898+1.7)*43758.5453));}
    // Maple leaves in more or less light. What reaches the inner ones has come through others, so
    // their shade is red. The gold ones would be engraved as straw if they were any rougher.
    static Tone Autumn(Tone Paint,double Light)
    {
        Paint.Color.R*=float(FMath::Pow(Light,.8));
        Paint.Color.G*=float(FMath::Pow(Light,1.3));
        Paint.Color.B*=float(FMath::Pow(Light,1.15));
        Paint.Rough=.83f;
        return Paint;
    }
    // One maple leaf on the skin of a tree: five points with notches between them, cupped about
    // the stalk.
    void Sprig(int Id,V Heel,V Tip,V Sky,Tone Paint,double Light)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Reach=Tip-Heel,Side=(Sky^Reach).GetSafeNormal()*Reach.Size(),Over=(Reach^Side).GetSafeNormal();
        // Along the leaf and across it, round from one lower point to the other.
        static constexpr double Outline[][2]={{-.1,-.34},{.16,-.28},{.42,-.62},{.48,-.22},{1.,0.},{.48,.22},{.42,.62},{.16,.28},{-.1,.34}};
        const int First=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Heel),Kit.Heading.RotateVector(Over),Autumn(Paint,.76*Light));
        for(int J=0;J<9;++J)
        {
            const double* Mark=Outline[J];
            const bool Point=J%2==0;
            Mesh.Vertex(Kit.At(Heel+Reach*Mark[0]+Side*Mark[1]-Over*(Point?.09*Reach.Size():0.)),
                Kit.Heading.RotateVector((Over+Side.GetSafeNormal()*(.6*Mark[1])).GetSafeNormal()),Autumn(Paint,(Point?1.16:.94)*Light));
            if(J)Facet(Mesh,First,First+J,First+J+1);
        }
    }
    // A head of leaves. Its outline swells into lobes, the sun catches the top of it and the
    // hollows lie in shade. Low is where it starts, from -1 for all of it to 0 for a dome.
    void Puff(int Id,V At,V Size,Tone Paint,Tone Sun,int Sides,int Rows,double Low,double Spin)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        auto Swell=[Spin](double A,double B){return cos(B)*(.075*sin(3.*A+Spin)+.05*sin(4.*A-2.*Spin+3.*B));};
        auto Form=[&](double A,double B){return V(cos(A)*cos(B),sin(A)*cos(B),sin(B))*Size*(1.+Swell(A,B));};
        const bool Whole=Low<=-1.;
        const double Start=Whole?-Quarter:asin(Low);
        int Last=0;
        for(int J=0;J<=Rows;++J)
        {
            constexpr double Tiny=.01;
            const double B=FMath::Lerp(Start,Quarter,double(J)/Rows),High=.5+.5*sin(B);
            const bool Tip=J==Rows || (!J && Whole),Shut=J==1 && Whole;
            const Tone Coat=Toned(Wash(Paint,Sun,1.5*High-.75),.7+.38*High);
            const int First=Mesh.P.Num();
            for(int K=0;K<(Tip?1:Sides);++K)
            {
                const double A=K*2.*Pi/Sides;
                const V Out=Tip?Lift(J?1.:-1.):((Form(A+Tiny,B)-Form(A-Tiny,B))^(Form(A,B+Tiny)-Form(A,B-Tiny))).GetSafeNormal();
                Mesh.Vertex(Kit.At(At+Form(A,B)),Kit.Heading.RotateVector(Out),Toned(Coat,1.+1.5*Swell(A,B)));
            }
            for(int K=0;J && K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                if(!Shut)Mesh.Tri(Last+K,Tip?First:First+Next,Last+Next);
                if(!Tip)Mesh.Tri(Shut?Last:Last+K,First+K,First+Next);
            }
            Last=First;
        }
    }
    // A leaf of a low bush. It is folded along its middle and bows over from Heel to Tip. Sky is
    // on the side that it turns up, and Broad is half its width. Either half has corners of its
    // own, so the fold stays sharp, and two of them along its edge, or the leaf would be a kite.
    void Frond(int Id,V Heel,V Tip,V Sky,double Broad,Tone Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const V Reach=Tip-Heel,Side=(Sky^Reach).GetSafeNormal(),Over=(Reach^Side).GetSafeNormal(),Ahead=Reach.GetSafeNormal();
        const double Long=Reach.Size();
        for(const double S:{-1.,1.})
        {
            const int First=Mesh.P.Num();
            const V Look=Over-Side*(.42*S);
            auto Put=[&](V Spot,V Out,double Light)
            {
                Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector(Out.GetSafeNormal()),Toned(Paint,S>0.?Light:.82*Light));
            };
            Put(Heel+Reach*.5+Over*(.12*Long),Look,.9);
            Put(Heel,Look-Ahead*.3,.62);
            Put(Heel+Reach*.24+Side*(.8*S*Broad)+Over*(.06*Long+.32*Broad),Look-Ahead*.14,.88);
            Put(Heel+Reach*.58+Side*(.9*S*Broad)+Over*(.09*Long+.36*Broad),Look+Ahead*.12,1.06);
            Put(Tip-Over*(.1*Long),Look+Ahead*.45,1.16);
            for(int J=1;J<4;++J)Facet(Mesh,First,First+J,First+J+1);
        }
    }
    // A round head of eight petals with a pale heart. The notches between them lie deeper and
    // in shade. Sky is the way it looks.
    void Blossom(int Id,V At,V Sky,double R,double Spin,Tone Petal)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FQuat World=Kit.Turn(FQuat::FindBetweenNormals(V::UpVector,Sky));
        const V Middle=Kit.At(At);
        const int Hub=Mesh.P.Num();
        auto Put=[&](double A,double Far,double Up,double Lean,const Tone& Coat)
        {
            const V D=Compass(A);
            Mesh.Vertex(Middle+World.RotateVector((D*Far+Lift(Up))*R),World.RotateVector((D*Lean+Lift(1.)).GetSafeNormal()),Coat);
        };
        Put(0.,0.,.8,0.,Wash(Petal,Honey,.7));
        for(int K=0;K<8;++K)
        {
            // From the heart over the brow of a petal to its tip, and then the notch beside it.
            const double A=Spin+K*Eighth;
            Put(A,.46,.66,.4,Toned(Petal,1.1));
            Put(A,1.04+.05*sin(2.6*K+Spin),0.,.95,Petal);
            Put(A+Eighth*.5,.72,.2,.5,Toned(Petal,.68));
        }
        for(int K=0;K<8;++K)
        {
            const int Here=Hub+1+K*3,Next=Hub+1+(K+1)%8*3;
            Facet(Mesh,Hub,Here,Next);
            Facet(Mesh,Here,Here+1,Here+2);
            Facet(Mesh,Here,Here+2,Next);
            Facet(Mesh,Next,Here+2,Next+1);
        }
    }
    // A low bush in bloom. Size is half of the dark heart of it, and two rounds of leaves come
    // out of that. The lower one reaches over the rim, and the upper one leaves room for the
    // flowers that stand at Aims.
    void Shrub(int Id,V At,V Size,const double (&Aims)[3],double Key)
    {
        if(!Ornate)return;
        Puff(Id,At,Size,Toned(Leafage,.8),Toned(Leafage,1.08),12,4,-.5,Key);
        constexpr int Skirt=11,Collar=7;
        for(int K=0;K<Skirt+Collar;++K)
        {
            const bool Low=K<Skirt;
            const double Luck=Chance(Key+.73*K),Fate=Chance(Key+.73*K+.31);
            const double A=Key+2.*Pi*(K+.6*Luck+(Low?0.:.5))/(Low?Skirt:Collar),B=(Low?.16:.72)+.22*Fate;
            bool Taken=false;
            for(const double Aim:Aims)Taken=Taken || (!Low && cos(A-Aim)>.88);
            if(Taken)continue;
            const V Round(cos(A)*cos(B),sin(A)*cos(B),sin(B)),Seat=At+Round*Size*.92,Out=(Round/Size).GetSafeNormal();
            const V Fly=(Compass(A)*(Low?.95:.7)+Lift(Low?.12+.3*Fate:.66)).GetSafeNormal()*(Low?9.5+2.5*Luck:8.+2.*Luck);
            Frond(Id,Seat-Fly*.2,Seat+Fly*.8,Out,Fly.Size()*.27,Toned(Leafage,.9+.3*Fate));
        }
    }
    // A brick trough with something growing in it, low enough to shoot over.
    void Trough(int Id,V Lo,V Hi,Tone Paint,int Seed)
    {
        Mass(Id,Lo,Hi,Paint);
        if(!Ornate)return;
        Fit(Id,V(Lo.X-3.,Lo.Y-3.,Hi.Z-8.),V(Hi.X+3.,Hi.Y+3.,Hi.Z),Lime);
        Flag(Id,Lo.X+7.,Hi.X-7.,Lo.Y+7.,Hi.Y-7.,Hi.Z+.8,Footing);
        FRandomStream Seedbed(Seed);
        const V Size=Hi-Lo;
        const int Count=FMath::Max(2,FMath::RoundToInt32(FMath::Max(Size.X,Size.Y)/34.));
        const bool Deeper=Size.Y>Size.X;
        for(int K=0;K<Count;++K)
        {
            const double T=(K+.5)/Count,Tall=Seedbed.FRandRange(13.f,21.f);
            const V Bush(Deeper?(Lo.X+Hi.X)*.5:FMath::Lerp(Lo.X,Hi.X,T),Deeper?FMath::Lerp(Lo.Y,Hi.Y,T):(Lo.Y+Hi.Y)*.5,Hi.Z+Tall*.45);
            double Aims[3];
            for(double& Aim:Aims)Aim=Seedbed.FRandRange(0.f,6.28f);
            Shrub(Id,Bush,V(19,19,Tall),Aims,Seed+K*2.3);
            // The flowers lean out with the bush.
            for(int J=0;J<3;++J)
                Blossom(Id,Bush+Compass(Aims[J])*11.+Lift(Tall*.8+.8),(Compass(Aims[J])*.42+Lift(1.)).GetSafeNormal(),6.9,Aims[J]+J,
                    (K+J)%3==0?Gold:(K+J)%3==1?Scarlet:Flame);
        }
    }
    // Living wood. It follows Path from 0 to 1, with a row of corners at each of the Cuts. Cords
    // of bark run along it and wind a little way round, and every seam between two of them is a
    // crease in the light. Girth gives the radius and Coat the paint, from the place along it,
    // the angle about it and the Back: above 0 on top of a cord, and 0 or less in a seam, which is
    // shallower the lower that is. Both ends are buried in something else, so they stay open.
    template<class FPath,class FGirth,class FCoat>
    void Bough(int Id,TConstArrayView<double> Cuts,FPath Path,FGirth Girth,FCoat Coat,int Cords,double Wind,double Crease,int Key)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Span=3*Cords,Base=Mesh.P.Num();
        // The angle of a seam. It wanders from its place and comes full circle.
        auto Seam=[&](int K,double S)
        {
            const double Own=2.4*(K%Cords)+Key;
            return 2.*Pi*K/Cords+Wind*S+.13*sin(Own)+.08*sin(5.*S+1.7*Own);
        };
        V Side=V::ForwardVector;
        for(int I=0;I<Cuts.Num();++I)
        {
            constexpr double Tiny=.01;
            const double S=Cuts[I];
            const V Stretch=Path(S+Tiny)-Path(S-Tiny),Dir=Stretch.GetSafeNormal();
            Side=(Side-Dir*(Side|Dir)).GetSafeNormal();
            const V Over=Dir^Side;
            for(int J=0;J<Span;++J)
            {
                // Out of one seam, over the back of the cord and down into the next. Two corners
                // share a seam, one for the cord on either side of it.
                const int Cord=J/3,Flank=J%3-1;
                const double A=FMath::Lerp(Seam(Cord,S),Seam(Cord+1,S),.5+.5*Flank);
                const double Back=Flank?-Chance(2.7*((Cord+(Flank+1)/2)%Cords)+1.9*I+Key):.7+.6*Chance(Cord+Key);
                const double R=Girth(S,A,Back),Rise=(Girth(S+Tiny,A,Back)-Girth(S-Tiny,A,Back))/Stretch.Size();
                const double Turn=(Girth(S,A+Tiny,Back)-Girth(S,A-Tiny,Back))/(2.*Tiny*R)-Crease*Flank*(1.+.6*Back);
                const V Out=Side*cos(A)+Over*sin(A),Spot=Path(S)+Out*R;
                Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector((Out-Dir*Rise-(Dir^Out)*Turn).GetSafeNormal()),
                    Toned(Coat(S,A,Back,Spot),.94+.12*Chance(.7*J+2.3*I+Key)));
                if(!I || Flank>0)continue;
                const int P=Base+(I-1)*Span+J;
                Mesh.Tri(P,P+1+Span,P+1);
                Mesh.Tri(P,P+Span,P+1+Span);
            }
        }
    }
    // A head of a maple: its middle, half its size, its paint, the paint of its sunny side, that
    // of a few stray leaves, and the turn of its lobes.
    struct FHead
    {
        V At,Size;
        Tone Paint,Sun,Stray;
        double Spin;
        // 0 in its heart and 1 at its outline, which is flatter below than above.
        double Depth(V Spot) const
        {
            V Far=(Spot-At)/Size;
            if(Far.Z<0.)Far.Z*=1.4;
            return Far.Size();
        }
    };
    // The depth of a spot in the nearest of the heads, or of all but its own. In gets a bit for
    // each one that covers the spot well enough to hide it.
    static double Nearest(TConstArrayView<FHead> Heads,V Spot,int Self=INDEX_NONE,uint32* In=nullptr)
    {
        double Near=2.;
        for(int K=0;K<Heads.Num();++K)
        {
            if(K==Self)continue;
            const double Sunk=Heads[K].Depth(Spot);
            Near=FMath::Min(Near,Sunk);
            if(In && Sunk<.74)*In|=1u<<K;
        }
        return Near;
    }
    // The light that is left there. It fades where two heads press together.
    static double Open(double Near){return .6+.4*FMath::SmoothStep(.85,1.4,Near);}
    // One of these heads. Three rounds of leaves hang over one another like thatch, each with a
    // ragged hem of points, and a flat belly closes the lowest. The sun catches the hems and
    // it is dark under every one of them.
    void Bower(int Id,TConstArrayView<FHead> Heads,int Self)
    {
        if(!Ornate)return;
        struct FRing
        {
            // Its height on the head in degrees, its reach, its twist in columns, how far its light
            // leans down or up, and how strong that is.
            double Rise,Reach,Twist,Lean,Light;
            // The hem that it is, or the one that it dips and climbs with.
            int Hem;
            bool Ragged;
        };
        // From the middle of the belly to the top. Every hem is listed twice: as the underside
        // that ends one round, and as the edge where the next one begins.
        static constexpr FRing Rings[]=
        {
            {-90.,.7,0.,-1.,.72,0,false},{-53.,.93,0.,-.7,.78,0,false},{-34.,.99,0.,-.6,.9,0,true},
            {-34.,.99,0.,.3,1.,0,true},{-10.,.98,.25,.1,.92,1,false},{11.,.88,.5,0.,.6,1,false},{0.,1.01,.5,-.6,.6,1,true},
            {0.,1.01,.5,.3,1.04,1,true},{40.,.88,.75,0.,.64,2,false},{29.,.97,.95,-.6,.64,2,true},
            {29.,.97,.95,.25,1.06,2,true},{60.,.99,1.1,0.,1.04,2,false},{90.,1.,0.,1.,1.06,2,false}
        };
        constexpr int Rows=int(UE_ARRAY_COUNT(Rings)),Columns=14;
        struct FKnot
        {
            V P,N;
            Tone Coat;
            uint32 In;
        };
        TArray<FKnot> Knots;
        Knots.Reserve(256);
        int First[Rows+1]={};
        const FHead& Head=Heads[Self];
        auto Swell=[&Head](double A,double B){return cos(B)*(.075*sin(3.*A+Head.Spin)+.05*sin(4.*A-2.*Head.Spin+3.*B));};
        auto Form=[&](double A,double B){return V(cos(A)*cos(B),sin(A)*cos(B),sin(B))*Head.Size*(1.+Swell(A,B));};
        for(int J=0;J<Rows;++J)
        {
            const FRing& Row=Rings[J];
            const bool Pole=FMath::Abs(Row.Rise)>89.;
            const int Count=Pole?1:Row.Ragged?2*Columns:Columns;
            First[J]=Knots.Num();
            for(int K=0;K<Count;++K)
            {
                constexpr double Tiny=.01;
                // Both copies of a hem get the same numbers. Its odd corners are points, which hang
                // down and out, and it draws back between them.
                const double Own=41.3*Self+11.7*Row.Hem+1.37*K+(Row.Ragged?0.:3.1*J+.5),Luck=Chance(Own),Fate=Chance(Own+.71);
                const double Hang=Pole?0.:!Row.Ragged?.8*Luck-.4:K%2?.6+.7*Luck:-.4-.5*Luck;
                const double A=2.*Pi*((K+(Row.Ragged?.5:.3)*(Fate-.5))/Count+Row.Twist/Columns)+Head.Spin;
                const double Tilt=Pole?0.:5.5*sin(A+1.3*Row.Hem)+2.5*sin(3.*A-Row.Hem);
                const double Level=(Row.Rise+Tilt)*Pi/180.,B=Level-10.*Hang*Pi/180.;
                const V Spot=Head.At+Form(A,B)*(Row.Reach+.07*Hang);
                // It is lit as part of one round head, and each spray of leaves turns a little from it.
                V Out=Lift(Row.Lean);
                if(!Pole)Out+=(((Form(A+Tiny,Level)-Form(A-Tiny,Level))^(Form(A,Level+Tiny)-Form(A,Level-Tiny))).GetSafeNormal()
                    +Compass(A+Quarter)*(.3*Fate-.15))*(1.-FMath::Abs(Row.Lean));
                uint32 In=0;
                const double Near=Nearest(Heads,Spot,Self,&In),High=.5+.5*sin(Level);
                const double Light=Row.Light*(.78+.3*High)*(1.+Swell(A,Level))*(!Row.Ragged?1.:K%2?1.06:.9)*(.92+.16*Fate)*Open(Near);
                Knots.Add({Spot,Out.GetSafeNormal(),Autumn(Wash(Head.Paint,Head.Sun,1.5*High-.95+.4*Luck+(K%2?.1:0.)),Light),In});
            }
        }
        First[Rows]=Knots.Num();
        // The skin from ring to ring. Whichever of the two has the nearer corner goes on, so a hem
        // may have twice as many as its neighbours. What lies inside another head is left out.
        TArray<int> Faces;
        Faces.Reserve(1024);
        for(int J=1;J<Rows;++J)
        {
            if(Rings[J-1].Ragged && Rings[J].Ragged)continue;
            const int Low=First[J-1],High=First[J],Lows=High-Low,Highs=First[J+1]-High;
            const int Round=Lows>1?Lows:0,Over=Highs>1?Highs:0;
            for(int A=0,B=0;A<Round || B<Over;)
            {
                const int P0=Low+A%Lows,P1=High+B%Highs;
                const bool Lower=B==Over || (A<Round && (2*A+1)*Over<(2*B+1)*Round);
                if(Lower)++A;
                else ++B;
                const int P2=Lower?Low+A%Lows:High+B%Highs;
                if(Knots[P0].In&Knots[P1].In&Knots[P2].In)continue;
                Faces.Add(P0);
                Faces.Add(P1);
                Faces.Add(P2);
            }
        }
        // Only the corners that are still in use, and all of them before the first triangle, so that
        // the engraver sees whole rounds and not loose scraps.
        TArray<int> Slot;
        Slot.Init(INDEX_NONE,Knots.Num());
        for(const int K:Faces)Slot[K]=0;
        auto& Mesh=Kit.Art(Id);
        for(int K=0;K<Knots.Num();++K)
        {
            if(Slot[K]==INDEX_NONE)continue;
            Slot[K]=Mesh.P.Num();
            Mesh.Vertex(Kit.At(Knots[K].P),Kit.Heading.RotateVector(Knots[K].N),Knots[K].Coat);
        }
        for(int K=0;K<Faces.Num();K+=3)Mesh.Tri(Slot[Faces[K]],Slot[Faces[K+1]],Slot[Faces[K+2]]);
        // Single leaves: the two rings that each of them grows between, and how many are tried on a
        // low head and on a high one. People walk under the low ones and look up at their bellies.
        // The high ones lose half of theirs to their neighbours.
        static constexpr int Beds[][4]={{1,0,4,1},{2,1,4,1},{3,4,8,8},{7,8,5,8},{10,11,4,6}};
        for(int J=0;J<5;++J)for(int N=0;N<Beds[J][Self%2?2:3];++N)
        {
            const double Own=17.9*Self+5.3*J+1.61*N,Luck=Chance(Own),Fate=Chance(Own+.37);
            const int Edge=Beds[J][0],Inner=Beds[J][1],Column=int(Columns*FMath::Frac(.618034*N+Chance(3.7*Self+J)));
            const V Seat=FMath::Lerp(Knots[First[Edge]+(Rings[Edge].Ragged?2*Column+N%2:Column)].P,
                Knots[Inner?First[Inner]+Column:0].P,(N%2?.4:.1)+.25*Luck);
            const double Near=Nearest(Heads,Seat,Self);
            if(Near<1.02)continue;
            // It lies on the skin, points down and out over the hem, and turns a little aside.
            const V Local=Seat-Head.At,Out=(Local/(Head.Size*Head.Size)).GetSafeNormal(),Aside=(Out^V::UpVector).GetSafeNormal();
            const V Fly=((Out^Aside).GetSafeNormal()+Out*(J<2?.3:.5)+Aside*(1.4*Fate-.7)).GetSafeNormal()*((.19+.07*Fate)*Head.Size.X);
            Sprig(Id,Seat-Out*.6-Fly*.1,Seat+Fly,Out,N%4==1?Head.Stray:Wash(Head.Paint,Head.Sun,Luck),
                (J<2?.85:1.)*(.93+.15*Local.Z/Head.Size.Z)*Open(Near));
        }
    }
    // A red maple in a brick ring. The trunk stops a shot and the ring stops a runner.
    void Maple(V Foot,double Tall,int Seed)
    {
        const int Ground=Panel(Part::Masonry,{},170),Tree=Panel(Part::Timber,{Ground},150);
        Trough(Ground,Foot+V(-68,-68,Root),Foot+V(68,68,46),Rust,Seed);
        Kit.Block(Tree,Foot+Lift(46.+Tall*.35),V(13,13,Tall*.35));
        if(!Ornate)return;
        FRandomStream Wild(Seed+17);
        const V Fork=Foot+Lift(46.+Tall*.5);
        // Six heads of leaves about the fork, every other one lower and further out, and a seventh
        // on top of them. All of them are known first, because they shade the wood and each other.
        TArray<FHead,TInlineAllocator<7>> Heads;
        double Aim[6]={};
        for(int K=0;K<6;++K)
        {
            const double A=K*Pi/3.+Wild.FRandRange(-.3f,.3f),Far=Tall*(K%2?.3:.23);
            Aim[K]=A;
            Heads.Add({Fork+Compass(A)*Far+Lift(Tall*(K%2?.2:.38)),V(Tall*.25,Tall*.25,Tall*.19),K%3==0?Flame:K%3==1?Scarlet:Gold,
                K%3==0?Gold:K%3==1?Flame:Wash(Gold,Linen,.3),K%3==0?Scarlet:K%3==1?Gold:Flame,K*1.9+Seed});
        }
        Heads.Add({Fork+Lift(Tall*.54),V(Tall*.29,Tall*.29,Tall*.21),Scarlet,Flame,Gold,double(Seed)});

        // The trunk stands on its toes, leans a little and runs on into a leader. It swells below
        // every limb that leaves it, and the low limbs go first.
        const double Peak=46.+Tall*.95;
        auto Axis=[&](double Z){return Foot+Lift(Z)+Compass(Seed)*(4.5*sin(1.82*Pi*(Z-40.)/(Peak-40.)));};
        auto Leave=[&](int K){return 46.+Tall*.5+(K%2?-38.:0.)+9.*(K/2);};
        auto Collar=[&](double Z,double A)
        {
            double Sum=0.;
            for(int K=0;K<6;++K)
            {
                const double Front=FMath::Max(0.,cos(A-Aim[K]));
                Sum+=Front*Front*Front*exp(-FMath::Square((Z-Leave(K))/15.));
            }
            return Sum;
        };
        // Worn pale on the backs of the cords, and a dark red in the seams.
        auto Rind=[](double Back,double Light)
        {
            return Back>0.?Toned(Wash(Oak,Plank,.4*Back-.2),(.92+.16*Back)*Light):Toned(Wash(Oak,Clinker,.4),(.64-.2*Back)*Light);
        };
        // Close together at the root and about the fork.
        static constexpr double Rises[]={0.,.024,.056,.103,.183,.287,.378,.443,.493,.544,.606,.709,1.};
        Bough(Tree,Rises,[&](double S){return Axis(FMath::Lerp(40.,Peak,S));},
            [&](double S,double A,double Back)
            {
                const double Z=FMath::Lerp(40.,Peak,S),H=(Z-46.)/(Tall*.5);
                const double Toe=8.6*exp((40.-Z)/18.)*(.35+.65*FMath::Max(0.,Back));
                return (14.4-3.6*H-5.*FMath::SmoothStep(.85,1.7,H)+Toe+3.6*Collar(Z,A))*(Back>0.?1.:.92-.05*Back);
            },
            [&](double S,double A,double Back,V Spot)
            {
                const double Z=FMath::Lerp(40.,Peak,S);
                return Rind(Back,(.74+.36*FMath::Min(1.,(Z-46.)/(Tall*.5)))*(1.-.3*FMath::Min(1.,Collar(Z-16.,A)))*Open(Nearest(Heads,Spot)));
            },7,1.1,.38,Seed);
        static constexpr double Cuts[]={0.,.17,.32,.48,.66,1.};
        for(int K=0;K<6;++K)
        {
            // A limb lies along the trunk for a while before it bears away, and it ends well inside
            // its head of leaves.
            const FHead& Head=Heads[K];
            const V D=Compass(Aim[K]),Bow=Compass(Aim[K]+Quarter)*(7.*sin(2.3*K+Seed));
            const V From=Axis(Leave(K)-24.),To=Head.At-D*(.22*Head.Size.X)-Lift(.4*Head.Size.Z),Out=To-From;
            const V Near=From+V(.1*Out.X,.1*Out.Y,.42*Out.Z)-Bow*.5,Far=From+V(.62*Out.X,.62*Out.Y,.72*Out.Z)+Bow;
            const double Thick=K%2?8.6:7.4;
            Bough(Tree,Cuts,[&](double S){return Bend(From,Near,Far,To,S);},
                [&](double S,double,double Back){return Thick*(1.04-.5*S)*(1.+.05*sin(9.*S+K))*(Back>0.?1.:.95-.04*Back);},
                [&](double S,double,double Back,V Spot){return Rind(Back,(.8+.3*FMath::SmoothStep(.12,.42,S))*Open(Nearest(Heads,Spot)));},
                4,.9,.26,Seed+K);
        }
        for(int K=0;K<Heads.Num();++K)Bower(Tree,Heads,K);
    }
    // A board on an iron arm. Its emblem reads from both directions.
    void Sign(int Id,const FBay& F,double Y,double Z,Tone Board,bool Leafy)
    {
        if(!Ornate)return;
        Kit.Rod(Id,F.At(V(0,Y,Z+44.)),F.At(V(92,Y,Z+44.)),3,Iron,10);
        // The brace is a quarter turn of iron, and thins out where it meets the arm.
        V Brace[8];
        for(int K=0;K<8;++K)Brace[K]=F.At(Bend(V(-1,Y,Z+4.),V(2,Y,Z+28.),V(20,Y,Z+41.),V(50,Y,Z+42.),K/7.));
        Tube(Id,Brace,[](double S){return 2.9-1.3*S;},6,Iron,Iron);
        Trim(Id,F,V(22,Y-3.,Z-34.),V(88,Y+3.,Z+32.),Board);
        for(const double T:{-34.,28.})Rolled(Id,F,V(19,Y-5.,Z+T),V(91,Y+5.,Z+T+5.),Copper,1.6);
        for(const double S:{-1.,1.})
        {
            Kit.Rod(Id,F.At(V(55.+S*25.,Y,Z+32.)),F.At(V(55.+S*25.,Y,Z+44.)),1.6,Iron,6);
            const FBay Side(F.At(V(55,Y+S*3.6,Z-1.)),F.Turn.Rotator().Yaw*Pi/180.+S*Quarter);
            if(Leafy)MapleLeaf(Id,Side,V::ZeroVector,25,Gilt,Honey);
            else Emblem(Id,Side,21);
        }
    }
    // The outline of a kettle, beaten out of sheet so that it swells a little.
    void Emblem(int Id,const FBay& F,double R)
    {
        if(!Ornate)return;
        Spun(Id,F.At(V(0,0,-R*.16)),{{.78*R,-.5,Toned(Copper,.66)},{.75*R,.05*R,Toned(Copper,.94)},{.5*R,.115*R,Toned(Copper,1.04)},
            {0.,.145*R,Toned(Copper,1.1)}},20,F.Turn*Outward());
        Hood(Id,F,V(-.5,0,R*.38),R*.56,R*.09,R*.11,Copper,12);
        // Half of a spout, which lies flat on the board.
        Sheet(Id,6,4,[&](double U,double W)
        {
            const V Mid=Bend(V(-.5,R*.58,-R*.28),V(-.5,R*.98,-R*.2),V(-.5,R*.86,R*.24),V(-.5,R*1.12,R*.44),U);
            const double Broad=R*(.17-.06*U);
            return F.At(Mid+V(.75*Broad*sin(Pi*W),.81*Broad*cos(Pi*W),-.585*Broad*cos(Pi*W)));
        },[](double,double W){return Toned(Copper,.7+.36*sin(Pi*W));},F.Turn.GetAxisX());
        Rolled(Id,F,V(-.4,-R*.42,R*.5),V(R*.13,R*.42,R*.62),Gilt,.9);
    }
    // Sheets of plank laid as stripes, for a floor that is walked on.
    void Boards(int Id,double X0,double X1,double Y0,double Y1,double Z,double Pitch,Tone Paint)
    {
        if(!Ornate)return;
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/Pitch));
        for(int K=0;K<Count;++K)
        {
            const double Y=FMath::Lerp(Y0,Y1,(K+.5)/Count);
            Flag(Id,X0+(K%3)*9.,X1-((K+1)%3)*9.,Y-Pitch*.22,Y+Pitch*.22,Z,Paint);
        }
    }
    // Deep shelves against a wall, full to the edge.
    void Shelves(int Id,const FBay& F,double Y0,double Y1,double Tall,int Seed)
    {
        Wall(Id,F,V(0,Y0,-20),V(34,Y1,Tall),Oak);
        if(!Ornate)return;
        FRandomStream Stock(Seed);
        Plate(Id,F,34.6,Y0+7.,Y1-7.,8,Tall-8.,Dusk);
        const int Rows=FMath::Max(2,int(Tall/52.));
        const double Pitch=(Tall-10.)/Rows;
        for(int J=0;J<Rows;++J)
        {
            const double Z=6.+J*Pitch;
            Trim(Id,F,V(30,Y0+3.,Z),V(43,Y1-3.,Z+5.),Plank);
            const int Count=FMath::Max(2,int((Y1-Y0)/30.));
            for(int K=0;K<Count;++K)
            {
                const double Y=FMath::Lerp(Y0+10.,Y1-10.,(K+.5)/Count);
                const V Spot=F.At(V(39,Y,Z+5.));
                if((J+K)%3==0)Kettle(Id,Spot,8.5,Stock.FRandRange(0.f,6.28f),K%2?Copper:Gilt);
                else if((J+K)%3==1)Jar(Id,Spot,7.5,Stock.FRandRange(17.f,25.f),Syrup);
                else Trim(Id,F,V(35,Y-8.,Z+5.),V(47,Y+8.,Z+5.+Stock.FRandRange(13.f,24.f)),K%2?Teal:Crimson);
            }
        }
    }

    // ---- Walls ----------------------------------------------------------

    // Ground-floor brickwork behind a bay's face, from the footing to the slab.
    void Pier(int Id,const FBay& F,double Y0,double Y1,Tone Paint,double Thick=40.)
    {
        Wall(Id,F,V(-Thick,Y0,Root),V(0,Y1,Below),Paint);
        Courses(Id,F,Y0,Y1);
        if(Y1-Y0>60.)Bricks(Id,F,Y0+3.,Y1-3.,60,310,3+int((Y1-Y0)/24.),5200+Id*17);
    }
    // The wall over an arched opening.
    void Head(int Id,const FBay& F,double Y0,double Y1,Tone Paint,double Thick=40.)
    {
        Wall(Id,F,V(-Thick,Y0,Crown),V(0,Y1,Below),Paint);
        Trim(Id,F,V(-2,Y0,318),V(9,Y1,335),Lime);
        Arch(Id,F,(Y0+Y1)*.5,(Y1-Y0)*.5,Spring,Crown,Thick,Paint);
    }
    // A strip of copper hides the edge of a slab. Top is the finished floor.
    void Band(int Id,const FBay& F,double Y0,double Y1,double Top)
    {
        Rolled(Id,F,V(-1,Y0,Top-22.),V(6,Y1,Top-2.),Copper,1.8);
    }
    // Dressing for an open window or a doorway upstairs, on both faces of a 40 wall. The
    // step of a doorway also covers the joint between two floors.
    void Surround(int Id,const FBay& F,double Y0,double Y1,double Sill,double Top,Tone Fill,bool Door=false)
    {
        Arch(Id,F,(Y0+Y1)*.5,(Y1-Y0)*.5,Top-42.,Top,40,Fill,7);
        for(const double S:{-1.,1.})
        {
            const double Edge=S>0.?Y1:Y0;
            Trim(Id,F,V(-43,Edge-S*2.,Sill+(Door?0.:3.)),V(4,Edge+S*10.,Top-41.),Lime);
        }
        const double Lip=Door?0.:11.;
        Trim(Id,F,V(-44.-Lip*.4,Y0-Lip,Sill-9.),V(4.+Lip*.6,Y1+Lip,Sill+(Door?1.1:3.)),Lime);
    }
    void Ledge(int Id,const FBay& F,double Y0,double Y1,Tone Paint)
    {
        Wall(Id,F,V(-14,Y0,0),V(14,Y1,92),Paint);
        if(!Ornate)return;
        Trim(Id,F,V(-18,Y0,86),V(18,Y1,96),Lime);
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/86.));
        for(int K=0;K<Count;++K)
        {
            // Pierced bricks, in pairs.
            const double Y=FMath::Lerp(Y0,Y1,(K+.5)/Count);
            for(const double S:{-1.,1.})
            {
                Plate(Id,F,14.7,Y+S*13.-9.,Y+S*13.+9.,30,62,Dusk);
                Leaf(Id,F.At(V(-14.7,Y+S*13.+9.,30)),F.At(V(-14.7,Y+S*13.-9.,30)),
                    F.At(V(-14.7,Y+S*13.-9.,62)),F.At(V(-14.7,Y+S*13.+9.,62)),Dusk);
            }
        }
    }
    // A small window with a hat, let into a roof.
    void Lucarne(int Id,const FBay& F,double Z)
    {
        if(!Ornate)return;
        Trim(Id,F,V(-90,-23,Z),V(0,23,Z+52.),Amber);
        Plate(Id,F,.8,-13,13,Z+12.,Z+46.,Glow);
        Trim(Id,F,V(0,-1.5,Z+12.),V(2.5,1.5,Z+46.),Iron);
        for(const double S:{-1.,1.})
            Rolled(Id,F,V(-92,S*16.-21.,Z+61.),V(9,S*16.+21.,Z+66.),Copper,1.7,FQuat(V::ForwardVector,-S*.62));
    }

    // ---- Gatehouse dressing ---------------------------------------------

    // Two mouldings that meet round a corner of a drum each grow by this for every unit that they
    // stand out of their wall. In a corner that looks inwards they lose as much.
    static constexpr double Splice=.41421356237;

    // A moulding along a face, from Y0 to Y1 of its bay. Its outline is that of a turned piece, from
    // the foot to the head: Reach stands out of the wall and Rise is the height. The low end is cut
    // on a mitre that grows by Lead for each unit out of the wall, and the high end by Trail. Shut
    // closes the low end with 1, the high end with 2 and both with 3, back to the innermost point
    // of the outline. Every stretch between two hard edges is a shape of its own. The engraver
    // finds the flat ones and lays their stone, and the round ones keep their paint.
    void Moulding(int Id,const FBay& F,double Y0,double Y1,std::initializer_list<FRim> Outline,double Lead=0.,double Trail=0.,int Shut=0)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const FRim* Rims=Outline.begin();
        const int Count=int(Outline.size());
        const FQuat World=Kit.Turn(F.Turn);
        auto Spot=[&](double Far,double Tall,int End)
        {
            return Kit.At(F.At(V(Far,End?Y1+Trail*Far:Y0-Lead*Far,Tall)));
        };
        for(int Low=0;Low+1<Count;)
        {
            int High=Low;
            while(High+1<Count && !Broken(Rims,Count,High))++High;
            const int Base=Mesh.P.Num(),Span=High-Low+1;
            for(int End=0;End<2;++End)for(int J=Low;J<=High;++J)
            {
                const FVector2D Look=Facing(Rims,Count,J);
                Mesh.Vertex(Spot(Rims[J].Reach,Rims[J].Rise,End),World.RotateVector(V(Look.X,0.,Look.Y)),Rims[J].Coat);
            }
            for(int J=0;J+1<Span;++J)Patch(Mesh,Base+J,Base+J+1,Base+Span+J+1,Base+Span+J);
            Low=High+1;
        }
        double Seat=Rims[0].Reach;
        for(int J=1;J<Count;++J)Seat=FMath::Min(Seat,Rims[J].Reach);
        for(int End=0;End<2;++End)
        {
            if(!(Shut&(1<<End)))continue;
            const V Out=World.RotateVector(V(End?-Trail:-Lead,End?1.:-1.,0.).GetSafeNormal());
            const int Base=Mesh.P.Num();
            for(int J=0;J<Count;++J)
            {
                Mesh.Vertex(Spot(Rims[J].Reach,Rims[J].Rise,End),Out,Rims[J].Coat);
                Mesh.Vertex(Spot(Seat,Rims[J].Rise,End),Out,Rims[J].Coat);
                if(J)Patch(Mesh,Base+2*J-2,Base+2*J,Base+2*J+1,Base+2*J-1);
            }
        }
    }
    // A brick pier that turns a corner of a drum, from inside the plinth up into the string course.
    // Its faces are flat and take the courses of the wall behind them, and the arris between them
    // is rubbed round, so light bends over the corner. Nook is the corner of the walls on the
    // ground and Bearing looks out between them. Broad runs along either wall.
    void Lesene(int Id,V Nook,double Bearing,double Lo,double Hi,double Broad,double Proud,Tone Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        constexpr double Round=3.4;
        constexpr int Steps=4;
        const double Tilt=Eighth*.5,Core=(Proud-Round)/cos(Tilt);
        const V Out=Compass(Bearing),Along=Compass(Bearing+Quarter);
        auto Spot=[&](double X,double Y,double Z){return Kit.At(Nook+Out*X+Along*Y+Lift(Z));};
        auto Look=[&](double A){return Kit.Heading.RotateVector(Out*cos(A)+Along*sin(A));};
        auto Pane=[&](double X0,double Y0,double X1,double Y1,double A,const Tone& Coat)
        {
            const int Base=Mesh.P.Num();
            Mesh.Vertex(Spot(X0,Y0,Lo),Look(A),Coat);
            Mesh.Vertex(Spot(X1,Y1,Lo),Look(A),Coat);
            Mesh.Vertex(Spot(X1,Y1,Hi),Look(A),Coat);
            Mesh.Vertex(Spot(X0,Y0,Hi),Look(A),Coat);
            Patch(Mesh,Base,Base+1,Base+2,Base+3);
        };
        for(const double Hand:{-1.,1.})
        {
            // Where this half leaves its wall, where it turns to the front, and where the round begins.
            const double WallX=-sin(Tilt)*Broad,WallY=Hand*cos(Tilt)*Broad;
            const double TurnX=WallX+cos(Tilt)*Proud,TurnY=WallY+Hand*sin(Tilt)*Proud;
            Pane(WallX,WallY,TurnX,TurnY,Hand*(Quarter+Tilt),Toned(Paint,.84));
            Pane(TurnX,TurnY,Core+Round*cos(Tilt),Hand*Round*sin(Tilt),Hand*Tilt,Paint);
        }
        const int Base=Mesh.P.Num();
        for(int Row=0;Row<2;++Row)for(int K=0;K<=Steps;++K)
        {
            const double A=FMath::Lerp(-Tilt,Tilt,double(K)/Steps);
            Mesh.Vertex(Spot(Core+Round*cos(A),Round*sin(A),Row?Hi:Lo),Look(A),Toned(Paint,1.1));
        }
        for(int K=0;K<Steps;++K)Patch(Mesh,Base+K,Base+K+1,Base+Steps+2+K,Base+Steps+1+K);
    }
    // A course of bricks set on edge with a corner out, from Y0 to Y1 of a face. Each tooth shades
    // the next one, and from the road it is their undersides that show.
    void Dogtooth(int Id,const FBay& F,double Y0,double Y1,double Lo,double Hi,double Proud,Tone Paint)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int Count=FMath::Max(1,FMath::RoundToInt32((Y1-Y0)/(2.*Proud)));
        const double Pitch=(Y1-Y0)/Count;
        const FQuat World=Kit.Turn(F.Turn);
        const V Down=Kit.Heading.RotateVector(-V::UpVector);
        for(int K=0;K<Count;++K)
        {
            const double A=Y0+K*Pitch,B=A+Pitch,Mid=.5*(A+B);
            for(const double Hand:{-1.,1.})
            {
                const int Base=Mesh.P.Num();
                const V Out=World.RotateVector(V(Pitch*.5,Hand*Proud,0.).GetSafeNormal());
                const double Edge=Hand<0.?A:B;
                const Tone Coat=Toned(Paint,Hand<0.?.84:1.06);
                Mesh.Vertex(Kit.At(F.At(V(0.,Edge,Lo))),Out,Coat);
                Mesh.Vertex(Kit.At(F.At(V(Proud,Mid,Lo))),Out,Coat);
                Mesh.Vertex(Kit.At(F.At(V(Proud,Mid,Hi))),Out,Coat);
                Mesh.Vertex(Kit.At(F.At(V(0.,Edge,Hi))),Out,Coat);
                Patch(Mesh,Base,Base+1,Base+2,Base+3);
            }
            const int Under=Mesh.P.Num();
            for(const V& Spot:{V(0.,A,Lo),V(Proud,Mid,Lo),V(0.,B,Lo)})Mesh.Vertex(Kit.At(F.At(Spot)),Down,Toned(Paint,.6));
            Facet(Mesh,Under,Under+1,Under+2);
        }
    }

    // The string course under the upper floor of the gatehouse: a round bed, a square nose and a
    // weathered back. Lead and Trail are those of a Moulding, and both of its ends are closed.
    void Stringcourse(int Id,const FBay& F,double Y0,double Y1,double Lead,double Trail)
    {
        Moulding(Id,F,Y0,Y1,{{0.,316.6,Toned(Lime,.7)},{4.4,318.6,Toned(Lime,.76)},{6.6,323.,Toned(Lime,.76)},{6.6,323.,Toned(Lime,.76)},
            {10.6,323.,Lime},{10.6,323.,Lime},{10.6,331.2,Lime},{10.6,331.2,Lime},{9.,334.2,Toned(Lime,1.04)},{5.,335.8,Lime},
            {0.,336.6,Toned(Lime,.9)}},Lead,Trail,3);
    }
    // The corbel table on one face of a drum, under its eave. Seven stone corbels carry six small
    // arches of brick, and the outer two are shared with the faces next door. The fields of the
    // arches are lime washed. Lo is the foot of the corbels. The brickwork over the arches stands
    // Proud of the wall and runs up to Hi. Half the face is Full.
    void Corbelled(int Id,const FBay& F,double Full,double Lo,double Hi,double Proud)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        constexpr int Bays=6,Steps=8;
        const double Pitch=2.*Full/Bays,Stub=.18*Pitch,R=.5*Pitch-Stub,Foot=Lo+17.,Brow=Foot+R+5.,Rear=.8;
        const double Reach=Full+Proud*Splice;
        const FQuat World=Kit.Turn(F.Turn);
        const V Fore=World.GetAxisX();
        auto Put=[&](double X,double Y,double Z,const V& Out,const Tone& Coat){Mesh.Vertex(Kit.At(F.At(V(X,Y,Z))),Out,Coat);};
        auto Pane=[&](double X,double Y0,double Y1,double Z0,double Z1,const Tone& Low,const Tone& High)
        {
            const int Base=Mesh.P.Num();
            Put(X,Y0,Z0,Fore,Low);
            Put(X,Y1,Z0,Fore,Low);
            Put(X,Y1,Z1,Fore,High);
            Put(X,Y0,Z1,Fore,High);
            Patch(Mesh,Base,Base+1,Base+2,Base+3);
        };
        // The band over the arches comes first. Its long level edges are what the engraver starts
        // the courses of the whole table from.
        Pane(Proud,-Reach,Reach,Brow,Hi,Rust,Rust);
        for(int K=0;K<Bays;++K)
        {
            const double Mid=(K+.5)*Pitch-Full;
            Pane(Proud,K?Mid-.5*Pitch:-Reach,Mid-R,Foot,Brow,Rust,Rust);
            Pane(Proud,Mid+R,K+1<Bays?Mid+.5*Pitch:Reach,Foot,Brow,Rust,Rust);
            // The brickwork round the arch, its soffit, and the field at the back of it.
            const int Face=Mesh.P.Num();
            for(int J=0;J<=Steps;++J)
            {
                const double A=J*Pi/Steps;
                Put(Proud,Mid+R*cos(A),Foot+R*sin(A),Fore,Rust);
                Put(Proud,Mid+R*cos(A),Brow,Fore,Rust);
                if(J)Patch(Mesh,Face+2*J-2,Face+2*J,Face+2*J+1,Face+2*J-1);
            }
            const int Under=Mesh.P.Num();
            for(int Row=0;Row<2;++Row)for(int J=0;J<=Steps;++J)
            {
                const double A=J*Pi/Steps;
                Put(Row?Rear:Proud,Mid+R*cos(A),Foot+R*sin(A),World.RotateVector(V(0.,-cos(A),-sin(A))),Toned(Rust,Row?.62:.82));
            }
            for(int J=0;J<Steps;++J)Patch(Mesh,Under+J,Under+J+1,Under+Steps+2+J,Under+Steps+1+J);
            const int Heart=Mesh.P.Num();
            Put(Rear,Mid,Foot,Fore,Lime);
            for(int J=0;J<=Steps;++J)Put(Rear,Mid+R*cos(J*Pi/Steps),Foot+R*sin(J*Pi/Steps),Fore,Toned(Lime,.88));
            for(int J=0;J<Steps;++J)Facet(Mesh,Heart,Heart+1+J,Heart+2+J);
            Pane(Rear,Mid-R,Mid+R,Lo-2.,Foot,Toned(Lime,.8),Lime);
        }
        // The corbels swell out of the wall in a double curve, under a square head.
        for(int K=0;K<=Bays;++K)
        {
            const double Mid=K*Pitch-Full;
            const bool First=K==0,Last=K==Bays;
            Moulding(Id,F,First?Mid:Mid-Stub,Last?Mid:Mid+Stub,
                {{0.,Lo,Toned(Honey,.7)},{3.4,Lo+2.2,Toned(Honey,.82)},{6.2,Lo+6.5,Toned(Honey,.94)},{7.8,Lo+11.,Honey},{Proud+1.4,Lo+14.,Honey},
                 {Proud+1.4,Lo+14.,Honey},{Proud+1.4,Lo+17.4,Honey},{Proud+1.4,Lo+17.4,Honey},{Proud-.6,Lo+17.4,Honey}},
                First?Splice:0.,Last?Splice:0.,(First?0:1)|(Last?0:2));
        }
    }
    // A place on the outline of a Helm, counted in rows from the eave: how far a face is from the
    // axis there, and how high. It is the curve that the sheets of the helm are bent to.
    template<int Count>
    static FVector2D Swept(const double (&Rows)[Count][2],double Place)
    {
        const int J=FMath::Clamp(int(Place),0,Count-2);
        const double U=Place-J;
        auto Taper=[&Rows](int K)
        {
            const int P=FMath::Max(K-1,0),Q=FMath::Min(K+1,Count-1);
            return (Rows[Q][0]-Rows[P][0])/(Rows[Q][1]-Rows[P][1]);
        };
        const double Rise=Rows[J+1][1]-Rows[J][1],Gain=Rows[J+1][0]-Rows[J][0];
        const double M=Taper(J)*Rise,N=Taper(J+1)*Rise;
        return FVector2D(Rows[J][0]+U*(M+U*(3.*Gain-2.*M-N+U*(M+N-2.*Gain))),Rows[J][1]+U*Rise);
    }
    // Standing seams on the eight sides of a Helm, two to a side, from the eave up to row Top, where
    // a collar takes their ends. They turn where the sheets do, so they lie on them all the way.
    template<int Count>
    void Welts(int Id,V C,const double (&Rows)[Count][2],int Top)
    {
        if(!Ornate)return;
        const double Corner=1./cos(Eighth*.5);
        for(int K=0;K<8;++K)for(const double Lane:{1./3.,2./3.})
        {
            const V Spoke=FMath::Lerp(Compass((K-.5)*Eighth),Compass((K+.5)*Eighth),Lane)*Corner;
            const V Out=Compass(K*Eighth),Aside=Compass(K*Eighth+Quarter);
            Sheet(Id,Top*3,2,[&](double U,double W)
            {
                // Where the seam is on the sheet, and the way the sheet runs up there.
                const double Place=U*Top;
                const FVector2D Here=Swept(Rows,Place);
                const FVector2D Climb=(Swept(Rows,FMath::Min(Place+.02,double(Top)))-Swept(Rows,FMath::Max(Place-.02,0.))).GetSafeNormal();
                return C+Spoke*Here.X+Lift(Here.Y)+Aside*(9.*(W-.5))+(Out*Climb.Y-Lift(Climb.X))*(4.6*(1.-FMath::Abs(2.*W-1.)));
            },[](double,double W){return Toned(Patina,.72+.4*(1.-FMath::Abs(2.*W-1.)));},Out);
        }
    }
    // A copper spout that throws the rain clear of a wall, drawn like the spout of a kettle, which
    // is what this town knows how to make. Heel is where it leaves the eave. Aim is the way it points.
    void Gargoyle(int Id,V Heel,double Aim,double Long)
    {
        if(!Ornate)return;
        const V D=Compass(Aim);
        V Line[9];
        for(int K=0;K<9;++K)
            Line[K]=Bend(Heel-D*(.2*Long),Heel+D*(.3*Long)+Lift(.07*Long),Heel+D*(.7*Long)+Lift(.02*Long),Heel+D*Long-Lift(.26*Long),K/8.);
        Tube(Id,Line,[Long](double S){const double Flare=S*S*S;return Long*(.13-.07*S+.06*Flare*Flare);},10,Toned(Copper,.8),Toned(Copper,1.1),-.9);
        // A rolled collar where it comes out of the eave.
        Spun(Id,Heel+D*(.04*Long),{{.15*Long,-.03*Long,Toned(Copper,.6)},{.18*Long,0.,Copper},{.16*Long,.04*Long,Toned(Copper,1.12)},
            {.12*Long,.06*Long,Toned(Copper,.8)}},12,FQuat::FindBetweenNormals(V::UpVector,D));
    }
    // A chain of forged links from one point to another. Every other link is seen on edge.
    void Chain(int Id,V From,V To,double R)
    {
        if(!Ornate)return;
        const V Fall=To-From;
        const int Count=FMath::Max(1,FMath::RoundToInt32(Fall.Size()/(1.5*R)));
        const FQuat Lie=FRotationMatrix::MakeFromX(Fall).ToQuat();
        for(int K=0;K<Count;++K)
            Kit.Art(Id).Hoop(Kit.At(From+Fall*((K+.5)/Count)),R,.24*R,Iron,6,3,Kit.Turn(Lie*FQuat(V::ForwardVector,K%2?Quarter:0.)));
    }

    // ---- Gatehouse ------------------------------------------------------

    // Panels that a neighbour leans on later.
    int DrumFront[2]={INDEX_NONE,INDEX_NONE},DrumBack[2]={INDEX_NONE,INDEX_NONE};

    void Drum(int K)
    {
        const double S=Way(K);
        const V C(1560,S*405.,0);
        const bool Yard=K==1;
        // Both drums count their faces alike. 0 looks down the road, 2 at the wing, 4 at
        // the plaza, and -2 has the door in the passage. One of them has a door at 4 too.
        auto Face=[&](int J){return FBay(C+Compass(S*J*Eighth)*250.,S*J*Eighth);};
        constexpr double Full=103.5,Short=79.;
        const int Front=Panel(Part::Masonry),Side=Panel(Part::Masonry),Back=Panel(Part::Masonry);
        DrumFront[K]=Front;
        DrumBack[K]=Back;
        // Mouldings run round the drum from face to face. One that reaches the corner of its face
        // is mitred to the next, and anywhere else it is sawn off square. Both ends are closed, in
        // case the wall next door goes first.
        auto Belt=[&](int Id,int J,double From,double To,std::initializer_list<FRim> Outline)
        {
            const double Y0=FMath::Min(S*From,S*To),Y1=FMath::Max(S*From,S*To);
            Moulding(Id,Face(J),Y0,Y1,Outline,FMath::Abs(Y0)==Full?Splice:0.,FMath::Abs(Y1)==Full?Splice:0.,3);
        };
        // A battered plinth of stone with a weathered top, and a roll of clinker to shed the rain.
        auto Plinth=[&](int Id,int J,double From,double To)
        {
            Belt(Id,J,From,To,{{13.5,Root,Toned(Footing,.8)},{11.5,36.,Footing},{11.5,36.,Footing},{10.4,40.5,Toned(Footing,1.2)},
                {7.6,43.6,Toned(Footing,1.1)},{6.2,44.6,Toned(Footing,.8)},{6.2,44.6,Toned(Clinker,.8)},{7.5,46.2,Clinker},
                {7.5,49.4,Toned(Clinker,1.15)},{5.8,51.4,Clinker},{2.6,52.3,Toned(Clinker,.9)},{0.,52.4,Toned(Clinker,.8)}});
        };
        // The string course goes all the way round, over the doors as well, on a course of dogtooth.
        auto Girdle=[&](int Id,int J)
        {
            Stringcourse(Id,Face(J),-Full,Full,Splice,Splice);
            Dogtooth(Id,Face(J),-Full,Full,304.,316.8,4.6,Rust);
        };
        auto Stand=[&](int Id,int J,double From,double To)
        {
            const FBay F=Face(J);
            Wall(Id,F,V(-34,S*From,Root),V(0,S*To,Below),Brick);
            // The leaf of the gate stands in front of most of the splay, and one drum has the
            // weigh hall built against its side, where nothing would ever be seen.
            if(!(Yard && J==2))
            {
                Plinth(Id,J,J==-1?73.:From,To);
                Girdle(Id,J);
            }
            Bricks(Id,F,-Short,Short,60,310,8,4100+K*90+J*7);
        };
        Stand(Front,-1,-Short,Full);
        Stand(Front,0,-Full,Full);
        Stand(Front,1,-Full,Full);
        Stand(Side,2,-Full,Full);
        Stand(Side,3,-Full,Yard?Short:Full);
        Stand(Back,-3,Yard?-Short:-Full,Short);
        if(!Yard)Stand(Back,4,-Full,Full);
        // The swing of a door's arch, and of the stone hood that follows its back.
        const double Sweep=(Full*Full+36.*36.)/72.,Span=asin(Full/(Sweep+33.));
        for(const int J:{-2,4})
        {
            if(J==4 && !Yard)continue;
            const FBay F=Face(J);
            Wall(Back,F,V(-34,-Full,Lintel),V(0,Full,Below),Brick);
            Girdle(Back,J);
            Arch(Back,F,0,Full,220,Lintel,34,Brick,7);
            Hood(Back,F,V(0,0,Lintel-Sweep),Sweep+33.,4.2,5.6,Honey,20,Quarter-Span,Quarter+Span);
        }
        // A brick pier turns every outer corner where two whole walls meet.
        auto Quoin=[&](int Id,int J)
        {
            const double Bearing=S*(J+.5)*Eighth;
            Lesene(Id,C+Compass(Bearing)*(250./cos(Eighth*.5)),Bearing,47.,323.2,26.,7.,Rust);
        };
        for(const int J:{-1,0,1})Quoin(Front,J);
        Quoin(Side,2);
        if(!Yard){Quoin(Side,3);Quoin(Back,4);}
        // Blind arches in lime wash on the walls that look at the plaza.
        Niche(Side,Face(3),Yard?-S*12.:0.,32,112,262,Lime,24);
        if(!Yard)Niche(Back,Face(4),0,36,112,268,Lime,28);
        // Neighbours of a door stop short of it. Their corners close again above the arch.
        auto Impost=[&](int Id,int J,double Hand)
        {
            Trim(Id,Face(J),V(-34,S*Hand*Short,220),V(0,S*Hand*Full,Below),Brick);
            Trim(Id,Face(J),V(-36,S*Hand*(Short-5.),211),V(5,S*Hand*(Short+13.),221),Lime);
        };
        Impost(Front,-1,-1.);
        Impost(Back,-3,1.);
        if(Yard){Impost(Side,3,1.);Impost(Back,-3,-1.);}

        // Flush with the floors on two sides, and just inside the walls on the others.
        const int Deck=Panel(Part::Floor,{Front,Side,Back});
        for(int J=0;J<4;++J)
            Kit.Solid(Deck,C+Lift(One-12.),V(J==2?250.:248.-.1*J,103.5,12),Plank,FQuat(V::UpVector,J*Eighth));
        // Long enough for the rolled ends to meet in a mitre.
        for(const int J:{-3,-1,0,1,3,4})Band(Deck,Face(J),-107.6,107.6,One);
        Boards(Deck,1375,1745,C.Y-98.,C.Y+98.,360.7,49,Pine);
        Lantern(Deck,C+Lift(Below),13);
        // Two oak beams carry the floor, one on either side of the lantern.
        for(const double T:{-1.,1.})Fit(Deck,V(C.X-217.,C.Y+T*62.-8.,318),V(C.X+217.,C.Y+T*62.+8.,Below+.5),Oak);

        // The upper room is open to the wing and to the chamber over the road.
        const int Brow=Panel(Part::Masonry,{Deck,Front}),Nape=Panel(Part::Masonry,{Deck,Back});
        for(const int J:{-3,-1,1,3})
        {
            const int Id=FMath::Abs(J)==1?Brow:Nape;
            const FBay F=Face(J);
            Wall(Id,F,V(-34,-Short,Below),V(0,Short,640),Amber);
            for(const double T:{-1.,1.})Jamb(Id,F,T*Short,-T,372,626);
            if(Id==Nape)Niche(Id,F,0,30,420,590,Rust,24);
            else Banner(Id,F,0,618,42,322,K?Teal:Crimson);
            // A moulded head ties the two rows of stones together under the eave.
            Moulding(Id,F,-Short,Short,{{0.,611.,Toned(Lime,.72)},{3.,613.,Toned(Lime,.8)},{5.2,617.5,Toned(Lime,.86)},{5.2,617.5,Toned(Lime,.86)},
                {7.4,617.5,Lime},{7.4,617.5,Lime},{7.4,625.5,Lime},{7.4,625.5,Lime},{6.,628.6,Toned(Lime,1.04)},{0.,631.,Lime}},0.,0.,3);
        }
        for(const int J:{0,4})
        {
            const int Id=J?Nape:Brow;
            Wall(Id,Face(J),V(-34,-Full,Below),V(0,Full,455),Amber);
            Trim(Id,Face(J),V(-39,-Full-2.,448),V(7,Full+2.,459),Lime);
            for(const double Y:{-52.,0.,52.})Plate(Id,Face(J),1.,Y-17.,Y+17.,378,430,Rust);
            // Four stone consoles carry the sill.
            for(const double Y:{-78.,-26.,26.,78.})
                Moulding(Id,Face(J),Y-6.,Y+6.,{{0.,426.,Toned(Honey,.72)},{3.2,429.,Toned(Honey,.86)},{4.8,435.,Honey},{5.4,442.,Honey},
                    {7.,447.8,Honey}},0.,0.,3);
        }
        const int Cap=Panel(Part::Roof,{Brow,Nape});
        for(int J=0;J<4;++J)
            Kit.Solid(Cap,C+Lift(680),V(250.-.1*J,103.5,40),Rust,FQuat(V::UpVector,J*Eighth));
        Octagon(Cap,C,631,646,253,262,Lime);
        // The weigh hall hides one side of its drum up to the eave.
        for(int J=0;J<8;++J)if(!(Yard && J==2))Corbelled(Cap,Face(J),Full,648.,697.6,9.);
        static constexpr double Rows[][2]={{274,706},{224,792},{160,940},{94,1150},{12,1400}};
        Helm(Cap,C,Rows);
        // Standing seams as far as a copper collar, and plain sheet from there up to the finial.
        Welts(Cap,C,Rows,3);
        Eightfold(Cap,C,{{97.4,1140.,Toned(Copper,.55)},{100.6,1143.5,Copper},{101.6,1150.,Toned(Copper,1.12)},{99.6,1156.5,Copper},
            {91.,1160.,Toned(Copper,.7)}});
        Finial(Cap,C+Lift(1396),84,S*.45);
        for(const int J:{-1,1,3})
        {
            const FBay F(C+Compass(S*J*Eighth)*226.,S*J*Eighth);
            Lucarne(Cap,F,806);
            // A roll along its ridge, and a gilt ball on the end of that.
            Pole(Cap,F.At(V(-88,0,877.5)),F.At(V(9.5,0,877.5)),2.8,Copper,8);
            Ball(Cap,F.At(V(10,0,881.5)),V(4.6),Gilt,8);
        }
        // The rain leaves by a spout at every corner but the two over the roof of the chamber, and
        // the two that the weigh hall has swallowed.
        for(int J=-1;J<5;++J)
        {
            if(Yard && (J==1 || J==2))continue;
            const double Bearing=S*(J+.5)*Eighth;
            Gargoyle(Cap,C+Compass(Bearing)*(274./cos(Eighth*.5))+Lift(702.5),Bearing,44.);
        }
        Lantern(Cap,C+Lift(640),13);

        // One leaf of the gate, folded back against the splay.
        const int Gate=Panel(Part::Timber,{Front});
        const FBay G=Face(-1);
        Wall(Gate,G,V(2,-70,4),V(12,70,250),Oak);
        // Five planks, paler and darker in turn, with a dark joint between every two of them. Each
        // is a sheet by itself, which is how the engraver runs its grain up and not across.
        for(const double Y:{-42.,-14.,14.,42.})Plate(Gate,G,12.5,Y-1.5,Y+1.5,8,246,Dusk);
        for(int J=0;J<5;++J)Plate(Gate,G,12.9,J?J*28.-68.5:-70.,J<4?J*28.-43.5:70.,4,250,Toned(Oak,J%2?.92:1.06));
        // The leaf is hung on the side next to the arch, and was swung out against the splay.
        const double Hang=-S;
        for(const double Z:{34.,120.,206.})
        {
            // A strap from the hinge to a beaten point, with a nail in each plank that it crosses,
            // and the knuckle that it turns on.
            Rolled(Gate,G,V(12.6,Hang*70.,Z),V(16.,-Hang*26.,Z+13.),Iron,1.1);
            Boss(Gate,G,V(13.1,-Hang*37.,Z+6.5),11.,3.,Iron);
            for(int J=0;J<4;++J)
                Spun(Gate,G.At(V(15.8,Hang*(58.-26.*J),Z+6.5)),{{2.9,0.,Toned(Iron,.7)},{2.2,1.3,Toned(Iron,1.15)},{0.,2.,Toned(Iron,1.4)}},7,G.Turn*Outward());
            Spun(Gate,G.At(V(8.,Hang*73.6,Z-4.)),{{0.,0.,Toned(Iron,.6)},{4.,.8,Toned(Iron,.8)},{4.,20.2,Iron},{0.,21.,Toned(Iron,1.3)}},8);
        }
        // An iron shoe along the foot, where the wet gets in.
        Rolled(Gate,G,V(12.6,-70,4),V(15.2,70,13),Iron,1.);
        // A ring to pull it by, on a boss near the free edge.
        Spun(Gate,G.At(V(12.9,-Hang*52.,176)),{{6.4,-.5,Toned(Copper,.7)},{6.,1.6,Copper},{3.6,3.6,Toned(Copper,1.1)},{0.,4.4,Copper}},12,G.Turn*Outward());
        Ring(Gate,G,V(16.4,-Hang*52.,166),10,1.9,Copper,20,6);

        // Shields over the arrow loops, and the loops themselves.
        for(const int J:{0,1})
        {
            const FBay F=Face(J),In(C+Compass(S*J*Eighth)*216.,S*J*Eighth+Pi);
            Niche(Front,F,0,36,116,268,Honey,28);
            Plate(Front,F,2.4,-3.5,3.5,142,232,Dusk);
            Plate(Front,F,2.6,-15,15,184,191,Dusk);
            Blazon(Front,In,176,40.5,4.4,7,6.4,28,J?Crimson:Teal);
        }
        // A high shelf in either guard room, out of the way of heads. One has the tea of the watch
        // on it, and the other the syrup that was taken in toll.
        const FBay Nook(C+Compass(S*3*Eighth)*216.,S*3*Eighth+Pi);
        Trim(Side,Nook,V(-1,-40,204),V(17,40,208),Plank);
        for(const double Y:{-30.,30.})Trim(Side,Nook,V(-1,Y-1.5,190),V(13,Y+1.5,204),Iron);
        if(Yard)
        {
            Kettle(Side,Nook.At(V(9,-22,208)),8.5,1.,Copper);
            for(const double Y:{2.,17.,30.})Cup(Side,Nook.At(V(9,Y,208)),4.6,8.,Linen);
        }
        else for(int J=0;J<4;++J)Jar(Side,Nook.At(V(9,J*19.-28.,208)),7.,16.+3.*(J%2),J==2?Saffron:Syrup);

        // What hangs on the splay towards the plaza.
        const FBay Lee=Face(-3);
        if(Yard)
        {
            // Fire buckets of beaten copper on an iron rail, high enough to walk under.
            Rolled(Back,Lee,V(.5,-52,247),V(5.,52,253),Iron,1.5);
            for(const double Y:{-34.,0.,34.})
            {
                Pole(Back,Lee.At(V(2,Y,250)),Lee.At(V(17,Y,246)),1.3,Iron,6);
                Ring(Back,Lee,V(15,Y,233),10.6,.9,Iron,10,4,0.,Pi);
                Spun(Back,Lee.At(V(15,Y,208)),{{7.2,0.,Toned(Copper,.6)},{8.,1.,Toned(Copper,.8)},{10.6,24.,Copper},{11.4,25.2,Toned(Copper,1.12)},
                    {10.6,26.,Copper},{9.8,24.6,Toned(Copper,.5)},{0.,3.,Toned(Copper,.3)}},12);
            }
        }
        else
        {
            // The tariff of the gate on an oak board in a copper frame, under the leaf of the house.
            // Paper and ink are as rough as cloth, so the engraver leaves them alone.
            Trim(Back,Lee,V(1.5,-30,118),V(4.5,30,196),Oak);
            for(const double Z:{118.,196.})Rolled(Back,Lee,V(1.,-34,Z-3.),V(6.,34,Z+3.),Copper,1.4);
            for(const double T:{-1.,1.})Rolled(Back,Lee,V(1.,T*31.-3.,121),V(6.,T*31.+3.,193),Copper,1.4);
            MapleLeaf(Back,Lee,V(5.,0,180),9.,Gilt,Honey);
            Tone Paper=Linen,Ink=Dusk;
            Paper.Rough=.95f;
            Ink.Rough=.95f;
            for(int J=0;J<2;++J)
            {
                const double Y=J?4.:-25.,Line=J?152.:158.;
                Plate(Back,Lee,5.,Y,Y+21.,J?126.:130.,J?160.:166.,Toned(Paper,J?.9:1.));
                for(int Row=0;Row<4;++Row)Plate(Back,Lee,5.3,Y+3.,Y+(Row==3?12.:18.),Line-Row*6.,Line+1.5-Row*6.,Ink);
            }
            // The seal of the reeve.
            Plate(Back,Lee,5.3,14.,19.,129.,134.,Crimson);
        }
        if(!Yard)return;
        // The watch plays draughts here.
        const int Desk=Panel(Part::Prop);
        Mass(Desk,V(1502,500,-20),V(1618,572,74),Oak);
        Fit(Desk,V(1494,492,74),V(1626,580,80),Plank);
        Tiles(Desk,1538,1582,514,558,80.6,7.3,Dusk);
        Kettle(Desk,V(1600,536,80),9,2.2,Copper);
        // A game that nobody has finished, with the men on the dark squares.
        for(int J=0;J<6;++J)
        {
            const bool Pale=J<3;
            const V Square(1538.+7.33*(2*(J%3)+(Pale?.5:1.5)),514.+7.33*(Pale?1.5:4.5),80.6);
            Spun(Desk,Square,{{2.7,0.,Toned(Pale?Linen:Rust,.7)},{2.6,1.7,Pale?Linen:Rust},{0.,2.,Toned(Pale?Linen:Rust,1.1)}},8);
        }
    }
    void Chamber()
    {
        const int Deck=Panel(Part::Floor,{DrumBack[0],DrumBack[1],DrumFront[0],DrumFront[1]});
        Mass(Deck,V(1422,-195,Below),V(1698,195,One),Plank);
        Boards(Deck,1466,1654,-147,147,360.7,49,Pine);
        Lantern(Deck,V(1560,0,Below),16);
        // Oak beams carry the floor over the road. Between them the watch has two holes to drop
        // things through, each in an iron frame. They are as rough as soot, so they stay dark.
        for(const double X:{1480.,1522.,1598.})Fit(Deck,V(X-7.,-156,318),V(X+7.,156,Below+.5),Oak);
        Tone Soot=Toned(Dusk,.6);
        Soot.Rough=.95f;
        for(const double S:{-1.,1.})
        {
            const double Y=S*72.,Z=Below-.7;
            Leaf(Deck,V(1546,Y+14.,Z),V(1574,Y+14.,Z),V(1574,Y-14.,Z),V(1546,Y-14.,Z),Soot);
            for(const double T:{-1.,1.})
            {
                Fit(Deck,V(1543,Y+T*15.5-2.,Below-3.),V(1577,Y+T*15.5+2.,Below),Iron);
                Fit(Deck,V(1560.+T*15.5-2.,Y-13.5,Below-3.),V(1560.+T*15.5+2.,Y+13.5,Below),Iron);
            }
        }
        int Ends[2]={};
        for(int K=0;K<2;++K)
        {
            const FBay F(V(K?1700.:1420.,0,0),K?0.:Pi);
            Wall(Deck,F,V(-40,-190,304),V(0,190,Below),Brick);
            Arch(Deck,F,0,191,250,304,40,Brick,13);
            // The string course of the drums goes on over the arch, with a mitre in either corner
            // where the splays come in.
            Stringcourse(Deck,F,-191.4,191.4,-Splice,-Splice);
            const int Id=Ends[K]=Panel(Part::Masonry,{Deck});
            Wall(Id,F,V(-40,-180,Below),V(0,180,455),Amber);
            Band(Id,F,-190,190,One);
            for(const double S:{-1.,1.})
            {
                Wall(Id,F,V(-40,S*100.,455),V(0,S*180.,640),Amber);
                Jamb(Id,F,S*100.,S,462,636);
            }
            Trim(Id,F,V(-45,-108,448),V(9,108,459),Lime);
            for(const double Y:{-126.,-63.,0.,63.,126.})Plate(Id,F,1.,Y-22.,Y+22.,378,430,Rust);
            // Four stone consoles carry the sill, between the pierced panels.
            for(const double Y:{-94.5,-31.5,31.5,94.5})
                Moulding(Id,F,Y-6.,Y+6.,{{0.,424.,Toned(Honey,.72)},{3.6,427.5,Toned(Honey,.86)},{5.6,434.,Honey},{6.6,442.,Honey},
                    {9.,447.8,Honey}},0.,0.,3);
            static constexpr double Rows[][2]={{180,780},{120,882},{60,985}};
            Gable(Id,F,640,Rows,Amber);
            Trim(Id,F,V(-3,-122,634),V(7,122,650),Lime);
            // A key of stone in the lintel, over the copper one in the arch.
            Rolled(Id,F,V(-2,-9,631),V(10.5,9,654),Honey,2.2);
            // The sign of the house, large enough to read from the ring road.
            Blazon(Id,F,765,82,7,9.5,7,62,Teal);
            Finial(Id,F.At(V(-20,0,990)),72,K?0.:Pi);
            for(const double S:{-1.,1.})Anchor(Id,F,S*148.,700);
            // A gilt knob on a copper stalk stands on the end of each of the lower steps.
            for(int J=0;J<2;++J)for(const double S:{-1.,1.})
                Spun(Id,F.At(V(-20,S*(Rows[J][0]-10.),Rows[J][1]+8.)),{{5.,0.,Toned(Copper,.6)},{3.,3.,Copper},{2.6,7.,Copper},
                    {2.6,7.,Toned(Gilt,.7)},{6.4,10.,Toned(Gilt,.85)},{7.6,15.,Gilt},{6.4,20.,Toned(Gilt,1.06)},{2.2,22.6,Gilt},{0.,23.,Gilt}},10);
            if(K)
            {
                // The bell of the gate hangs in a blind arch under the finial, over the road. It is
                // open below, and dark inside.
                Tone Dark=Toned(Dusk,.7);
                Dark.Rough=.95f;
                Field(Id,F,1.6,0,20,898,938,Dark,Dark);
                Hood(Id,F,V(0,0,938),24.,5.,6.,Lime,16);
                for(const double S:{-1.,1.})Trim(Id,F,V(-1,S*19.,898),V(5.5,S*28.,938),Lime);
                Trim(Id,F,V(-1,-31,889),V(8.5,31,898),Lime);
                Trim(Id,F,V(-1,-2.5,943),V(17,2.5,947),Iron);
                Pole(Id,F.At(V(13.5,0,930)),F.At(V(13.5,0,944)),1.3,Iron,6);
                Spun(Id,F.At(V(13.5,0,0)),{{11.4,906.,Toned(Gilt,.6)},{12.6,905.2,Gilt},{12.9,907.,Toned(Gilt,1.08)},{11.4,910.,Gilt},
                    {9.4,914.5,Gilt},{8.,919.5,Gilt},{6.8,924.,Toned(Gilt,1.06)},{4.6,928.,Gilt},{2.,930.4,Toned(Gilt,.9)},{0.,931.,Gilt}},14);
                Spun(Id,F.At(V(13.5,0,0)),{{0.,926.,Dusk},{6.,922.,Dusk},{9.4,912.,Dusk},{11.4,906.,Toned(Gilt,.6)}},14);
                Ball(Id,F.At(V(13.5,0,905)),V(3.2),Iron,8);
            }
            else
            {
                // Towards the plaza it is a blind eye in lime wash.
                Spun(Id,F.At(V(1.6,0,930)),{{21.,0.,Toned(Lime,.8)},{0.,0.,Lime}},24,F.Turn*Outward());
                Hood(Id,F,V(0,0,930),24.5,5.,6.,Rust,24,0.,2.*Pi);
            }
        }
        const int Roof=Panel(Part::Roof,{Ends[0],Ends[1]});
        for(const double S:{-1.,1.})Slope(Roof,V(1560,S*182.,690),V(1560,0,905),V::ForwardVector,99,4);
        Pole(Roof,V(1461,0,908),V(1659,0,908),8,Copper,14);
        // Five copper buds stand along the ridge, for whoever comes down from the sky.
        for(int K=0;K<5;++K)
            Spun(Roof,V(1480.+K*40.,0,914.5),{{4.4,0.,Toned(Copper,.6)},{2.4,3.,Copper},{4.8,7.5,Toned(Copper,1.1)},{3.,11.5,Copper},
                {0.,16.,Copper}},8);
        Lantern(Roof,V(1560,0,884),18);
        // Teeth of the raised portcullis. All of it stays above the arch.
        const FQuat Roadward=FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector);
        for(int K=0;K<7;++K)
        {
            const double Y=(K-3)*48.;
            Pole(Deck,V(1640,Y,270),V(1640,Y,Below),4.5,Iron,12);
            Spun(Deck,V(1640,Y,0),{{0.,256.,Iron},{3.8,262.5,Iron},{6.6,269.,Toned(Iron,1.2)},{4.4,273.,Iron}},12);
            // It is riveted where a tooth crosses either bar.
            for(const double Z:{279.,300.})
                Spun(Deck,V(1644.,Y,Z),{{3.,0.,Toned(Iron,.7)},{2.3,1.4,Toned(Iron,1.15)},{0.,2.1,Toned(Iron,1.4)}},7,Roadward);
        }
        Fit(Deck,V(1636,-152,296),V(1644,152,304),Iron);
        Fit(Deck,V(1636.5,-150,276),V(1643.5,150,282),Iron);
        const FBay Road(V(1700,0,0),0);
        for(const double S:{-1.,1.})Sconce(Deck,Road,S*158.,322,14);
        // The windlass that lets it down hangs on the gable over the window on the road side,
        // above the opening, so nobody shoots or steps round it. Its chains come down in front of
        // the piers and go on through the floor.
        const FQuat Athwart=Road.Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector);
        Pole(Ends[1],Road.At(V(-52,-152,654)),Road.At(V(-52,152,654)),3.4,Iron,8);
        Pole(Ends[1],Road.At(V(-52,-136,654)),Road.At(V(-52,136,654)),8.,Oak,12);
        for(const double S:{-1.,1.})
        {
            Trim(Ends[1],Road,V(-58,S*146.-2.5,647),V(-39,S*146.+2.5,661),Iron);
            Spun(Ends[1],Road.At(V(-52,S*120.-11.,654)),{{8.2,0.,Toned(Iron,.7)},{10.4,2.,Iron},{11.,11.,Toned(Iron,1.15)},{10.4,20.,Iron},
                {8.2,22.,Toned(Iron,.7)}},12,Athwart);
            Chain(Ends[1],Road.At(V(-52,S*120.,643)),Road.At(V(-52,S*120.,361)),7.);
            Chain(Deck,V(1640,S*120.,304),V(1640,S*120.,Below),7.);
        }
        // Two bars through its end to heave it round by.
        Pole(Ends[1],Road.At(V(-74,156,654)),Road.At(V(-41,156,654)),1.8,Oak,6);
        Pole(Ends[1],Road.At(V(-52,156,632)),Road.At(V(-52,156,676)),1.8,Oak,6);
    }

    // ---- Exchange -------------------------------------------------------

    // Its roof, in slabs from the plaza to the street and from the outer wall inwards.
    int Patio[3][2]={};

    void Exchange()
    {
        static constexpr double SeamX[]={760,1130,1480,1800},SeamY[]={-1900,-1285,-655};
        static constexpr double Posts[][2]={{-1900,-1842},{-1622,-1544},{-1324,-1246},{-1026,-948},{-728,-655}};
        static constexpr double Bays[]={-1900,-1583,-1285,-987,-655};
        const FBay Street(V(1800,0,0),0),Front(V(1500,0,0),0),Plaza(V(760,0,0),Pi),End(V(0,-1900,0),-Quarter),Court(V(0,-655,0),Quarter);

        // An arcade along the road, and the shop fronts behind it on the same rhythm.
        int Arcade[2]={},Shops[4]={},Rear[3]={},Ends[2]={},Inner[2]={};
        for(int K=0;K<2;++K)
        {
            const int Id=Arcade[K]=Panel(Part::Masonry);
            Wall(Id,Street,V(-60,SeamY[K],Crown),V(0,SeamY[K+1],Below),Brick);
            Trim(Id,Street,V(-2,SeamY[K],318),V(9,SeamY[K+1],335),Lime);
        }
        for(int K=0;K<4;++K)
        {
            const int Id=Shops[K]=Panel(Part::Masonry);
            const double Middle=(Posts[K][1]+Posts[K+1][0])*.5;
            Wall(Id,Front,V(-40,Bays[K],Crown),V(0,Bays[K+1],Below),Amber);
            Arch(Id,Front,Middle,110,Spring,Crown,40,Amber);
            Arch(Arcade[K<2?0:1],Street,Middle,110,Spring,Crown,60,Brick);
        }
        for(int K=0;K<5;++K)
        {
            const double Y0=Posts[K][0],Y1=Posts[K][1];
            const int Outer=Arcade[K>2?1:0],Shop=Shops[K?K-1:0];
            Wall(Outer,Street,V(-60,Y0,Root),V(0,Y1,Crown),Brick);
            Trim(Outer,Street,V(-64,Y0-4.,Root),V(5,Y1+4.,34),Footing);
            Trim(Outer,Street,V(-64,Y0-4.,221),V(5,Y1+4.,233),Lime);
            for(const double Z:{74.,120.,166.})Trim(Outer,Street,V(-61.5,Y0-1.5,Z),V(1.5,Y1+1.5,Z+17.),Honey);
            Wall(Shop,Front,V(-40,Y0,Root),V(0,Y1,Crown),Amber);
            Trim(Shop,Front,V(-43,Y0-3.,Root),V(4,Y1+3.,40),Footing);
            Trim(Shop,Front,V(-43,Y0-3.,222),V(4,Y1+3.,233),Lime);
            if(K && K<4)Sconce(Shop,Front,(Y0+Y1)*.5,206,11);
        }
        // This one turns the corner to the gatehouse.
        Mass(Arcade[1],V(1664,-728,Root),V(1742,-655,Below),Brick);
        for(int K=1;K<3;++K)
        {
            const int Id=Shops[K];
            const double Y0=Posts[K][1],Y1=Posts[K+1][0];
            Wall(Id,Front,V(-40,Y0,Root),V(0,Y1,102),K==1?Crimson:Teal);
            Trim(Id,Front,V(-53,Y0-2.,99),V(20,Y1+2.,107),Oak);
            for(int J=0;J<3;++J)
            {
                const double Y=FMath::Lerp(Y0,Y1,(J+.5)/3.);
                Trim(Id,Front,V(-1,Y-29.,18),V(4,Y+29.,84),K==1?Rust:Deep);
                if(K==2)Kettle(Id,Front.At(V(-16,Y,107)),14.+J*2.,.5+J,J%2?Gilt:Copper);
                else for(const double T:{-13.,13.})Jar(Id,Front.At(V(-16.+T*.4,Y+T,107)),10,26.+J*4.,Syrup);
            }
        }
        Sign(Shops[2],Front,-966,264,Deep,false);
        Sign(Shops[0],Front,-1604,264,Crimson,true);

        // Brick on the other three sides, with two doors to the plaza.
        for(int& Id:Rear)Id=Panel(Part::Masonry);
        Pier(Rear[0],Plaza,1645,1900,Brick);
        Head(Rear[0],Plaza,1445,1645,Brick);
        Pier(Rear[1],Plaza,1020,1445,Brick);
        Head(Rear[1],Plaza,820,1020,Brick);
        Pier(Rear[2],Plaza,655,820,Brick);
        Jamb(Rear[0],Plaza,1645,1,52,Spring);
        Jamb(Rear[1],Plaza,1445,-1,52,Spring);
        Jamb(Rear[1],Plaza,1020,1,52,Spring);
        Jamb(Rear[2],Plaza,820,-1,52,Spring);
        Window(Rear[0],Plaza,1776,112,38,86,true);
        Window(Rear[2],Plaza,733,120,30,76);
        for(int K=0;K<2;++K)
        {
            Ends[K]=Panel(Part::Masonry);
            Pier(Ends[K],End,800+K*330,1130+K*330,Brick);
            Window(Ends[K],End,965+K*330,108,46,88,true);
            Inner[K]=Panel(Part::Masonry);
            Pier(Inner[K],Court,-1130-K*330,-800-K*330,Brick);
            Window(Inner[K],Court,K?-1246.:-965.,108,44,88,true);
        }
        Courses(Ends[0],End,752,800);
        Courses(Inner[0],Court,-800,-752);
        Awning(Rear[1],Plaza,812,1028,302,108,50,Teal);
        Awning(Rear[0],Plaza,1437,1653,302,108,50,Saffron);
        Awning(Arcade[1],Street,-954,-722,303,104,52,Crimson);

        // A framed screen between the two shops.
        const int Screen=Panel(Part::Timber);
        Mass(Screen,V(800,-1305,Root),V(1040,-1265,Below),Honey);
        Mass(Screen,V(1240,-1305,Root),V(1460,-1265,Below),Honey);
        Mass(Screen,V(1040,-1305,Lintel),V(1240,-1265,Below),Honey);
        for(const double X:{808.,922.,1033.,1247.,1353.,1452.})Fit(Screen,V(X-7.,-1308,0),V(X+7.,-1262,Below),Oak);
        for(const double Z:{2.,150.,322.})
        {
            Fit(Screen,V(800,-1307,Z),V(1040,-1263,Z+13.),Oak);
            Fit(Screen,V(1240,-1307,Z),V(1460,-1263,Z+13.),Oak);
        }
        Fit(Screen,V(1026,-1309,Lintel-2.),V(1254,-1261,Lintel+12.),Oak);

        auto Lay=[&](int I,int J,std::initializer_list<int> Under)
        {
            const int Id=Patio[I][J]=Panel(Part::Floor,Under);
            Mass(Id,V(SeamX[I],SeamY[J],Below),V(SeamX[I+1],SeamY[J+1],One),Clay);
            Tiles(Id,SeamX[I]+5.,SeamX[I+1]-5.,SeamY[J]+5.,SeamY[J+1]-5.,360.7,88,(I+J)%2?Amber:Honey);
        };
        Lay(0,0,{Rear[0],Rear[1],Ends[0],Screen});
        Lay(0,1,{Rear[1],Rear[2],Inner[0],Screen});
        Lay(1,0,{Shops[0],Shops[1],Ends[1],Screen});
        Lay(1,1,{Shops[2],Shops[3],Inner[1],Screen});
        Lay(2,0,{Arcade[0],Shops[0],Shops[1]});
        Lay(2,1,{Arcade[1],Shops[2],Shops[3]});
        for(int J=0;J<2;++J)
        {
            Band(Patio[2][J],Street,SeamY[J],SeamY[J+1],One);
            Band(Patio[0][J],Plaza,-SeamY[J+1],-SeamY[J],One);
            for(int K=0;K<2;++K)Lantern(Patio[2][J],V(1622,-1732+J*596+K*298,Below),12);
        }
        for(int I=0;I<3;++I)Band(Patio[I][0],End,SeamX[I],SeamX[I+1],One);
        for(int I=0;I<2;++I)
        {
            Band(Patio[I][1],Court,-SeamX[I+1],-SeamX[I],One);
            Lantern(Patio[I][0],V(I?1300.:950.,-1590,Below),16);
            Lantern(Patio[I][1],V(I?1320.:930.,-985,Below),16);
        }

        Goods();
        FireStair(Arcade[0]);

        // From the plaza a brick stair comes up between the two doors.
        const V Step(200,-1285,0);
        const int Grand=Kit.Stairs(Step,0,Run,One,Wide,Honey,Rust);
        Causeway(Grand,Step,0,Root,Brick);

        // Teeth toward the country, plain parapets toward the plaza.
        const FBay Fore(V(1786,0,One),0),Rim(V(0,-1886,One),-Quarter),Yon(V(774,0,One),Pi),Close(V(0,-669,One),Quarter);
        Battlement(Panel(Part::Masonry,{Patio[2][0]}),Fore,-1550,-1285,2,90,Brick);
        Battlement(Panel(Part::Masonry,{Patio[2][1]}),Fore,-1285,-655,4,96,Brick);
        for(int I=0;I<3;++I)Battlement(Panel(Part::Masonry,{Patio[I][0]}),Rim,SeamX[I],SeamX[I+1],2,102,Brick);
        Ledge(Panel(Part::Masonry,{Patio[0][0]}),Yon,1390,1700,Amber);
        Ledge(Panel(Part::Masonry,{Patio[0][1]}),Yon,655,1180,Amber);
        Ledge(Panel(Part::Masonry,{Patio[0][1]}),Close,-1130,-788,Amber);
        Ledge(Panel(Part::Masonry,{Patio[1][1]}),Close,-1456,-1130,Amber);
        Ledge(Panel(Part::Masonry,{Patio[2][1]}),Close,-1772,-1664,Amber);
        Restaurant();
    }
    // What the two shops sell. The floor under the kettle bar stays bare, since a chest
    // may come down there.
    void Goods()
    {
        Shelves(Panel(Part::Timber),FBay(V(0,-1265,0),Quarter),-1020,-826,196,71);
        Shelves(Panel(Part::Timber),FBay(V(0,-1305,0),-Quarter),1264,1444,196,72);
        const int Bench=Panel(Part::Prop);
        Mass(Bench,V(1194,-1012,-20),V(1374,-934,76),Oak);
        Fit(Bench,V(1186,-1020,76),V(1382,-926,83),Plank);
        for(const double X:{1224.,1284.,1344.})Fit(Bench,V(X-24.,-1014,18),V(X+24.,-932,62),Plank);
        Kettle(Bench,V(1226,-972,83),17,2.7,Copper);
        Kettle(Bench,V(1276,-985,83),12,.4,Penny);
        Spun(Bench,V(1332,-968,83),{{12.,0.,Toned(Copper,.66)},{17.6,4.,Toned(Copper,.9)},{20.6,11.,Copper},{22.2,14.,Toned(Copper,1.1)},
            {21.,14.8,Copper},{18.6,12.,Toned(Copper,.6)}},20);
        Ball(Bench,V(1332,-968,95),V(19,19,7),Saffron,16);
        const int Tun=Panel(Part::Prop);
        Kit.Block(Tun,V(852,-1354,42),V(40,40,62));
        Cask(Tun,V(852,-1354,0),44,104,false,-.7);
        // It stands on the head, which lies a little below the rim.
        Jar(Tun,V(852,-1354,101.2),15,20,Syrup);
    }
    // Sheet iron and copper, straight and broad, on the street side of the arcade.
    void FireStair(int Arcade)
    {
        const V Foot(1915,-990,0);
        const int Flight=Kit.Stairs(Foot,-Quarter,Run,One,Wide,Penny,Iron);
        Burnish(Flight);
        // The outer grip runs on into the rail of the landing.
        for(const double S:{-1.,1.})Banister(Flight,Foot,-Quarter,S*101.,Teal,0.,1.,S>0.?3.:0.);
        for(const double X:{1828.,2002.})Mass(Flight,V(X-11.,-1341,Root),V(X+11.,-1319,196),Iron);
        for(const double S:{-1.,1.})Pole(Flight,V(1915.-S*87.,-1330,24),V(1915.+S*87.,-1330,182),4,Iron);
        // A forged eye holds the two braces where they cross.
        Spun(Flight,V(1915,-1330,103),{{0.,-6.4,Iron},{7.,-5.6,Iron},{9.4,-2.4,Toned(Iron,1.2)},{9.4,2.4,Toned(Iron,1.2)},{7.,5.6,Iron},{0.,6.4,Iron}},12,
            FQuat::FindBetweenNormals(V::UpVector,V::RightVector));
        Fit(Flight,V(1822,-1338,176),V(2008,-1322,190),Iron);

        const int Trestle=Panel(Part::Timber);
        for(const double Y:{-1870.,-1580.})
        {
            Mass(Trestle,V(1978,Y-12.,Root),V(2002,Y+12.,Below),Iron);
            Fit(Trestle,V(1802,Y-9.,314),V(1980,Y+9.,Below),Iron);
            Fit(Trestle,V(1970,Y-20.,Root),V(2010,Y+20.,12),Clinker);
            Pole(Trestle,V(1990,Y,226),V(1896,Y,322),5,Iron);
        }
        Fit(Trestle,V(1980,-1896,312),V(2000,-1554,Below),Iron);
        Pole(Trestle,V(1990,-1866,232),V(1990,-1784,322),5,Iron);
        Pole(Trestle,V(1990,-1584,232),V(1990,-1666,322),5,Iron);

        const int Landing=Panel(Part::Floor,{Trestle,Arcade});
        Mass(Landing,V(1800,-1900,Below),V(2030,-1550,One),Penny);
        Boards(Landing,1808,2022,-1896,-1554,360.7,38,Copper);
        for(const double Y:{-1901.5,-1548.5})Rolled(Landing,V(1806,Y-3.,Below-3.),V(2033,Y+3.,One-2.),Copper);
        Rolled(Landing,V(2027,-1900,Below-3.),V(2034,-1550,One-2.),Copper);
        Lantern(Landing,V(1900,-1732,Below),14);
        const int Guard=Panel(Part::Timber,{Landing});
        Rail(Guard,FBay(V(2019,0,One),0),-1900,-1550,Teal);
        Rail(Guard,FBay(V(0,-1893,One),-Quarter),1800,2013,Teal);
    }
    // The restaurant on the roof. Two lanes stay open through it, one from stair to stair
    // along the plaza and one behind the teeth to the gatehouse.
    void Restaurant()
    {
        const int Bar=Panel(Part::Timber,{Patio[0][1]});
        Mass(Bar,V(962,-1040,One),V(1300,-972,462),Teal);
        Rolled(Bar,V(952,-1052,460),V(1310,-962,469),Copper,3.);
        Fit(Bar,V(958,-1044,One),V(1304,-968,372),Deep);
        const FBay Guests(V(0,-1040,One),-Quarter);
        for(int K=0;K<4;++K)
        {
            const double X=1004.+K*84.5;
            Plate(Bar,Guests,.8,X-32.,X+32.,24,88,Deep);
            Emblem(Bar,FBay(V(X,-1041.2,416),-Quarter),19);
        }
        for(const double X:{972.,1290.})
        {
            Pole(Bar,V(X,-1006,466),V(X,-1006,616),5,Copper,14);
            Pole(Bar,V(X,-669,452),V(X,-669,650),5,Copper,14);
            // One pair stands on the counter and the other on the coping of the parapet.
            for(const double Y:{-1006.,-669.})
                Spun(Bar,V(X,Y,Y<-1000.?468.5:455.5),{{9.4,0.,Toned(Copper,.7)},{9.,2.4,Copper},{6.4,4.6,Toned(Copper,1.1)},{4.9,9.,Copper}},14);
        }
        Awning(Bar,FBay(V(0,-640,0),-Quarter),930,1332,656,450,46,Crimson);
        Kettle(Bar,V(1010,-1004,469),13,-1.2,Gilt);
        Kettle(Bar,V(1222,-1000,469),16,-2.,Copper);
        for(int K=0;K<4;++K)Cup(Bar,V(1060+K*22,-1012+(K%2)*16,469),6,11,Linen);

        // The great kettle on its brick stove.
        const int Stove=Panel(Part::Masonry,{Patio[1][1]},150);
        Mass(Stove,V(1190,-826,One),V(1284,-732,424),Rust);
        Kit.Block(Stove,V(1237,-779,454),V(32,32,30));
        Fit(Stove,V(1183,-833,418),V(1291,-725,428),Clinker);
        Kettle(Stove,V(1237,-779,428),39,.45,Copper);
        const FBay Fire(V(1237,-826,One),-Quarter);
        Field(Stove,Fire,1,0,22,10,34,Glow,Ember);
        Hood(Stove,Fire,V(0,0,34),26,5,6.4,Honey,Bends(22));
        for(const double S:{-1.,1.})Trim(Stove,Fire,V(-1,S*21.4,6),V(6,S*30.6,34),Honey);

        Parasol(V(1055,-1370,One),Patio[0][0],Crimson,.2);
        Parasol(V(1330,-1226,One),Patio[1][1],Saffron,.5);
        Parasol(V(1040,-1640,One),Patio[0][0],Teal,.35);
        Parasol(V(1330,-1600,One),Patio[1][0],Crimson,.1);
        Parasol(V(1690,-1120,One),Patio[2][1],Teal,.3);
        Parasol(V(1690,-1400,One),Patio[2][0],Saffron,.6);
        Trough(Panel(Part::Masonry,{Patio[2][0]},120),V(1690,-1562,One),V(1768,-1506,414),Rust,11);
        Trough(Panel(Part::Masonry,{Patio[1][0]},120),V(1170,-1868,One),V(1440,-1824,410),Rust,12);
    }

    // ---- Weigh hall -----------------------------------------------------

    // Four slabs around the stairwell, the same on both storeys.
    void Storey(const int (&Id)[4],double Top,double In,Tone Paint)
    {
        const double Z=Top-Slab;
        Mass(Id[0],V(900.+In,655.+In,Z),V(1300,1285,Top),Paint);
        Mass(Id[0],V(1300,950,Z),V(1432,1285,Top),Paint);
        Mass(Id[1],V(900.+In,1285,Z),V(1300,1900.-In,Top),Paint);
        Mass(Id[1],V(1300,1285,Z),V(1432,1510,Top),Paint);
        Mass(Id[2],V(1300,655.+In,Z),V(1700.-In,950,Top),Paint);
        Mass(Id[3],V(1300,1510,Z),V(1700.-In,1900.-In,Top),Paint);
    }
    void WeighHall()
    {
        const FBay Street(V(1700,0,0),0),Plaza(V(900,0,0),Pi),End(V(0,1900,0),Quarter),Court(V(0,655,0),-Quarter);

        // Three arches to the plaza, a door to the road and one to the country.
        static constexpr double Posts[][2]={{655,715},{935,1055},{1275,1395},{1615,1900}};
        int Yard[4]={},Road[4]={},Far[2]={},Near[2]={};
        for(int K=0;K<4;++K)
        {
            Yard[K]=Panel(Part::Masonry);
            Pier(Yard[K],Plaza,-Posts[K][1],-Posts[K][0],Brick);
            if(K)Jamb(Yard[K],Plaza,-Posts[K][0],-1,52,Spring);
            if(K==3)break;
            Jamb(Yard[K],Plaza,-Posts[K][1],1,52,Spring);
            Head(Yard[K],Plaza,-Posts[K+1][0],-Posts[K][1],Brick);
        }
        Window(Yard[3],Plaza,-1762,112,44,86,true);
        for(int K=0;K<4;++K)Road[K]=Panel(Part::Masonry);
        Pier(Road[0],Street,655,700,Brick);
        Head(Road[0],Street,700,900,Brick);
        Pier(Road[1],Street,900,1230,Brick);
        Pier(Road[2],Street,1230,1560,Brick);
        Pier(Road[3],Street,1560,1900,Brick);
        Jamb(Road[0],Street,700,-1,52,Spring);
        Jamb(Road[1],Street,900,1,52,Spring);
        Window(Road[1],Street,1080,108,48,90,true);
        Window(Road[2],Street,1395,108,48,90,true);
        Window(Road[3],Street,1730,108,48,90,true);
        for(int K=0;K<2;++K){Far[K]=Panel(Part::Masonry);Near[K]=Panel(Part::Masonry);}
        Pier(Far[0],End,-1080,-940,Brick);
        Head(Far[0],End,-1280,-1080,Brick);
        Pier(Far[1],End,-1660,-1280,Brick);
        Jamb(Far[0],End,-1080,1,52,Spring);
        Jamb(Far[1],End,-1280,-1,52,Spring);
        Window(Far[1],End,-1480,108,48,90,true);
        Courses(Far[0],End,-940,-900);
        Courses(Far[1],End,-1700,-1660);
        Pier(Near[0],Court,940,1310,Brick);
        Pier(Near[1],Court,1310,1660,Brick);
        Courses(Near[0],Court,900,940);
        Window(Near[0],Court,1080,108,48,90,true);

        const int Loft[4]={Panel(Part::Floor,{Yard[0],Yard[1],Near[0]}),Panel(Part::Floor,{Yard[2],Yard[3],Far[0]}),
            Panel(Part::Floor,{Road[0],Near[1]}),Panel(Part::Floor,{Road[3],Far[1]})};
        OfficeFloor=Loft[0];
        Storey(Loft,One,2,Plank);
        Boards(Loft[0],944,1426,955,1280,360.7,46,Pine);
        Boards(Loft[0],944,1296,700,945,360.7,46,Pine);
        Boards(Loft[1],944,1296,1515,1856,360.7,46,Pine);
        Boards(Loft[1],944,1426,1290,1508,360.7,46,Pine);
        Boards(Loft[2],1304,1656,700,945,360.7,46,Pine);
        Boards(Loft[3],1304,1656,1515,1856,360.7,46,Pine);
        for(int K=0;K<8;++K)
        {
            const double Y=745.+K*148.;
            Fit(Loft[Y<1285.?0:1],V(938,Y-7.,317),V(1300,Y+7.,Below+.5),Oak);
        }
        Fit(Loft[0],V(1289,694,309),V(1311,1285,Below+.5),Oak);
        Fit(Loft[1],V(1289,1285,309),V(1311,1862,Below+.5),Oak);
        Lantern(Loft[0],V(1110,1110,Below),17);
        Lantern(Loft[1],V(1170,1500,Below),17);

        // The counting room looks out over the plaza and down the road.
        static constexpr double Solids[][2]={{655,735},{915,1075},{1255,1415},{1595,1696}};
        static constexpr double Joints[]={655,995,1335,1646,1900};
        int Inland[4]={},Outer[4]={},Back[2]={},Side[2]={};
        for(int K=0;K<4;++K)
        {
            const int Id=Inland[K]=Panel(Part::Masonry,{Yard[K],Loft[K<2?0:1]});
            Wall(Id,Plaza,V(-40,-Solids[K][1],Below),V(0,-Solids[K][0],616),Amber);
            Wall(Id,Plaza,V(-40,-Joints[K+1],616),V(0,-Joints[K],Above),Amber);
            Corbels(Id,Plaza,-Joints[K+1],-Joints[K],670,Honey);
            Bricks(Id,Plaza,-Solids[K][1]+12.,-Solids[K][0]-12.,366,600,7,6300+K);
            if(K==3)continue;
            const double A=-Solids[K+1][0],B=-Solids[K][1];
            Wall(Id,Plaza,V(-40,A,Below),V(0,B,455),Amber);
            Surround(Id,Plaza,A,B,455,616,Amber);
        }
        Wall(Inland[3],Plaza,V(-40,-1900,Below),V(0,-1860,616),Amber);
        Surround(Inland[3],Plaza,-1860,-1696,One,616,Amber,true);
        for(int K=0;K<4;++K)Band(Inland[K],Plaza,K==3?-1696.:-Joints[K+1],-Joints[K],One);
        HallHook=Inland[0];

        Outer[0]=Panel(Part::Masonry,{Road[0],Loft[2]});
        Outer[1]=Panel(Part::Masonry,{Road[1]});
        Outer[2]=Panel(Part::Masonry,{Road[2]});
        Outer[3]=Panel(Part::Masonry,{Road[3],Loft[3]});
        for(int K=0;K<2;++K)
        {
            // One firing window at either end, and a blank wall by the stair.
            const int Id=Outer[K*3];
            const double A=K?1510.:655.,B=K?1610.:710.,D=B+180.,E=K?1900.:950.;
            Wall(Id,Street,V(-40,A,Below),V(0,B,616),Amber);
            Wall(Id,Street,V(-40,B,Below),V(0,D,455),Amber);
            Wall(Id,Street,V(-40,D,Below),V(0,E,616),Amber);
            Wall(Id,Street,V(-40,A,616),V(0,E,Above),Amber);
            Surround(Id,Street,B,D,455,616,Amber);
            Corbels(Id,Street,A,E,670,Honey);
            Band(Id,Street,A,E,One);
            const int Mid=Outer[K+1];
            const double Y0=950.+K*280.,Y1=Y0+280.;
            Wall(Mid,Street,V(-40,Y0,Below),V(0,Y1,Two),Amber);
            Corbels(Mid,Street,Y0,Y1,670,Honey);
            Band(Mid,Street,Y0,Y1,One);
            Band(Mid,Street,Y0,Y1,Two);
            Bricks(Mid,Street,Y0,Y1,366,650,13,6340+K);
            Window(Mid,Street,Y0+140.,444,46,116,true);
        }
        Back[0]=Panel(Part::Masonry,{Far[0],Loft[1]});
        Wall(Back[0],End,V(-40,-1090,Below),V(0,-940,616),Amber);
        Wall(Back[0],End,V(-40,-1270,Below),V(0,-1090,455),Amber);
        Wall(Back[0],End,V(-40,-1270,616),V(0,-940,Above),Amber);
        Surround(Back[0],End,-1270,-1090,455,616,Amber);
        Back[1]=Panel(Part::Masonry,{Far[1],Loft[3]});
        Wall(Back[1],End,V(-40,-1660,Below),V(0,-1270,Above),Amber);
        Window(Back[1],End,-1462,444,46,104,true);
        for(int K=0;K<2;++K)
        {
            Corbels(Back[K],End,K?-1700.:-1270.,K?-1270.:-900.,670,Honey);
            Band(Back[K],End,K?-1700.:-1270.,K?-1270.:-900.,One);
            Side[K]=Panel(Part::Masonry,{Near[K],Loft[K?2:0]});
            const double X0=K?1200.:940.,X1=K?1465.:1200.;
            Wall(Side[K],Court,V(-40,X0,Below),V(0,X1,Above),Amber);
            Window(Side[K],Court,(X0+X1)*.5-6.,444,44,100,true);
            Corbels(Side[K],Court,K?1200.:900.,K?1700.:1200.,670,Honey);
            Band(Side[K],Court,K?1200.:900.,X1,One);
        }
        // This doorway meets the open side of the drum.
        Wall(Side[1],Court,V(-40,1465,616),V(0,1660,Above),Amber);
        Surround(Side[1],Court,1465,1660,One,616,Amber,true);

        const int Terrace[4]={Panel(Part::Floor,{Inland[0],Inland[1],Side[0],Side[1]}),Panel(Part::Floor,{Inland[2],Inland[3],Back[0]}),
            Panel(Part::Floor,{Outer[0],Side[1]}),Panel(Part::Floor,{Outer[3],Back[1]})};
        TerraceFloor=Terrace[0];
        Storey(Terrace,Two,0,Clay);
        Tiles(Terrace[0],905,1295,660,1280,720.7,88,Honey);
        Tiles(Terrace[1],905,1295,1290,1895,720.7,88,Amber);
        Tiles(Terrace[2],1305,1695,660,945,720.7,88,Amber);
        Tiles(Terrace[3],1305,1695,1515,1895,720.7,88,Honey);
        Band(Terrace[0],Plaza,-1285,-655,Two);
        Band(Terrace[1],Plaza,-1900,-1285,Two);
        Band(Terrace[0],Court,900,1300,Two);
        Band(Terrace[2],Court,1300,1700,Two);
        Band(Terrace[2],Street,655,950,Two);
        Band(Terrace[3],Street,1510,1900,Two);
        Band(Terrace[1],End,-1300,-900,Two);
        Band(Terrace[3],End,-1700,-1300,Two);
        Lantern(Terrace[0],V(1120,1080,Above),17);
        Lantern(Terrace[1],V(1120,1590,Above),17);
        Lantern(Terrace[2],V(1500,800,Above),15);

        // Two flights, one above the other, along the street wall.
        const V Low(1545,950,0),High(1545,950,One);
        const int First=Kit.Stairs(Low,Quarter,Run,One,Wide,Plank,Oak);
        Banister(First,Low,Quarter,101,Teal);
        const int Second=Kit.Stairs(High,Quarter,Run,One,Wide,Plank,Oak);
        Kit.RestOn(Second,Loft[2]);
        Kit.RestOn(Second,Terrace[3]);
        const int Rails=Panel(Part::Timber,{Loft[0],Loft[1]});
        Rail(Rails,FBay(V(1425,0,One),0),950,1510,Teal);
        const int Upper=Panel(Part::Timber,{Terrace[0],Terrace[1],Terrace[2]});
        Rail(Upper,FBay(V(1425,0,Two),0),938,1510,Teal);
        Rail(Upper,FBay(V(0,943,Two),Quarter),-1658,-1431,Teal);

        const FBay Fore(V(1686,0,Two),0),Rim(V(0,1886,Two),Quarter),Yon(V(914,0,Two),Pi),Close(V(0,669,Two),-Quarter);
        Battlement(Panel(Part::Masonry,{Terrace[2]}),Fore,655,950,2,92,Brick);
        Battlement(Panel(Part::Masonry,{Outer[1]}),Fore,950,1230,2,92,Brick);
        Battlement(Panel(Part::Masonry,{Outer[2]}),Fore,1230,1510,2,92,Brick);
        Battlement(Panel(Part::Masonry,{Terrace[3]}),Fore,1510,1830,2,96,Brick);
        Battlement(Panel(Part::Masonry,{Terrace[3]}),Rim,-1630,-1300,2,96,Brick);
        Battlement(Panel(Part::Masonry,{Terrace[1]}),Rim,-1300,-928,2,104,Brick);
        Ledge(Panel(Part::Masonry,{Terrace[0]}),Yon,-1285,-655,Brick);
        Ledge(Panel(Part::Masonry,{Terrace[1]}),Yon,-1900,-1285,Brick);
        Ledge(Panel(Part::Masonry,{Terrace[0]}),Close,928,1300,Brick);
        Ledge(Panel(Part::Masonry,{Terrace[2]}),Close,1300,1672,Brick);
        Turret(V(1692,1892,0),{Outer[3],Back[1],Terrace[3]});

        Awning(Road[0],Street,692,908,303,104,52,Teal);
        Sign(Road[1],Street,926,264,Crimson,true);
        WeighRoom();
        Offices(Loft[0],Loft[1]);
        TopTables(Terrace[0],Terrace[1],Terrace[2]);
    }
    // A pepper pot on the outer corner.
    void Turret(V Axle,std::initializer_list<int> Under)
    {
        const int Id=Panel(Part::Masonry,Under);
        Kit.Block(Id,Axle+Lift(826),V(63,63,136));
        // The two smaller sentry roofs are round with three folded courses.
        // Use their actual eave, collar and tip heights.
        RoofCourse(Id,Axle,V(104,0,954),V(72,0,1009),12);
        RoofCourse(Id,Axle,V(72,0,1009),V(41,0,1082),12);
        RoofCourse(Id,Axle,V(41,0,1082),V(6,0,1186),12);
        Kit.Block(Id,Axle+Lift(1184),V(7.,7.,12.));
        if(!Ornate)return;
        constexpr int Sides=28;
        for(int K=0;K<4;++K)
        {
            Turned(Id,Axle,596+K*25,621+K*25,24+K*17,38+K*17,K%2?Honey:Rust,Sides);
            // Every course has an underside of its own, down to a drop at the bottom.
            if(K)Turned(Id,Axle,596+K*25,596+K*25,21+K*17,24+K*17,K%2?Honey:Rust,Sides);
        }
        Spun(Id,Axle,{{0.,578.,Toned(Honey,.7)},{9.,581.,Toned(Honey,.8)},{12.,588.,Honey},{17.,592.,Toned(Honey,.86)},{25.,597.,Toned(Honey,.8)}},16);
        Turned(Id,Axle,696,948,88,88,Brick,Sides);
        for(const double Z:{704.,836.})
            Spun(Id,Axle,{{86.,Z-1.,Toned(Lime,.74)},{93.,Z+2.5,Toned(Lime,.94)},{93.,Z+11.5,Lime},{86.,Z+15.,Lime}},Sides);
        for(int K=0;K<12;++K)
        {
            const FBay F(Axle+Compass(K*Pi/6.)*88.,K*Pi/6.);
            Trim(Id,F,V(-6,-7,916),V(9,7,948),Honey);
            if(K%3==1)Window(Id,F,0,744,15,44);
        }
        // The eave, and then a hat that flares in one curve. A copper roll covers each joint
        // between its three sheets.
        Spun(Id,Axle,{{86.,946.,Toned(Copper,.5)},{103.,947.,Toned(Copper,.68)},{108.4,951.,Copper},{109.4,956.5,Toned(Copper,1.1)},
            {107.,961.5,Copper},{102.,963.,Toned(Copper,.8)}},Sides);
        Spun(Id,Axle,{{105.4,961.,Toned(Verdigris,.8)},{93.5,976.,Verdigris},{83.,992.,Verdigris},{74.,1007.6,Toned(Verdigris,.86)},
            {74.,1007.6,Toned(Copper,.8)},{75.6,1010.4,Toned(Copper,1.1)},{71.4,1012.8,Toned(Copper,.9)},
            {71.4,1012.8,Patina},{61.,1032.,Patina},{50.5,1056.,Patina},{41.6,1079.6,Toned(Patina,.86)},
            {41.6,1079.6,Toned(Copper,.8)},{43.,1082.4,Toned(Copper,1.1)},{39.4,1084.8,Toned(Copper,.9)},
            {39.4,1084.8,Verdigris},{29.5,1112.,Verdigris},{18.,1146.,Verdigris},{6.,1186.,Toned(Verdigris,.86)}},Sides);
        Finial(Id,Axle+Lift(1184),58,.8);
    }
    // Ground floor. A platform scale, and goods that wait for it.
    void WeighRoom()
    {
        const int Scale=Panel(Part::Prop,{},110);
        Mass(Scale,V(968,1542,-20),V(1088,1662,30),Iron);
        Mass(Scale,V(941,1570,-20),V(968,1634,176),Teal);
        Rolled(Scale,V(964,1538,28),V(1092,1666,34),Copper,2.);
        const FBay Gauge(V(969,1602,186),0);
        // A drum with a rolled rim around the face.
        Spun(Scale,Gauge.Base,{{0.,-15.,Toned(Copper,.7)},{42.,-15.,Toned(Copper,.7)},{47.,-11.,Copper},{47.,-2.,Copper},{48.2,2.2,Copper},
            {45.4,5.,Toned(Copper,1.1)},{41.4,4.4,Copper},{39.8,2.,Toned(Copper,.7)}},32,Gauge.Turn*Outward());
        Disc(Scale,Gauge,V::ZeroVector,2.6,2.6,41,0,Linen,32);
        for(int K=0;K<8;++K)
        {
            const V D(0,cos(K*Eighth),sin(K*Eighth));
            Trim(Scale,FBay(Gauge.At(V(3,0,0)+D*34.),0),V(0,-2,-2),V(1,2,2),Dusk);
        }
        Leaf(Scale,Gauge.At(V(3.6,-3,-5)),Gauge.At(V(3.6,3,-5)),Gauge.At(V(3.6,21,27)),Gauge.At(V(3.6,19,28)),Crimson);
        Sack(Scale,V(1026,1580,50),.08,20,26,Linen);
        Sack(Scale,V(1026,1622,50),-.13,20,26,Linen);
        Sack(Scale,V(1024,1601,81),.4,19,25,Honey);

        const int Bales=Panel(Part::Prop,{},110);
        Mass(Bales,V(1552,1752,-20),V(1644,1846,70),Pine);
        Mass(Bales,V(1572,1772,70),V(1636,1836,134),Plank);
        for(const double Z:{4.,58.})Fit(Bales,V(1548,1748,Z),V(1648,1850,Z+9.),Oak);
        for(const double Z:{72.,122.})Fit(Bales,V(1569,1769,Z),V(1639,1839,Z+8.),Oak);
        MapleLeaf(Bales,FBay(V(1598,1751,32),-Quarter),V::ZeroVector,18,Crimson,Rust);
        Kettle(Bales,V(1604,1804,134),17,-1.9,Copper);
    }
    // Middle floor. Room enough between the ledgers for a chest that falls from above.
    void Offices(int Front,int Rear)
    {
        Shelves(Panel(Part::Timber,{Front}),FBay(V(0,695,One),Quarter),-1160,-962,188,73);
        const int Desk=Panel(Part::Prop,{Rear},100);
        Mass(Desk,V(986,1428,One-20.),V(1094,1536,438),Oak);
        Fit(Desk,V(978,1420,438),V(1102,1544,445),Plank);
        const FBay Clerk(V(1094,1482,One),0);
        for(const double Y:{-27.,27.})
        {
            Trim(Desk,Clerk,V(-1,Y-22.,14),V(3,Y+22.,68),Plank);
            // A turned knob on a collar.
            Spun(Desk,Clerk.At(V(3,Y,42)),{{2.9,-.4,Toned(Gilt,.7)},{2.6,.6,Gilt},{1.5,1.1,Toned(Gilt,.74)},{1.7,1.9,Gilt},{3.5,3.,Toned(Gilt,.9)},
                {3.1,4.7,Gilt},{0.,5.5,Toned(Gilt,1.1)}},12,Clerk.Turn*Outward());
        }
        // An open ledger, a lamp, and the week's takings.
        for(const double S:{-1.,1.})Fit(Desk,V(1022,1482,445),V(1062,1482.+S*27.,449),Linen);
        for(int K=0;K<3;++K)
            Spun(Desk,V(1008+K*17,1530,445),{{5.8,0.,Toned(Gilt,.7)},{6.,4.4+K*4.,Gilt},{5.4,5.+K*4.,Gilt},{0.,5.+K*4.,Gilt}},14);
        Spun(Desk,V(1000,1438,445),{{9.4,0.,Toned(Copper,.7)},{9.,2.2,Copper},{5.,4.4,Toned(Copper,1.1)},{1.8,8.,Copper},{1.8,27.,Copper}},14);
        Spun(Desk,V(1000,1438,470),{{14.,0.,Ember},{12.6,5.,Wash(Ember,Glow,.6)},{9.6,11.5,Glow},{6.,16.,Glow}},16);
    }
    void TopTables(int Near,int Far,int Street)
    {
        Parasol(V(1100,812,Two),Near,Saffron,.3);
        Parasol(V(1060,1490,Two),Far,Teal,.15);
        Parasol(V(1392,796,Two),Street,Crimson,.45);
        Trough(Panel(Part::Masonry,{Far},120),V(932,1590,Two),V(976,1840,768),Rust,13);
        const FBay Booth(V(932,0,Two),0);
        const int Shade=Awning(Near,Booth,1082,1318,277,232,30,Crimson);
        for(const double Y:{1090.,1310.})
        {
            Pole(Shade,V(1156,Y,Two),V(1156,Y,966),4,Copper,12);
            Pole(Shade,V(936,Y,Two),V(936,Y,996),4,Copper,12);
            // They stand on the same turned feet as the poles of the kettle bar.
            for(const double X:{1156.,936.})
                Spun(Shade,V(X,Y,Two),{{7.8,0.,Toned(Copper,.7)},{7.4,2.,Copper},{5.2,3.9,Toned(Copper,1.1)},{3.9,7.6,Copper}},14);
        }
    }

    // ---- Curtain walls --------------------------------------------------

    // A length of solid rampart. The bay is its outer face, and the walk on top is 172
    // clear behind the teeth. Tooth 0 leaves the parapet to somebody else.
    int Rampart(const FBay& F,double A,double B,int Teeth,double Broad)
    {
        const int Id=Panel(Part::Masonry,{},340);
        Wall(Id,F,V(-200,A,Root),V(0,B,One),Brick);
        if(Teeth>0)Battlement(Panel(Part::Masonry,{Id}),F.Raised(One,14.),A,B,Teeth,Broad,Brick);
        if(!Ornate)return Id;
        const FBay In=F.Behind(200.);
        const int Blind=FMath::Max(1,FMath::RoundToInt32((B-A)/168.));
        for(int Side=0;Side<2;++Side)
        {
            const FBay& Skin=Side?In:F;
            const double Lo=Side?-B:A,Hi=Side?-A:B;
            Courses(Id,Skin,Lo,Hi);
            Band(Id,Skin,Lo,Hi,One);
            Bricks(Id,Skin,Lo+4.,Hi-4.,60,310,9,7000+Id*3+Side);
            for(int K=0;K<Blind;++K)
                Niche(Id,Skin,FMath::Lerp(Lo,Hi,(K+.5)/Blind),47,70,282,Side?Honey:Clinker);
        }
        // Paving stones on the walk, two abreast.
        const int Slabs=FMath::Max(2,FMath::RoundToInt32((B-A)/84.));
        for(int K=0;K<Slabs*2;++K)
        {
            if((K%Slabs+K/Slabs)%2)continue;
            const double Y0=FMath::Lerp(A,B,double(K%Slabs)/Slabs),Y1=FMath::Lerp(A,B,(K%Slabs+1.)/Slabs),X=K<Slabs?-200.:-114.;
            const V P=F.At(V(X,Y0,One+.7)),Q=F.At(V(X+86.,Y0,One+.7)),R=F.At(V(X+86.,Y1,One+.7)),T=F.At(V(X,Y1,One+.7));
            Leaf(Id,P,Q,R,T,Clay);
        }
        return Id;
    }
    // The small gate in a long wall. It hangs between the lengths on either side.
    void Postern(const FBay& F,double A,double B,int First,int Second)
    {
        const int Id=Panel(Part::Masonry,{First,Second});
        Wall(Id,F,V(-200,A,264),V(0,B,One),Brick);
        Battlement(Panel(Part::Masonry,{Id}),F.Raised(One,14.),A,B,1,112,Brick);
        if(!Ornate)return;
        const FBay In=F.Behind(200.);
        const double Mid=(A+B)*.5;
        Arch(Id,F,Mid,(B-A)*.5,226,264,200,Brick,11);
        for(int Side=0;Side<2;++Side)
        {
            const FBay& Skin=Side?In:F;
            const double Lo=Side?-B:A,Hi=Side?-A:B;
            Band(Id,Skin,Lo,Hi,One);
            Trim(Id,Skin,V(-2,Lo,318),V(9,Hi,335),Lime);
            Jamb(Side?Second:First,Skin,Lo,-1,52,226);
            Jamb(Side?First:Second,Skin,Hi,1,52,226);
            Sconce(Side?Second:First,Skin,Lo-46.,238,13);
        }
        Fit(Id,F.At(V(-196,A+4.,One)),F.At(V(-30,B-4.,One+.7)),Clay);
    }
    void Ramparts()
    {
        // Along these two a bay counts X, on the first upwards and on the second downwards.
        const FBay Left(V(0,-1900,0),-Quarter),Right(V(0,1900,0),Quarter),Rear(V(-1600,0,0),Pi);
        Rampart(Left,335,760,2,122);
        const int Near=Rampart(Left,-90,335,2,122);
        const int Far=Rampart(Left,-705,-310,2,116);
        Rampart(Left,-1100,-705,2,116);
        Rampart(Left,-1400,-1100,2,92);
        const int Corner=Rampart(Left,-1600,-1400,0,0);
        Postern(Left,-310,-90,Far,Near);
        Rampart(Right,-900,-405,3,100);
        const int Close=Rampart(Right,-405,90,3,100);
        const int Beyond=Rampart(Right,310,800,3,100);
        Rampart(Right,800,1290,3,100);
        Postern(Right,90,310,Close,Beyond);
        Rampart(Rear,1130,1700,3,112);
        Rampart(Rear,560,1130,3,112);
        // The back corner has a pepper pot instead of teeth.
        const int Lip=Panel(Part::Masonry,{Corner});
        Wall(Lip,Left.Raised(One,14.),V(-14,-1531,0),V(14,-1400,92),Brick);
        Wall(Lip,Rear.Raised(One,14.),V(-14,1700,0),V(14,1831,92),Brick);
        Trim(Lip,Left.Raised(One,14.),V(-18,-1531,86),V(18,-1400,96),Lime);
        Trim(Lip,Rear.Raised(One,14.),V(-18,1700,86),V(18,1831,96),Lime);
        Turret(V(-1592,-1892,-One),{Corner});
        Courses(Corner,Rear,1700,1900);
        Band(Corner,Rear,1700,1900,One);
        Niche(Corner,Rear,1778,44,70,282,Clinker);
    }

    // ---- Keep -----------------------------------------------------------

    // Its long wall is also a wall of the cooperage.
    int Shared=INDEX_NONE;
    // The floors that carry a chest, besides the patio.
    int OfficeFloor=INDEX_NONE,TerraceFloor=INDEX_NONE,GalleryFloor=INDEX_NONE,ClockFloor=INDEX_NONE;

    void Column(V Foot,double Tall,int Id)
    {
        Kit.Block(Id,Foot+Lift((Tall+Root)*.5),V(20,20,(Tall-Root)*.5));
        if(!Ornate)return;
        // A plain drum, a base with a hollow in it, the shaft with two belts, and a capital
        // that opens under its slab.
        constexpr int Sides=24;
        Turned(Id,Foot,Root,26,33,33,Footing,Sides);
        Turned(Id,Foot,26,26,33,28,Footing,Sides);
        Spun(Id,Foot,{{29.6,25.,Toned(Clinker,.7)},{32.,27.6,Clinker},{32.,31.6,Toned(Clinker,1.1)},{29.4,34.4,Clinker},{25.6,37.4,Toned(Clinker,.84)},
            {24.4,41.,Clinker},{24.8,43.6,Toned(Clinker,1.1)},{21.6,46.,Clinker}},Sides);
        Turned(Id,Foot,44,Tall-52.,22,20,Honey,Sides);
        for(const double T:{.34,.62})
            Spun(Id,Foot,{{20.4,Tall*T-1.,Toned(Rust,.74)},{23.8,Tall*T+1.6,Rust},{24.4,Tall*T+6.5,Toned(Rust,1.08)},{23.8,Tall*T+11.4,Rust},
                {20.4,Tall*T+14.,Toned(Rust,.86)}},Sides);
        Spun(Id,Foot,{{19.6,Tall-55.,Toned(Rust,.76)},{22.4,Tall-52.,Rust},{22.,Tall-46.,Toned(Rust,.9)},{23.6,Tall-37.,Rust},{28.,Tall-27.,Rust},
            {33.6,Tall-20.,Toned(Rust,1.08)},{36.2,Tall-15.5,Rust}},Sides);
        Turned(Id,Foot,Tall-16.,Tall-16.,33,38,Lime,Sides);
        Turned(Id,Foot,Tall-16.,Tall,38,38,Lime,Sides);
    }
    void Keep()
    {
        const FBay Front(V(-1060,0,0),0),Rear(V(-1800,0,0),Pi),Left(V(0,-560,0),-Quarter),Right(V(0,560,0),Quarter);
        int Fore[2]={},Aft[3]={},Port[2]={},Star[2]={},Post[2]={};
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            Fore[K]=Panel(Part::Masonry,{},300);
            Pier(Fore[K],Front,K?110.:-560.,K?560.:-110.,Brick);
            Jamb(Fore[K],Front,S*110.,S,52,Spring);
            Window(Fore[K],Front,S*330.,106,54,96,true);
            Sconce(Fore[K],Front,S*176.,244,14);
            Port[K]=Panel(Part::Masonry);
            Pier(Port[K],Left,-1760+K*330,-1430+K*330,Brick);
            Star[K]=Panel(Part::Masonry);
            Pier(Star[K],Right,1430-K*330,1760-K*330,Brick);
            Post[K]=Panel(Part::Masonry,{},190);
            Column(V(-1300,S*300.,0),Below,Post[K]);
        }
        Shared=Star[0];
        Head(Fore[0],Front,-110,110,Brick);
        for(int& Id:Aft)Id=Panel(Part::Masonry);
        Pier(Aft[0],Rear,520,560,Brick);
        Head(Aft[0],Rear,320,520,Brick);
        Pier(Aft[1],Rear,-120,320,Brick);
        Pier(Aft[2],Rear,-560,-120,Brick);
        Jamb(Aft[0],Rear,520,1,52,Spring);
        Jamb(Aft[1],Rear,320,-1,52,Spring);
        Window(Aft[1],Rear,96,108,44,88,true);
        Window(Aft[2],Rear,-340,108,44,88,true);
        Window(Port[0],Left,-1682,108,34,84);
        Window(Port[1],Left,-1246,108,50,92,true);
        Window(Star[1],Right,1176,108,42,88);
        for(int K=0;K<2;++K)
        {
            Courses(Port[K],Left,K?-1100.:-1800.,K?-1060.:-1760.);
            Courses(Star[K],Right,K?1060.:1760.,K?1100.:1800.);
        }

        // The upper floor leaves a well over the stair, along the back wall.
        const int Deck[6]={Panel(Part::Floor,{Aft[0],Port[0]}),Panel(Part::Floor,{Fore[0],Port[1],Post[0]}),
            Panel(Part::Floor,{Aft[2],Star[0]}),Panel(Part::Floor,{Fore[1],Star[1],Post[1]}),
            Panel(Part::Floor,{Fore[0],Post[0]}),Panel(Part::Floor,{Fore[1],Post[1]})};
        GalleryFloor=Deck[1];
        for(int K=0;K<4;++K)
        {
            const double X0=K%2?-1430.:-1798.,X1=K%2?-1062.:-1430.,Y0=K<2?-558.:280.,Y1=K<2?-280.:558.;
            Mass(Deck[K],V(X0,Y0,Below),V(X1,Y1,One),Plank);
            Boards(Deck[K],X0+4.,X1-4.,K<2?-518.:284.,K<2?-284.:518.,360.7,46,Pine);
        }
        for(int K=0;K<2;++K)
        {
            Mass(Deck[4+K],V(-1532,K?0.:-280.,Below),V(-1062,K?280.:0.,One),Plank);
            Boards(Deck[4+K],-1528,-1104,K?4.:-276.,K?276.:-4.,360.7,46,Pine);
            Fit(Deck[4+K],V(-1532,K?-1.:-19.,312),V(-1100,K?19.:1.,Below+.5),Oak);
            Fit(Deck[1+K*2],V(-1532,Way(K)*300.-11.,310),V(-1100,Way(K)*300.+11.,Below+.5),Oak);
            Lantern(Deck[4+K],V(-1270,Way(K)*140.,Below),18);
        }
        const V Foot(-1645,-280,0);
        const int Flight=Kit.Stairs(Foot,Quarter,Run,One,Wide,Plank,Oak);
        Carriage(Flight,Foot,Quarter,Oak);
        Banister(Flight,Foot,Quarter,-101,Teal);
        const int Rails=Panel(Part::Timber,{Deck[0],Deck[4],Deck[5]});
        Rail(Rails,FBay(V(-1525,0,One),Pi),-280,280,Teal);
        Rail(Rails,FBay(V(0,-287,One),Quarter),1531,1758,Teal);

        // Upper hall. Doors to the balcony, to the wall walk and to the cooper's roof.
        int Brow[2]={},Nape[2]={},Left2[2]={},Right2[2]={},Gables[2]={};
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Id=KeepHook[K]=Brow[K]=Panel(Part::Masonry,{Fore[K],Deck[1+K*2],Deck[4+K]});
            Wall(Id,Front,V(-40,S*100.,Below),V(0,S*260.,616),Brick);
            Wall(Id,Front,V(-40,S*260.,Below),V(0,S*420.,455),Brick);
            Wall(Id,Front,V(-40,S*420.,Below),V(0,S*560.,616),Brick);
            Wall(Id,Front,V(-40,0,616),V(0,S*560.,690),Brick);
            Surround(Id,Front,K?260.:-420.,K?420.:-260.,455,616,Brick);
            Band(Id,Front,K?200.:-560.,K?560.:-200.,One);
            // Short enough to hang clear of the balcony rail.
            Banner(Id,Front,S*180.,632,44,168,Crimson);
            Niche(Id,Front,S*490.,34,424,590,Lime);

            Nape[K]=Panel(Part::Masonry,{Aft[K?2:1],Deck[K*2]});
            Wall(Nape[K],Rear,V(-40,K?-560.:0.,Below),V(0,K?0.:560.,690),Brick);
            Band(Nape[K],Rear,K?-560.:0.,K?0.:560.,One);
            for(const double Y:{150.,410.})Window(Nape[K],Rear,-S*Y,448,46,100);

            Left2[K]=Panel(Part::Masonry,{Port[K],Deck[K]});
            Wall(Left2[K],Left,V(-40,K?-1391.:-1760.,Below),V(0,K?-1100.:-1581.,616),Brick);
            Wall(Left2[K],Left,V(-40,K?-1430.:-1760.,616),V(0,K?-1100.:-1430.,690),Brick);
            Right2[K]=Panel(Part::Masonry,{Star[K],Deck[2+K]});
            Wall(Right2[K],Right,V(-40,K?1100.:1500.,Below),V(0,K?1310.:1760.,616),Brick);
            Wall(Right2[K],Right,V(-40,K?1100.:1430.,616),V(0,K?1430.:1760.,690),Brick);
        }
        Surround(Brow[1],Front,-100,100,One,616,Brick,true);
        Surround(Left2[1],Left,-1581,-1391,One,616,Brick,true);
        Surround(Right2[1],Right,1310,1500,One,616,Brick,true);
        Window(Left2[1],Left,-1222,446,48,104,true);
        Window(Right2[1],Right,1172,446,40,104);
        Band(Left2[1],Left,-1400,-1060,One);
        Band(Right2[1],Right,1060,1290,One);
        Banner(Left2[1],Left.Behind(40.),1180,668,62,236,Teal);

        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Id=Gables[K]=Panel(Part::Masonry,{K?Right2[0]:Left2[0],K?Right2[1]:Left2[1]});
            const FBay F(V(-1430,S*560.,0),S*Quarter);
            static constexpr double Rows[][2]={{370,872},{250,1026},{130,1204}};
            Gable(Id,F,690,Rows,Brick);
            Trim(Id,F,V(-2,-370,684),V(9,370,700),Lime);
            for(const double Y:{-300.,-190.,190.,300.})Niche(Id,F,Y,33,716,FMath::Abs(Y)>250.?848.:990.,Lime);
            for(const double Y:{-76.,76.})Niche(Id,F,Y,33,716,1150,Lime);
            Spun(Id,F.At(V(3,0,784)),{{34.,0.,Wash(Glow,Ember,.6)},{0.,0.,Glow}},28,F.Turn*Outward());
            Hood(Id,F,V(0,0,784),37.5,6,8.5,Honey,28,0.,2.*Pi);
            Finial(Id,F.At(V(-20,0,1210)),80,S*Quarter);
        }
        Balcony(Front,Fore[0],Fore[1]);
        KeepRoof(Front,Brow,Nape,Gables);

        // Below, a hearth and a clerk's table. Above, a table laid by the window.
        const int Hearth=Panel(Part::Masonry);
        Mass(Hearth,V(-1282,452,Root),V(-1122,522,Below-2.),Rust);
        const FBay Fire(V(-1202,452,0),-Quarter);
        Field(Hearth,Fire,1,0,46,8,72,Clinker,Tone(0x331c24,.9f));
        Kit.Ignite(Hearth,Kit.At(Fire.At(V(8,0,6))),32.,76.,22.);
        for(double Side:{-1.,1.})
            Kit.Ignite(Hearth,Kit.At(Fire.At(V(8,Side*26.,6))),17.,44.);
        Hood(Hearth,Fire,V(0,0,72),53,8,10,Honey,Bends(46));
        for(const double S:{-1.,1.})Trim(Hearth,Fire,V(-1,S*45.4,4),V(9.4,S*60.6,72),Honey);
        Trim(Hearth,Fire,V(-2,-88,138),V(18,88,150),Oak);
        Kettle(Hearth,V(-1240,440,150),12,.3,Copper);
        Kettle(Hearth,V(-1168,440,150),10,2.8,Gilt);
        Trim(Hearth,Fire,V(0,-40,0),V(20,40,9),Clinker);
        Table(-1240,-1132,196,346,0,INDEX_NONE);
        Table(-1294,-1190,124,268,One,Deck[5]);
    }
    void Table(double X0,double X1,double Y0,double Y1,double Floor,int Support)
    {
        const int Id=Support==INDEX_NONE?Panel(Part::Prop):Panel(Part::Prop,{Support});
        Mass(Id,V(X0+6.,Y0+6.,Floor-20.),V(X1-6.,Y1-6.,Floor+72.),Oak);
        Fit(Id,V(X0,Y0,Floor+72.),V(X1,Y1,Floor+79.),Plank);
        Fit(Id,V((X0+X1)*.5-18.,Y0-1.,Floor+78.),V((X0+X1)*.5+18.,Y1+1.,Floor+80.),Crimson);
        const V Mid((X0+X1)*.5,(Y0+Y1)*.5,Floor+80.);
        Kettle(Id,Mid,13,.7,Copper);
        for(const double S:{-1.,1.})for(const double T:{-1.,1.})
        {
            const V Seat=Mid+V(S*(X1-X0)*.34,T*(Y1-Y0)*.27,-1);
            Dish(Id,Seat,13,Linen);
            Cup(Id,Seat+V(S*2.,T*19.,0),5.5,10,Syrup);
        }
    }
    void Balcony(const FBay& F,int First,int Second)
    {
        const int Id=Panel(Part::Floor,{First,Second});
        Mass(Id,V(-1060,-200,Below),V(-900,200,One),Pine);
        Boards(Id,-1056,-904,-196,196,360.7,44,Plank);
        for(const double S:{-1.,1.})
        {
            Pole(Id,F.At(V(0,S*172.,238)),F.At(V(140,S*172.,330)),9,Oak,14);
            Fit(Id,V(-1062,S*172.-9.,318),V(-906,S*172.+9.,Below+.5),Oak);
        }
        Rolled(Id,V(-902,-203,Below-3.),V(-896,203,One-2.),Copper);
        const int Guard=Panel(Part::Timber,{Id});
        Rail(Guard,FBay(V(-906,0,One),0),-200,200,Teal);
        Rail(Guard,FBay(V(0,194,One),Quarter),911,1060,Teal);
        Rail(Guard,FBay(V(0,-194,One),-Quarter),-1060,-911,Teal);
    }
    void KeepRoof(const FBay& Front,const int (&Brow)[2],const int (&Nape)[2],const int (&Gables)[2])
    {
        // The ridge runs across the fort at 1150, and the eaves pass over the walls.
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const int Fore=Panel(Part::Roof,{Brow[K],Gables[K]}),Aft=Panel(Part::Roof,{Nape[K],Gables[K]});
            Slope(Fore,V(-1040,S*260.,676),V(-1430,S*260.,1150),V::RightVector,259,8);
            Slope(Aft,V(-1820,S*260.,676),V(-1430,S*260.,1150),V::RightVector,259,8);
            Pole(Fore,V(-1430,S*1.,1153),V(-1430,S*519.,1153),9,Copper,14);
            for(const double Y:{170.,350.})
            {
                Fit(Fore,V(-1762,S*Y-9.,690),V(-1098,S*Y+9.,712),Oak);
                if(Y<200.)Lantern(Fore,V(-1300,S*Y,690),22);
            }
            Lucarne(Aft,FBay(V(-1716,S*270.,0),Pi),790);
            Lucarne(Fore,FBay(V(-1144,S*400.,0),0),790);
            const int Stack=Panel(Part::Masonry,{Aft,Gables[K]},180);
            Mass(Stack,V(-1604,S*410.-34.,900),V(-1536,S*410.+34.,1286),Rust);
            Fit(Stack,V(-1611,S*410.-41.,1244),V(-1529,S*410.+41.,1260),Lime);
            Rolled(Stack,V(-1608,S*410.-38.,1286),V(-1532,S*410.+38.,1298),Copper,3.);
            for(const double T:{-15.,15.})
                Spun(Stack,V(-1570,S*410.+T,1298),{{9.6,0.,Toned(Clay,.76)},{8.,6.,Clay},{7.2,22.,Clay},{8.8,25.,Toned(Clay,1.1)},{8.8,29.,Clay},
                    {6.6,30.4,Clay},{5.6,22.,Toned(Clay,.25)},{0.,21.,Toned(Clay,.15)}},12);
        }
        // A stepped gable over the balcony, with a small roof that dies into the big one.
        const int Id=Panel(Part::Masonry,{Brow[0],Brow[1]});
        static constexpr double Rows[][2]={{232,856},{156,972},{80,1092}};
        Gable(Id,Front,690,Rows,Amber);
        Stop(Id,V(-1230,-66,720),V(-1100,66,930));
        for(const double S:{-1.,1.})
        {
            const V Eave(-1100,S*200.,749),Peak(-1100,0,985),Heel(-1294,0,985);
            if(S>0.)Shard(Id,Eave,Heel,Peak,Patina);
            else Shard(Id,Eave,Peak,Heel,Patina);
            for(const double T:{.25,.5,.75})
                Pole(Id,FMath::Lerp(Peak,Heel,T)+Lift(1),FMath::Lerp(Eave,Heel,T)+Lift(1),2.4,Verdigris,8);
            Niche(Id,Front,S*170.,34,712,830,Lime);
            Niche(Id,Front,S*108.,20,868,952,Lime);
        }
        Pole(Id,V(-1098,0,988),V(-1290,0,988),7,Copper,12);
        Trim(Id,Front,V(-2,-232,700),V(9,232,712),Lime);
        Blazon(Id,Front,800,86,8,10.5,7,66,Teal);
        Finial(Id,Front.At(V(-20,0,1098)),76,0);
    }

    // ---- Cooperage ------------------------------------------------------

    void Cooperage()
    {
        const FBay Front(V(-1290,0,0),0),Rear(V(-1800,0,0),Pi);
        const int Door=Panel(Part::Masonry),Post=Panel(Part::Masonry);
        const int Back[2]={Panel(Part::Masonry),Panel(Part::Masonry)};
        Pier(Door,Front,560,1020,Rust);
        Head(Door,Front,1020,1240,Rust);
        Pier(Post,Front,1240,1420,Rust);
        Jamb(Door,Front,1020,-1,52,Spring);
        Jamb(Post,Front,1240,1,52,Spring);
        Window(Door,Front,776,106,52,92,true);
        Window(Post,Front,1344,112,34,82);
        for(int K=0;K<2;++K)
        {
            Pier(Back[K],Rear,-990-K*430,-560-K*430,Rust);
            Window(Back[K],Rear,-775-K*430,108,48,90,true);
        }
        Awning(Door,Front,1010,1250,303,110,50,Saffron);
        Sign(Door,Front,988,264,Teal,false);

        // Its flat roof is the way from the keep to the tower.
        const int Deck[2]={Panel(Part::Floor,{Door,Back[0],Shared}),Panel(Part::Floor,{Door,Post,Back[1]})};
        for(int K=0;K<2;++K)
        {
            const double Y0=K?990.:560.,Y1=Y0+430.;
            Mass(Deck[K],V(-1800,Y0,Below),V(-1290,Y1,One),Clay);
            Tiles(Deck[K],-1738,-1320,Y0+4.,Y1-4.,360.7,86,K?Amber:Honey);
            Band(Deck[K],Front,Y0,Y1,One);
            Band(Deck[K],Rear,-Y1,-Y0,One);
            Fit(Deck[K],V(-1762,Y0+206.,314),V(-1328,Y0+226.,Below+.5),Oak);
            Lantern(Deck[K],V(-1545,Y0+215.,314),17);
            Ledge(Panel(Part::Masonry,{Deck[K]}),Front.Raised(One,14.),Y0,Y1,Rust);
            Trough(Panel(Part::Masonry,{Deck[K]},150),V(-1798,Y0+2.,One),V(-1744,Y1-2.,438),Rust,21+K);
        }
        const V Foot(-1635,860,One);
        const int Flight=Kit.Stairs(Foot,Quarter,Run,One,Wide,Honey,Rust);
        for(const int Id:Deck)Kit.RestOn(Flight,Id);
        Causeway(Flight,Foot,Quarter,0,Rust);
        for(const double S:{-1.,1.})Banister(Flight,Foot,Quarter,S*101.,Teal);

        // Three casks on their ends, and the bench where they are hooped.
        const int Row=Panel(Part::Prop,{},110);
        Kit.Block(Row,V(-1714,962,42),V(38,112,62));
        for(int K=0;K<3;++K)Cask(Row,V(-1714,888+K*74,0),37,104,false,.35-.3*K);
        const int Bench=Panel(Part::Prop);
        Mass(Bench,V(-1390,650,-20),V(-1332,850,80),Oak);
        Fit(Bench,V(-1396,642,80),V(-1330,858,87),Plank);
        for(int K=0;K<3;++K)
        {
            // Hoops in three sizes, waiting for their casks.
            const double Wider=25.-K*3.,Z=K*5.;
            const Tone Metal=K%2?Penny:Copper;
            Spun(Bench,V(-1362,684,87),{{Wider-1.2,Z,Toned(Metal,.7)},{Wider+.4,Z+2.,Toned(Metal,1.06)},{Wider-1.2,Z+4.4,Metal},
                {Wider-3.2,Z+2.2,Toned(Metal,.6)}},20);
        }
        Kettle(Bench,V(-1360,752,87),14,-2.4,Copper);
        Turned(Bench,V(-1364,816,87),0,26,13,15,Plank,14);
        Turned(Bench,V(-1364,816,87),22,22,14.6,0,Dusk,14);
        for(double Y:{690.,750.,810.})Fit(Bench,V(-1393,Y-24.,14),V(-1391,Y+24.,64),Plank);
    }

    // ---- Clock tower ----------------------------------------------------

    void Dial(int Id,const FBay& F,double Y,double Z,double R)
    {
        if(!Ornate)return;
        const V C(0,Y,Z);
        const FQuat Look=F.Turn*Outward();
        // A copper case with a gilded roll in it, and the lit face behind that.
        Spun(Id,F.At(C),{{R+16.,-2.,Toned(Copper,.62)},{R+16.4,4.5,Copper},{R+14.4,8.4,Toned(Copper,1.1)},{R+11.,9.2,Copper},
            {R+11.,9.2,Toned(Verdigris,.7)},{R-1.,9.2,Verdigris}},40,Look);
        Hood(Id,F,C+V(8,0,0),R+8.,4.9,6.4,Gilt,40,0.,2.*Pi);
        Spun(Id,F.At(C),{{R+.6,10.,Ember},{R*.72,10.,Glow},{0.,10.,Glow}},40,Look);
        Disc(Id,F,C,10.8,10.8,R*.46,0,Linen,32);
        for(int K=0;K<12;++K)
        {
            const double A=K*Pi/6.;
            const V D(0,sin(A),cos(A));
            Trim(Id,F,C+D*(R*.84)+V(10,-3.5,-R*.09),C+D*(R*.84)+V(13,3.5,R*.09),K%3?Rust:Dusk,FQuat(V::ForwardVector,-A));
        }
        // This leaf is flatter than the others, so that the hands pass over it.
        Foil(Id,F,[&](V Spot){return F.At(C+V(12.+.45*Spot.X,Spot.Y,Spot.Z));},R*.36,Crimson,Rust);
        // Ten past ten, as in every clockmaker's window.
        for(int K=0;K<2;++K)
        {
            const double A=K?Pi/3.:-.95,Far=R*(K?.74:.5),Broad=K?4.:6.;
            const V D(0,sin(A),cos(A)),E(0,cos(A),-sin(A));
            const V Tail=C+V(16.+K,0,0)-D*(R*.12),Tip=C+V(16.+K,0,0)+D*Far;
            Leaf(Id,F.At(Tail-E*Broad),F.At(Tail+E*Broad),F.At(Tip+E*(Broad*.4)),F.At(Tip-E*(Broad*.4)),Dusk);
        }
        Spun(Id,F.At(C),{{8.4,14.5,Toned(Gilt,.7)},{8.,18.,Gilt},{5.2,20.8,Gilt},{0.,22.,Toned(Gilt,1.08)}},16,Look);
    }
    void Tower()
    {
        const FBay Front(V(-1290,0,0),0),Rear(V(-1800,0,0),Pi),Right(V(0,1900,0),Quarter),Left(V(0,1420,0),-Quarter);
        int Base[4]={},Room[4]={},Post[4]={};
        for(int& Id:Base)Id=Panel(Part::Masonry,{},320);
        Pier(Base[0],Front,1420,1900,Brick);
        Pier(Base[1],Rear,-1900,-1420,Brick);
        Pier(Base[2],Right,1330,1760,Brick);
        Pier(Base[3],Left,-1760,-1645,Brick);
        Pier(Base[3],Left,-1445,-1330,Brick);
        Head(Base[3],Left,-1645,-1445,Brick);
        Jamb(Base[3],Left,-1645,-1,52,Spring);
        Jamb(Base[3],Left,-1445,1,52,Spring);
        // Syrup is boiled at the foot of the tower, in the corner away from the chest.
        const int Vat=Panel(Part::Prop,{},130);
        const V Hob(-1424,1766,0);
        Kit.Block(Vat,Hob+Lift(48),V(50,50,88));
        Octagon(Vat,Hob,-20,44,58,56,Rust);
        Kettle(Vat,Hob+Lift(44),54,-2.3,Copper);
        Courses(Base[2],Right,1290,1330);
        Courses(Base[2],Right,1760,1800);
        Window(Base[0],Front,1560,108,48,90,true);
        Window(Base[1],Rear,-1660,108,48,90,true);
        Window(Base[2],Right,1545,108,48,90,true);

        const int Mid=Panel(Part::Floor,{Base[0],Base[1],Base[2],Base[3]});
        Mass(Mid,V(-1798,1422,Below),V(-1292,1898,One),Plank);
        Boards(Mid,-1756,-1334,1464,1856,360.7,46,Pine);
        Lantern(Mid,V(-1545,1660,Below),16);

        // The room between the terrace and the long wall. The case from the room above
        // may land in it, so nothing stands on this floor.
        for(int K=0;K<4;++K)Room[K]=Panel(Part::Masonry,{Base[K],Mid});
        Wall(Room[0],Front,V(-40,1420,Below),V(0,1700,616),Brick);
        Wall(Room[0],Front,V(-40,1860,Below),V(0,1900,616),Brick);
        Wall(Room[0],Front,V(-40,1420,616),V(0,1900,Above),Brick);
        Surround(Room[0],Front,1700,1860,One,616,Brick,true);
        Wall(Room[1],Rear,V(-40,-1900,Below),V(0,-1420,Above),Brick);
        Wall(Room[2],Right,V(-40,1330,Below),V(0,1760,Above),Brick);
        Wall(Room[3],Left,V(-40,-1760,Below),V(0,-1500,Above),Brick);
        Wall(Room[3],Left,V(-40,-1500,616),V(0,-1330,Above),Brick);
        Surround(Room[3],Left,-1500,-1330,One,616,Brick,true);
        Banner(Room[0],Front,1552,684,58,338,Crimson);
        Window(Room[1],Rear,-1660,440,46,120,true);
        Window(Room[2],Right,1545,440,46,120,true);
        Band(Room[0],Front,1420,1700,One);
        Band(Room[1],Rear,-1900,-1420,One);
        Band(Room[2],Right,1290,1800,One);

        // The clock hangs over an open belfry with a parapet on three sides.
        const int Top=ClockFloor=Panel(Part::Floor,{Room[0],Room[1],Room[2],Room[3]});
        Mass(Top,V(-1800,1420,Above),V(-1290,1900,Two),Plank);
        Boards(Top,-1756,-1334,1464,1856,720.7,46,Pine);
        for(int& Id:Post)Id=Panel(Part::Masonry,{Top});
        Mass(Post[0],V(-1800,1420,Two),V(-1740,1480,1010),Amber);
        Mass(Post[0],V(-1800,1480,Two),V(-1760,1810,815),Amber);
        Mass(Post[1],V(-1530,1420,Two),V(-1290,1460,1010),Amber);
        Mass(Post[1],V(-1330,1460,Two),V(-1290,1810,815),Amber);
        Mass(Post[2],V(-1800,1810,Two),V(-1710,1900,1010),Amber);
        Mass(Post[2],V(-1710,1860,Two),V(-1380,1900,815),Amber);
        Mass(Post[3],V(-1380,1810,Two),V(-1290,1900,1010),Amber);
        Arch(Post[0],Left,-1635,105,944,1009,40,Amber,9);
        Arch(Post[0],Rear,-1645,165,918,1009,40,Amber,13);
        Arch(Post[1],Front,1635,175,914,1009,40,Amber,13);
        Arch(Post[2],Right,1545,165,918,1009,40,Amber,13);
        Trim(Post[0],Rear,V(-46,-1814,808),V(10,-1476,819),Lime);
        Trim(Post[1],Front,V(-46,1456,808),V(10,1814,819),Lime);
        Trim(Post[2],Right,V(-46,1376,808),V(10,1714,819),Lime);
        for(int K=0;K<4;++K)
        {
            // Pierced brick under each sill.
            const double Y=1522.+K*75.;
            Plate(Post[1],Front,1,Y-14.,Y+14.,742,796,Rust);
            Plate(Post[0],Rear,1,-Y-14.,-Y+14.,742,796,Rust);
            Plate(Post[2],Right,1,1434+K*74-14,1434+K*74+14,742,796,Rust);
        }
        Niche(Post[1],Left,-1410,42,764,930,Lime);
        Band(Top,Front,1420,1900,Two);
        Band(Top,Rear,-1900,-1420,Two);
        Band(Top,Right,1290,1800,Two);
        Band(Top,Left,-1800,-1290,Two);

        const int Clock=Panel(Part::Masonry,{Post[0],Post[1],Post[2],Post[3]},300);
        Mass(Clock,V(-1800,1420,1010),V(-1290,1900,1400),Brick);
        const FBay* Sides[]={&Front,&Rear,&Right,&Left};
        const double Middles[]={1660,-1660,1545,-1545},Halves[]={240,240,255,255};
        for(int K=0;K<4;++K)
        {
            const FBay& F=*Sides[K];
            const double Y=Middles[K],Half=Halves[K];
            Dial(Clock,F,Y,1204,116);
            Trim(Clock,F,V(-2,Y-Half-7.,1010),V(9,Y+Half+7.,1026),Lime);
            Corbels(Clock,F,Y-Half,Y+Half,1374,Honey);
            for(const double S:{-1.,1.})
            {
                Jamb(Clock,F,Y+S*Half,-S,1034,1366);
                Niche(Clock,F,Y+S*171.,21,1078,1330,Lime);
            }
        }
        // A bell under the works. It is open below, and the clapper hangs in the dark.
        const V Bell(-1545,1660,0);
        Spun(Clock,Bell,{{40.6,953.4,Toned(Gilt,.7)},{42.6,951.6,Gilt},{43.4,955.,Toned(Gilt,1.08)},{40.,961.,Gilt},{35.4,970.,Gilt},{31.6,981.,Gilt},
            {28.4,991.,Toned(Gilt,1.06)},{23.,1000.,Gilt},{23.,1000.,Copper},{15.6,1005.6,Toned(Copper,1.08)},{9.,1011.,Copper}},28);
        Spun(Clock,Bell,{{0.,998.,Dusk},{19.,994.,Dusk},{28.,979.,Dusk},{34.,963.,Wash(Dusk,Gilt,.25)},{40.6,953.4,Toned(Gilt,.6)}},28);
        Pole(Clock,V(-1545,1660,956),V(-1545,1660,996),1.5,Iron,6);
        Ball(Clock,V(-1545,1660,951),V(7.5),Iron,12);

        const int Lid=Panel(Part::Roof,{Clock});
        const V Axle(-1545,1660,0);
        Mass(Lid,V(-1812,1408,1398),V(-1278,1912,1434),Rust);
        Rolled(Lid,V(-1818,1402,1426),V(-1272,1918,1438),Copper,4.);
        for(const double S:{-1.,1.})for(const double T:{-1.,1.})
        {
            const V Tooth=Axle+V(S*219.,T*204.,0);
            Mass(Lid,Tooth+V(-42,-42,1434),Tooth+V(42,42,1512),Brick);
            Fit(Lid,Tooth+V(-47,-47,1506),Tooth+V(47,47,1516),Lime);
            // Four flat sheets of copper, folded sharply where they meet.
            for(int K=0;K<4;++K)
            {
                const V D=Compass((K-.5)*Quarter),E=Compass((K+.5)*Quarter);
                Leaf(Lid,Tooth+D*66.+Lift(1516),Tooth+E*66.+Lift(1516),Tooth+E*5.+Lift(1572),Tooth+D*5.+Lift(1572),Verdigris);
            }
            Ball(Lid,Tooth+Lift(1576),V(7.),Gilt);
        }
        static constexpr double Rows[][2]={{198,1440},{160,1510},{102,1612},{52,1712},{9,1804}};
        Helm(Lid,Axle,Rows);
        for(const double A:{0.,Quarter,Pi,-Quarter})Lucarne(Lid,FBay(Axle+Compass(A)*168.,A),1506);
        Finial(Lid,Axle+Lift(1800),54,0);
    }

    // ---- Plaza ----------------------------------------------------------

    // Where the far ends of the bunting are made fast.
    int HallHook=INDEX_NONE,KeepHook[2]={INDEX_NONE,INDEX_NONE};

    // Flags on a cord. It goes when either end does, and never blocks anybody.
    void Bunting(int First,int Second,V A,V B,double Sag,int Flags)
    {
        const int Id=Kit.Tether(First,Second);
        if(!Ornate)return;
        auto On=[&](double T){return FMath::Lerp(A,B,T)-Lift(4.*Sag*T*(1.-T));};
        V Cord[17];
        for(int K=0;K<17;++K)Cord[K]=On(K/16.);
        Tube(Id,Cord,[](double){return 1.4;},5,Oak,Oak);
        const V Along=(B-A).GetSafeNormal2D()*11.;
        for(int K=0;K<Flags;++K)
        {
            const V P=On((K+.5)/Flags)-Lift(1);
            const Tone Cloth=K%4==0?Crimson:K%4==1?Linen:K%4==2?Teal:Saffron;
            Shard(Id,P-Along,P+Along,P-Lift(31),Cloth,.5);
            Shard(Id,P+Along,P-Along,P-Lift(31),Cloth,.5);
        }
    }
    int Mast(V Foot,double Tall,double Wind,Tone Cloth)
    {
        const int Id=Panel(Part::Timber,{},150);
        Kit.Block(Id,Foot+Lift(Tall*.5-15.),V(10,10,Tall*.5+15.));
        if(!Ornate)return Id;
        Turned(Id,Foot,-8,26,27,23,Clinker,18);
        Turned(Id,Foot,26,34,23,11,Lime,18);
        Pole(Id,Foot,Foot+Lift(Tall),8,Oak,14);
        for(const double Z:{120.,330.})
            Spun(Id,Foot,{{7.6,Z-1.,Toned(Copper,.7)},{9.8,Z+2.4,Copper},{9.8,Z+13.6,Toned(Copper,1.06)},{7.6,Z+17.,Copper}},14);
        Spun(Id,Foot+Lift(Tall),{{7.8,-3.,Toned(Copper,.7)},{9.4,-1.,Copper},{6.,1.,Copper}},14);
        Ball(Id,Foot+Lift(Tall+9.),V(11.),Gilt,14);
        // The flag is one long wave. Its stripes are yarn, so they are rougher than paint.
        const V D=Compass(Wind),N=Compass(Wind+Quarter),Head=Foot+Lift(Tall-8.);
        auto Hem=[&](double Far,double Up){return Head+D*(9.+Far*37.)+N*(7.*sin(Far*1.35))-Lift(Far*2.+Up*(76.-Far*6.));};
        for(int K=0;K<5;++K)
        {
            Tone Yarn=K%2?Linen:Cloth;
            Yarn.Rough=.95f;
            Sheet(Id,3,1,[&](double U,double W){return Hem(K+U,W);},[&](double,double){return Yarn;},N,true);
        }
        return Id;
    }
    // The town's joke. A kettle that never runs dry.
    void Fountain(V C)
    {
        const int Basin=Panel(Part::Masonry,{},300),Works=Panel(Part::Masonry,{Basin},200);
        for(int J=0;J<4;++J)
            Kit.Solid(Basin,C+Lift(6),V(150.-.1*J,62.1,46),Rust,FQuat(V::UpVector,J*Eighth));
        Kit.Block(Works,C+Lift(126),V(46,46,74));
        if(!Ornate)return;
        for(int J=0;J<8;++J)
        {
            const FBay F(C+Compass(J*Eighth)*150.,J*Eighth);
            Trim(Basin,F,V(-2,-65,Root),V(7,65,14),Footing);
            Niche(Basin,F,0,19,15,36,Honey);
        }
        // The rim is one course of stone with a round nose, mitred at the corners.
        Eightfold(Basin,C,{{149.,45.,Toned(Lime,.74)},{154.4,46.,Toned(Lime,.84)},{156.4,50.,Lime},{156.,55.6,Lime},{153.4,59.6,Lime},{148.,61.,Lime},
            {134.,61.,Lime},{131.,59.6,Lime},{130.,56.,Toned(Lime,.9)},{130.,50.,Toned(Lime,.7)}});
        // Slow rings run out over the water, with a line of foam on two of them.
        Spun(Basin,C,{{141.,53.,Wash(Patina,Deep,.5)},{128.,53.3,Wash(Patina,Deep,.2)},{112.,53.8,Patina},{94.,52.8,Wash(Patina,Deep,.45)},
            {76.,53.8,Patina},{50.,52.8,Wash(Patina,Deep,.6)}},36);
        for(const double R:{76.,112.})
            Spun(Basin,C,{{R+1.9,53.5,Toned(Linen,.86)},{R,55.,Linen},{R-1.9,53.5,Toned(Linen,.86)}},36);
        Octagon(Works,C,50,108,54,46,Brick,false);
        Octagon(Works,C,106,120,58,60,Lime);
        Kettle(Works,C+Lift(120),62,0,Copper);
        // Down from the spout in a bow.
        const V Lip=C+V(103,0,196);
        V Fall[13];
        for(int K=0;K<13;++K)Fall[K]=Bend(Lip-V(5,0,5),Lip+V(9,0,8),Lip+V(23,0,-34),Lip+V(23,0,-144),K/12.);
        Tube(Works,Fall,[](double S){return 5.6-1.7*S;},10,Patina,Wash(Patina,Linen,.6));
        for(int K=0;K<5;++K)Ball(Works,C+V(126,0,54)+Compass(K*1.26)*(9.+K),V(5,5,3),Linen,12);
        for(int J=0;J<4;++J)
        {
            // Each leaf leans in with the brickwork behind it.
            const FBay F(C+Compass(J*Quarter)*51.,J*Quarter);
            Foil(Works,F,[&](V Spot){return F.At(V(Spot.X-.138*Spot.Z,Spot.Y,80.+Spot.Z));},17,Gilt,Honey);
        }
    }
    void Stall(V Foot,double Angle,Tone Stripe,int Wares)
    {
        const int Id=Panel(Part::Timber,{},120);
        const FBay F(Foot,Angle);
        Wall(Id,F,V(-36,-104,-20),V(36,104,80),Oak);
        Kit.Block(Id,F.At(V(-6,0,270)),V(84,122,8),F.Turn);
        if(!Ornate)return;
        Trim(Id,F,V(-43,-111,80),V(46,111,87),Plank);
        for(int K=0;K<5;++K)Plate(Id,F,36.8,-98.+K*40.,-62.+K*40.,10,72,K%2?Linen:Stripe);
        for(const double S:{-1.,1.})for(const double T:{-1.,1.})
            Trim(Id,F,V(T*70.-9.,S*108.-3.,0),V(T*70.-3.,S*108.+3.,258),Oak);
        for(int K=0;K<8;++K)
        {
            const double A=-126.+K*31.5,B=A+31.5;
            Tone Cloth=K%2?Linen:Stripe;
            Cloth.Rough=.95f;
            for(const double S:{-1.,1.})
            {
                // Along the eave the two slopes run in opposite senses.
                const double Y0=S>0.?A:B,Y1=S>0.?B:A,X=S*90.-6.;
                const V Eave0=F.At(V(X,Y0,252)),Eave1=F.At(V(X,Y1,252)),Top0=F.At(V(-6,Y0,296)),Top1=F.At(V(-6,Y1,296));
                // Full between the seams, with a little sag, and a second skin for the shaded side.
                for(const double Low:{0.,2.})
                    Sheet(Id,2,2,[&](double U,double W)
                    {
                        return FMath::Lerp(FMath::Lerp(Eave0,Eave1,W),FMath::Lerp(Top0,Top1,W),U)+Lift(sin(Pi*U)*(6.*W*(1.-W)-2.6)-Low);
                    },[&](double,double W){return Toned(Cloth,(Low>0.?.8:.94)+.36*W*(1.-W));},Lift(Low>0.?-1.:1.));
                Scallop(Id,Eave0-Lift(8),Eave1-Lift(8),8.,10.,K%2?Stripe:Linen);
            }
        }
        // The canvas lies over a ridge pole on two pairs of rafters, and the lantern hangs from that.
        Pole(Id,F.At(V(-6,-125,291.4)),F.At(V(-6,125,291.4)),2.6,Oak,10);
        for(const double S:{-1.,1.})for(const double T:{-1.,1.})
            Pole(Id,F.At(V(T*70.-6.,S*108.,255)),F.At(V(-6,S*108.,290.4)),2.2,Oak,8);
        Lantern(Id,F.At(V(-6,60,290)),12);
        for(int K=0;K<7;++K)
        {
            const double Y=-87.+K*29.;
            const V Spot=F.At(V((K%2?14.:-12.),Y,87));
            if(Wares==0)Pumpkin(Id,Spot+Lift(9),V(14,14,10),K*1.7,K%3==0?Saffron:Flame);
            else if(Wares==1)Kettle(Id,Spot,8.+K%3*3.,Angle+K*.8,K%2?Copper:Gilt);
            else Jar(Id,Spot,8,22.+K%3*7.,K%2?Syrup:Saffron);
        }
    }
    void Cart(V Foot,double Angle)
    {
        const int Id=Panel(Part::Prop,{},100);
        const FBay F(Foot,Angle);
        Kit.Block(Id,F.At(V(0,0,34)),V(70,40,48),F.Turn);
        if(!Ornate)return;
        Trim(Id,F,V(-70,-40,34),V(70,40,42),Oak);
        for(const double S:{-1.,1.})
        {
            Trim(Id,F,V(-70,S*40.-3.,42),V(70,S*40.+3.,70),Teal);
            Trim(Id,F,V(S*70.-3.,-40,42),V(S*70.+3.,40,66),Teal);
            const FBay Wheel(F.At(V(-8,S*47.,31)),Angle+S*Quarter);
            Ring(Id,Wheel,V::ZeroVector,28,4,Oak,24,7);
            Spun(Id,Wheel.Base,{{0.,-4.,Copper},{8.,-3.,Toned(Copper,.7)},{8.,2.,Copper},{5.4,5.4,Toned(Copper,1.1)},{0.,6.4,Copper}},14,Wheel.Turn*Outward());
            for(int K=0;K<3;++K)
            {
                const V D(0,cos(K*Pi/3.),sin(K*Pi/3.));
                Pole(Id,Wheel.At(D*-27.),Wheel.At(D*27.),2.2,Plank,8);
            }
            Pole(Id,F.At(V(66,S*30.,44)),F.At(V(142,S*27.,58)),3,Oak);
        }
        Pole(Id,F.At(V(60,0,36)),F.At(V(66,0,-4)),3.5,Oak);
        for(int K=0;K<8;++K)Pumpkin(Id,F.At(V(-48.+K%4*32.,K<4?-17.:17.,62.+K%3*4.)),V(18,18,14),Angle+K*1.7,K%3==0?Saffron:Flame);
        Pumpkin(Id,F.At(V(2,2,82)),V(20,20,15),Angle+.4,Flame);
    }
    void Square()
    {
        Fountain(V(120,0,0));
        Stall(V(-610,-1010,0),.5,Crimson,0);
        Stall(V(270,1010,0),-1.2,Teal,1);
        Stall(V(-520,-560,0),.25,Saffron,2);
        Maple(V(-130,-740,0),350,31);
        Maple(V(-610,640,0),380,32);
        Maple(V(2230,1230,0),400,33);
        Cart(V(520,1210,0),.7);
        const int Pile=Panel(Part::Prop,{},110);
        Kit.Block(Pile,V(150,1520,32),V(46,46,52));
        Kit.Block(Pile,V(156,1516,112),V(32,32,28));
        Crate(Pile,V(150,1520,0),46,84,0,Pine);
        Crate(Pile,V(156,1516,84),32,56,.12,Plank);
        // Low brickwork on both sides of the road and of the way to the keep.
        for(const double S:{-1.,1.})
        {
            Trough(Panel(Part::Masonry,{},170),V(2070,S*278.-28.,Root),V(2310,S*278.+28.,52),Brick,40+int(S));
            Trough(Panel(Part::Masonry,{},170),V(-880,S*330.-30.,Root),V(-620,S*330.+30.,62),Brick,44+int(S));
        }
        // Bunting between two masts, the keep, the hall and the restaurant.
        int Poles[2]={};
        for(int K=0;K<2;++K)
        {
            const double S=Way(K);
            const V Foot(-300,S*430.,0),Tip=Foot+Lift(588);
            Poles[K]=Mast(Foot,640,.4,K?Crimson:Teal);
            Bunting(Poles[K],KeepHook[K],Tip,V(-1052,S*240.,650),62,14);
            if(K)Bunting(Poles[K],HallHook,Tip,V(892,800,655),110,20);
            else Bunting(Poles[K],Patio[0][1],Tip,V(753,-1100,348),84,18);
        }
        Bunting(Poles[0],Poles[1],V(-300,-430,588),V(-300,430,588),70,14);
    }
    // Beds along the walls, from the island's own instanced plants. No collision, and
    // nothing in a doorway.
    void Bed(V From,V To,int Count,int Seed)
    {
        FRandomStream Wild(Seed);
        for(int K=0;K<Count;++K)
        {
            const V Spot=FMath::Lerp(From,To,(K+.5)/Count)+Compass(Wild.FRandRange(0.f,6.28f))*Wild.FRandRange(0.f,13.f);
            const int Kind=Wild.RandRange(0,3);
            Kit.Site.Canopy.Add(FName(Kind==0?TEXT("Cyclamen"):Kind==1?TEXT("Caltha"):TEXT("Fern")),
                Kit.At(Spot-Lift(3)),Wild.FRandRange(0.f,6.28f),Wild.FRandRange(.62f,1.02f));
        }
    }
    void Planting()
    {
        if(!Ornate)return;
        Bed(V(1742,960,0),V(1742,1860,0),9,61);
        Bed(V(1330,1942,0),V(1650,1942,0),4,62);
        Bed(V(1864,300,0),V(1864,500,0),2,63);
        Bed(V(1864,-500,0),V(1864,-300,0),2,64);
        Bed(V(-1010,250,0),V(-1010,540,0),3,65);
        Bed(V(-1010,-540,0),V(-1010,-250,0),3,66);
        Bed(V(-1250,620,0),V(-1250,950,0),4,67);
        Bed(V(-1080,-1658,0),V(-380,-1658,0),7,68);
        Bed(V(20,-1658,0),V(700,-1658,0),6,69);
        Bed(V(-1200,1658,0),V(-420,1658,0),7,70);
        Bed(V(320,1658,0),V(840,1658,0),5,71);
        Bed(V(-1358,-1620,0),V(-1358,-640,0),8,72);
        Bed(V(800,-1942,0),V(1430,-1942,0),6,73);
        Bed(V(840,-612,0),V(1240,-612,0),4,74);
    }

    // ---- Rooms and routes -----------------------------------------------

    void Rooms()
    {
        // The guard room in the left-hand drum.
        Kit.Chest(V(1560,-545,0),Quarter,INDEX_NONE,TEXT("Gatehouse"));
        Kit.Walk({V(3100,0,0),V(1900,0,0),V(1560,0,0),V(1560,-405,0)});
        // The far shop, straight in under the fire stair.
        Kit.Chest(V(1000,-1800,0),Quarter,INDEX_NONE,TEXT("Exchange"));
        Kit.Walk({V(2800,-1732,0),V(1900,-1732,0),V(1480,-1732,0),V(1250,-1700,0),V(1000,-1660,0)});
        // The weigh hall, by its country door.
        Kit.Chest(V(1370,1230,0),Pi,INDEX_NONE,TEXT("Weigh hall"));
        Kit.Walk({V(1180,2800,0),V(1180,1900,0),V(1180,1400,0),V(1230,1230,0)});
        // The cooperage, by the postern in the right-hand wall.
        Kit.Chest(V(-1545,660,0),Quarter,INDEX_NONE,TEXT("Cooperage"));
        Kit.Walk({V(-200,2800,0),V(-200,1560,0),V(-850,1130,0),V(-1310,1130,0),V(-1545,1130,0),V(-1545,800,0)});
        // The great hall, past the fountain.
        Kit.Chest(V(-1690,400,0),0,INDEX_NONE,TEXT("Keep"));
        Kit.Walk({V(3100,0,0),V(1560,0,0),V(700,0,0),V(150,330,0),V(-450,60,0),V(-1080,0,0),V(-1250,0,0),
            V(-1400,220,0),V(-1480,400,0),V(-1550,400,0)});
        // Behind the kettle bar on the restaurant roof.
        Kit.Chest(V(1050,-750,One),-Quarter,Patio[0][1],TEXT("Exchange"));
        Kit.Walk({V(3100,0,0),V(1560,0,0),V(1250,0,0),V(700,-350,0),V(60,-1050,0),V(60,-1285,0),V(200,-1285,0),
            V(760,-1285,One),V(874,-1285,One),V(874,-890,One),V(1050,-890,One)});
        // The counting room over the weigh hall.
        Kit.Chest(V(1010,1000,One),0,OfficeFloor,TEXT("Weigh hall"));
        Kit.Walk({V(3100,0,0),V(1560,0,0),V(1250,0,0),V(760,480,0),V(760,825,0),V(1545,825,0),V(1545,950,0),
            V(1545,1510,One),V(1545,1660,One),V(1300,1660,One),V(1300,1000,One),V(1150,1000,One)});
        // The high terrace. Up the fire stair, across the roof and through the gatehouse.
        Kit.Chest(V(1000,1200,Two),0,TerraceFloor,TEXT("Weigh hall"));
        Kit.Walk({V(3100,0,0),V(2350,-450,0),V(1915,-850,0),V(1915,-990,0),V(1915,-1550,One),V(1915,-1725,One),
            V(1640,-1725,One),V(1560,-1450,One),V(1560,660,One),V(1545,830,One),V(1545,950,One),V(1545,1510,Two),
            V(1545,1680,Two),V(1250,1680,Two),V(1140,1200,Two)});
        // Under the clock, through the keep. Its back is to the country, so the side over the
        // plaza stays free, and it is well off the way through the room below.
        Kit.Chest(V(-1690,1740,Two),0,ClockFloor,TEXT("Cooperage"));
        Kit.Walk({V(3100,0,0),V(1560,0,0),V(700,0,0),V(150,-330,0),V(-450,-60,0),V(-1080,0,0),V(-1220,0,0),
            V(-1445,-150,0),V(-1490,-400,0),V(-1645,-400,0),V(-1645,-280,0),V(-1645,280,One),V(-1645,400,One),
            V(-1405,400,One),V(-1405,700,One),V(-1635,700,One),V(-1635,860,One),V(-1635,1420,Two),V(-1635,1500,Two),
            V(-1550,1600,Two),V(-1550,1740,Two)});
        // The keep's gallery, over the left-hand wall.
        Kit.Chest(V(-1180,-400,One),Pi,GalleryFloor,TEXT("Keep"));
        Kit.Walk({V(3100,0,0),V(1560,0,0),V(1250,0,0),V(700,-350,0),V(60,-1050,0),V(60,-1285,0),V(200,-1285,0),
            V(760,-1285,One),V(874,-1285,One),V(874,-1786,One),V(-1486,-1786,One),V(-1486,-400,One),V(-1320,-400,One)});
        // The other way to the clock closes the ring. Along the right-hand wall and through
        // the room under the belfry.
        Kit.Walk({V(3100,0,0),V(1560,0,0),V(1250,0,0),V(760,480,0),V(760,825,0),V(1545,825,0),V(1545,950,0),
            V(1545,1510,One),V(1545,1660,One),V(1180,1660,One),V(1000,1780,One),V(-1310,1780,One),V(-1410,1780,One),
            V(-1410,1440,One),V(-1410,700,One),V(-1635,700,One),V(-1635,860,One),V(-1635,1420,Two),V(-1635,1500,Two),
            V(-1550,1600,Two),V(-1550,1740,Two)});
    }

    // A part comes after everything it rests on.
    void Build()
    {
        for(int K=0;K<2;++K)Drum(K);
        Chamber();
        Exchange();
        WeighHall();
        Ramparts();
        Keep();
        Cooperage();
        Tower();
        Square();
        Planting();
        Rooms();
    }
};
}

void Coppergate(FNightLandscape& Site,FVector Origin,double Yaw)
{
    CoppergateArt::FFort(Site,Origin,Yaw).Build();
}
}
