#include "NightLandscape.h"
#include "Misc/App.h"

namespace ShoalArt
{
void Bonbon(FNightLandscape& Site,FVector Origin,double Yaw,int Edition);

namespace BonbonArt
{
using V=FVector;
using Part=ENightPart;
using Paint=Reef::FPaint;

constexpr double Pi=UE_DOUBLE_PI;
// Finished floors above the street: the parlour with its terrace, then the roof.
constexpr double LoftZ=320.,RoofZ=620.;

const Paint Lead(0x432a3d,.5f,.3f),Iron(0x35283f,.42f,.55f),Copper(0xe47c49,.3f,.6f),Gilt(0xffc255,.32f,.5f,.14f);
const Paint Amber(0xffb54a,.32f,.05f,1.f),Rose(0xff8088,.34f,.05f,.8f),Mint(0x7be3c4,.34f,.05f,.6f),Flame(0xff8a36,.4f,.05f,1.6f);
const Paint Oak(0x7d4434,.78f),Honey(0xd99550,.76f),Marble(0xf6eee6,.34f),Plaster(0xffe3bd,.9f),Ivy(0x5b9150,.84f);
const Paint Cassis(0x53253e,.43f),Cherry(0xdb2248,.23f),Melon(0xe96852,.32f),Leaf(0x2f916c,.64f),Lime(0xaeda62,.65f);
const Paint Toffee(0xab5432,.4f,.35f),Foil(0xffdf85,.27f,.46f,.16f),Vanilla(0xfff1c8,.29f,.04f,1.38f);

// One recipe for each plot. The plan never changes, only what is served on it.
struct FRecipe
{
    uint32 Brick,Clinker,Blush,Icing,Enamel,Cloth,Sugar,Treat,Floor;
    double Kiosk[2];
};
// Keep all three base brick paints inside the fired clay range in NightFacade.
constexpr FRecipe Recipes[]={
    {0xb8432e,0x84302b,0xd66b4b,0xfff0d2,0x1f8d86,0xe4405b,0xef3f5b,0xffbb44,0xe6bf8f,{230.,-240.}},
    {0xa63f34,0x712a31,0xc9604d,0xfbe8bd,0x6d3c7a,0x38ab98,0x33b39b,0xff82a5,0xdcae8c,{230.,240.}},
    {0xc55233,0x8d392a,0xe27e50,0xfff4df,0x2d4080,0xf0a23a,0x71382a,0xe53d5f,0xe9c49c,{-350.,-240.}}};

static V Lift(double Z){return V(0.,0.,Z);}
static V Compass(double A){return V(cos(A),sin(A),0.);}
static Paint Shaded(const Paint& Base,double Value)
{
    const float K=float(Value);
    return Paint(FLinearColor(Base.Color.R*K,Base.Color.G*K,Base.Color.B*K,Base.Color.A),Base.Rough,Base.Metal);
}
static Paint Blend(const Paint& A,const Paint& B,double T)
{
    const float K=float(T);
    return Paint(FMath::Lerp(A.Color,B.Color,K),FMath::Lerp(A.Rough,B.Rough,K),FMath::Lerp(A.Metal,B.Metal,K));
}
// Scatter for ornament only, the same on every machine.
static double Chance(int Seed)
{
    uint32 H=uint32(Seed)*0x9e3779b1u;
    H^=H>>15;
    H*=0x85ebca77u;
    H^=H>>13;
    return double(H&0xffffu)/65535.;
}

// One wall. X points out of it, Y runs along it and Z is up.
struct FBay
{
    V Base;
    FQuat Turn;
    FBay(V In,double Angle):Base(In),Turn(V::UpVector,Angle){}
    V At(V Local) const {return Base+Turn.RotateVector(Local);}
    V Out(double Rise=0.) const {return Turn.RotateVector(V(1.,0.,Rise));}
    FBay Moved(V Local) const {FBay Next=*this;Next.Base=At(Local);return Next;}
};
// The head of an opening, centred on its bay.
struct FArch
{
    double Half,Spring,Crown;
    // U runs from 0 to 1 over the arch. Grow is a parallel curve outside it.
    V Spot(const FBay& F,double U,double Grow,double X) const
    {
        return F.At(V(X,(Half+Grow)*cos(Pi*U),Spring+(Crown-Spring+Grow)*sin(Pi*U)));
    }
};
struct FStep {double Half,Z;};
// One ring of a turned piece. The same ring written twice is an edge, where the light and the
// colour may break. Everywhere else both of them run on.
struct FRing {double R,Z;Paint Tone;};
// The section of a band of piped icing, from one foot over the crown to the other, as shares
// of its breadth and of how proud it stands. Every arch, jamb and roundel has it.
constexpr double Piped[5][2]={{0.,-.17},{.07,.84},{.5,1.1},{.93,.84},{1.,-.17}};

struct FBonbon
{
    FNightBuild Kit;
    // Ornament only. No panel, collider, support, socket or walk reads this.
    const bool Ornate;
    const int Look;
    const FRecipe& Recipe;
    const Paint Brick,Clinker,Blush,Icing,Fold,Enamel,Cloth,Sugar,Treat,Tile;

    // Index 0 is the -Y side and 1 the +Y side, or front before back.
    int Front[2]={},Party[2]={},Rear[2]={},Lane[3]={},Pole[2]={},Loft[6]={};
    int UpFront[2]={},UpParty[2]={},UpRear[2]={},UpLane[2]={},UpPole[2]={},Deck[4]={};
    int WingFront[2]={},WingSide[2]={},WingRear[2]={},WingPole=INDEX_NONE,Terrace[4]={};
    int Crest=INDEX_NONE,Lintel=INDEX_NONE;
    // The four faces of the shop. Along them Y is +Y, +X, -Y and then -X.
    const FBay Street{V(380,0,0),0.},Side{V(0,-390,0),-Pi*.5},Back{V(-500,0,0),Pi},Court{V(0,390,0),Pi*.5};

    FBonbon(FNightLandscape& Site,V Origin,double Yaw,int Edition)
        :Kit(Site,Origin,Yaw),Ornate(FApp::CanEverRender()),Look((Edition%3+3)%3),Recipe(Recipes[Look]),
         Brick(Recipe.Brick,.9f),Clinker(Recipe.Clinker,.9f),Blush(Recipe.Blush,.9f),Icing(Recipe.Icing,.78f),
         Fold(Shaded(Icing,.8)),Enamel(Recipe.Enamel,.5f),Cloth(Recipe.Cloth,.84f),Sugar(Recipe.Sugar,.4f),
         Treat(Recipe.Treat,.4f),Tile(Recipe.Floor,.88f){}

    static double Way(int K){return K?1.:-1.;}

    // Structure. Every host and client runs all of these in the same order.
    int Raise(Part Type,std::initializer_list<int> Below={},int Strength=0)
    {
        const int Id=Kit.Panel(Type,Strength);
        for(int On:Below)Kit.RestOn(Id,On);
        return Id;
    }
    void Mass(int Id,V Lo,V Hi,const Paint& Tone){Kit.Solid(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs(),Tone);}
    void Body(int Id,V Lo,V Hi){Kit.Block(Id,(Lo+Hi)*.5,((Hi-Lo)*.5).GetAbs());}

    // Ornament.
    //
    // One soft body over a grid of corners. Spot gives a corner by row and column, and Dye the
    // paint by stripe and row. A stripe is Cuts columns wide. The light is worked out for the
    // grid as one piece before it is cut up, so a stripe is a change of colour and never a
    // fold. With Crisp every stripe is lit by itself and does show an edge. A cell is folded
    // along its shorter diagonal, or a twisted stick would be pinched at every row.
    //
    // It faces columns x rows, or towards Out if that is given. A row that is drawn together
    // into a tip takes a single corner for each stripe.
    template<class FSpot,class FDye>
    void Skin(int Id,int Rows,int Stripes,int Cuts,bool Closed,FSpot&& Spot,FDye&& Dye,V Out=V::ZeroVector,bool Crisp=false)
    {
        if(!Ornate)return;
        const int Cols=Stripes*Cuts,Around=Closed?Cols:Cols+1;
        TArray<V,TInlineAllocator<128>> Grid,Light;
        TArray<bool,TInlineAllocator<32>> Tip;
        for(int J=0;J<=Rows;++J)
        {
            const V Start=Spot(J,0);
            bool Same=true;
            for(int K=0;K<Around;++K)
            {
                Grid.Add(Spot(J,K));
                Same=Same && Grid.Last().Equals(Start,.001);
            }
            Tip.Add(Same);
        }
        auto At=[&](int J,int K){return Grid[J*Around+K%Around];};
        V Sum=V::ZeroVector;
        for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
        {
            Light.Add((At(J+1,K+1)-At(J,K))^(At(J+1,K)-At(J,K+1)));
            Sum+=Light.Last();
        }
        const bool Flip=(Sum|Out)<0.;
        // The cells that meet in a corner light it, the broad ones most of all. Round a tip
        // that is the whole ring.
        auto Lit=[&](int J,int K,int From,int To)
        {
            V N=V::ZeroVector;
            for(int Row=FMath::Max(J-1,0);Row<FMath::Min(J+1,Rows);++Row)
            {
                const int Lo=Tip[J]?(Crisp?From:0):K-1,Hi=Tip[J]?(Crisp?To:Cols)-1:K;
                for(int C=Lo;C<=Hi;++C)
                {
                    if(Crisp && (C<From || C>=To))continue;
                    if(!Closed && (C<0 || C>=Cols))continue;
                    N+=Light[Row*Cols+(C+Cols)%Cols];
                }
            }
            return Kit.Heading.RotateVector((Flip?-N:N).GetSafeNormal(1.e-12,V::UpVector));
        };
        auto& Mesh=Kit.Art(Id);
        TArray<int,TInlineAllocator<32>> Line;
        for(int S=0;S<Stripes;++S)
        {
            const int From=S*Cuts,To=From+Cuts;
            Line.Reset();
            for(int J=0;J<=Rows;++J)
            {
                Line.Add(Mesh.P.Num());
                const Paint Tone=Dye(S,J);
                for(int K=From;K<=(Tip[J]?From:To);++K)Mesh.Vertex(Kit.At(At(J,K)),Lit(J,K,From,To),Tone);
            }
            auto Shut=[&](int A,int B,int D){Mesh.Tri(A,Flip?D:B,Flip?B:D);};
            for(int J=0;J<Rows;++J)for(int C=0;C<Cuts;++C)
            {
                const int A=Line[J]+(Tip[J]?0:C),B=Line[J]+(Tip[J]?0:C+1);
                const int D=Line[J+1]+(Tip[J+1]?0:C+1),E=Line[J+1]+(Tip[J+1]?0:C);
                if(Tip[J] && Tip[J+1])continue;
                if(Tip[J]){Shut(A,E,D);continue;}
                if(Tip[J+1]){Shut(A,D,B);continue;}
                const double Rising=V::DistSquared(At(J,From+C),At(J+1,From+C+1)),Falling=V::DistSquared(At(J,From+C+1),At(J+1,From+C));
                if(Rising<=Falling*1.0001){Shut(A,D,B);Shut(A,E,D);}
                else {Shut(A,E,B);Shut(B,E,D);}
            }
        }
    }
    // A turned piece in one go, from rings listed upward for an outer surface.
    void Spin(int Id,V Foot,int Steps,std::initializer_list<FRing> Rings,FQuat Pose=FQuat::Identity)
    {
        const FRing* Cut=Rings.begin();
        const int Count=int(Rings.size());
        for(int Low=0;Low+1<Count;)
        {
            int High=Low+1;
            while(High+1<Count && (Cut[High].R!=Cut[High+1].R || Cut[High].Z!=Cut[High+1].Z))++High;
            Skin(Id,High-Low,1,Steps,true,[&](int J,int K)
            {
                const FRing& Here=Cut[Low+J];
                return Foot+Pose.RotateVector(Compass(K*2.*Pi/Steps)*Here.R+Lift(Here.Z));
            },[&](int,int J)->const Paint&{return Cut[Low+J].Tone;});
            Low=High+1;
        }
    }
    // A round bar on a smooth way through a few places in one plane. Flat is square to that.
    void Tube(int Id,std::initializer_list<V> Places,V Flat,double R0,double R1,const Paint& Tone,int Sides=8,int Cuts=3)
    {
        const V* Place=Places.begin();
        const int Last=int(Places.size())-1,Rows=Last*Cuts;
        auto Path=[&](int J)
        {
            const double T=double(FMath::Clamp(J,0,Rows))/Cuts;
            const int K=FMath::Min(int(T),Last-1);
            const double U=T-K;
            const V A=Place[FMath::Max(K-1,0)],B=Place[K],D=Place[K+1],E=Place[FMath::Min(K+2,Last)];
            return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*U)*U)*(.5*U);
        };
        Skin(Id,Rows,1,Sides,true,[&](int J,int K)
        {
            const V Run=(Path(J+1)-Path(J-1)).GetSafeNormal();
            const double A=2.*Pi*K/Sides;
            return Path(J)+(Flat*cos(A)+(Run^Flat)*sin(A))*FMath::Lerp(R0,R1,double(J)/Rows);
        },[&](int,int)->const Paint&{return Tone;});
    }
    // A flat patch from three corners or more, in order round it.
    void Plate(int Id,TConstArrayView<V> Rim,V Out,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Light=Kit.Heading.RotateVector(Out.GetSafeNormal());
        V Sum=V::ZeroVector;
        for(const V& Spot:Rim)Mesh.Vertex(Kit.At(Spot),Light,Tone);
        for(int K=1;K+1<Rim.Num();++K)Sum+=(Rim[K]-Rim[0])^(Rim[K+1]-Rim[0]);
        const int Next=(Sum|Out)>0.?1:0;
        for(int K=1;K+1<Rim.Num();++K)Mesh.Tri(First,First+K+Next,First+K+1-Next);
    }
    // A box with its edges and corners eased. A side keeps its own light, so it stays flat and
    // only the narrow arris between two of them turns. It has no more corners than a plain
    // box. With Grain the sides are pieces of their own, as the relief of timber wants them.
    void Eased(int Id,V Middle,V Half,FQuat Pose,double Ease,const Paint& Tone,bool Grain=false)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        const V Core=Half-V(FMath::Min(Ease,.7*Half.GetMin()));
        // Corner K has a bit for each axis, and stands once on each of the three sides there.
        for(int K=0;K<8;++K)
        {
            const V Way(K&1?1.:-1.,K&2?1.:-1.,K&4?1.:-1.);
            for(int Axis=0;Axis<3;++Axis)
            {
                V Spot=Way*Core,Out=V::ZeroVector;
                Spot[Axis]=Way[Axis]*Half[Axis];
                Out[Axis]=Way[Axis];
                Mesh.Vertex(Kit.At(Middle+Pose.RotateVector(Spot)),Kit.Heading.RotateVector(Pose.RotateVector(Out)),Tone);
            }
        }
        // The light tells which way a corner has to be shut.
        auto Shut=[&](int A,int B,int D)
        {
            const V Cross=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            const bool Wrong=(Cross|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.;
            Mesh.Tri(A,Wrong?D:B,Wrong?B:D);
        };
        auto Cell=[&](int A,int B,int D,int E){Shut(A,B,D);Shut(A,D,E);};
        auto Mark=[First](int K,int Axis){return First+3*K+Axis;};
        for(int Axis=0;Axis<3;++Axis)
        {
            // Four arrises run along each axis and join the sides of the other two.
            const int Next=(Axis+1)%3,Last=(Axis+2)%3,T=1<<Axis,U=1<<Next,W=1<<Last;
            for(int Edge:{0,U,W,U|W})Cell(Mark(Edge,Next),Mark(Edge|T,Next),Mark(Edge|T,Last),Mark(Edge,Last));
        }
        for(int K=0;K<8;++K)Shut(Mark(K,0),Mark(K,1),Mark(K,2));
        for(int Axis=0;Axis<3;++Axis)for(int End:{0,1<<Axis})
        {
            const int U=1<<((Axis+1)%3),W=1<<((Axis+2)%3);
            int Rim[]={Mark(End,Axis),Mark(End|U,Axis),Mark(End|U|W,Axis),Mark(End|W,Axis)};
            if(Grain)for(int& Corner:Rim)
            {
                const V Spot=Mesh.P[Corner],Out=Mesh.N[Corner];
                Corner=Mesh.P.Num();
                Mesh.Vertex(Spot,Out,Tone);
            }
            Cell(Rim[0],Rim[1],Rim[2],Rim[3]);
        }
    }
    // Boxes by two corners. A little Ease takes their edges off.
    void Slab(int Id,V Lo,V Hi,const Paint& Tone,double Ease=0.,bool Grain=false)
    {
        const V Middle=(Lo+Hi)*.5,Half=((Hi-Lo)*.5).GetAbs();
        if(Ease>0.)Eased(Id,Middle,Half,FQuat::Identity,Ease,Tone,Grain);
        else if(Ornate)Kit.Box(Id,Middle,Half,Tone);
    }
    void Trim(int Id,const FBay& F,V Lo,V Hi,const Paint& Tone,double Ease=0.,bool Grain=false)
    {
        const V Middle=F.At((Lo+Hi)*.5),Half=((Hi-Lo)*.5).GetAbs();
        if(Ease>0.)Eased(Id,Middle,Half,F.Turn,Ease,Tone,Grain);
        else if(Ornate)Kit.Box(Id,Middle,Half,Tone,F.Turn);
    }
    // A stuffed cushion between two corners, square at its own corners and fullest in the
    // middle.
    void Pad(int Id,V Lo,V Hi,const Paint& Tone)
    {
        static constexpr double Puff[4][2]={{.92,0.},{1.,.42},{.85,.9},{0.,1.12}};
        const V Middle=(Lo+Hi)*.5,Half=(Hi-Lo)*.5;
        Skin(Id,3,1,12,true,[&](int J,int K)
        {
            const double A=(K+.5)*Pi/6.,X=cos(A),Y=sin(A),Square=Puff[J][0]*FMath::Pow(FMath::Pow(X,6.)+FMath::Pow(Y,6.),-1./6.);
            return V(Middle.X+X*Square*Half.X,Middle.Y+Y*Square*Half.Y,FMath::Lerp(Lo.Z,Hi.Z,Puff[J][1]));
        },[&](int,int J){return Shaded(Tone,J==0?.66:J==1?.92:J==2?1.:1.08);});
    }
    // A raised panel on a flat face, like the door of a cupboard.
    void Raised(int Id,const FBay& F,double Y,double Z,double HalfY,double HalfZ,const Paint& Tone,double Proud=2.2)
    {
        auto Mark=[&](int K,double In,double X)
        {
            return F.At(V(X,Y+(K%4==1 || K%4==2?1.:-1.)*(HalfY-In),Z+(K%4>1?1.:-1.)*(HalfZ-In)));
        };
        Face(Id,Mark(0,3.6,Proud),Mark(1,3.6,Proud),Mark(2,3.6,Proud),Mark(3,3.6,Proud),F.Out(),Tone);
        for(int K=0;K<4;++K)Face(Id,Mark(K,0.,.3),Mark(K+1,0.,.3),Mark(K+1,3.6,Proud),Mark(K,3.6,Proud),F.Out(),Tone);
    }
    // A bar from one thing to another. Both of its ends are inside them, so they stay open.
    void Bar(int Id,V From,V To,double R,const Paint& Tone,int Sides=6)
    {
        const V Run=To-From;
        Turned(Id,From,0.,Run.Size(),R,R,Tone,Sides,FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()));
    }
    void Ball(int Id,V Heart,V Size,const Paint& Tone,int Steps=10)
    {
        if(Ornate)Kit.Art(Id).Globe(Kit.At(Heart),Size,Tone,Steps,Kit.Turn());
    }
    // A round sweet that something holds from below. Low is where that lets go of it, in radians
    // from its waist, and nothing under there is drawn. It is in shadow at that end. Pose turns
    // it over, for one that is held from the side or from above.
    void Gumball(int Id,V Heart,V Size,const Paint& Tone,double Low,int Rows,int Steps,FQuat Pose=FQuat::Identity)
    {
        Skin(Id,Rows,1,Steps,true,[&](int J,int K)
        {
            const double A=FMath::Lerp(Low,.5*Pi,double(J)/Rows);
            return Heart+Pose.RotateVector((Compass(K*2.*Pi/Steps)*cos(A)+Lift(sin(A)))*Size);
        },[&](int,int J){return Shaded(Tone,J?1.:.74);});
    }
    void Turned(int Id,V Foot,double Lo,double Hi,double R0,double R1,const Paint& Tone,int Steps=8,FQuat Pose=FQuat::Identity)
    {
        if(Ornate)Kit.Art(Id).Lathe(Kit.At(Foot),Lo,Hi,R0,R1,Tone,Steps,0.,2.*Pi,Kit.Turn(Pose));
    }
    // A flat quad and a flat triangle, turned to face Out whatever their order.
    void Face(int Id,V A,V B,V D,V E,V Out,const Paint& Tone)
    {
        if(!Ornate)return;
        if((((B-A)^(D-A))|Out)<0.)Swap(B,E);
        Kit.Art(Id).Quad(Kit.At(A),Kit.At(B),Kit.At(D),Kit.At(E),Tone);
    }
    void Chip(int Id,V A,V B,V D,V Out,const Paint& Tone)
    {
        if(!Ornate)return;
        if((((B-A)^(D-A))|Out)<0.)Swap(B,D);
        auto& Mesh=Kit.Art(Id);
        A=Kit.At(A);B=Kit.At(B);D=Kit.At(D);
        const V Normal=((B-A)^(D-A)).GetSafeNormal();
        const int K=Mesh.P.Num();
        Mesh.Vertex(A,Normal,Tone);
        Mesh.Vertex(B,Normal,Tone);
        Mesh.Vertex(D,Normal,Tone);
        Mesh.Tri(K,K+2,K+1);
    }
    // Upright paint on a wall, a hair proud of it.
    void Patch(int Id,const FBay& F,double Y0,double Y1,double Z0,double Z1,const Paint& Tone,double Proud=.8)
    {
        Face(Id,F.At(V(Proud,Y0,Z0)),F.At(V(Proud,Y1,Z0)),F.At(V(Proud,Y1,Z1)),F.At(V(Proud,Y0,Z1)),F.Out(),Tone);
    }
    // A sweet or a pane as it leaves the press, from three corners or more in order round it.
    // Its middle is flat and stands Rise over the rim, and light rolls over the slope between
    // them. Share is how far the middle is drawn in. At 1 it is a single point.
    void Pressed(int Id,TConstArrayView<V> Rim,V Out,double Rise,double Share,const Paint& Tone)
    {
        if(!Ornate)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Count=Rim.Num();
        const bool Point=Share>=1.;
        const Paint Edge=Shaded(Tone,.8);
        V Heart=V::ZeroVector,Sum=V::ZeroVector;
        for(const V& Spot:Rim)Heart+=Spot/double(Count);
        for(const V& Spot:Rim)Mesh.Vertex(Kit.At(Spot),Kit.Heading.RotateVector((Out+(Spot-Heart).GetSafeNormal()*.7).GetSafeNormal()),Edge);
        for(int K=0;K<(Point?1:Count);++K)Mesh.Vertex(Kit.At(FMath::Lerp(Rim[K],Heart,Share)+Out*Rise),Kit.Heading.RotateVector(Out),Tone);
        for(int K=0;K<Count;++K)Sum+=(Rim[K]-Heart)^(Rim[(K+1)%Count]-Heart);
        const bool Turn=(Sum|Out)>0.;
        auto Shut=[&](int A,int B,int D){Mesh.Tri(First+A,First+(Turn?D:B),First+(Turn?B:D));};
        for(int K=0;K<Count;++K)
        {
            const int Next=(K+1)%Count;
            Shut(K,Next,Count+(Point?0:Next));
            if(!Point)Shut(K,Count+Next,Count+K);
        }
        for(int K=1;!Point && K+1<Count;++K)Shut(Count,Count+K,Count+K+1);
    }
    // A lozenge of boiled sugar. Heart is a centimetre off the wall, and the edges of the sweet
    // go down to it from there. One that is always Far away is only cut to a low point.
    void Lozenge(int Id,const FBay& F,V Heart,double Wide,double Tall,const Paint& Tone,bool Far=false)
    {
        const V Foot=Heart-V(.8,0.,0.);
        const V Rim[]={F.At(Foot-V(0,Wide,0)),F.At(Foot-V(0,0,Tall)),F.At(Foot+V(0,Wide,0)),F.At(Foot+V(0,0,Tall))};
        const double Proud=1.8+.08*FMath::Min(Wide,Tall);
        if(!Far)
        {
            Pressed(Id,Rim,F.Out(),Proud*.85,.4,Tone);
            return;
        }
        const V Peak=F.At(Foot+V(Proud,0.,0.));
        for(int K=0;K<4;++K)Chip(Id,Rim[K],Rim[(K+1)%4],Peak,F.Out(),Tone);
    }
    // The same, set in a frame of icing that climbs to it from the wall.
    void Stud(int Id,const FBay& F,V Heart,double Wide,double Tall,double StoneWide,double StoneTall,const Paint& Rim,const Paint& Stone,
        bool Far=false)
    {
        auto Mark=[&](int K,double W,double T,double X)
        {
            return F.At(Heart+V(X,K%2?0.:K%4?W:-W,K%2?(K%4==1?-T:T):0.));
        };
        for(int K=0;K<4;++K)
            Face(Id,Mark(K,Wide,Tall,-.8),Mark(K+1,Wide,Tall,-.8),Mark(K+1,StoneWide,StoneTall,1.5),Mark(K,StoneWide,StoneTall,1.5),F.Out(),Rim);
        Lozenge(Id,F,Heart+V(1.6,0.,0.),StoneWide,StoneTall,Stone,Far);
    }

    // A turned body in twisted stripes: sugar sticks, bonbons and the domes. Shape(U) gives
    // the radius and the height from one end to the other. Sag draws the middle of every
    // stripe in, like cloth between two ribs, and leaves both ends round.
    template<class FShape,class FTint>
    void Swirl(int Id,V Foot,FQuat Pose,int Bands,int Rows,double Twist,FShape&& Shape,FTint&& Tint,double Sag=0.)
    {
        Skin(Id,Rows,Bands,2,true,[&](int J,int K)
        {
            const double U=double(J)/Rows;
            const FVector2D Here=Shape(U);
            return Foot+Pose.RotateVector(Compass(K*Pi/Bands+Twist*U)*(Here.X*(K%2?1.-Sag*sin(Pi*U):1.))+Lift(Here.Y));
        },[&](int S,int)->const Paint&{return Tint(S);},V::ZeroVector,Sag>0.);
    }
    void Candy(int Id,V Foot,double Tall,double R,int Rows,const Paint& A,const Paint& B)
    {
        // It never turns by more than twenty degrees from one row to the next.
        Swirl(Id,Foot,FQuat::Identity,6,FMath::Max(Rows,FMath::CeilToInt32(Tall/18.)),Tall*.02,[&](double U){return FVector2D(R,Tall*U);},
            [&](int J)->const Paint&{return J%2?A:B;});
    }
    // How far out column K lies on a stick that was twisted while it was warm. Every stripe is a
    // round strand of three cuts, and the light breaks in the furrow between two of them.
    static double Strand(int K){return K%3?1.:.88;}
    // Such a stick, for the ones that people brush past. The stripes are those of a Candy.
    void Twisted(int Id,V Foot,double Tall,double R,const Paint& A,const Paint& B)
    {
        const int Rows=FMath::CeilToInt32(Tall/18.);
        Skin(Id,Rows,6,3,true,[&](int J,int K)
        {
            const double Up=Tall*J/Rows;
            return Foot+Compass(K*Pi/9.+.02*Up)*(R*Strand(K))+Lift(Up);
        },[&](int S,int)->const Paint&{return S%2?A:B;},V::ZeroVector,true);
    }
    // The gilded head of a sugar stick, spreading to carry what lies on it. A Bare one is closed
    // on top, because a part of it shows past the edge of that.
    void Capital(int Id,V Foot,double R,double Wide,double Tall,bool Bare=false)
    {
        const Paint Dim=Shaded(Gilt,.72);
        Spin(Id,Foot,16,{{R*1.04,0.,Dim},{R*1.22,Tall*.1,Gilt},{R*1.06,Tall*.22,Dim},{FMath::Lerp(R,Wide,.2),Tall*.44,Gilt},
            {FMath::Lerp(R,Wide,.72),Tall*.74,Gilt},{Wide,Tall*.86,Shaded(Gilt,1.12)},{Wide,Tall,Gilt}});
        if(Bare)Spin(Id,Foot,16,{{Wide,Tall-.3,Dim},{0.,Tall-.3,Dim}});
    }
    // A pleated paper frill, open at the wide end. It is one sheet, which shows from both sides.
    void Frill(int Id,V Neck,FQuat Pose,double R0,double R1,double Long,int Pleats,const Paint& A,const Paint& B)
    {
        if(!Ornate)return;
        auto Spot=[&](int Half,bool Rim)
        {
            const double R=Rim?R1*(Half%2?1.:.88):R0,Rise=Rim?Long*(Half%2?1.:.92):0.;
            return Neck+Pose.RotateVector(Compass(Pi*Half/Pleats)*R+Lift(Rise));
        };
        for(int J=0;J<2*Pleats;++J)
        {
            const V Out=Pose.RotateVector(Compass(Pi*(J+.5)/Pleats)*Long-Lift(R1-R0));
            Face(Id,Spot(J,false),Spot(J+1,false),Spot(J+1,true),Spot(J,true),Out,J%2?A:B);
        }
    }
    // The same for the big sweets over the door, where people on the balcony look right into it.
    // The paper fans out of its neck in one curve, which starts and ends Curl off the straight
    // way, in radians. The pleats open as it goes, until every other fold lies in by Deep, a
    // share of the radius. The folds are sharp, and light runs on along each side of a pleat.
    // Dye takes the side, two to a pleat, and the row. The first pleat starts at Phase.
    template<class FDye>
    void Paper(int Id,V Neck,FQuat Pose,double R0,double R1,double Long,double Curl,double Deep,int Pleats,int Rows,double Phase,FDye&& Dye)
    {
        if(!Ornate)return;
        const double Lean=atan2(R1-R0,Long),From=Lean-Curl,Bow=FMath::Sqrt(FMath::Square(R1-R0)+Long*Long)*.5/sin(Curl);
        auto Crease=[&](int J,int K,double Inset)
        {
            const double T=double(J)/Rows,A=From+2.*Curl*T,In=K%2?0.:1.;
            const double Far=R0+Bow*(cos(From)-cos(A)),Up=Bow*(sin(A)-sin(From));
            const double Angle=Phase+Pi*K/Pleats;
            const double Crimp=1.+T*T*(.043*cos(3.*Angle)+.026*sin(5.*Angle));
            return Neck+Pose.RotateVector(Compass(Angle+.25*T*T)*(Far*(1.-In*Deep*FMath::Sqrt(T))-Inset)+Lift(Up*(1.-In*.08*T)*Crimp));
        };
        Skin(Id,Rows,2*Pleats,1,true,[&](int J,int K){return Crease(J,K,0.);},Dye,V::ZeroVector,true);
        // Bronze shadow inside the gathered neck, lit foil on the cut edge.
        const double Thick=FMath::Min(R0*.18,1.8);
        Skin(Id,Rows,2*Pleats,1,true,[&](int J,int K){return Crease(Rows-J,K,Thick);},
            [&](int N,int J){return Blend(J==Rows?Cassis:Toffee,Dye(N,Rows-J),.61*(1.-double(J)/Rows));},V::ZeroVector,true);
        Skin(Id,1,2*Pleats,1,true,[&](int J,int K){return Crease(Rows,K,J*Thick);},
            [&](int,int)->const Paint&{return Foil;},Pose.GetAxisZ(),true);
    }

    // The brick, the icing and the filling of an arch are all cut at the same places, two to
    // each of its nine stones. That is what lets their edges meet.
    static constexpr int Stones=9,Bends=2*Stones;
    // Brickwork over an arch, up to a level line, through the whole wall.
    void Vault(int Id,const FBay& F,const FArch& A,double Top,const Paint& Outer,const Paint& Inner)
    {
        for(int Deep:{0,1})
        {
            const double X=Deep?-28.:0.;
            Skin(Id,1,1,Bends,false,[&](int J,int K)
            {
                const double U=double(K)/Bends;
                return J?F.At(V(X,A.Half*cos(Pi*U),Top)):A.Spot(F,U,0.,X);
            },[&](int,int)->const Paint&{return Deep?Inner:Outer;},F.Out()*(Deep?-1.:1.));
        }
        Skin(Id,1,1,Bends,false,[&](int J,int K){return A.Spot(F,double(K)/Bends,0.,J?-28.:0.);},
            [&](int,int)->const Paint&{return Outer;},-V::UpVector);
    }
    // Striped arch stones. The odd count puts one colour on the crown.
    void Hoop(int Id,const FBay& F,const FArch& A,double Wide,double Proud,const Paint& First,const Paint& Second)
    {
        if(!Ornate)return;
        auto Spot=[&](int J,int K){return A.Spot(F,double(K)/Bends,Piped[J][0]*(Wide+.5)-.5,Piped[J][1]*Proud);};
        Skin(Id,4,Stones,2,false,Spot,[&](int S,int)->const Paint&{return S%2?Second:First;},F.Out());
        // Both feet are closed. Some of them reach out past the jamb below.
        for(int End:{0,Bends})
        {
            const V Foot[]={Spot(0,End),Spot(1,End),Spot(2,End),Spot(3,End),Spot(4,End)};
            Plate(Id,Foot,-V::UpVector,First);
        }
    }
    void Casing(int Id,const FBay& F,const FArch& A,double Sill)
    {
        if(!Ornate)return;
        Trim(Id,F,V(-32,-A.Half-17.,Sill-11.),V(15,A.Half+17.,Sill+1.),Icing,2.6);
        // The jambs have the section of the arch that springs from them.
        for(double S:{-1.,1.})Skin(Id,4,1,1,false,[&](int J,int K)
        {
            return F.At(V(Piped[J][1]*6.,S*(A.Half-.5+Piped[J][0]*14.5),K?A.Spring:Sill));
        },[&](int,int)->const Paint&{return Icing;},F.Out());
        Hoop(Id,F,A,14.,6.,Icing,Sugar);
        // A narrow brass bead catches the light just inside the striped voussoirs.
        // The enamel return is cut to the very same arch on the inside of the room.
        FBay Reveal=F.Moved(V(-28.,0.,0.));
        Reveal.Turn=F.Turn*FQuat(V::UpVector,Pi);
        Hoop(Id,Reveal,A,8.,3.,Fold,Icing);
        Skin(Id,3,1,Bends,false,[&](int J,int K)
        {
            static constexpr double Bead[][2]={{.05,2.2},{.62,6.1},{2.1,7.},{3.3,5.9}};
            return A.Spot(F,double(K)/Bends,Bead[J][0],Bead[J][1]);
        },[&](int,int J)->const Paint&{return J==2?Foil:Gilt;},F.Out());
        for(double S:{-1.,1.})
        {
            const double Post=S*(A.Half+6.8);
            Trim(Id,Reveal,V(-1.,S*A.Half,Sill),V(3.,S*(A.Half+8.),A.Spring),Icing,1.2);
            // Lacquered reeds and metal shoes on the mullions.
            Bar(Id,F.At(V(5.,Post,Sill+7.)),F.At(V(5.,Post,A.Spring-4.)),3.1,Enamel,10);
            for(double Z:{Sill+1.,A.Spring-9.})
                Spin(Id,F.At(V(4.8,Post,Z)),12,{{5.7,0.,Toffee},{6.8,1.5,Gilt},{6.45,3.,Foil},{5.,4.1,Gilt},{4.3,7.6,Gilt},{6.,8.5,Foil},{6.,9.8,Gilt},{0.,9.8,Gilt}});
        }
        Stud(Id,F,V(6.8,0.,A.Crown+8.),12.,11.,7.8,8.,Gilt,Enamel);
        Trim(Id,F,V(13.,-A.Half-10.,Sill-7.8),V(16.2,A.Half+10.,Sill-4.7),Gilt,1.);
    }
    // Two pictures in pâte de verre, fired into the large shop windows. Everything
    // from the first pane to the last drop of frosting shatters with the glass.
    void WindowPicture(int Id,const FBay& F,bool Cakes)
    {
        if(!Cakes)
        {
            // A bouquet of three lollipops with a ribbon at their stems.
            for(int K=-1;K<2;++K)
            {
                const double X=K?5.:8.,Z=K?6.:19.;
                const V Root=F.At(V(X,2.*K,-39.)),Top=F.At(V(X,K*24.,Z));
                Bar(Id,Root,Top,1.9,Cassis,8);
                Bar(Id,Root+F.Out()*1.35,Top+F.Out()*1.35,1.25,Foil,6);
                const V SweetSpot(X,K*24.,Z);
                const double R=K?13.:17.;
                Pinwheel(Id,F,SweetSpot+V(.7,0.,0.),R,8,K?1.25:-1.22,K<0?Sugar:K?Treat:Enamel,Icing,1.45);
                Ring(Id,F,SweetSpot,R,3.8,2.5,12,Cassis,Gilt);
            }
            for(double S:{-1.,1.})
            {
                Tube(Id,{F.At(V(11.,0.,-24.)),F.At(V(11.,S*13.,-18.)),F.At(V(11.,S*20.,-22.)),
                    F.At(V(11.,S*15.,-28.)),F.At(V(11.,0.,-24.))},F.Out(),2.2,2.4,Cherry,7,3);
                Tube(Id,{F.At(V(11.,0.,-24.)),F.At(V(11.,S*8.,-35.)),F.At(V(11.,S*18.,-39.))},F.Out(),2.2,1.36,Cherry,6);
            }
            Ball(Id,F.At(V(11.,0.,-24.)),V(4.8),Gilt,10);
            return;
        }
        // A tiered cake on a footed dish, with a single stemmed cherry.
        auto P=[&](double Y,double Z,double X=6.){return F.At(V(X,Y,Z));};
        const V Base[]={P(-17.,-40.),P(17.,-40.),P(10.,-36.),P(-10.,-36.)};
        Pressed(Id,Base,F.Out(),1.9,.22,Cassis);
        Bar(Id,P(0.,-38.),P(0.,-25.),4.2,Cassis,8);
        const V Dish[]={P(-37.,-22.),P(-22.,-29.),P(22.,-29.),P(37.,-22.)};
        Pressed(Id,Dish,F.Out(),2.3,.21,Enamel);
        Bar(Id,P(-37.,-22.,8.),P(37.,-22.,8.),2.1,Gilt,8);
        for(int J=0;J<2;++J)
        {
            const double W=31.-J*11.,Z=-21.+J*21.;
            const V Tier[]={P(-W,Z),P(W,Z),P(W,Z+18.),P(W-3.,Z+21.),P(3.-W,Z+21.),P(-W,Z+18.)};
            Pressed(Id,Tier,F.Out(),1.8,.17,J?Sugar:Cassis);
            Skin(Id,3,1,20,false,[&](int M,int K)
            {
                const double T=K/20.,Sag=FMath::Square(sin(Pi*K/4.))*(K/4%2?5.:9.);
                return P((2.*T-1.)*W*(M==3?.92:1.04),Z+(M<2?15.5-Sag+M*1.6:M==2?19.:21.),M==0?7.1:M==3?7.5:9.6);
            },[&](int,int M)->const Paint&{return M?Icing:Foil;},F.Out());
        }
        Ball(Id,P(0.,27.,8.),V(5.,7.6,7.5),Cherry,12);
        Tube(Id,{P(0.,32.,8.),P(.7,37.,8.),P(7.,40.,8.)},F.Out(),1.4,.9,Leaf,6);
    }

    // Leaded fanlight over three rolled panes. The colour of the glass becomes
    // warmer toward the light behind it and cooler at the edge of each opening.
    void Harlequin(int Id,const FBay& Pane,const FArch& A,double Sill)
    {
        if(!Ornate)return;
        const bool Show=A.Half>85.;
        const Paint Peach(0xff9854,.28f,.06f,.78f),Lemon(0xffd681,.27f,.04f,1.12f);
        const Paint Border=Look==1?Mint:Rose;
        const Paint Edge=Blend(Border,Enamel,.57);
        const Paint Seam=Blend(Lead,Toffee,.28);
        const double Half=A.Half,Height=A.Spring-Sill;
        for(double S:{-1.,1.})
        {
            FBay F=Pane;
            if(S<0.)F.Turn=Pane.Turn*FQuat(V::UpVector,Pi);
            const V Out=F.Out();
            Patch(Id,F,-Half,Half,Sill,A.Spring,Lead,1.4);
            for(int N=-1;N<2;++N)
            {
                const double W=N?.24:.52,C=N*.76;
                auto Glass=[&](double X,double Y,double H)
                {
                    return F.At(V(X,(C+W*Y)*Half,Sill+H*Height));
                };
                Skin(Id,5,1,4,false,[&](int J,int K)
                {
                    const double T=.016+.968*J/5.,U=.96*(K*.5-1.);
                    return Glass(2.+1.4*sin(Pi*T)*(1.-U*U),U,T);
                },[&](int,int J)
                {
                    static constexpr double Light[6]={.08,.48,.82,1.,.68,.19};
                    return N?Blend(Edge,Border,Light[J]):Blend(Peach,Lemon,Light[J]);
                },Out);
                if(N)
                {
                    const double G=Half*W*.44;
                    Stud(Id,F,V(4.5,C*Half,Sill+.48*Height),G+2.,G*1.68+3.,G,G*1.68,Gilt,Lemon);
                    for(double H:{.23,.73})Lozenge(Id,F,V(4.6,C*Half,Sill+H*Height),G*.45,G*.72,Vanilla);
                    Trim(Id,F,V(1.5,N*Half*.52-1.8,Sill),V(5.2,N*Half*.52+1.8,A.Spring),Seam,1.2);
                }
                // A little oblique streak of reflected sky high on each pane.
                Face(Id,Glass(4.,-.77,.73),Glass(4.,-.77,.81),Glass(4.,-.33,.95),Glass(4.,-.19,.95),Out,Blend(N?Border:Peach,Vanilla,.57));
            }
            if(Show && S>0.)WindowPicture(Id,F.Moved(Lift(Sill+.485*Height)),F.Base.Y>0.);
            else
            {
                Stud(Id,F,V(4.6,0.,Sill+Height*.5),Half*.38,Height*.415,Half*.32,Height*.36,Seam,Border);
                Stud(Id,F,V(9.4,0.,Sill+Height*.5),Half*.23,Height*.265,Half*.18,Height*.21,Gilt,Vanilla);
            }
            Skin(Id,4,Stones,2,false,[&](int J,int K)
            {
                const double U=J*.25;
                return FMath::Lerp(F.At(V(1.8,0.,A.Spring)),A.Spot(F,double(K)/Bends,0.,1.8),U)+Out*(1.6*sin(U*Pi));
            },[&](int N,int J)
            {
                const double U=.5-.5*cos(Pi*.25*J);
                return N%2?Blend(Lemon,Border,U):Blend(Vanilla,Peach,U);
            },Out);
            for(int K=1;K<Stones;++K)
                Bar(Id,F.At(V(3.8,0.,A.Spring)),A.Spot(F,double(K)/Stones,0.,3.8),1.32,Seam,6);
            Trim(Id,F,V(1.1,-Half,A.Spring-2.6),V(5.8,Half,A.Spring+2.6),Seam,1.5);
            const double R=Half*.143;
            Pinwheel(Id,F,V(6.1,0.,A.Spring),R,8,.95,Sugar,Vanilla,1.);
            Ring(Id,F,V(5.4,0.,A.Spring),R,3.6,2.5,12,Gilt,Foil);
        }
    }
    // One window that can be smashed out of its arch. Head is where the lintel
    // starts to stop shots, halfway up the curve.
    int Glaze(int On,const FBay& F,const FArch& A,double Sill,double Head)
    {
        const int Id=Raise(Part::Glass,{On});
        const FBay Pane=F.Moved(V(-14.,0.,0.));
        Kit.Block(Id,Pane.At(Lift((Sill+Head)*.5)),V(2.5,A.Half,(Head-Sill)*.5),Pane.Turn);
        Harlequin(Id,Pane,A,Sill);
        return Id;
    }

    // A cove of shallow flutes, like the paper case of a cake, under a round-nosed cap. From
    // is the lower end of the run. Turn wraps an end round a corner. The pleats are sharp, and
    // each of them runs out from the wall in one curve.
    void Flutes(int Id,const FBay& F,double From,double To,double Lo,double Hi,double Far,int Count,double Turn0,double Turn1)
    {
        if(!Ornate)return;
        static constexpr double Rise[]={0.,.36,.7,1.},Swell[]={0.,.13,.48,1.};
        Skin(Id,3,2*Count,1,false,[&](int J,int K)
        {
            const double Reach=Far*Swell[J];
            return F.At(V(Reach+(K%2?5.:.5),FMath::Lerp(From-Turn0*Reach,To+Turn1*Reach,K/(2.*Count)),FMath::Lerp(Lo,Hi,Rise[J])));
        },[&](int S,int)->const Paint&{return S%2?Fold:Icing;},F.Out(-.6),true);

        // The cap is mitred at a corner, where the next one meets it, and closed elsewhere.
        const double Nose=Far+6.;
        const FVector2D Line[]={{-2.,Hi-1.},{Nose-3.4,Hi-1.},{Nose-.7,Hi+1.},{Nose,Hi+4.},{Nose-.7,Hi+7.},{Nose-3.4,Hi+9.},{-2.,Hi+9.}};
        auto Spot=[&](int J,int K){return F.At(V(Line[J].X,K?To+Turn1*Line[J].X:From-Turn0*Line[J].X,Line[J].Y));};
        Skin(Id,6,1,1,false,Spot,[&](int,int)->const Paint&{return Icing;},F.Out());
        // A rounded lip of poured fondant. The occasional long drop breaks the
        // rhythm of the straight cornice. Pull both ends back inside the mitres.
        const int Drips=FMath::Max(2,(Count+1)/2);
        const double Run=Hi-Lo;
        Skin(Id,6,1,Drips*8,false,[&](int J,int K)
        {
            static constexpr double Lip[][2]={{-5.,.08},{-3.7,.68},{-1.5,.96},{.8,1.},{2.4,.78},{2.2,.34},{-.3,-.1}};
            const double T=double(K)/(Drips*8),Y=FMath::Lerp(From-Turn0*Far+1.,To+Turn1*Far-1.,T);
            const double Swell=FMath::Square(sin(Pi*K/8.));
            const double Width=K/8%3==0?1.15:.74;
            const double Depth=Run*(.07+Width*(.24+.16*cos(1.9*(K/8)+Look))*Swell*Swell);
            return F.At(V(Nose+Lip[J][0],Y,Hi+1.-Depth*Lip[J][1]));
        },[&](int,int J){return J<3?Shaded(Fold,.76+.09*J):Blend(Icing,Marble,J==4?.44:.14);},F.Out());
        Skin(Id,2,1,1,false,[&](int J,int K)
        {
            const double X=Nose+(J==1?1.1:-.94);
            return F.At(V(X,K?To+Turn1*X:From-Turn0*X,Hi+2.2+J*2.3));
        },[&](int,int J)->const Paint&{return J==1?Foil:Gilt;},F.Out());
        for(int K:{0,1})
        {
            if((K?Turn1:Turn0)>0.)continue;
            const V End[]={Spot(0,K),Spot(1,K),Spot(2,K),Spot(3,K),Spot(4,K),Spot(5,K),Spot(6,K)};
            Plate(Id,End,F.Turn.RotateVector(V(0.,K?1.:-1.,0.)),Icing);
        }
    }
    // Sugar-stick coping, striped so that every edge reads from the glider. It is round where a
    // hand or a knee goes over it, and an end that stands free is domed.
    void Coping(int Id,const FBay& F,double From,double To,double Z,double Deep,int Count,const Paint& First,const Paint& Second)
    {
        if(!Ornate)return;
        // Out from the wall and up, from the outer foot over the top to the inner one.
        const FVector2D Line[]={{6.,-5.},{7.2,1.4},{4.6,6.5},{-2.,8.4},{3.-Deep,8.4},{-3.6-Deep,6.5},{-6.2-Deep,1.4},{-5.-Deep,-5.}};
        Skin(Id,7,Count,1,false,[&](int J,int K)
        {
            return F.At(V(Line[J].X,FMath::Lerp(From,To,double(K)/Count),Z+Line[J].Y));
        },[&](int S,int)->const Paint&{return S%2?Second:First;},V::UpVector);
        Face(Id,F.At(V(6,From,Z-5.)),F.At(V(6,To,Z-5.)),F.At(V(-.5,To,Z-5.)),F.At(V(-.5,From,Z-5.)),-V::UpVector,Fold);
        for(int K:{0,1})
        {
            const double Way=K?1.:-1.;
            Skin(Id,2,1,8,true,[&](int J,int C)
            {
                const double Share=J==0?1.:J==1?.86:0.;
                return F.At(V(FMath::Lerp(.5-.5*Deep,Line[C%8].X,Share),(K?To:From)+Way*(J==0?0.:J==1?2.4:3.6),Z+FMath::Lerp(1.4,Line[C%8].Y,Share)));
            },[&](int,int)->const Paint&{return K && Count%2==0?Second:First;},F.Turn.RotateVector(V(0.,Way,0.)));
        }
    }
    // Stray headers, darker or paler than their wall.
    void Speckle(int Id,const FBay& F,double From,double To,double Lo,double Hi,int Count,int Seed)
    {
        if(!Ornate)return;
        for(int J=0;J<Count;++J)
        {
            const double Y=FMath::Lerp(From+18.,To-18.,Chance(Seed*61+J*2));
            const double Z=FMath::FloorToDouble(FMath::Lerp(Lo,Hi-12.,(J+Chance(Seed*61+J*2+1))/Count)/12.)*12.;
            Patch(Id,F,Y-15.,Y+15.,Z+1.,Z+11.,J%3?Clinker:Blush,.7);
            if(J%2)Patch(Id,F,Y+1.,Y+16.,Z+13.,Z+23.,Blush,.7);
        }
    }
    // Plinth and string course line up all the way round the building.
    void Courses(int Id,const FBay& F,double From,double To)
    {
        Trim(Id,F,V(-2,From,-20),V(8,To,24),Clinker);
        Trim(Id,F,V(-1.,From,18.),V(10.,To,25.),Enamel,1.8);
        Trim(Id,F,V(-2.,From,284.),V(7.,To,298.),Icing,2.1);
    }
    // Pale stones wrapped around an outside corner. Ox and Oy point outward.
    void Quoins(int Id,V Corner,double Ox,double Oy,double Lo,double Hi)
    {
        if(!Ornate)return;
        constexpr int Rows=5;
        const double Pitch=(Hi-Lo)/Rows;
        for(int J=0;J<Rows;++J)
        {
            const V Near=Corner+V(-Ox*(J%2?22.:40.),-Oy*(J%2?33.:20.),Lo+J*Pitch+1.);
            Slab(Id,Near,Corner+V(Ox*5.5,Oy*5.5,Lo+(J+1)*Pitch-1.),J%2?Fold:Icing,2.6);
        }
    }

    // Flat paint on one slab of a floor. It is cut along the joints, so a hole
    // in the deck takes only its own share of the pattern. Shape goes round once
    // and names each of its corners once.
    void Inlay(int Id,const FBox2D& Area,double Z,std::initializer_list<FVector2D> Shape,const Paint& Tone)
    {
        if(!Ornate)return;
        TArray<FVector2D,TInlineAllocator<16>> Loop(Shape),Kept;
        for(int Cut=0;Cut<4;++Cut)
        {
            const int Along=Cut/2;
            const double Flip=Cut%2?-1.:1.,Edge=Cut%2?Area.Max[Along]:Area.Min[Along];
            Kept.Reset();
            for(int J=0;J<Loop.Num();++J)
            {
                const FVector2D From=Loop[J],To=Loop[(J+1)%Loop.Num()];
                const double A=(From[Along]-Edge)*Flip,B=(To[Along]-Edge)*Flip;
                if(A>=0.)Kept.Add(From);
                if(A*B<0.)Kept.Add(From+(To-From)*(A/(A-B)));
            }
            Swap(Loop,Kept);
        }
        double Sense=0.;
        for(int J=1;J+1<Loop.Num();++J)Sense+=(Loop[J]-Loop[0])^(Loop[J+1]-Loop[0]);
        if(FMath::Abs(Sense)<4.)return;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const FVector2D& P:Loop)Mesh.Vertex(Kit.At(V(P.X,P.Y,Z)),V::UpVector,Tone);
        for(int J=1;J+1<Loop.Num();++J)
        {
            if(Sense>0.)Mesh.Tri(First,First+J+1,First+J);
            else Mesh.Tri(First,First+J,First+J+1);
        }
    }

    // A cut lozenge of boiled sugar on a cord, in a gilt hoop and cap. It is the lamp of the
    // house. Its six faces are flat, and the edges between them are ground off, so light rolls
    // over them and catches there. Hook is on the ceiling, where the cord ends in a gilt boss.
    void Lamp(int Id,V Hook,double Cord,double R)
    {
        if(!Ornate)return;
        const double Top=Cord+R*1.5;
        const V Heart=Hook-Lift(Top);
        Kit.Kindle(Id,Kit.At(Heart),R,0xffa04a);
        Spin(Id,Heart,8,{{1.3,R*1.5,Iron},{1.3,Top-4.2,Iron},{3.6,Top-3.,Gilt},{4.8,Top,Gilt}});
        // A ring has two corners to each edge, so every other stripe is one of the narrow ones.
        auto Cut=[&](const double (&At)[2],int K)
        {
            const V Here=Compass((K/2)*Pi/3.),Next=Compass((K/2+(K%2?1:-1))*Pi/3.);
            return Heart+FMath::Lerp(Here,Next,.1)*(At[0]*R)+Lift(At[1]*R);
        };
        static constexpr double Under[3][2]={{0.,-1.45},{.15,-1.3},{1.,0.}},Over[2][2]={{1.,0.},{0.,1.5}},Hoop[3][2]={{.89,-.16},{1.11,0.},{.89,.16}};
        const Paint Spark(0xffe9bf,.3f,.05f,1.4f),Warm=Blend(Flame,Spark,.5),Pale=Blend(Amber,Spark,.6),Dim=Shaded(Gilt,.72);
        Skin(Id,2,12,1,true,[&](int J,int K){return Cut(Under[J],K);},[&](int S,int)->const Paint&{return S%2?Flame:Warm;});
        Skin(Id,1,12,1,true,[&](int J,int K){return Cut(Over[J],K);},[&](int S,int)->const Paint&{return S%2?Amber:Pale;});
        Skin(Id,2,1,12,true,[&](int J,int K){return Cut(Hoop[J],K);},[&](int,int J)->const Paint&{return J?Gilt:Dim;});
        Spin(Id,Heart,10,{{R*.27,R*.98,Dim},{R*.56,R*1.06,Gilt},{R*.45,R*1.22,Shaded(Gilt,1.12)},{R*.1,R*1.62,Gilt}});
        // Slender bronze ribs cradle the glowing jewel rather than covering its faces.
        for(int K=0;K<3;++K)
        {
            const double A=K*2.*Pi/3.;
            const V WayOut=Compass(A);
            auto P=[&](double X,double Z){return Heart+(WayOut*X+Lift(Z))*R;};
            Tube(Id,{P(.11,-1.33),P(.81,-.65),P(1.12,.06),P(.94,.61),P(.36,1.13)},
                Compass(A+Pi*.5),R*.06,R*.072,Gilt,5,2);
        }
        Spin(Id,Heart,9,{{0.,-1.73*R,Foil},{R*.18,-1.45*R,Gilt},{R*.22,-1.23*R,Gilt},{0.,-1.18*R,Dim}});
    }
    // A round jar of sweets with a pale shoulder, under a domed lid. One that is Backed stands
    // against a wall on its -X side, and its belly is only there where the room can see it.
    void Jar(int Id,V Foot,double R,double Tall,const Paint& Fill,bool Backed=false)
    {
        const int Steps=Backed?12:16;
        const Paint Heel=Shaded(Fill,.6),Low=Shaded(Fill,.86);
        static constexpr double Belly[3][2]={{.84,0.},{1.,.07},{1.,.68}};
        const int Cuts=Backed?8:Steps;
        Skin(Id,2,1,Cuts,!Backed,[&](int J,int K)
        {
            return Foot+Compass((Backed?K-4:K)*2.*Pi/Steps)*(R*Belly[J][0])+Lift(Tall*Belly[J][1]);
        },[&](int,int J)->const Paint&{return J==0?Heel:J==1?Low:Fill;});
        Spin(Id,Foot,Steps,{{R,Tall*.68,Shaded(Marble,.84)},{R*.94,Tall*.77,Marble},{R*.68,Tall*.85,Marble}});
        Spin(Id,Foot,Steps,{{R*.82,Tall*.83,Toffee},{R*.88,Tall*.865,Foil},{R*.86,Tall*.9,Enamel},
            {R*.52,Tall*.948,Shaded(Enamel,1.15)},{R*.2,Tall*.955,Enamel},{R*.21,Tall*.99,Gilt},{0.,Tall,Foil}});
        if(!Ornate)return;
        // Curved paper label, never a flat floating card. The narrow highlight
        // beside it belongs to the glass and ends short of the rolled shoulder.
        const double Angle=Backed?0.:.28*sin(Foot.Y*.13);
        const double A=Angle-.82;
        Skin(Id,3,1,8,false,[&](int J,int K)
        {
            const double U=K*.25-1.,Z=.38+(J/3.-.5)*(.4-.17*U*U);
            return Foot+Compass(Angle+U*.66)*(R+.4)+Lift(Tall*Z);
        },[&](int,int J)->const Paint&{return J==0 || J==3?Gilt:Icing;});
        Skin(Id,3,1,1,false,[&](int J,int K)
        {
            return Foot+Compass(A+K*.11)*(R+.39)+Lift(Tall*(.13+J*.17));
        },[&](int,int J){return Blend(Fill,Marble,J==1 || J==2?.43:.09);});
        Lozenge(Id,FBay(Foot,Angle),V(R+1.55,0.,Tall*.38),R*.36,Tall*.124,Enamel,true);
    }
    const Paint& Sweet(int K) const {return K%4==0?Sugar:K%4==1?Treat:K%4==2?Mint:Rose;}
    // A sugared leaf, pinched at both ends. Two shells meet along the serrated edges,
    // with a raised vein between the blades. Ahead and Across need not be level.
    void MintLeaf(int Id,V Start,V Reach,V Across,const Paint& Tone)
    {
        if(!Ornate)return;
        const V Faceward=(Across^Reach).GetSafeNormal();
        const double R=Across.Size();
        for(int LeafFace:{0,1})
        {
            Skin(Id,6,1,4,false,[&](int J,int K)
            {
                const double U=J/6.,T=.5*K-1.,Wave=sin(Pi*U);
                const double W=Wave*(1.15-.28*U)*(J%2?1.:.93);
                const double Bend=.38*Wave+.36*U*U,Vein=.46*Wave*(1.-FMath::Abs(T));
                return Start+Reach*U+Across*(T*W)+Faceward*(R*(Bend+(LeafFace?-.32:1.)*Vein));
            },[&](int,int J){return Shaded(Blend(Tone,Lime,.42*J/6.),(LeafFace?.62:1.)*(J?.95:.58));},LeafFace?-Faceward:Faceward);
        }
    }
    // A maraschino pressed into the last twist of cream. Two unequal cheeks and a pit
    // under the stem keep this distinct from the round boiled sweets on the same roof.
    void Maraschino(int Id,V Heart,double R,double Turn)
    {
        if(!Ornate)return;
        static constexpr double Cut[][2]={{.42,-.72},{.77,-.58},{.96,-.26},{1.,.08},{.92,.47},{.7,.76},{.44,.84},{.19,.72},{0.,.59}};
        const V Across=Compass(Turn),Slant=Compass(Turn+Pi*.5);
        const int Steps=R>12.?32:16;
        Skin(Id,8,1,Steps,true,[&](int J,int K)
        {
            const double A=2.*Pi*K/Steps,Lobe=sin(A)*sin(A);
            return Heart+(Compass(A+Turn)*(Cut[J][0]*(1.-.09*Lobe))+
                Lift(Cut[J][1]-.12*Lobe*Cut[J][0]+.04*cos(A)*Cut[J][0]))*R;
        },[&](int,int J){return Blend(Cassis,Blend(Cherry,Melon,J==5?.35:.06),J<2?.36+.23*J:J>6?.56:1.);});
        auto Branch=[&](double Y,double Z){return Heart+(Across*Y+Lift(Z))*R;};
        Tube(Id,{Branch(0.,.56),Branch(.06,1.),Branch(.24,1.37),Branch(.58,1.83)},Slant,R*.115,R*.064,Leaf,7);
        Ball(Id,Branch(.58,1.83),V(R*.084),Lime,8);
        MintLeaf(Id,Branch(.23,1.36),(-Across*1.19+Slant*.23+Lift(.36))*R,(Slant*.4+Lift(.25))*R,Leaf);
        MintLeaf(Id,Branch(.34,1.5),(Across*1.12-Slant*.26-Lift(.35))*R,(-Slant*.43-Lift(.31))*R,Leaf);
    }
    // Two brass curls meet at a piped sugar pearl. A local drawing fits between
    // the adjacent uprights or wraps either side of a central badge.
    void Flourish(int Id,const FBay& F,V Root,double Wide,double Tall,double Gauge,const Paint& Tone)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            auto P=[&](double Y,double Z){return F.At(Root+V(0.,S*Y*Wide,Z*Tall));};
            Tube(Id,{P(0.,0.),P(.27,-.31),P(.58,-.45),P(.88,-.18),P(.96,.26),P(.78,.55),P(.58,.33),P(.64,.12)},
                F.Out(),Gauge,Gauge*.62,Tone,6,2);
            Ball(Id,P(.64,.12),V(Gauge*1.38),Foil,6);
        }
        Ball(Id,F.At(Root),V(Gauge*1.8),Foil,8);
    }
    // A clipped head of ivy. Its leaves lie over one another round a dark middle. Each of them is
    // arched along the rib, and its tip stands off a little. Near is where the next heads are,
    // and a leaf that would be inside one of those is left out.
    void Tuft(int Id,V Heart,double R,int Seed,TConstArrayView<V> Near)
    {
        static constexpr double Core[4][2]={{.4,-.95},{.86,-.3},{.8,.36},{0.,.74}};
        Skin(Id,3,1,10,true,[&](int J,int K){return Heart+(Compass(K*Pi/5.)*Core[J][0]+Lift(Core[J][1]))*R;},
            [&](int,int J){return Shaded(Ivy,J?.6:.42);});
        // From the stalk to the tip: how far along the rib and the edges are, how far the edges
        // are to either side, and how far out the rib and the edges lie. The first three are
        // in radians and the others in radii. Beside the stalk the edges run back a little,
        // which makes a heart of it.
        static constexpr double Blade[4][5]={{-.34,-.34,0.,.9,.9},{-.2,-.38,.34,1.03,.95},{.1,-.02,.31,1.05,.97},{.46,.46,0.,1.06,1.06}};
        static constexpr double Value[4]={.66,.9,1.04,1.2},Height[3]={1.22,.55,-.12};
        // On a small head the lowest row would be down in the box.
        for(int Row=0;Row<(R>14.?3:2);++Row)for(int M=0;M<(Row?6:4);++M)
        {
            const double A=(M+.5*(Row%2))*2.*Pi/(Row?6:4)+.7*Seed,Up=Height[Row],Fresh=.94+.06*((M*2+Row+Seed)%3);
            const V Middle=Compass(A)*cos(Up)+Lift(sin(Up)),Down=Compass(A)*sin(Up)-Lift(cos(Up)),Across=Compass(A+.5*Pi);
            auto Place=[&](const V& Ahead,double Reach){return Heart+V(Ahead.X,Ahead.Y,Ahead.Z*.85)*(R*Reach);};
            bool Hidden=false;
            for(const V& Next:Near)Hidden=Hidden || V::DistSquared(Next,Place(Middle,1.))<FMath::Square(.8*R);
            if(Hidden)continue;
            Skin(Id,3,1,2,false,[&](int J,int K)
            {
                const double Along=Blade[J][K==1?0:1],Off=(K-1)*Blade[J][2];
                return Place((Middle*cos(Along)+Down*sin(Along))*cos(Off)+Across*sin(Off),Blade[J][K==1?3:4]);
            },[&](int,int J){return Shaded(Ivy,Value[J]*Fresh);},Middle);
        }
    }
    // A sugar rose built around an amber pearl. The tips fold back and one side
    // of the petal lies over the next. The smaller inner fan turns the other way.
    void Rosette(int Id,V Heart,V Axis,double R,double Phase,const Paint& Tint)
    {
        if(!Ornate)return;
        const FQuat Tilt=FQuat::FindBetweenNormals(V::UpVector,Axis.GetSafeNormal());
        Gumball(Id,Heart,V(R*.77,R*.77,R*.67),Shaded(Tint,.59),-1.1,3,10,Tilt);
        for(int Row:{0,1})
        {
            const int Count=Row?4:6;
            for(int N=0;N<Count;++N)
            {
                const double Turn=Phase+Row*.72+N*2.*Pi/Count;
                Skin(Id,3,1,4,false,[&](int J,int K)
                {
                    const double U=J/3.,T=.5*K-1.,Roll=1.-T*T;
                    const double A=Turn+T*(.1+.79*U)+(Row?-.28:.28)*U;
                    const double Reach=(.18+U*(.66+.21*Roll))*(Row?.57:1.);
                    const double Up=Row*.31-.06+U*(.97+.19*T)-.44*U*U*U+.1*Roll*U;
                    return Heart+Tilt.RotateVector((Compass(A)*Reach+Lift(Up))*R);
                },[&](int,int J){return Shaded(Blend(Tint,Icing,J==3?(Row?.36:.17):.02),.48+.19*J);},Axis);
            }
        }
        Gumball(Id,Heart+Tilt.RotateVector(Lift(.72*R)),V(.23*R),Foil,-.42,3,8,Tilt);
    }
    // Small, uneven trails of mint spill over the front lip of a window box.
    void WindowMint(int Id,const FBay& F,int Seed)
    {
        if(!Ornate)return;
        const V Across=F.Turn.GetAxisY();
        for(int K:{-1,0,1})
        {
            const double Start=K*53.+8.*cos(Seed+K*1.2);
            const double Long=32.+16.*Chance(51+13*K+Seed);
            auto Mark=[&](double U)
            {
                return F.At(V(33.,Start+6.4*sin(4.1*U+K),395.-Long*U));
            };
            Tube(Id,{Mark(0.),Mark(.26),Mark(.51),Mark(.75),Mark(1.)},F.Out(),1.6,.72,Leaf,5,2);
            for(int J=0;J<6;++J)
            {
                const double U=.03+.18*J,D=J%2?1.:-1.;
                const V Here=Mark(U);
                const V Reach=(Across*(D*(14.-6.*U))+F.Out()*3.-Lift(8.6+J*.7));
                MintLeaf(Id,Here,Reach,Across*(3.7*D)+Lift(4.1),J%3?Leaf:Ivy);
            }
            Rosette(Id,Mark(.15)+F.Out()*2.2,F.Out(.4),K?10.2:13.,1.3*K+Seed,K?Cherry:Treat);
        }
    }
    // Round heads bedded in a box or on a wall. The centres alternate between
    // clipped ivy, boiled sweets and rosettes of spun sugar.
    void Blooms(int Id,V From,V To,int Count,double R)
    {
        if(!Ornate)return;
        static constexpr double Bead[6][3]={{.42,-.79,.58},{.88,-.4,.8},{1.,.05,.95},{.83,.47,1.},{.47,.75,1.05},{0.,.85,1.08}};
        auto Place=[&](int N){return FMath::Lerp(From,To,(N+.5)/Count)+Lift(N%2?R*.35:0.);};
        const int Steps=R>14.?14:12;
        for(int J=0;J<Count;++J)
        {
            const V Heart=Place(J);
            if(J%3==0)
            {
                TArray<V,TInlineAllocator<2>> Near;
                if(J>0)Near.Add(Place(J-1));
                if(J+1<Count)Near.Add(Place(J+1));
                Tuft(Id,Heart,R,J,Near);
                continue;
            }
            if(J%3==2)
            {
                const V Faceward=((To-From).GetSafeNormal()^V::UpVector);
                const V Aim=Faceward*(J%2?.89:.45)+Lift(.7);
                Rosette(Id,Heart,Aim,R*.9,J*1.42,J%2?Treat:Cherry);
                continue;
            }
            const Paint& Tone=Sugar;
            Skin(Id,5,1,Steps,true,[&](int N,int K){return Heart+(Compass(K*2.*Pi/Steps)*Bead[N][0]+Lift(Bead[N][1]))*R;},
                [&](int,int N){return Shaded(Tone,Bead[N][2]);});
        }
    }
    // A low solid board under an open handrail. Only the board stops a shot.
    void Banister(int Flight,V Foot,double Yaw,double Run,double Rise,double Width,std::initializer_list<double> Sides)
    {
        const int Id=Raise(Part::Timber,{Flight},100);
        const FQuat Level(V::UpVector,Yaw),Rake=Level*FQuat(V::RightVector,-atan2(Rise,Run));
        const double Long=FMath::Sqrt(Run*Run+Rise*Rise);
        const Paint Dim=Shaded(Gilt,.72);
        // The rail across and up, from its right foot over the top to the left one. It is worn
        // round by hands, and has a groove along either side for the fingers.
        static constexpr double Worn[11][2]={{2.8,-3.5},{2.9,-1.7},{4.4,-.3},{4.4,1.6},{2.7,3.1},{0.,3.6},
            {-2.7,3.1},{-4.4,1.6},{-4.4,-.3},{-2.9,-1.7},{-2.8,-3.5}};
        for(double S:Sides)
        {
            auto Mark=[&](double U,double Above){return Foot+Level.RotateVector(V(U*Run,S*(Width*.5-4.),U*Rise+Above));};
            Kit.Solid(Id,Mark(.5,24.),V(Long*.5-16.,4.,23.),Enamel,Rake);
            if(!Ornate)continue;
            // The end of the board leans out in front of the lower newel, so its coping does too.
            Eased(Id,Mark(.5-7./Long,49.),V(Long*.5-8.,5.5,3.),Rake,1.7,Icing);
            // The rail goes into a newel at either end, just under its collar.
            Skin(Id,1,1,11,true,[&](int J,int K)
            {
                return Mark(.5,90.)+Rake.RotateVector(V((J?1.:-1.)*(Long*.5-20.),Worn[K][0],Worn[K][1]));
            },[&](int,int)->const Paint&{return Icing;});
            for(int J=0;J<5;++J)
            {
                const double U=FMath::Lerp(.035,.965,J/4.);
                if(J%4)
                {
                    // The board hides the lower half of a baluster.
                    Spin(Id,Mark(U,0.),8,{{3.3,50.,Fold},{3.3,53.4,Icing},{2.2,55.6,Fold},{3.7,65.,Icing},{2.2,80.,Icing},
                        {2.9,83.4,Icing},{2.9,89.,Fold}});
                    continue;
                }
                Eased(Id,Mark(U,42.),V(7.,7.,58.),Level,2.2,Sugar);
                Spin(Id,Mark(U,0.),14,{{5.,99.8,Dim},{7.7,99.2,Dim},{8.8,100.8,Gilt},{8.4,102.6,Shaded(Gilt,1.12)}});
                Gumball(Id,Mark(U,108.),V(11.),Treat,-.77,6,14);
            }
        }
    }
    // Plaster on the inner face of a wall, over a painted dado. A and B are
    // opposite corners of that face and Out is the way it looks.
    void Wash(int Id,V A,V B,V Out,double Dado)
    {
        if(!Ornate)return;
        auto Band=[&](double Lo,double Hi,double Proud,const Paint& Tone)
        {
            if(Hi<=Lo)return;
            const V Off=Out*Proud;
            Face(Id,V(A.X,A.Y,Lo)+Off,V(B.X,B.Y,Lo)+Off,V(B.X,B.Y,Hi)+Off,V(A.X,A.Y,Hi)+Off,Out,Tone);
        };
        Band(A.Z,FMath::Min(Dado,B.Z),.6,Enamel);
        Band(FMath::Max(Dado,A.Z),B.Z,.6,Plaster);
        if(Dado<=A.Z || Dado>=B.Z)return;
        // The rail over it is a moulding, out from the wall and up.
        static constexpr double Rail[4][2]={{.4,-3.4},{1.4,-1.8},{1.6,1.4},{.4,3.4}};
        Skin(Id,3,1,1,false,[&](int J,int K)
        {
            const V& End=K?B:A;
            return V(End.X,End.Y,Dado+Rail[J][1])+Out*Rail[J][0];
        },[&](int,int)->const Paint&{return Icing;},Out);
    }
    // Painted plaques on the blind arches, shaped like porcelain serving plates.
    void Niche(int Id,const FBay& F,const FArch& A,double Sill)
    {
        if(!Ornate)return;
        TArray<V,TInlineAllocator<24>> Blank;
        for(int J=0;J<=Bends;++J)Blank.Add(A.Spot(F,double(J)/Bends,0.,1.4));
        for(double S:{-1.,1.})Blank.Add(F.At(V(1.4,S*A.Half,Sill)));
        Plate(Id,Blank,F.Out(),Blend(Cassis,Enamel,.42));
        Hoop(Id,F,A,13.,5.,Icing,Blush);
        for(double S:{-1.,1.})
        {
            const double Y=S*(A.Half+6.);
            Trim(Id,F,V(-1.,Y-6.,Sill),V(5.,Y+6.,A.Spring),Icing,1.8);
            Bar(Id,F.At(V(4.6,Y,Sill)),F.At(V(4.6,Y,A.Spring)),2.3,Gilt);
        }
        Trim(Id,F,V(-1,-A.Half-15.,Sill-9.),V(9,A.Half+15.,Sill),Icing,2.2);
        const double Z=(Sill+A.Crown)*.5+2.,R=A.Half*.72;
        const V At(1.9,0.,Z);
        const FQuat Pose=FQuat::FindBetweenNormals(V::UpVector,F.Out());
        Spin(Id,F.At(At),36,{{R+6.,-1.,Toffee},{R+8.,3.,Foil},{R,4.6,Gilt},{R,4.6,Fold},{R*.78,2.6,Icing},{0.,2.5,Icing}},Pose);
        if(R>47.)
        {
            const bool CakeSide=F.Base.Y>0.;
            WindowPicture(Id,F.Moved(At),CakeSide);
            Flourish(Id,F,V(2.,0.,Z-R-19.),A.Half*.73,17.,1.9,Foil);
            Stud(Id,F,V(2.6,0.,Z+R+16.),14.,10.,9.,6.,Gilt,Treat);
        }
        else Pinwheel(Id,F,At+V(4.,0.,0.),R*.8,10,1.24,Treat,Sugar,1.35);
    }
    // One lit lozenge let into a blank wall.
    void Drop(int Id,const FBay& F,double Y,double Z,double Wide)
    {
        Stud(Id,F,V(2.,Y,Z),Wide*1.4,Wide*2.1,Wide,Wide*1.5,Icing,Amber);
    }
    // A row of unlit lozenges along a parapet.
    void Frieze(int Id,const FBay& F,double From,double To,int Count)
    {
        if(!Ornate)return;
        const double W=(To-From)/Count;
        const Paint Lacquer=Blend(Enamel,Cassis,.25);
        Trim(Id,F,V(-1.,From,651.),V(2.6,To,704.),Lacquer,1.6);
        for(int J=0;J<Count;++J)
        {
            const double Y=FMath::Lerp(From,To,(J+.5)/Count);
            const double Wide=FMath::Min(W*.38,27.);
            Stud(Id,F,V(3.6,Y,678.),Wide,21.,Wide*.68,13.,Icing,J%2?Treat:Sugar,true);
            if(J)Lozenge(Id,F,V(3.6,Y-W*.5,678.),6.,10.,Gilt,true);
        }
    }
    // A boiled-sugar swirl on a flat face. It is a shallow dome, and its rim goes a little way
    // under the ring round it. The arms turn by no more than twelve degrees between two rows, so
    // that the paint runs in a curve. With a Pull they are strands of sugar, each of them that
    // much higher along its middle, and the light breaks in the furrow between two.
    void Pinwheel(int Id,const FBay& F,V Heart,double R,int Count,double Twist,const Paint& First,const Paint& Second,double Pull=0.)
    {
        const int Cuts=R>40.?5:2;
        const int Rings=FMath::Max(3,FMath::CeilToInt32(FMath::Abs(Twist)/(R>40.?.105:.2)));
        Skin(Id,Rings,Count,Cuts,true,[&](int J,int K)
        {
            const double U=1.-double(J)/Rings,A=2.*K*Pi/(Cuts*Count)+Twist*U,Reach=(R+1.)*U;
            // It is flat at the eye, where the arms meet, and lower again at the ring.
            const double Swell=sin(Pi*(K%Cuts)/Cuts)*Pull*FMath::Min(1.,3.*U)*(1.-.3*U);
            return F.At(Heart+V(.05*R*(1.-U*U)+Swell,cos(A)*Reach,sin(A)*Reach));
        },[&](int S,int J){return Shaded(S%2?Second:First,.78+.25*sin(.5*Pi*J/Rings));},F.Out(),Pull>0.);
    }
    // Lozenges on one shared grid, so they carry on from slab to slab.
    void Diamonds(int Id,const FBox2D& Area,double Z,double Pitch,double R,const Paint& Tone)
    {
        if(!Ornate)return;
        const int J0=int(FMath::FloorToDouble(Area.Min.X/Pitch)),J1=int(FMath::CeilToDouble(Area.Max.X/Pitch));
        const int K0=int(FMath::FloorToDouble(Area.Min.Y/Pitch)),K1=int(FMath::CeilToDouble(Area.Max.Y/Pitch));
        for(int J=J0;J<=J1;++J)for(int K=K0;K<=K1;++K)
        {
            const FVector2D P(J*Pitch,K*Pitch);
            Inlay(Id,Area,Z,{P+FVector2D(R,0.),P+FVector2D(0.,R),P-FVector2D(R,0.),P-FVector2D(0.,R)},Tone);
        }
    }

    // Street level: one shop, open to the street, the patio and the kitchen.
    void Shell()
    {
        const FArch Show{90.,186.,262.},Porch{105.,255.,284.},Arch{100.,252.,284.},Blind{76.,172.,236.};
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Front[K]=Raise(Part::Masonry);
            const FBay F=Street.Moved(V(0,S*250.,0));
            Mass(Id,V(352,S*105.,-20),V(380,S*390.,70),Brick);
            Mass(Id,V(352,S*105.,70),V(380,S*160.,296),Brick);
            Mass(Id,V(352,S*340.,70),V(380,S*390.,296),Brick);
            Body(Id,V(352,S*160.,238),V(380,S*340.,296));
            Vault(Id,F,Show,296.,Brick,Plaster);
            Casing(Id,F,Show,70.);
            Courses(Id,Street,S*105.,S*398.);
            Quoins(Id,V(380,S*390.,0),1.,S,24.,284.);
            Patch(Id,F,-94.,94.,29.,56.,Enamel);
            for(int J=-1;J<2;++J)Lozenge(Id,F,V(1.8,J*60.,42.5),24.,11.,J?Rose:Amber);
            // A sugar stick on each side of the way in, up to the floor of the balcony.
            Trim(Id,Street,V(-30,S*103.5,0),V(5,S*113.,255),Icing,1.6);
            Slab(Id,V(378,S*110.,-20),V(408,S*138.,26),Icing,2.6);
            Twisted(Id,V(393,S*124.,26),252.,10.,Sugar,Icing);
            Capital(Id,V(393,S*124.,278),10.,17.,18.);
            for(int J=0;J<3;++J)
            {
                const double Y0=J?J>1?340.:160.:105.,Y1=J?J>1?362.:340.:160.;
                Wash(Id,V(352,S*Y0,0),V(352,S*Y1,J==1?70.:296.),V(-1,0,0),96.);
            }
            Glaze(Id,F,Show,70.,238.);
        }
        {
            const int Id=Raise(Part::Masonry,{Front[0],Front[1]});
            Body(Id,V(352,-105,270),V(380,105,296));
            Vault(Id,Street,Porch,296.,Brick,Plaster);
            Hoop(Id,Street,Porch,12.,6.,Icing,Enamel);
            Trim(Id,Street,V(-2,-105,284),V(7,105,298),Icing);
        }
        for(int K:{0,1})
        {
            const double X0=K?-500.:-60.,X1=K?-60.:352.;
            const int Id=Party[K]=Raise(Part::Masonry);
            Mass(Id,V(X0,-390,-20),V(X1,-362,296),Brick);
            Courses(Id,Side,K?-508.:-60.,K?-60.:388.);
            Speckle(Id,Side,X0+40.,X1,30.,280.,9,11+K);
            Wash(Id,V(FMath::Max(X0,-472.),-362,0),V(X1,-362,296),V(0,1,0),96.);
            if(K)
            {
                Quoins(Id,V(-500,-390,0),-1.,-1.,24.,284.);
                Niche(Id,Side.Moved(V(0,-280,0)),Blind,62.);
                continue;
            }
            // These climb with the staircase on the other side.
            const FBay Stairwell(V(0,-362,0),Pi*.5);
            for(int J=0;J<3;++J)
            {
                Drop(Id,Side,190.-J*82.,118.+J*50.5,16.);
                Drop(Id,Stairwell,J*82.-190.,118.+J*50.5,16.);
            }
        }
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Rear[K]=Raise(Part::Masonry);
            Mass(Id,V(-500,0,-20),V(-472,S*362.,296),Brick);
            Courses(Id,Back,0.,K?-390.:398.);
            Speckle(Id,Back,K?-362.:0.,K?0.:362.,30.,280.,8,21+K);
            Niche(Id,Back.Moved(V(0,-S*190.,0)),Blind,62.);
            Wash(Id,V(-472,0,0),V(-472,S*362.,296),V(1,0,0),96.);
            if(!K)continue;
            // The jar wall behind the counter.
            Body(Id,V(-472,20,0),V(-440,345,250));
            for(int J=0;J<5;++J)Slab(Id,V(-472,20,J*61.),V(-438,345,J*61.+6.),Honey,.9,true);
            for(double Y:{23.,130.,236.,342.})Slab(Id,V(-472,Y-3.,0),V(-439,Y+3.,250),Honey,.9,true);
            if(Ornate)for(int J=0;J<4;++J)for(int M=0;M<6;++M)
                Jar(Id,V(-454,51.+M*52.6,J*61.+6.),15.,42.-(J+M)%3*5.,Sweet(J*5+M*3),true);
        }
        constexpr double Posts[3][2]={{260.,352.},{-130.,60.},{-500.,-330.}};
        for(int K=0;K<3;++K)
        {
            const double X0=Posts[K][0],X1=Posts[K][1];
            const int Id=Lane[K]=Raise(Part::Masonry);
            Mass(Id,V(X0,362,-20),V(X1,390,296),Brick);
            Wash(Id,V(FMath::Max(X0,-472.),362,0),V(X1,362,296),V(0,-1,0),96.);
            if(K)Wash(Id,V(X0,390,0),V(FMath::Min(X1,12.),390,296),V(0,1,0),96.);
        }
        Courses(Lane[0],Court,-388.,-260.);
        Courses(Lane[1],Court,-60.,-40.);
        Slab(Lane[0],V(259,360,0),V(268,394,252),Icing,1.6);
        Slab(Lane[1],V(52,360,0),V(61,394,252),Icing,1.6);
        Slab(Lane[1],V(-131,360,0),V(-122,392,252),Icing,1.6);
        Slab(Lane[2],V(-338,360,0),V(-329,392,252),Icing,1.6);
        {
            const int Id=Raise(Part::Masonry,{Lane[0],Lane[1]});
            const FBay F=Court.Moved(V(0,-160,0));
            Body(Id,V(60,362,270),V(260,390,296));
            Vault(Id,F,Arch,296.,Brick,Plaster);
            Hoop(Id,F,Arch,12.,6.,Icing,Enamel);
            Trim(Id,F,V(-2,-100,284),V(7,100,298),Icing);
        }
        {
            const int Id=Lintel=Raise(Part::Masonry,{Lane[1],Lane[2]});
            Body(Id,V(-330,362,270),V(-130,390,296));
            Vault(Id,Court.Moved(V(0,230,0)),Arch,296.,Plaster,Plaster);
            Hoop(Id,Court.Moved(V(0,230,0)),Arch,11.,5.,Icing,Treat);
            Hoop(Id,FBay(V(-230,362,0),-Pi*.5),Arch,11.,5.,Icing,Treat);
        }
        for(int K:{0,1})
        {
            const V Foot(K?-300.:120.,-172.,0.);
            const int Id=Pole[K]=Raise(Part::Timber);
            Body(Id,Foot+V(-12,-12,-20),Foot+V(12,12,296));
            Slab(Id,Foot+V(-16,-16,-20),Foot+V(16,16,10),Enamel,2.6);
            Twisted(Id,Foot+Lift(10.),264.,11.5,Sugar,Icing);
            // It reaches out past the floor above, over the stair.
            Capital(Id,Foot+Lift(274.),11.5,20.,22.,true);
        }
    }
    // A raised ring of striped stones around a roundel.
    void Ring(int Id,const FBay& F,V Heart,double R,double Wide,double Proud,int Count,const Paint& First,const Paint& Second)
    {
        // Two cuts to a stone.
        constexpr int Cuts=2;
        Skin(Id,4,Count,Cuts,true,[&](int J,int K)
        {
            const double A=K*2.*Pi/(Count*Cuts),Reach=R+Piped[J][0]*Wide;
            return F.At(Heart+V(Piped[J][1]*Proud,cos(A)*Reach,sin(A)*Reach));
        },[&](int S,int)->const Paint&{return S%2?Second:First;},F.Out());
    }

    // The parlour floor in six slabs, with a rail around the stairwell.
    void Floors()
    {
        constexpr double Spans[6][4]={{150.,362.,-372.,0.},{150.,362.,0.,372.},{-90.,150.,-184.,372.},
            {-314.,-90.,-184.,372.},{-482.,-314.,-372.,0.},{-482.,-314.,0.,372.}};
        const int Under[6][3]={{Front[0],Party[0],Pole[0]},{Front[1],Lane[0],Lane[0]},{Lane[1],Pole[0],Pole[1]},
            {Lintel,Lane[1],Pole[1]},{Rear[0],Party[1],Party[1]},{Rear[1],Lane[2],Lane[2]}};
        for(int K=0;K<6;++K)
        {
            const double X0=Spans[K][0],X1=Spans[K][1],Y0=Spans[K][2],Y1=Spans[K][3];
            const int Id=Loft[K]=Raise(Part::Floor,{Under[K][0],Under[K][1],Under[K][2]});
            Mass(Id,V(X0,Y0,LoftZ-24.),V(X1,Y1,LoftZ),Tile);
            if(!Ornate)continue;
            for(int J=0;J<3;++J)
            {
                const double X=FMath::Lerp(X0,X1,(J+.5)/3.);
                Slab(Id,V(X-7.,Y0+4.,LoftZ-35.),V(X+7.,Y1-4.,LoftZ-23.),Honey);
            }
            const FBox2D Room(FVector2D(FMath::Max(X0,-472.),FMath::Max(Y0,-362.)),FVector2D(FMath::Min(X1,352.),FMath::Min(Y1,362.)));
            Diamonds(Id,Room,LoftZ+.7,103.,35.,Blush);
        }
        const int Id=Raise(Part::Timber,{Loft[2],Loft[3],Loft[0]});
        Mass(Id,V(-288,-184,LoftZ),V(108,-176,LoftZ+88.),Enamel);
        Mass(Id,V(132,-184,LoftZ),V(158,-176,LoftZ+88.),Enamel);
        Mass(Id,V(150,-362,LoftZ),V(158,-184,LoftZ+88.),Enamel);
        Slab(Id,V(-288,-187,LoftZ+84.),V(108,-173,LoftZ+91.),Icing,2.2);
        Slab(Id,V(132,-187,LoftZ+84.),V(161,-173,LoftZ+91.),Icing,2.2);
        Slab(Id,V(147,-362,LoftZ+84.),V(161,-187,LoftZ+91.),Icing,2.2);
        for(double Out:{-1.,1.})
        {
            const FBay Long(V(0.,-180.+Out*4.,0.),Out*Pi*.5),Short(V(154.+Out*4.,0.,0.),Out>0.?0.:Pi);
            for(int J=0;J<6;++J)Lozenge(Id,Long,V(1.,Out*(255.-J*66.),LoftZ+42.),25.,30.,J%2?Treat:Icing);
            for(int J=0;J<3;++J)Lozenge(Id,Short,V(1.,Out*(J*56.-329.),LoftZ+42.),22.,30.,J%2?Treat:Icing);
        }
    }

    // The upper walls. Each has the wall below and its own floor under it.
    void Storey()
    {
        constexpr double Dado=LoftZ+72.;
        const FArch High{78.,494.,562.},Small{66.,500.,562.};
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=UpFront[K]=Raise(Part::Masonry,{Front[K],Loft[K]});
            const FBay F=Street.Moved(V(0,S*250.,0));
            Mass(Id,V(352,S*80.,296),V(380,S*390.,400),Brick);
            Mass(Id,V(352,S*80.,400),V(380,S*172.,596),Brick);
            Mass(Id,V(352,S*328.,400),V(380,S*390.,596),Brick);
            Body(Id,V(352,S*172.,544),V(380,S*328.,596));
            Vault(Id,F,High,596.,Brick,Plaster);
            Casing(Id,F,High,400.);
            Quoins(Id,V(380,S*390.,0),1.,S,302.,584.);
            Trim(Id,Street,V(-30,S*78.5,LoftZ),V(5,S*90.,552),Icing,1.6);
            // The pier beside the balcony door is each shop's own.
            const FBay Pier=Street.Moved(V(0.,S*124.,478.));
            if(Look==0)
            {
                for(int J=-1;J<2;++J)Lozenge(Id,Pier,V(1.5,0.,J*50.),16.,23.,J?Treat:Enamel);
            }
            else if(Look==1)
            {
                Pinwheel(Id,Pier,V(1.5,0.,0.),23.,8,S,Treat,Icing,1.2);
                Ring(Id,Pier,V(0.),23.,6.,4.,10,Gilt,Enamel);
            }
            else
            {
                Twisted(Id,Pier.At(V(9.,0.,-58.)),116.,8.,Treat,Icing);
                // The knobs that hold it are let into the wall.
                for(double End:{-62.,62.})
                    Gumball(Id,Pier.At(V(9.,0.,End)),V(11.),Gilt,-.96,7,16,FQuat::FindBetweenNormals(V::UpVector,Pier.Out()));
            }
            // Boiled sweets and ivy in the window box.
            Slab(Id,V(378,S*250.-81.,369),V(409,S*250.+81.,394),Enamel,2.4);
            Slab(Id,V(376,S*250.-84.,390),V(413,S*250.+84.,397),Icing,2.2);
            Blooms(Id,V(395,S*250.-72.,400),V(395,S*250.+72.,400),9,10.);
            WindowMint(Id,F,Look*2+K);
            Wash(Id,V(352,S*80.,LoftZ),V(352,S*172.,596),V(-1,0,0),Dado);
            Wash(Id,V(352,S*172.,LoftZ),V(352,S*328.,400),V(-1,0,0),Dado);
            Wash(Id,V(352,S*328.,LoftZ),V(352,S*362.,596),V(-1,0,0),Dado);
            Glaze(Id,F,High,400.,544.);
        }
        for(int K:{0,1})
        {
            const double X0=K?-500.:-60.,X1=K?-60.:352.;
            const int Id=UpParty[K]=Raise(Part::Masonry,{Party[K],Loft[K?4:0]});
            const FBay Inner(V(0,-362,0),Pi*.5);
            Mass(Id,V(X0,-390,296),V(X1,-362,596),Brick);
            Speckle(Id,Side,X0+40.,X1,310.,575.,9,31+K);
            Wash(Id,V(FMath::Max(X0,-472.),-362,296),V(X1,-362,596),V(0,1,0),Dado);
            if(K)
            {
                Quoins(Id,V(-500,-390,0),-1.,-1.,302.,584.);
                for(int J=0;J<3;++J)
                {
                    Drop(Id,Side,-164.-J*82.,336.+J*50.5,16.);
                    Drop(Id,Inner,164.+J*82.,336.+J*50.5,16.);
                }
                continue;
            }
            // The whole trade in one roundel, for anyone coming up the lane.
            const V Heart(0.,150.,446.);
            Pinwheel(Id,Side,Heart+V(2.,0.,0.),84.,12,1.1,Sugar,Icing,3.);
            Ring(Id,Side,Heart,84.,15.,7.,16,Icing,Treat);
            for(double S:{-1.,1.})
            {
                auto P=[&](double Y,double Z){return Side.At(Heart+V(3.,S*Y,Z));};
                Tube(Id,{P(52.,-80.),P(103.,-67.),P(154.,-42.),P(157.,8.),P(132.,26.),P(112.,10.),P(119.,-10.)},
                    Side.Out(),5.4,3.5,Gilt,9,4);
                Tube(Id,{P(154.,-41.),P(184.,-6.),P(166.,51.),P(118.,83.),P(52.,80.)},Side.Out(),3.2,6.,Icing,8);
                Ball(Id,P(119.,-10.),V(8.),Treat,12);
                Stud(Id,Side,Heart+V(2.,S*122.,51.),13.,19.,8.,13.,Foil,Sugar);
            }
            Pinwheel(Id,Inner,V(2.,-246.,470.),46.,10,1.1,Treat,Icing,1.4);
            Ring(Id,Inner,V(0.,-246.,470.),46.,9.,4.,12,Honey,Enamel);
        }
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=UpRear[K]=Raise(Part::Masonry,{Rear[K],Loft[4+K]});
            const FBay F=Back.Moved(V(0,-S*180.,0));
            Mass(Id,V(-500,0,296),V(-472,S*362.,400),Brick);
            Mass(Id,V(-500,0,400),V(-472,S*114.,596),Brick);
            Mass(Id,V(-500,S*246.,400),V(-472,S*362.,596),Brick);
            Body(Id,V(-500,S*114.,544),V(-472,S*246.,596));
            Vault(Id,F,Small,596.,Brick,Plaster);
            Casing(Id,F,Small,400.);
            Speckle(Id,Back,K?-362.:0.,K?0.:362.,304.,392.,4,51+K);
            Wash(Id,V(-472,0,LoftZ),V(-472,S*114.,596),V(1,0,0),Dado);
            Wash(Id,V(-472,S*114.,LoftZ),V(-472,S*246.,400),V(1,0,0),Dado);
            Wash(Id,V(-472,S*246.,LoftZ),V(-472,S*362.,596),V(1,0,0),Dado);
            Glaze(Id,F,Small,400.,544.);
        }
        {
            const int Id=UpLane[0]=Raise(Part::Masonry,{Lane[0],Lane[1],Loft[1]});
            const FBay F=Court.Moved(V(0,-190,0));
            Mass(Id,V(20,362,296),V(352,390,400),Brick);
            Mass(Id,V(20,362,400),V(124,390,596),Brick);
            Mass(Id,V(256,362,400),V(352,390,596),Brick);
            Body(Id,V(124,362,544),V(256,390,596));
            Vault(Id,F,Small,596.,Brick,Plaster);
            Casing(Id,F,Small,400.);
            Speckle(Id,Court,-352.,-50.,304.,392.,5,61);
            Slab(Id,V(11,360,LoftZ),V(21,395,552),Icing,1.6);
            Wash(Id,V(20,362,LoftZ),V(124,362,596),V(0,-1,0),Dado);
            Wash(Id,V(124,362,LoftZ),V(256,362,400),V(0,-1,0),Dado);
            Wash(Id,V(256,362,LoftZ),V(352,362,596),V(0,-1,0),Dado);
            Glaze(Id,F,Small,400.,544.);
        }
        {
            const int Id=UpLane[1]=Raise(Part::Masonry,{Lane[2],Loft[5],Loft[3]});
            Mass(Id,V(-500,362,296),V(-140,390,596),Brick);
            Speckle(Id,Court,150.,490.,330.,575.,8,71);
            Slab(Id,V(-141,360,LoftZ),V(-131,395,552),Icing,1.6);
            Wash(Id,V(-472,362,LoftZ),V(-140,362,596),V(0,-1,0),Dado);
            Niche(Id,Court.Moved(V(0,430,0)),FArch{42.,462.,506.},382.);
        }
        for(int K:{0,1})
        {
            const V Foot(K?-300.:120.,-172.,LoftZ);
            const int Id=UpPole[K]=Raise(Part::Timber,{Loft[K?3:2]});
            Body(Id,Foot+V(-12,-12,0),Foot+V(12,12,276));
            Slab(Id,Foot+V(-15,-15,0),Foot+V(15,15,10),Enamel,2.4);
            Twisted(Id,Foot+Lift(10.),246.,11.5,Sugar,Icing);
            Capital(Id,Foot+Lift(256.),11.5,20.,20.);
        }
    }
    // A striped sweet on a gilded cup. On the skyline the sugar has been
    // pulled into a flame and twisted back over the tip of the gable.
    void Finial(int Id,V Foot,double R,bool Skyline=false)
    {
        if(!Ornate)return;
        if(Skyline)Spin(Id,Foot,14,{{0.,R*-.42,Shaded(Fold,.8)},{R*.95,R*-.2,Fold}});
        Spin(Id,Foot,14,{{R*.95,R*-.2,Fold},{R*.92,R*.13,Icing},{R*.6,R*.36,Icing},{R*.42,R*.5,Fold},
            {R*.42,R*.5,Shaded(Gilt,.7)},{R*.5,R*.68,Gilt},{R*.69,R*.87,Shaded(Gilt,1.12)},{R*.58,R*.96,Gilt}});
        if(Skyline || R>15.)
        {
            const double High=Skyline?3.56:2.73;
            const V Along=V(.24,Foot.Y>0.?-.74:.74,0.);
            Skin(Id,13,8,3,true,[&](int J,int K)
            {
                const double T=J/13.,A=2.*Pi*K/24.+1.85*T;
                const double Bowl=(.52*(1.-T)+1.13*sin(Pi*T)*(1.-T*.63))*(K%3?1.:.87);
                return Foot+(Along*(T*T*T)+Compass(A)*Bowl+Lift(.87+High*T))*R;
            },[&](int N,int J){return Shaded(N%2?Icing:Sugar,J?.89+.19*J/13.:.58);},V::ZeroVector,true);
            Ball(Id,Foot+(Along+Lift(.84+High))*R,V(R*.18),Foil,8);
            return;
        }
        Swirl(Id,Foot+Lift(R*1.7),FQuat::Identity,8,6,.75,[&](double U)
        {
            const double A=Pi*FMath::Lerp(.18,1.,U);
            return FVector2D(R*sin(A),-R*cos(A));
        },[&](int J)->const Paint&{return J%2?Icing:Sugar;});
    }
    // The roof is a sign as well. It is drawn to be read from the glider.
    void Mosaic(int Id,const FBox2D& Area)
    {
        if(!Ornate)return;
        constexpr double Z=RoofZ+.8;
        if(Look==2)
        {
            Diamonds(Id,Area,Z,152.,75.,Treat);
            Diamonds(Id,Area,Z+.5,152.,34.,Icing);
            return;
        }
        // The wider spiral of the two takes more cuts to be a curve.
        constexpr int Arms=16;
        const int Rows=Look?12:8;
        const double Twist=Look?.3:.1;
        // All four slabs meet at the eye of the swirl. A place is given by turns round it and by
        // how far out it lies. Every quarter turn falls right on the joint between two slabs and
        // not a hair beside it, so a corner there is shared by both and is never cut twice.
        const FVector2D Eye(-60.,0.);
        auto Spot=[&](double Round,double R)
        {
            const int Quarter=FMath::RoundToInt32(4.*Round);
            const double Off=Round-.25*Quarter,A=FMath::Abs(Off)<1.e-9?0.:2.*Pi*Off;
            const FVector2D Ray(cos(A),sin(A));
            return Eye+(Quarter&1?FVector2D(-Ray.Y,Ray.X):Ray)*(Quarter&2?-R:R);
        };
        auto Mark=[&](int Arm,int Row)
        {
            const double U=double(Row)/Rows;
            return Spot(double(Arm)/Arms+Twist*U,284.*U);
        };
        for(int J=0;J<Arms;++J)
        {
            const Paint& Tone=(Look?J/2:J)%2?Icing:Look?Treat:Sugar;
            // An arm starts as one triangle, and all sixteen of them fan out from the eye.
            Inlay(Id,Area,Z,{Eye,Mark(J+1,1),Mark(J,1)},Tone);
            for(int K=1;K<Rows;++K)Inlay(Id,Area,Z,{Mark(J,K),Mark(J+1,K),Mark(J+1,K+1),Mark(J,K+1)},Tone);
            for(int K=0;K<4;++K)
            {
                const double Lo=(J+.25*K)/Arms,Hi=Lo+.25/Arms;
                Inlay(Id,Area,Z+.5,{Spot(Lo,276.),Spot(Hi,276.),Spot(Hi,304.),Spot(Lo,304.)},K/2?Enamel:Icing);
            }
        }
    }

    // The false front over the door. Its outline is what tells the three
    // shops apart from the far end of the street.
    void Gable()
    {
        static constexpr FStep Bell[9]={{150.,716.},{150.,730.},{127.,742.},{104.,772.},{94.,806.},{84.,830.},{58.,856.},{26.,870.},{2.,873.}};
        static constexpr FStep Crow[9]={{150.,716.},{150.,748.},{112.,748.},{112.,790.},{74.,790.},{74.,832.},{38.,832.},{38.,872.},{2.,872.}};
        static constexpr FStep Ogee[9]={{150.,716.},{150.,728.},{116.,742.},{84.,770.},{58.,806.},{38.,840.},{18.,876.},{6.,904.},{2.,906.}};
        static constexpr FStep Cores[3][3]={{{100.,800.},{66.,846.},{0.,846.}},{{112.,790.},{74.,832.},{38.,872.}},{{92.,760.},{50.,810.},{24.,856.}}};
        const int Id=Crest=Raise(Part::Masonry,{UpFront[0],UpFront[1]});
        Body(Id,V(352,-80,582),V(380,80,596));
        Mass(Id,V(352,-150,596),V(380,150,716),Brick);
        double Base=716.;
        for(const FStep& Core:Cores[Look])
        {
            if(Core.Half>0.)Body(Id,V(352,-Core.Half,Base),V(380,Core.Half,Core.Z));
            Base=Core.Z;
        }
        const FArch Head{80.,546.,581.};
        Vault(Id,Street,Head,596.,Brick,Plaster);
        Hoop(Id,Street,Head,12.,6.,Icing,Sugar);
        Flutes(Id,Street,-150.,150.,588.,640.,24.,15,0.,0.);
        if(!Ornate)return;
        const FStep* Line=Look==0?Bell:Look==1?Crow:Ogee;
        if(Look==1)for(int J=0;J<8;++J)
        {
            // Crow steps are square, and stay so.
            const FStep A=Line[J],B=Line[J+1];
            for(double S:{-1.,1.})
            {
                const double X=S>0.?380.:352.;
                if(B.Z>A.Z+.5)Face(Id,V(X,-A.Half,A.Z),V(X,A.Half,A.Z),V(X,B.Half,B.Z),V(X,-B.Half,B.Z),V(S,0,0),Brick);
                const V From(366.,S*A.Half,A.Z),To(366.,S*B.Half,B.Z),Span=To-From;
                Eased(Id,(From+To)*.5,V(21.,Span.Size()*.5+3.,5.),FQuat(V::ForwardVector,atan2(Span.Z,Span.Y)),1.8,J%2?Icing:Sugar);
            }
        }
        else
        {
            // The other two sweep through their places in one curve, four cuts to a stripe.
            constexpr int Cuts=4,Rows=8*Cuts;
            auto Edge=[&](int K)
            {
                const double T=double(FMath::Clamp(K,0,Rows))/Cuts;
                const int J=FMath::Min(int(T),7);
                const double U=T-J;
                auto Place=[&](int N){const FStep& At=Line[FMath::Clamp(N,0,8)];return FVector2D(At.Half,At.Z);};
                const FVector2D A=Place(J-1),B=Place(J),D=Place(J+1),E=Place(J+2);
                return B+((D-A)+((A*2.-B*5.+D*4.-E)+((B-D)*3.+E-A)*U)*U)*(.5*U);
            };
            // Along the wall is how far it reaches to either side, and up how proud the coping is.
            static constexpr double Roll[7][2]={{-21.,-5.},{-22.4,1.},{-18.5,5.2},{0.,6.4},{18.5,5.2},{22.4,1.},{21.,-5.}};
            for(double S:{-1.,1.})
            {
                Skin(Id,Rows,1,1,false,[&](int J,int K)
                {
                    const FVector2D At=Edge(J);
                    return V(S>0.?380.:352.,K?At.X:-At.X,At.Y);
                },[&](int,int)->const Paint&{return Brick;},V(S,0,0));
                Skin(Id,6,8,Cuts,false,[&](int J,int K)
                {
                    // The last cut runs on a little, so that both sides meet under the sweet.
                    const FVector2D At=Edge(K),Run=(Edge(K+1)-Edge(K-1)).GetSafeNormal();
                    const double Reach=K==Rows?-1.:At.X;
                    return V(366.+Roll[J][0],S*(Reach+Run.Y*Roll[J][1]),At.Y-Run.X*Roll[J][1]);
                },[&](int N,int)->const Paint&{return N%2?Icing:Sugar;},V(0.,S,1.));
            }
        }
        // A sugar rose window, lit from both sides.
        const FBay Inner(V(352,0,0),Pi);
        const V Heart(0.,0.,776.);
        const Paint& Cool=Look==1?Mint:Rose;
        for(const FBay& F:{Street,Inner})
        {
            Pinwheel(Id,F,Heart+V(1.5,0.,0.),50.,12,Look==1?-1.2:.7,Amber,Cool);
            Ring(Id,F,Heart,49.,9.,6.,16,Icing,Gilt);
            // The chest sits close against the inner wall. Keep its bottom band flat.
            if(F.Base.X>360.)
            {
                Flourish(Id,F,V(2.1,0.,686.),134.,54.,3.6,Gilt);
                Stud(Id,F,V(4.8,0.,685.),27.,33.,19.,24.,Icing,Enamel);
            }
            else Patch(Id,F,-148.,148.,650.,704.,Enamel);
            for(double S:{-1.,1.})
            {
                auto P=[&](double Y,double Z){return F.At(V(1.6,S*Y,Z));};
                Tube(Id,{P(21.,722.),P(52.,712.),P(97.,720.),P(109.,739.),P(90.,748.),P(78.,737.)},
                    F.Out(),3.4,2.4,Icing,8);
                Ball(Id,P(78.,737.),V(4.),Foil,8);
            }
        }
        for(double S:{-1.,1.})Finial(Id,V(366,S*133.,Look==1?752.:741.),13.,true);
        Finial(Id,V(366,0,Line[8].Z+3.),18.,true);
        Kit.Kindle(Id,Kit.At(V(398,0,740)),16.,0xffa04a);
    }

    // The roof garden, behind a fluted cornice and a sugar-stick parapet.
    void Roof()
    {
        constexpr double Rim=RoofZ+96.;
        const int Under[4][3]={{UpFront[0],UpParty[0],UpPole[0]},{UpFront[1],UpLane[0],UpLane[0]},
            {UpParty[1],UpRear[0],UpPole[1]},{UpLane[1],UpRear[1],UpRear[1]}};
        for(int K=0;K<4;++K)
        {
            const double S=Way(K%2),X0=K<2?-60.:-482.,X1=K<2?362.:-60.;
            const int Id=Deck[K]=Raise(Part::Floor,{Under[K][0],Under[K][1],Under[K][2]});
            Mass(Id,V(X0,0,RoofZ-24.),V(X1,S*372.,RoofZ),Tile);
            // The outside stair lands on this sill, through the parapet.
            if(K==3)Mass(Id,V(-360,372,RoofZ-24.),V(-160,390,RoofZ),Tile);
            for(int J=0;J<4;++J)
            {
                const double X=FMath::Lerp(X0,X1,(J+.5)/4.);
                Slab(Id,V(X-7.,S*2.,RoofZ-35.),V(X+7.,S*368.,RoofZ-23.),Honey);
            }
            Mosaic(Id,FBox2D(FVector2D(K<2?-60.:-472.,K%2?0.:-362.),FVector2D(K<2?352.:-60.,K%2?362.:0.)));
        }
        Gable();
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Raise(Part::Masonry,{UpFront[K],Deck[K]},220);
            Mass(Id,V(352,S*150.,596),V(380,S*390.,Rim),Brick);
            Flutes(Id,Street,K?150.:-390.,K?390.:-150.,588.,640.,24.,12,K?0.:1.,K?1.:0.);
            Coping(Id,Street,K?150.:-396.,K?396.:-150.,Rim-5.,28.,8,Sugar,Icing);
            Frieze(Id,Street,K?160.:-380.,K?380.:-160.,3);
            Wash(Id,V(352,S*150.,RoofZ),V(352,S*362.,Rim-10.),V(-1,0,0),RoofZ+44.);
            Finial(Id,V(366,S*376.,Rim+3.),17.);
        }
        for(int K:{0,1})
        {
            const double X0=K?-500.:-60.,X1=K?-60.:352.;
            const int Id=Raise(Part::Masonry,{UpParty[K],Deck[K?2:0]},220);
            Mass(Id,V(X0,-390,596),V(X1,-362,Rim),Brick);
            Flutes(Id,Side,X0,K?-60.:380.,588.,640.,24.,22,K?1.:0.,K?0.:1.);
            Coping(Id,Side,K?-467.:-60.,K?-60.:347.,Rim-5.,28.,14,Sugar,Icing);
            Frieze(Id,Side,X0,X1,5);
            Wash(Id,V(FMath::Max(X0,-472.),-362,RoofZ),V(X1,-362,Rim-10.),V(0,1,0),RoofZ+44.);
            if(K)Finial(Id,V(-486,-376,Rim+3.),17.);
        }
        for(int K:{0,1})
        {
            const double S=Way(K);
            const int Id=Raise(Part::Masonry,{UpRear[K],Deck[2+K]},220);
            Mass(Id,V(-500,0,596),V(-472,S*362.,Rim),Brick);
            Flutes(Id,Back,K?-390.:0.,K?0.:390.,588.,640.,24.,19,K?1.:0.,K?0.:1.);
            Coping(Id,Back,K?-396.:0.,K?0.:396.,Rim-5.,28.,12,Sugar,Icing);
            Frieze(Id,Back,K?-380.:0.,K?0.:380.,5);
            Wash(Id,V(-472,0,RoofZ),V(-472,S*362.,Rim-10.),V(1,0,0),RoofZ+44.);
        }
        {
            const int Id=Raise(Part::Masonry,{UpLane[0],UpLane[1],Deck[1]},220);
            const FBay F=Court.Moved(V(0,60,0));
            const FArch Head{80.,546.,581.};
            Body(Id,V(-140,362,582),V(20,390,596));
            Mass(Id,V(-160,362,596),V(352,390,Rim),Brick);
            Vault(Id,F,Head,596.,Brick,Plaster);
            Hoop(Id,F,Head,12.,6.,Icing,Sugar);
            Flutes(Id,Court,-380.,160.,588.,640.,24.,27,1.,0.);
            Coping(Id,Court,-347.,160.,Rim-5.,28.,17,Sugar,Icing);
            Frieze(Id,Court,-370.,150.,7);
            Wash(Id,V(-160,362,RoofZ),V(352,362,Rim-10.),V(0,-1,0),RoofZ+44.);
            Finial(Id,V(-146,376,Rim+3.),13.);
        }
        {
            const int Id=Raise(Part::Masonry,{UpLane[1],Deck[3]},220);
            Mass(Id,V(-500,362,596),V(-360,390,Rim),Brick);
            Flutes(Id,Court,360.,500.,588.,640.,24.,7,0.,1.);
            Coping(Id,Court,360.,467.,Rim-5.,28.,4,Sugar,Icing);
            Frieze(Id,Court,365.,495.,2);
            Wash(Id,V(-472,362,RoofZ),V(-360,362,Rim-10.),V(0,-1,0),RoofZ+44.);
            Finial(Id,V(-486,376,Rim+3.),17.);
            Finial(Id,V(-374,376,Rim+3.),13.);
        }
    }
    // The sugar kitchen, one storey high, with the firing terrace on top.
    void Wing()
    {
        const FArch Show{60.,190.,252.},Arch{100.,252.,284.},Blind{72.,172.,232.};
        // Along these Y is +Y, -X, -Y and then +X.
        const FBay East(V(40,0,0),0.),North(V(0,1020,0),Pi*.5),West(V(-740,0,0),Pi),South(V(0,390,0),-Pi*.5);
        {
            const int Id=WingFront[0]=Raise(Part::Masonry);
            Mass(Id,V(12,390,-20),V(40,500,296),Brick);
            Courses(Id,East,390.,500.);
            Drop(Id,East,445.,170.,17.);
            Wash(Id,V(12,390,0),V(12,500,296),V(-1,0,0),96.);
        }
        {
            const int Id=WingFront[1]=Raise(Part::Masonry);
            Mass(Id,V(12,700,-20),V(40,1020,296),Brick);
            Courses(Id,East,700.,820.);
            Drop(Id,East,760.,170.,17.);
            Quoins(Id,V(40,1020,0),1.,1.,24.,284.);
            Wash(Id,V(12,700,0),V(12,992,296),V(-1,0,0),96.);
        }
        {
            const int Id=Raise(Part::Masonry,{WingFront[0],WingFront[1]});
            const FBay F=East.Moved(V(0,600,0));
            Body(Id,V(12,500,270),V(40,700,296));
            Vault(Id,F,Arch,296.,Brick,Plaster);
            Hoop(Id,F,Arch,12.,6.,Icing,Enamel);
            Trim(Id,F,V(-2,-100,284),V(7,100,298),Icing);
        }
        {
            const int Id=WingSide[0]=Raise(Part::Masonry);
            const FBay F=North.Moved(V(0,70,0));
            Mass(Id,V(-360,992,-20),V(12,1020,96),Brick);
            Mass(Id,V(-360,992,96),V(-130,1020,296),Brick);
            Mass(Id,V(-10,992,96),V(12,1020,296),Brick);
            Body(Id,V(-130,992,232),V(-10,1020,296));
            Vault(Id,F,Show,296.,Brick,Plaster);
            Casing(Id,F,Show,96.);
            Courses(Id,North,-48.,360.);
            Speckle(Id,North,140.,310.,30.,280.,5,81);
            Wash(Id,V(-360,992,0),V(-130,992,296),V(0,-1,0),96.);
            Wash(Id,V(-130,992,0),V(12,992,96),V(0,-1,0),97.);
            Glaze(Id,F,Show,96.,232.);
        }
        {
            const int Id=WingSide[1]=Raise(Part::Masonry);
            Mass(Id,V(-740,992,-20),V(-360,1020,296),Brick);
            Courses(Id,North,360.,748.);
            Speckle(Id,North,480.,740.,30.,280.,6,91);
            Quoins(Id,V(-740,1020,0),-1.,1.,24.,284.);
            Niche(Id,North.Moved(V(0,600,0)),Blind,62.);
            Wash(Id,V(-712,992,0),V(-360,992,296),V(0,-1,0),96.);
        }
        {
            const int Id=WingRear[0]=Raise(Part::Masonry);
            Mass(Id,V(-740,390,-20),V(-712,640,296),Brick);
            Mass(Id,V(-712,390,-20),V(-488,418,296),Brick);
            Courses(Id,West,-640.,-382.);
            Courses(Id,South,-748.,-500.);
            Speckle(Id,South,-720.,-510.,30.,280.,5,101);
            Quoins(Id,V(-740,390,0),-1.,-1.,24.,284.);
            Niche(Id,West.Moved(V(0,-520,0)),Blind,62.);
            Wash(Id,V(-712,418,0),V(-712,640,296),V(1,0,0),96.);
            Wash(Id,V(-712,418,0),V(-488,418,296),V(0,1,0),96.);
        }
        {
            const int Id=WingRear[1]=Raise(Part::Masonry);
            Mass(Id,V(-740,840,-20),V(-712,992,296),Brick);
            Courses(Id,West,-1028.,-840.);
            Drop(Id,West,-920.,170.,17.);
            Wash(Id,V(-712,840,0),V(-712,992,296),V(1,0,0),96.);
        }
        {
            const int Id=Raise(Part::Masonry,{WingRear[0],WingRear[1]});
            const FBay F=West.Moved(V(0,-740,0));
            Body(Id,V(-740,640,270),V(-712,840,296));
            Vault(Id,F,Arch,296.,Brick,Plaster);
            Hoop(Id,F,Arch,12.,6.,Icing,Enamel);
            Trim(Id,F,V(-2,-100,284),V(7,100,298),Icing);
        }
        {
            const V Foot(-360.,705.,0.);
            const int Id=WingPole=Raise(Part::Timber);
            Body(Id,Foot+V(-12,-12,-20),Foot+V(12,12,296));
            Slab(Id,Foot+V(-16,-16,-20),Foot+V(16,16,10),Enamel,2.6);
            Twisted(Id,Foot+Lift(10.),264.,11.5,Treat,Icing);
            Capital(Id,Foot+Lift(274.),11.5,20.,22.);
        }
        const int Under[4][3]={{WingFront[0],Lane[1],WingPole},{WingFront[1],WingSide[0],WingPole},
            {WingRear[0],Lane[2],WingPole},{WingRear[1],WingSide[1],WingPole}};
        for(int K=0;K<4;++K)
        {
            const double X0=K<2?-360.:-740.,X1=K<2?40.:-360.,Y0=K%2?705.:390.,Y1=K%2?1020.:705.;
            const int Id=Terrace[K]=Raise(Part::Floor,{Under[K][0],Under[K][1],Under[K][2]});
            Mass(Id,V(X0,Y0,LoftZ-24.),V(X1,Y1,LoftZ),Tile);
            // The sill of the terrace door runs on through the shop wall.
            if(!K)Mass(Id,V(-140,372,LoftZ-24.),V(20,390,LoftZ),Tile);
            for(int J=0;J<3;++J)
            {
                const double X=FMath::Lerp(X0,X1,(J+.5)/3.);
                Slab(Id,V(X-7.,Y0+2.,LoftZ-35.),V(X+7.,Y1-6.,LoftZ-23.),Honey);
            }
            const FBox2D Field(FVector2D(FMath::Max(X0,-716.),Y0),FVector2D(FMath::Min(X1,16.),FMath::Min(Y1,996.)));
            Diamonds(Id,Field,LoftZ+.7,126.,48.,Enamel);
            Diamonds(Id,Field,LoftZ+1.2,126.,22.,Treat);
        }

        // Chest-high cover all round, open only at the stairhead.
        constexpr double Rim=LoftZ+96.,Dado=LoftZ+40.;
        {
            const int Id=Raise(Part::Masonry,{Terrace[0],Terrace[1]},200);
            Mass(Id,V(16,390,LoftZ),V(40,816,Rim),Brick);
            Flutes(Id,East,390.,816.,290.,326.,18.,16,0.,0.);
            Coping(Id,East,390.,818.,Rim-5.,24.,14,Treat,Icing);
            Wash(Id,V(16,390,LoftZ),V(16,816,Rim-10.),V(-1,0,0),Dado);
            for(int J=0;J<4;++J)Drop(Id,East,444.+J*106.,374.,11.);
            Finial(Id,V(28,803,Rim+3.),13.);
        }
        {
            const int Id=Raise(Part::Masonry,{Terrace[1]},200);
            Mass(Id,V(-360,996,LoftZ),V(40,1020,Rim),Brick);
            Flutes(Id,North,-40.,360.,290.,326.,18.,15,0.,0.);
            Coping(Id,North,-44.,360.,Rim-5.,24.,14,Treat,Icing);
            Wash(Id,V(-360,996,LoftZ),V(40,996,Rim-10.),V(0,-1,0),Dado);
            for(int J=0;J<3;++J)Drop(Id,North,20.+J*106.,374.,11.);
            Finial(Id,V(28,1008,Rim+3.),13.);
        }
        {
            const int Id=Raise(Part::Masonry,{Terrace[3]},200);
            Mass(Id,V(-740,996,LoftZ),V(-360,1020,Rim),Brick);
            Flutes(Id,North,360.,740.,290.,326.,18.,14,0.,1.);
            Coping(Id,North,360.,711.,Rim-5.,24.,12,Treat,Icing);
            Wash(Id,V(-716,996,LoftZ),V(-360,996,Rim-10.),V(0,-1,0),Dado);
            for(int J=0;J<2;++J)Drop(Id,North,550.+J*106.,374.,11.);
            Finial(Id,V(-728,1008,Rim+3.),13.);
        }
        {
            const int Id=Raise(Part::Masonry,{Terrace[3]},200);
            Mass(Id,V(-740,705,LoftZ),V(-716,996,Rim),Brick);
            Flutes(Id,West,-1020.,-705.,290.,326.,18.,15,1.,0.);
            Coping(Id,West,-1026.,-705.,Rim-5.,24.,11,Treat,Icing);
            Wash(Id,V(-716,705,LoftZ),V(-716,996,Rim-10.),V(1,0,0),Dado);
            for(int J=0;J<3;++J)Drop(Id,West,-970.+J*106.,374.,11.);
        }
        {
            const int Id=Raise(Part::Masonry,{Terrace[2]},200);
            Mass(Id,V(-740,390,LoftZ),V(-716,705,Rim),Brick);
            Mass(Id,V(-716,390,LoftZ),V(-488,414,Rim),Brick);
            Flutes(Id,West,-705.,-390.,290.,326.,18.,15,0.,1.);
            Flutes(Id,South,-740.,-500.,290.,326.,18.,11,1.,0.);
            Coping(Id,West,-705.,-384.,Rim-5.,24.,11,Treat,Icing);
            Coping(Id,South,-711.,-488.,Rim-5.,24.,7,Treat,Icing);
            Wash(Id,V(-716,414,LoftZ),V(-716,705,Rim-10.),V(1,0,0),Dado);
            Wash(Id,V(-716,414,LoftZ),V(-488,414,Rim-10.),V(0,1,0),Dado);
            for(int J=0;J<3;++J)Drop(Id,West,-652.+J*106.,374.,11.);
            Finial(Id,V(-728,402,Rim+3.),13.);
        }
    }

    // Three flights: the shop stair, then up from the patio to the terrace
    // and on to the roof with the sky over them all the way.
    void Flights()
    {
        {
            const V Foot(206.,-272.,0.);
            const int Id=Kit.Stairs(Foot,Pi,520.,LoftZ,176.,Honey,Enamel);
            Banister(Id,Foot,Pi,520.,LoftZ,176.,{-1.});
            Chip(Id,V(200,-186,-4),V(84,-186,-4),V(84,-186,58),V(0,1,0),Enamel);
        }
        {
            const V Foot(560.,920.,0.);
            const int Id=Kit.Stairs(Foot,Pi,520.,LoftZ,200.,Tile,Icing);
            Banister(Id,Foot,Pi,520.,LoftZ,200.,{-1.,1.});
            // Solid brickwork below, stepped just inside the painted wedge.
            Body(Id,V(40,832,-20),V(170,1008,219));
            Body(Id,V(170,832,-20),V(300,1008,139));
            Body(Id,V(300,832,-20),V(430,1008,59));
            for(double S:{-1.,1.})
            {
                const FBay F(V(0.,920.+S*90.,0.),S*Pi*.5);
                Chip(Id,F.At(V(0.,-S*40.,-20.)),F.At(V(0.,-S*556.,-20.)),F.At(V(0.,-S*40.,299.)),F.Out(),Brick);
                for(int J=0;J<4;++J)
                {
                    const double X=104.+J*100.-J*J*3.,Size=36.-J*7.5,Z=122.-J*30.;
                    Stud(Id,F,V(1.,-S*X,Z),Size*1.3,Size*1.95,Size,Size*1.5,Icing,J%2?Enamel:Treat);
                }
            }
        }
        {
            const V Foot(-260.,870.,LoftZ);
            const int Id=Kit.Stairs(Foot,-Pi*.5,480.,RoofZ-LoftZ,200.,Tile,Icing);
            Kit.RestOn(Id,Terrace[1]);
            Kit.RestOn(Id,Terrace[0]);
            Kit.RestOn(Id,UpLane[1]);
            Banister(Id,Foot,-Pi*.5,480.,RoofZ-LoftZ,200.,{-1.,1.});
            // A cupboard under the stair. The bay behind it stays open, so a
            // fighter can cut through to the far corner of the terrace.
            Body(Id,V(-352,560,LoftZ),V(-168,640,442));
            Body(Id,V(-352,640,LoftZ),V(-168,740,380));
            for(double S:{-1.,1.})
            {
                const double X=-260.+S*90.;
                Chip(Id,V(X,560,LoftZ),V(X,834,LoftZ),V(X,560,492),V(S,0,0),Brick);
                const FBay F(V(X,0.,0.),S>0.?0.:Pi);
                Stud(Id,F,V(1.,S*622.,382.),30.,45.,22.,33.,Icing,Treat);
            }
            const FBay Hatch(V(-260,560,0),-Pi*.5);
            Patch(Id,Hatch,-90.,90.,LoftZ,492.,Brick,0.);
            // Its door stands proud of the frame, down to the floor.
            Raised(Id,Hatch,0.,LoftZ+67.,52.,65.,Icing);
            Raised(Id,Hatch,0.,LoftZ+63.,47.,63.,Enamel,4.);
            Lozenge(Id,Hatch,V(5.,0.,LoftZ+70.),24.,36.,Treat);
            Ball(Id,Hatch.At(V(6.,36.,LoftZ+62.)),V(4.),Gilt);
        }
    }
    // The house seal over the door. A foil twist fans out on each side of
    // the mint. Each pleat of the wrapper has its own plane of reflected light.
    void BalconySeal(int Id,const FBay& F)
    {
        if(!Ornate)return;
        const V At(0.,0.,LoftZ+46.);
        const Paint Deep=Blend(Enamel,Cassis,.43);
        const Paint Ribbon=Blend(Cloth,Foil,.21);
        const FBay Badge=F.Moved(At);
        for(double S:{-1.,1.})
        {
            // The border dips under the mint and turns up again at each end.
            auto P=[&](double Y,double Z){return Badge.At(V(1.2,Y,S*Z));};
            Tube(Id,{P(-158.,39.),P(-126.,39.),P(-72.,32.),P(0.,42.),P(72.,32.),P(126.,39.),P(158.,39.)},F.Out(),1.85,1.85,Gilt,6);
            Skin(Id,7,10,1,false,[&](int J,int K)
            {
                const double T=J/7.,Up=K*.2-1.;
                const double Y=28.+79.*T+(K%2?1.:-4.)*T*T-10.*(1.-Up*Up)*T*T;
                const double Z=Up*(5.8+27.*T*T)+3.7*sin(Pi*T);
                return Badge.At(V(3.+(K%2?4.8:0.)*(.28+T*.68),S*Y,Z));
            },[&](int N,int J)
            {
                return J==7?Foil:Shaded((N/2)%2?Icing:Ribbon,(N%2?.74:1.)*(.67+.055*J));
            },F.Out(),true);
            for(double Edge:{-1.,1.})
            {
                auto Curl=[&](double Y,double Z){return Badge.At(V(2.,S*Y,Edge*Z));};
                Tube(Id,{Curl(39.,13.),Curl(62.,19.),Curl(96.,32.),Curl(124.,31.),Curl(146.,18.),
                    Curl(139.,6.),Curl(124.,10.),Curl(127.,18.)},F.Out(),2.65,1.85,Foil,7);
                Ball(Id,Curl(127.,18.),V(3.5),Vanilla,8);
            }
            Stud(Id,Badge,V(1.,S*109.,0.),11.,14.,6.,9.,Gilt,Treat);
        }
        const FQuat Upright=FQuat::FindBetweenNormals(V::UpVector,F.Out());
        Spin(Id,Badge.Base,48,{{39.,-.6,Deep},{44.,2.,Deep},{45.,5.,Toffee},{43.7,7.8,Gilt},{39.,9.,Foil},{29.,9.,Deep},{0.,9.,Deep}},Upright);
        Pinwheel(Id,Badge,V(9.7,0.,0.),34.,10,-1.42,Look==2?Treat:Sugar,Icing,3.1);
        Ring(Id,Badge,V(9.,0.,0.),34.,6.5,4.,18,Gilt,Foil);
        for(int K=0;K<12;++K)
        {
            const double A=2.*Pi*K/12.;
            Gumball(Id,Badge.At(V(12.8,37.*cos(A),37.*sin(A))),V(2.4),Vanilla,-.12,3,7,Upright);
        }
    }

    // The balcony over the door, and an awning over each window.
    void Shopfront()
    {
        const int Perch=Raise(Part::Floor,{Front[0],Front[1]});
        // It starts inside the wall, so the door sill has no gap in it.
        Mass(Perch,V(362,-164,LoftZ-24.),V(528,164,LoftZ),Tile);
        Diamonds(Perch,FBox2D(FVector2D(384.,-150.),FVector2D(514.,150.)),LoftZ+.7,75.,29.,Blush);
        Slab(Perch,V(508,-161,277),V(526,161,297),Fold);
        Flutes(Perch,FBay(V(528,0,0),0.),-164.,164.,277.,312.,10.,14,1.,1.);
        Flutes(Perch,FBay(V(0,-164,0),-Pi*.5),382.,528.,277.,312.,10.,6,0.,1.);
        Flutes(Perch,FBay(V(0,164,0),Pi*.5),-528.,-382.,277.,312.,10.,6,1.,0.);
        if(Ornate)for(int K=-1;K<2;++K)
        {
            // Three scallops of little pearl lights, suspended from the lintel.
            auto Hang=[&](double T){return V(521.,K*106.+53.*T,282.-(K?22.:30.)*(1.-T*T));};
            Tube(Perch,{Hang(-1.),Hang(-.5),Hang(0.),Hang(.5),Hang(1.)},V::ForwardVector,1.45,1.45,Toffee,6);
            for(int J=-2;J<=2;++J)
            {
                const V P=Hang(J*.345);
                Spin(Perch,P,8,{{0.,-11.,Amber},{3.5,-9.,Vanilla},{5.,-5.,Vanilla},{3.4,-2.,Amber},
                    {3.4,-2.,Gilt},{3.2,1.,Gilt},{0.,2.,Toffee}});
            }
        }
        for(double S:{-1.,1.})
        {
            Slab(Perch,V(382,S*146.,277),V(508,S*162.,297),Fold);
            // The arm springs from the sugar stick beside the door.
            Tube(Perch,{V(396,S*124.,190),V(424,S*124.,200),V(452,S*124.,226),V(476,S*124.,257),V(512,S*124.,284)},V(0,1,0),6.4,5.6,Icing,12);
            Tube(Perch,{V(460,S*124.,236),V(444,S*124.,259),V(417,S*124.,264),V(406,S*124.,246),
                V(416,S*124.,230),V(431,S*124.,232),V(431,S*124.,244)},V::RightVector,4.6,2.65,Gilt,8);
            Ball(Perch,V(431,S*124.,244),V(5.3),Foil,10);
            Gumball(Perch,V(405,S*124.,190),V(11.),Sugar,-.9,6,14,FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
            Lamp(Perch,V(456,S*98.,296),9.,13.);
        }
        {
            const int Id=Raise(Part::Timber,{Perch},110);
            Mass(Id,V(518,-164,LoftZ),V(528,164,LoftZ+92.),Enamel);
            Slab(Id,V(514,-168,LoftZ+89.),V(532,168,LoftZ+97.),Icing,2.6);
            const FBay Fore(V(528,0,0),0.),Aft(V(518,0,0),Pi);
            BalconySeal(Id,Fore);
            for(int J=-1;J<2;++J)
            {
                Stud(Id,Aft,V(1.,J*104.,LoftZ+46.),34.,34.,23.,23.,Gilt,Icing);
            }
            for(double S:{-1.,1.})
            {
                Mass(Id,V(380,S*154.,LoftZ),V(518,S*164.,LoftZ+92.),Enamel);
                Slab(Id,V(380,S*150.,LoftZ+89.),V(514,S*168.,LoftZ+97.),Icing,2.6);
                const FBay F(V(0.,S*164.,0.),S*Pi*.5);
                Flourish(Id,F,V(2.,-S*449.,LoftZ+46.),60.,49.,3.,Icing);
                Stud(Id,F,V(3.,-S*449.,LoftZ+46.),18.,33.,12.,24.,Gilt,Treat);
                Spin(Id,V(523.,S*159.,LoftZ),14,{{10.,-.5,Toffee},{12.,6.,Gilt},{8.,11.,Foil},{8.,11.,Fold},{6.8,35.,Icing},
                    {7.6,79.,Icing},{8.6,82.,Fold},{8.6,82.,Gilt},{11.,86.,Gilt},{11.,90.,Foil},{7.,92.,Gilt}});
                Finial(Id,V(523,S*159.,LoftZ+97.),10.);
            }
        }
        for(int K:{0,1})
        {
            const int Id=Raise(Part::Prop,{UpFront[K],Front[K]},70);
            const FBay F=Street.Moved(V(0,Way(K)*290.,0));
            Kit.Block(Id,F.At(V(70,0,314)),V(78.,97.,2.5),FQuat(V::RightVector,atan2(72.,140.)));
            if(!Ornate)continue;
            // One piece of fabric from the wall all the way around the hem, including
            // the lining. The length of the scallop varies independently of the gathers.
            constexpr int Bays=8,Cuts=6;
            auto Taffeta=[&](int J,int K)
            {
                const double Y=194.*K/(Bays*Cuts)-97.;
                const double FoldOut=sin(Pi*(K%Cuts)/Cuts);
                const double Billow=FoldOut*FoldOut;
                if(J<=6)
                {
                    const double T=J/6.;
                    return F.At(V(142.*T,Y,353.-73.*T-36.*T*(1.-T)+Billow*4.6*sin(Pi*T)));
                }
                if(J>=13)
                {
                    const double T=(19.-J)/6.;
                    return F.At(V(140.*T,Y,349.-72.*T-36.*T*(1.-T)+Billow*4.3*sin(Pi*T)));
                }
                const double Drape=FoldOut*(12.+2.2*cos(Y*.062));
                const double X=Billow*3.4;
                if(J==7)return F.At(V(146.+X,Y,275.));
                if(J==8)return F.At(V(147.+X,Y,266.-Drape));
                if(J==9)return F.At(V(146.+X,Y,263.-Drape));
                if(J==10)return F.At(V(144.+X,Y,262.-Drape));
                if(J==11)return F.At(V(142.+X,Y,264.-Drape));
                return F.At(V(142.+X,Y,272.));
            };
            const Paint Lining=Blend(Cloth,Cassis,.27);
            Skin(Id,19,Bays,Cuts,false,Taffeta,[&](int N,int J)
            {
                const Paint& Dye=N%2?Icing:Cloth;
                if(J==9 || J==10)return J==9?Foil:Gilt;
                if(J>10)return N%2?Fold:Lining;
                return Shaded(Dye,J==0?.64:J==6?1.09:J>6?.82:.94);
            },F.Out(2.));
            for(double S:{-1.,1.})
            {
                const int HemEdge=S>0.?Bays*Cuts:0;
                const V SideOut=V(0.,S,0.);
                Skin(Id,6,1,1,false,[&](int J,int M){return Taffeta(M?J:19-J,HemEdge);},
                    [&](int,int)->const Paint&{return Gilt;},SideOut);
                // The pleat sticks out from the gusset. Fan from the upper fold.
                V Toe[8];
                for(int M=0;M<8;++M)Toe[M]=Taffeta(6+(M+1)%8,HemEdge);
                Plate(Id,Toe,SideOut,Lining);
                for(double Out:{-1.,1.})
                {
                    const double Y=S*96.4+Out*.28;
                    V Cheek[8]={F.At(V(0.,Y,283.))};
                    for(int J=0;J<=6;++J)
                    {
                        const double T=1.-J/6.;
                        Cheek[J+1]=F.At(V(141.*T,Y,351.-72.*T-36.*T*(1.-T)));
                    }
                    Plate(Id,Cheek,SideOut*Out,Out>0.?Cloth:Lining);
                }
                const V End=F.At(V(142.,S*92.,282.));
                Bar(Id,F.At(V(-1,S*92.,262)),End,2.5,Iron,8);
                auto P=[&](double X,double Z){return F.At(V(X,S*92.,Z));};
                Tube(Id,{P(0.,228.),P(19.,233.),P(58.,264.),P(89.,275.)},SideOut,2.5,2.,Gilt,6);
                Tube(Id,{P(46.,254.),P(40.,266.),P(21.,261.),P(20.,249.),P(29.,247.)},SideOut,1.9,1.3,Foil,6);
                Ball(Id,P(29.,247.),V(3.2),Gilt,8);
            }
            // Half a stitch beyond each fold, a tiny pendant catches the sunlight.
            for(int J=1;J<Bays;++J)
            {
                const V End=Taffeta(10,J*Cuts);
                Spin(Id,End,8,{{0.,-12.,Copper},{3.4,-8.,Gilt},{3.5,-5.,Foil},{1.7,-3.,Gilt},{2.,1.5,Toffee}});
            }
            // The rail runs out past the cloth to a knob at either end.
            const Paint Dim=Shaded(Gilt,.72);
            Spin(Id,F.At(V(142,0,282)),8,{{0.,-103.4,Gilt},{3.6,-102.4,Gilt},{4.8,-99.8,Gilt},{3.4,-97.4,Dim},{3.,-96.6,Gilt},
                {3.,96.6,Gilt},{3.4,97.4,Dim},{4.8,99.8,Gilt},{3.6,102.4,Gilt},{0.,103.4,Gilt}},FQuat(V::ForwardVector,-Pi*.5));
        }
    }

    // A pair of curled, fork-cut ribbon ends. Each edge is bound in gold and
    // both sides of the silk are visible from the balcony below the sign.
    void BowTails(int Id,V Knot,double Length,double Spread,const Paint& Silk)
    {
        if(!Ornate)return;
        for(double S:{-1.,1.})
        {
            Skin(Id,9,3,2,false,[&](int J,int K)
            {
                const double T=J/9.,U=(K-3)/3.;
                const double X=Length*(.25*sin(T*Pi)+.057*sin(2.*Pi*T)+.07*(1.-U*U)+S*.027);
                const double Y=Spread*(1.-cos(T*Pi))*.5+U*Length*(.086+.075*T);
                const double Down=T*Length*(S>0.?.89:1.)-(J==9?Length*.13*(1.-FMath::Abs(U)):0.);
                return Knot+V(X,S*Y,-Down);
            },[&](int N,int J){return N==1?Shaded(Silk,.71+.31*sin(J*Pi/9.)):Shaded(Gilt,.85+.21*sin(J*Pi/9.));},V::ForwardVector);
        }
        Ball(Id,Knot,V(6.4,8.7,7.4),Foil,12);
    }
    // Painted reflections run around the candy, under the specular light of the
    // scene. Preserve roughness, metal and the glow stored in vertex alpha.
    void SugarSheen(int Id,int First,V Heart,double Radius)
    {
        auto& Mesh=Kit.Art(Id);
        const V Centre=Kit.At(Heart);
        for(int K=First;K<Mesh.P.Num();++K)
        {
            const V P=Kit.Heading.UnrotateVector(Mesh.P[K]-Centre)/Radius;
            const double Shine=FMath::Max(0.,1.-FMath::Abs(P.Z-.48-.16*P.Y)*9.);
            const float Light=float(FMath::Clamp(.95+.23*P.Z,.68,1.13));
            FLinearColor& C=Mesh.Colors[K];
            const float Gleam=float(.47*Shine*Shine*FMath::Max(0.,P.X));
            C.R=FMath::Lerp(C.R*Light,1.f,Gleam);
            C.G=FMath::Lerp(C.G*Light,.86f,Gleam);
            C.B=FMath::Lerp(C.B*Light,.69f,Gleam);
        }
    }

    // The sign needs no words. It is whatever the house is famous for.
    void Sign()
    {
        const int Id=Raise(Part::Prop,{Crest},130);
        if(Look==0)
        {
            // A bonbon in a twist of paper.
            const V Heart(478.,0.,766.);
            Kit.Block(Id,Heart,V(60.,88.,60.));
            for(double S:{-1.,1.})Kit.Block(Id,Heart+V(0.,S*124.,0.),V(44.,32.,44.));
            if(!Ornate)return;
            const Paint Dim=Shaded(Gilt,.72);
            // Twelve strands of pulled sugar wind from one neck to the other.
            constexpr double Wind=1.9;
            const FQuat Lie(V::ForwardVector,-Pi*.5);
            auto Stripe=[&](int J)->const Paint&{return J%3==0?Sugar:J%3==1?Icing:Treat;};
            const int First=Kit.Art(Id).P.Num();
            Skin(Id,24,12,6,true,[&](int J,int K)
            {
                const double U=J/24.,Groove=.92+.08*sin(Pi*(K%6)/6.);
                const double Wide=(17.+58.*sin(Pi*U))*Groove;
                return Heart+Lie.RotateVector(Compass(K*Pi/36.+Wind*U)*Wide-Lift(98.*cos(Pi*U)));
            },[&](int S,int J){return Shaded(Stripe(S),.6+.4*FMath::Min(1.,5.*sin(J*Pi/24.)));},V::ZeroVector,true);
            SugarSheen(Id,First,Heart,75.);
            for(double S:{-1.,1.})
            {
                const FQuat Pose(V::ForwardVector,-S*Pi*.5);
                Spin(Id,Heart,28,{{19.,90.5,Dim},{24.6,93.,Gilt},{24.,96.,Foil},{22.,97.,Toffee},
                    {22.,100.,Toffee},{24.,102.,Foil},{23.,104.,Gilt},{17.,105.5,Dim},{0.,105.,Cassis}},Pose);
                BowTails(Id,Heart+V(22.,S*98.,-5.),53.,23.,Enamel);
                // The paper carries on the stripes of the sweet, a pleat to each of them. One side of
                // a pleat is turned from the light, and all of it is in shadow down at the neck.
                Paper(Id,Heart+V(0.,S*101.,0.),Pose,17.,62.,54.,.5,.2,12,4,S>0.?Wind:0.,[&](int N,int J)
                {
                    static constexpr double Value[5]={.58,.84,.97,1.03,1.08};
                    return Shaded(Stripe(S>0.?N/2:11-N/2),Value[J]*(N%2?.86:1.));
                });
                Slab(Id,V(379,S*88.,702),V(386,S*106.,758),Gilt,1.8);
                Bar(Id,V(384,S*97.,748),V(478,S*97.,766),4.5,Iron,8);
                Bar(Id,V(384,S*97.,710),V(456,S*97.,762),3.5,Iron,8);
            }
            return;
        }
        // The other two stand on a corbel above the cornice.
        Kit.Block(Id,V(450,0,659),V(72,50,9));
        Slab(Id,V(378,-50,650),V(522,50,668),Icing,3.2);
        for(double S:{-1.,1.})
        {
            // Bent iron, out of the wall under the cornice and up to a knob near the front.
            Tube(Id,{V(376,S*36.,589),V(418,S*36.,594),V(466,S*36.,617),V(506,S*36.,649)},V(0,1,0),5.4,4.6,Iron,10);
            Gumball(Id,V(508,S*36.,646),V(9.),Gilt,-.5,5,14,FQuat(V::RightVector,Pi));
        }
        if(Look==1)
        {
            // A lollipop, wound the other way on its far side.
            const V Heart(470.,0.,802.);
            Kit.Block(Id,Heart,V(16.,100.,42.));
            Kit.Block(Id,Heart,V(16.,42.,100.));
            Kit.Block(Id,Heart,V(16.,74.,74.));
            Body(Id,V(461,-9,668),V(479,9,702));
            if(!Ornate)return;
            Spin(Id,Heart,56,{{103.6,-15.4,Shaded(Treat,.8)},{105.4,-7.,Treat},{105.4,7.,Treat},{103.6,15.4,Shaded(Treat,.8)}},
                FQuat(V::RightVector,Pi*.5));
            for(double S:{-1.,1.})
            {
                const FBay F(Heart+V(S*15.,0.,0.),S>0.?0.:Pi);
                Pinwheel(Id,F,V(0.),96.,14,1.96,Treat,Icing,8.);
                Ring(Id,F,V(0.),94.,10.,5.,28,Sugar,Icing);
                for(int J=0;J<14;++J)
                {
                    const double A=(J+.25)*Pi/7.;
                    Gumball(Id,F.At(V(5.,99.*cos(A),99.*sin(A))),V(3.),Vanilla,-.18,3,8,FQuat::FindBetweenNormals(V::UpVector,F.Out()));
                }
                // A paper bow, drawn together under the knot.
                Paper(Id,V(484.,S*3.,684.),FQuat(V::ForwardVector,-S*Pi*.5),4.,21.,44.,.35,.3,6,3,0.,[&](int N,int J)
                {
                    static constexpr double Value[4]={.6,.88,1.,1.06};
                    return Shaded(N%2?Treat:Icing,Value[J]);
                });
            }
            Bar(Id,V(470,0,667),V(470,0,704),9.,Icing,12);
            Bar(Id,V(379,0,802),V(456,0,802),6.,Iron,8);
            BowTails(Id,V(488,0,684),15.,20.,Enamel);
            return;
        }
        // A praline in its paper case.
        const V Foot(470.,0.,668.);
        const Paint Cream=Shaded(Sugar,2.1);
        Body(Id,Foot+V(-60,-60,0),Foot+V(60,60,132));
        if(!Ornate)return;
        Paper(Id,Foot,FQuat::Identity,44.,78.,64.,.22,.11,18,3,0.,[&](int N,int J)
        {
            static constexpr double Value[4]={.62,.86,1.,1.06};
            return Shaded(N%2?Treat:Icing,Value[J]);
        });
        // It is piped in twelve strands with a furrow between each pair.
        const int First=Kit.Art(Id).P.Num();
        Skin(Id,20,12,5,true,[&](int J,int K)
        {
            // The first two rows are drawn in, to sit down inside the case. The dome is round
            // from the third one up.
            static constexpr double Tuck[2][2]={{47.,28.},{60.,52.}};
            const double A=Pi*.5*FMath::Lerp(.2,1.,FMath::Max(J-2,0)/18.);
            const double Wide=J<2?Tuck[J][0]:70.*FMath::Pow(FMath::Max(cos(A),0.),.75)+2.,Up=J<2?Tuck[J][1]:38.+112.*sin(A);
            return Foot+Compass(K*Pi/30.+1.8*J/20.)*(Wide*(.91+.09*sin(Pi*(K%5)/5.)))+Lift(Up);
        },[&](int S,int J){return Shaded(S%4==0?Icing:S%2?Sugar:Cream,J<2?.7:1.);},V::ZeroVector,true);
        SugarSheen(Id,First,Foot+Lift(61.),71.);
        // The cherry has sunk in a little.
        Maraschino(Id,Foot+Lift(162.),22.,1.16);
        Bar(Id,V(379,0,720),V(410,0,720),6.,Iron,8);
    }

    // From above the pavilion is a single, enormous pastry. The nozzle turns as
    // it rises and trails off to one side just before the cherry is set on top.
    void Gateau(int Id,V Eave,double High)
    {
        if(!Ornate)return;
        constexpr int Folds=12,Cuts=5,Rows=32;
        const V Lean=Compass(.91+Look*1.6)*(Look==0?15.:Look==1?26.:17.);
        const Paint& Ripple=Look==0?Sugar:Look==1?Treat:Cloth;
        const Paint Cream=Blend(Icing,Marble,.52);
        auto Pipe=[&](int J,int K)
        {
            const double T=double(J)/Rows,Fan=Pi*T*.5,U=Look?T:sin(Fan);
            const double Arc=Look==0?1.27*T:Look==1?2.64*T:1.92*T;
            const double A=2.*Pi*K/(Cuts*Folds)+Arc;
            const double Bow=Look==0?FMath::Pow(FMath::Max(0.,cos(Fan)),.92):
                Look==1?FMath::Pow(1.-T,.8)*(1.+.137*sin(T*5.*Pi)):
                .36*(1.-T)+.64*FMath::Pow(1.-T,2.3);
            const double Ridge=sin(Pi*(K%Cuts)/Cuts);
            const double Puff=.14*FMath::Pow(Ridge,.72)-.077;
            const double Radius=11.+129.*Bow*(1.+Puff*FMath::Min(1.,6.*T));
            return Eave+Lean*(T*T*T)+Compass(A)*Radius+Lift(High*U);
        };
        Skin(Id,Rows,Folds,Cuts,true,Pipe,[&](int S,int J)
        {
            const double U=double(J)/Rows;
            const Paint& Tone=S%2?Cream:Ripple;
            return Shaded(Blend(Tone,Cream,S%2?0.:.09*U*U),.73+.35*FMath::Min(1.,U*4.)-.08*U*U);
        },V::ZeroVector,true);
        // The ceiling and the skirt share the rim at exactly the cuts of the dome.
        Spin(Id,Eave,Cuts*Folds,{{0.,3.,Plaster},{125.,2.,Fold},{140.,0.,Icing}});
        constexpr int Pleats=18;
        static constexpr double Skirt[][2]={{129.,3.},{134.,-5.},{136.,-14.},{139.,-18.},{144.,-18.},
            {148.,-13.},{149.,-4.},{147.,5.},{141.,9.},{130.,10.}};
        Skin(Id,9,Pleats,6,true,[&](int J,int K)
        {
            const double Drop=FMath::Square(sin(Pi*K/6.))*(K/6%3==0?22.:12.);
            const double U=FMath::Max(0.,-Skirt[J][1]/18.);
            return Eave+Compass(2.*Pi*K/(6*Pleats))*(Skirt[J][0]+U*Drop*.13)+Lift(Skirt[J][1]-Drop*U);
        },[&](int S,int J){return Shaded(S%2?Cream:Blend(Cream,Ripple,.26),J<4?.61+.09*J:J>7?.85:1.);});
        Spin(Id,Eave,60,{{143.,3.,Toffee},{149.,6.,Gilt},{150.,9.,Foil},{148.,13.,Gilt},{139.,16.,Toffee},{129.,13.,Toffee}});
        for(int K=0;K<Pleats;++K)
        {
            const double A=2.*Pi*(K+.5)/Pleats;
            const V Pearl=Eave+Compass(A)*148.-Lift(K%3?16.:22.);
            Gumball(Id,Pearl,V(7.6),K%3?Gilt:Vanilla,-.24,3,10,FQuat::FindBetweenNormals(V::UpVector,Compass(A)));
        }
        Maraschino(Id,Eave+Lean+Lift(High+9.),Look==2?22.:29.,1.35+Look*.52);
    }

    // Shade and cover on the roof, under a different sweet for each edition.
    void Pavilion()
    {
        const V Heart(Recipe.Kiosk[0],Recipe.Kiosk[1],RoofZ);
        const V Corner(Heart.X>0.?42.:-42.,Heart.Y>0.?42.:-42.,0.);
        const int Frame=Raise(Part::Timber,{Deck[Look]});
        for(double X:{-100.,100.})for(double Y:{-100.,100.})
        {
            const V Foot=Heart+V(X,Y,0.);
            Body(Frame,Foot+V(-9,-9,0),Foot+V(9,9,274));
            Slab(Frame,Foot+V(-13,-13,0),Foot+V(13,13,12),Enamel,2.6);
            Twisted(Frame,Foot+Lift(12.),248.,9.,Sugar,Icing);
            Capital(Frame,Foot+Lift(256.),9.,16.,18.);
        }
        for(double S:{-1.,1.})
        {
            Slab(Frame,Heart+V(-108.,S*100.-6.,262.),Heart+V(108.,S*100.+6.,279.),Icing,2.4);
            Slab(Frame,Heart+V(S*100.-6.,-94.,262.),Heart+V(S*100.+6.,94.,279.),Icing,2.4);
            // The cornice is carried on little scrolled knees above the four open bays.
            if(Ornate)for(double A:{S*Pi*.5,(1.-S)*Pi*.5})
            {
                const FBay Rail(Heart+Compass(A)*100.,A);
                for(double End:{-1.,1.})
                {
                    auto P=[&](double Y,double Z){return Rail.At(V(0.,End*Y,Z));};
                    Tube(Frame,{P(98.,205.),P(86.,211.),P(75.,232.),P(56.,249.),P(40.,253.),P(33.,267.)},Rail.Out(),3.2,4.,Gilt);
                    Tube(Frame,{P(61.,246.),P(72.,253.),P(87.,247.),P(88.,234.),P(81.,231.),P(78.,237.)},Rail.Out(),2.9,1.8,Icing);
                    Ball(Frame,P(78.,237.),V(3.4),Foil,8);
                }
            }
        }

        constexpr double Tall[]={158.,196.,226.},Waist[]={84.,62.,54.},Neck[]={46.,32.,24.};
        const double High=Tall[Look];
        const int Dome=Raise(Part::Roof,{Frame});
        const V Eave=Heart+Lift(274.);
        Kit.Block(Dome,Eave+Lift(10.),V(112.,112.,10.));
        Body(Dome,Eave+V(-Waist[Look],-Waist[Look],20.),Eave+V(Waist[Look],Waist[Look],High*.5));
        Body(Dome,Eave+V(-Neck[Look],-Neck[Look],High*.5),Eave+V(Neck[Look],Neck[Look],High*.82));
        Gateau(Dome,Eave,High);
        Lamp(Dome,Eave+Corner+Lift(3.),5.,12.);

        // The gumball machine stands to one side, so there is room to shelter.
        const int Id=Raise(Part::Prop,{Deck[Look]});
        const V Foot=Heart+Corner,Bowl=Foot+Lift(118.);
        Body(Id,Foot+V(-30,-30,0),Foot+V(30,30,158));
        Slab(Id,Foot+V(-30,-30,0),Foot+V(30,30,14),Icing,2.6);
        // A waisted stand and a dished gilt collar that the bowl sits in.
        const Paint Dim=Shaded(Gilt,.72),Base=Shaded(Enamel,.72),Under=Shaded(Sugar,.62);
        Spin(Id,Foot,16,{{27.,13.6,Base},{27.4,18.,Enamel},{23.8,36.,Enamel},{20.8,58.,Enamel},{20.,77.,Base},
            {20.,77.,Dim},{21.8,81.,Gilt},{28.,88.6,Gilt},{33.,93.,Gilt},{32.4,95.6,Shaded(Gilt,1.12)},{27.,95.,Gilt},{14.,91.,Dim}});
        Ball(Id,Bowl,V(29.),Marble,12);
        if(Ornate)for(int J=0;J<18;++J)
        {
            // Each is half sunk in the bowl, and only the outer half of it is there.
            const double Up=.92-1.84*(J+.5)/18.,Reach=FMath::Sqrt(1.-Up*Up);
            const V Off=Compass(J*2.39996)*(Reach*26.)+Lift(Up*25.);
            Gumball(Id,Bowl+Off,V(11.),Sweet(J),-.12,4,12,FQuat::FindBetweenNormals(V::UpVector,Off.GetSafeNormal()));
        }
        // The lid is closed below, where a crouching fighter looks up at it.
        Spin(Id,Foot,16,{{9.,146.4,Under},{23.,145.2,Under},{25.4,147.2,Sugar},{25.4,152.6,Sugar},{23.,156.4,Sugar},
            {15.4,161.4,Sugar},{7.,165.,Sugar},{0.,166.,Sugar}});
        if(Ornate)
        {
            // The quarter slot, a brass crank and a sweet left in the tray.
            const FBay Machine(Foot,Heart.X>0.?Pi:0.);
            Trim(Id,Machine,V(12.,-12.,34.),V(24.4,12.,75.),Gilt,2.6);
            Trim(Id,Machine,V(23.,-9.,38.),V(25.3,9.,71.8),Lead,1.7);
            Trim(Id,Machine,V(25.,-7.,64.),V(26.1,7.,68.2),Foil,.6);
            Patch(Id,Machine,-5.5,5.5,65.,67.,Cassis,26.5);
            Spin(Id,Machine.At(Lift(52.)),16,{{7.5,24.9,Dim},{8.4,26.,Gilt},{6.,27.,Foil},{3.,28.,Dim},{3.,31.,Gilt},{0.,31.,Gilt}},
                FQuat::FindBetweenNormals(V::UpVector,Machine.Out()));
            Trim(Id,Machine,V(29.,-8.,49.),V(32.,8.,55.),Gilt,1.4);
            Trim(Id,Machine,V(22.,-9.,15.),V(28.,9.,32.),Lead,1.8);
            Trim(Id,Machine,V(26.,-10.,16.),V(33.,10.,19.),Gilt,1.4);
            Gumball(Id,Machine.At(V(29.,1.,22.5)),V(4.4),Rose,-.81,4,10);
            Finial(Id,Foot+Lift(165.),5.);
        }
    }

    // The kitchen flue. It stands on its own footing outside the end wall.
    void Stack()
    {
        const int Id=Raise(Part::Masonry,{},340);
        const FBay Outer(V(0,1068,0),Pi*.5),Inner(V(0,1020,0),-Pi*.5),Left(V(-450,0,0),Pi),Right(V(-330,0,0),0.);
        Mass(Id,V(-470,1020,-20),V(-310,1076,330),Brick);
        Mass(Id,V(-450,1020,330),V(-330,1068,760),Brick);
        Slab(Id,V(-478,1018,-20),V(-302,1084,30),Clinker);
        Slab(Id,V(-476,1018,326),V(-304,1082,337),Icing,2.8);
        for(double Z:{470.,600.})Slab(Id,V(-455,1016,Z),V(-325,1073,Z+12.),Icing,2.8);
        Speckle(Id,FBay(V(0,1076,0),Pi*.5),312.,468.,40.,310.,7,111);
        for(double Z:{410.,541.,670.})
        {
            Drop(Id,Outer,390.,Z,17.);
            Drop(Id,Inner,-390.,Z,17.);
        }
        Flutes(Id,Outer,330.,450.,724.,752.,13.,6,1.,1.);
        Flutes(Id,Inner,-450.,-330.,724.,752.,13.,6,1.,1.);
        Flutes(Id,Left,-1068.,-1020.,724.,752.,13.,2,1.,1.);
        Flutes(Id,Right,1020.,1068.,724.,752.,13.,2,1.,1.);
        const Paint Dim=Shaded(Gilt,.72);
        for(double X:{-418.,-362.})
        {
            const V Foot(X,1044.,761.);
            Candy(Id,Foot,48.,15.,4,Sugar,Icing);
            Spin(Id,Foot,12,{{15.,43.,Dim},{18.8,46.4,Gilt},{19.6,51.,Gilt},{17.6,55.6,Shaded(Gilt,1.12)},{13.4,55.,Gilt},{12.4,50.,Dim}});
            Spin(Id,Foot,12,{{14.,52.,Lead},{0.,52.,Lead}});
        }
    }
    // A marble round on a sugar-stick leg, and the seat that goes with it.
    void Table(int Id,V Foot,double R)
    {
        Body(Id,Foot+V(-R*.86,-R*.86,0.),Foot+V(R*.86,R*.86,76.));
        const Paint Dim=Shaded(Gilt,.72);
        Spin(Id,Foot,16,{{R*.62,0.,Dim},{R*.62,1.6,Gilt},{R*.47,4.,Gilt},{R*.22,6.8,Dim},{7.6,11.5,Gilt},{6.4,15.,Dim}});
        Candy(Id,Foot+Lift(6.),64.,6.,4,Sugar,Icing);
        // The top has a rolled gilt edge, round enough to be looked at from a chair.
        Spin(Id,Foot,24,{{6.,68.,Shaded(Honey,.7)},{R*.92,69.,Honey},{R*.92,69.,Dim},{R*.985,70.,Gilt},{R,72.8,Gilt},
            {R*.985,75.4,Shaded(Gilt,1.12)},{R*.95,76.,Gilt},{R*.95,76.,Marble},{0.,76.,Marble}});
    }
    void Stool(int Id,V Foot,const Paint& Tone)
    {
        Body(Id,Foot+V(-14,-14,0),Foot+V(14,14,43));
        Spin(Id,Foot,12,{{14.,0.,Shaded(Honey,.7)},{14.,2.4,Honey},{8.2,8.,Honey},{4.8,18.,Honey},{4.6,26.,Honey},{7.4,33.,Shaded(Honey,.7)}});
        // The seat is seen from above, by whoever stands over it, so it is rounder than the leg.
        Spin(Id,Foot,16,{{6.,32.,Shaded(Gilt,.72)},{15.8,35.6,Gilt},{16.8,37.6,Shaded(Gilt,1.12)}});
        Spin(Id,Foot,16,{{16.4,37.2,Shaded(Tone,.7)},{17.2,39.6,Tone},{15.,42.,Tone},{8.,43.3,Shaded(Tone,1.08)},{0.,43.6,Shaded(Tone,1.08)}});
    }
    // A cake in tiers. The bottom tier has radius R. The icing rolls over the edge of a tier
    // and runs down it in five round drips, none of them as long as the next. A lip goes along
    // their edge, and is tucked in against the sponge.
    void Cake(int Id,V Foot,double R,int Tiers,const Paint& Sponge)
    {
        // How far the icing comes down at each of the four cuts to a drip, between its shortest
        // and the length of that drip. Then how far each ring of it lies from the axis.
        static constexpr double Long[5]={.42,.33,.45,.3,.38},Swell[4]={1.,.5,0.,.5},Reach[5]={.985,1.075,1.07,.95,0.};
        for(int J=0;J<Tiers;++J)
        {
            const double Wide=R*(1.-J*.29),Lo=J*R*.78,Hi=Lo+R*.78;
            Spin(Id,Foot,20,{{Wide*.98,Lo,Shaded(Sponge,.69)},{Wide,Lo+R*.15,Sponge},
                {Wide*1.015,Lo+R*.18,Marble},{Wide*1.014,Lo+R*.25,Fold},{Wide,Lo+R*.28,Sponge},{Wide,Hi-R*.12,Shaded(Sponge,.96)}});
            Skin(Id,4,1,20,true,[&](int N,int M)
            {
                const double Drop=FMath::Lerp(.17,Long[((M+1)/4+J)%5],Swell[M%4]);
                return Foot+Compass(M*Pi/10.+.3*J)*(Reach[N]*Wide)+Lift(Hi-R*(N==0?Drop:N==1?Drop-.05:N==2?.08:0.));
            },[&](int,int N)->const Paint&{return N?Icing:Fold;});
        }
        Maraschino(Id,Foot+Lift(Tiers*R*.78+R*.14),R*.24,.79+Tiers);
    }
    // A cup of tea, open at the top.
    void Cup(int Id,V Foot,double Sideways)
    {
        if(!Ornate)return;
        const Paint Dim=Shaded(Enamel,.68),Tea(Oak.Color,.2f);
        Spin(Id,Foot,20,{{5.,.1,Fold},{9.4,.8,Icing},{10.2,1.8,Gilt},{9.7,2.,Foil},{8.9,1.6,Fold},{5.,1.,Icing},{0.,1.,Icing}});
        Foot+=Lift(.96);
        Spin(Id,Foot,20,{{3.4,0.,Dim},{4.4,.9,Enamel},{6.2,4.2,Enamel},{6.9,8.2,Enamel},{7.,9.,Gilt},{6.4,9.,Gilt},{6.,7.4,Dim},
            {6.,7.4,Tea},{0.,7.4,Tea}});
        auto P=[&](double X,double Z){return Foot+V(X*Sideways,0.,Z);};
        Tube(Id,{P(6.,7.2),P(9.1,8.),P(10.3,6.4),P(9.1,3.8),P(5.,2.5)},V::RightVector,.78,.65,Gilt,7);
        Spin(Id,Foot,18,{{6.1,5.2,Foil},{6.53,5.7,Foil},{6.52,6.,Gilt},{6.,6.1,Gilt}});
    }
    // A sack of sugar, tied at the neck with its mouth pushed open.
    void Sack(int Id,V Foot,const Paint& Tone)
    {
        static constexpr double Girth[7][2]={{20.,0.},{25.,7.},{26.,20.},{23.6,35.},{17.,46.},{12.,51.},{15.4,58.}};
        static constexpr double Shade[7]={.66,.9,1.,1.,.94,.72,.96};
        Skin(Id,7,1,16,true,[&](int J,int M)
        {
            // The mouth falls into folds, and the cloth under the cord is gathered by them.
            const double Gather=J==7?(M%2?17.:21.):Girth[J][0]*(J==4 || J==6?(M%2?.93:1.05):1.);
            return Foot+Compass(M*Pi/8.)*Gather+Lift(J==7?(M%2?64.:66.5):Girth[J][1]);
        },[&](int,int J){return Shaded(Tone,J==7?1.06:Shade[J]);});
        // The sugar reaches the cloth all round.
        Spin(Id,Foot,16,{{15.9,60.,Shaded(Marble,.82)},{10.5,64.2,Marble},{0.,66.4,Marble}});
        Spin(Id,Foot,16,{{13.,48.,Shaded(Sugar,.7)},{15.2,50.,Sugar},{15.2,52.6,Sugar},{13.,54.4,Shaded(Sugar,.7)}});
    }

    // The shop and the kitchen. All of this stands on the ground by itself.
    void Fittings()
    {
        {
            // The long counter, with the till and the day's cakes on it.
            const int Id=Raise(Part::Prop,{},110);
            Body(Id,V(-288,-8,-6),V(-232,198,100));
            Slab(Id,V(-288,-8,-6),V(-232,198,100),Enamel,2.4);
            Slab(Id,V(-291,-11,-6),V(-229,201,10),Clinker);
            Slab(Id,V(-294,-14,98),V(-226,204,106),Marble,2.7);
            const FBay F(V(-232,95,0),0.),Aft(V(-288,95,0),Pi);
            for(int J=-1;J<2;++J)
            {
                Stud(Id,F,V(1.,J*66.,54.),29.,38.,20.,27.,Icing,J?Sugar:Treat);
                // Whoever serves has a drawer over every cupboard.
                Raised(Id,Aft,J*66.,83.,30.,11.,Honey);
                Raised(Id,Aft,J*66.,41.,30.,27.,Honey);
                Ball(Id,Aft.At(V(4.2,J*66.,83.)),V(2.8),Gilt,8);
            }
            for(double S:{-1.,1.})Stud(Id,FBay(V(-260.,95.+S*103.,0.),S*Pi*.5),V(1.,0.,54.),20.,38.,14.,27.,Icing,Sugar);
            const Paint Dim=Shaded(Gilt,.72);
            for(int J:{0,1})
            {
                const V Foot(-260.,26.+J*138.,106.);
                Spin(Id,Foot,20,{{12.,0.,Dim},{11.8,1.4,Gilt},{6.4,4.,Gilt},{3.8,8.,Gilt},{5.,11.,Dim},{15.,12.6,Gilt},{24.6,13.2,Gilt},
                    {25.2,14.4,Shaded(Gilt,1.12)},{24.6,15.,Gilt},{24.6,15.,Marble},{0.,15.,Marble}});
                Cake(Id,Foot+Lift(15.),18.,2,J?Treat:Sugar);
            }
            // The till is one curved bank over a brass drawer. The porcelain keys on
            // the slope face the customer. A strip of receipt paper curls out the top.
            Slab(Id,V(-280,78,106),V(-242,112,126),Gilt,2.2);
            static constexpr double Bank[10][2]={{-244.5,125.4},{-247.,131.5},{-253.,136.},{-259.5,139.4},{-262.6,142.8},{-265.6,145.6},
                {-271.,146.8},{-277.,145.4},{-280.,141.5},{-280.,125.4}};
            Skin(Id,9,1,1,false,[&](int J,int K){return V(Bank[J][0],K?108.:82.,Bank[J][1]);},[&](int,int)->const Paint&{return Enamel;},V(1.,0.,1.));
            for(double Y:{82.,108.})
            {
                // From the low corner at the back, which sees the whole outline.
                V Cheek[10];
                for(int J=0;J<10;++J)Cheek[J]=V(Bank[(J+9)%10][0],Y,Bank[(J+9)%10][1]);
                Plate(Id,Cheek,V(0.,Y-95.,0.),Enamel);
            }
            Ball(Id,V(-242,95,118),V(5.),Sugar);
            if(Ornate)
            {
                const FQuat Tilt(V::RightVector,.61);
                for(int J=-2;J<=2;++J)for(int Row:{0,1})
                {
                    const V Key(-248.-Row*5.,95.+4.7*J,131.7+Row*4.3);
                    const Paint& Cap=(J+Row)%3?Icing:Sugar;
                    Spin(Id,Key,8,{{1.3,-1.7,Lead},{1.2,1.9,Toffee},{2.,2.6,Gilt},{1.85,3.4,Cap},{0.,3.4,Cap}},Tilt);
                }
                Slab(Id,V(-274.,87.,145.),V(-270.,103.,147.7),Lead,.78);
                Skin(Id,6,1,1,false,[&](int J,int K)
                {
                    const double T=J/6.;
                    return V(-272.-6.4*T*T,K?101.:89.,146.+11.*sin(T*1.64));
                },[&](int,int J)->const Paint&{return J?Icing:Fold;},V(1.,0.,.2));
            }
        }
        {
            // A stepped window, dressed for the street.
            const int Id=Raise(Part::Prop);
            Mass(Id,V(272,182,-6),V(342,322,50),Honey);
            Mass(Id,V(272,182,50),V(306,322,80),Honey);
            Slab(Id,V(268,178,78),V(309,326,83),Icing,1.7);
            Slab(Id,V(306,178,48),V(345,326,53),Icing,1.7);
            // Panelled towards the room and the door.
            for(double S:{-1.,1.})Raised(Id,FBay(V(272,252,0),Pi),S*35.,38.,32.,32.,Honey);
            Raised(Id,FBay(V(307,182,0),-Pi*.5),0.,23.,31.,20.,Honey);
            Cake(Id,V(326,252,53),19.,4,Sugar);
            Cake(Id,V(326,206,53),14.,2,Treat);
            Cake(Id,V(326,298,53),14.,2,Mint);
            for(int J=0;J<3;++J)Jar(Id,V(287,206.+J*46.,83),15.,44.,Sweet(J));
        }
        {
            // Sweets on strings turn in the other window, over the stair foot. The strings come
            // down from the ceiling.
            for(int J=0;J<5;++J)
            {
                const double Y=-310.+J*30.,Low=J%2?152.:128.;
                Bar(Loft[0],V(336,Y,297),V(336,Y,Low),.7,Icing,3);
                for(int M=0;M<3;++M)
                {
                    // Boiled sweets, with a paler sugar pulled through them.
                    const Paint& Boiled=Sweet(J+M);
                    const Paint Pulled=Blend(Boiled,Icing,.5);
                    Swirl(Loft[0],V(336,Y,Low+M*38.),FQuat::Identity,6,6,.9,[](double U){return FVector2D(9.*sin(Pi*U),-8.*cos(Pi*U));},
                        [&](int N)->const Paint&{return N%2?Pulled:Boiled;});
                }
            }
        }
        {
            // The boiling range, with three coppers and a hood over the fire.
            const int Id=Raise(Part::Masonry,{},240);
            Mass(Id,V(-560,904,-20),V(-200,992,92),Clinker);
            Body(Id,V(-518,912,92),V(-242,984,150));
            Slab(Id,V(-566,898,90),V(-194,992,99),Icing,2.8);
            const FBay F(V(0,904,0),-Pi*.5);
            const Paint Dim=Shaded(Gilt,.72);
            for(int J=0;J<3;++J)
            {
                const double X=-472.+J*92.;
                const V Foot(X,948.,99.);
                const Paint& Syrup=J==1?Mint:J?Amber:Rose;
                // A full belly and a rolled brim, with syrup that stands up a little in the middle.
                Spin(Id,Foot,20,{{25.6,0.,Shaded(Copper,.6)},{27.6,3.,Copper},{32.4,15.,Copper},{34.8,28.,Copper},{35.2,41.5,Shaded(Copper,.8)},
                    {35.2,41.5,Dim},{38.2,43.,Gilt},{39.,46.4,Gilt},{37.4,49.6,Shaded(Gilt,1.12)},{34.6,49.8,Gilt},{33.,46.,Dim}});
                Spin(Id,Foot,20,{{33.6,46.8,Shaded(Syrup,.82)},{22.,48.,Syrup},{0.,48.6,Syrup}});
                // The fire is palest at the bed, and cut to the same places as the arch over it.
                const FArch Fire{28.,42.,66.};
                const FBay G=F.Moved(V(0.,X,0.));
                Skin(Id,1,1,Bends,false,[&](int N,int K)
                {
                    const double U=double(K)/Bends;
                    return N?Fire.Spot(G,U,0.,1.):G.At(V(1.,28.*cos(Pi*U),12.));
                },[&](int,int N)->const Paint&{return N?Flame:Amber;},G.Out());
                Hoop(Id,G,Fire,8.,5.,Icing,Copper);
            }
            if(Ornate)Kit.Kindle(Id,Kit.At(V(-380,872,64)),22.,0xff7a2e);
            const V Low[]={V(-524,900,206),V(-236,900,206),V(-236,992,206),V(-524,992,206)};
            const V Top[]={V(-440,948,296),V(-320,948,296),V(-320,992,296),V(-440,992,296)};
            const V Outward[]={V(0,-1,.4),V(1,0,.4),V(0,1,0),V(-1,0,.4)};
            // The hood sweeps up into the flue. The skin inside it is a little way off the outer one.
            for(int J:{0,1,3})for(double S:{-1.,1.})Skin(Id,4,1,1,false,[&](int N,int K)
            {
                const int At=(J+K)%4;
                const double T=N/4.;
                V Spot=FMath::Lerp(Low[At],Top[At],1.-FMath::Pow(1.-T,1.6));
                Spot.Z=FMath::Lerp(206.,296.,T);
                return S<0.?Spot-Outward[J]*.7:Spot;
            },[&](int,int N){return Shaded(Copper,.8+.07*N);},Outward[J]*S);
            Slab(Id,V(-528,896,200),V(-232,904,212),Gilt,2.2);
            for(double X:{-526.,-234.})
            {
                Slab(Id,V(X-4.,896,200),V(X+4.,992,212),Gilt,2.2);
                Bar(Id,V(X,904,98),V(X,904,204),4.,Iron,10);
            }
        }
        {
            // The pulling table, and a length of rock that is still warm.
            const int Id=Raise(Part::Prop,{},110);
            Mass(Id,V(-306,694,-6),V(-134,776,80),Honey);
            Slab(Id,V(-312,688,80),V(-128,782,90),Marble,2.8);
            // Cupboards along both sides and a panel at either end.
            for(double S:{-1.,1.})
            {
                const FBay Long(V(-220.,735.+S*41.,0.),S*Pi*.5),Short(V(-220.+S*86.,735.,0.),S>0.?0.:Pi);
                for(int J=-1;J<2;++J)Raised(Id,Long,J*56.,38.,25.,33.,Honey);
                Raised(Id,Short,0.,38.,34.,33.,Honey);
            }
            Swirl(Id,V(-290,722,100),FQuat(V::RightVector,Pi*.5),6,14,4.2,[](double U)
            {
                // Closer rows towards the ends, to round them off.
                const double Along=69.-69.*cos(Pi*U),End=FMath::Min(Along,138.-Along);
                return FVector2D(End<10.?FMath::Sqrt(FMath::Max(0.,20.*End-End*End)):10.,Along);
            },[&](int J)->const Paint&{return J%2?Icing:Sugar;});
            for(int J=0;J<5;++J)Gumball(Id,V(-280.+J*22.,758,95),V(9,7,6),Sweet(J),-1.05,6,14);
        }
        {
            // Sugar in sacks by the garden window.
            const int Id=Raise(Part::Prop);
            Body(Id,V(-92,884,-6),V(-10,978,66));
            for(int J=0;J<3;++J)Sack(Id,V(J==2?-38.:-64.+J*6.,J==2?930.:906.+J*48.,0.),J==1?Fold:Icing);
        }
        // They hang from the ceiling, between its beams.
        Lamp(Loft[3],V(-260,95,296),22.,13.);
        Lamp(Loft[1],V(306,252,296),16.,12.);
        Lamp(Terrace[1],V(-220,735,296),22.,13.);
    }

    // The tea parlour upstairs.
    void Parlour()
    {
        {
            // One corner seat under two windows, around the best table.
            const int Id=Raise(Part::Prop,{Loft[1]},110);
            Mass(Id,V(308,178,LoftZ),V(352,322,LoftZ+36.),Honey);
            Mass(Id,V(126,320,LoftZ),V(254,362,LoftZ+36.),Honey);
            const FBay Settle(V(308,250,0),Pi),Bench(V(190,320,0),-Pi*.5);
            for(int J=0;J<3;++J)
            {
                Raised(Id,Settle,(J-1)*48.,LoftZ+18.,20.5,13.5,Honey);
                Raised(Id,Bench,(J-1)*42.,LoftZ+18.,17.5,13.5,Honey);
                Pad(Id,V(306,180.+J*48.,LoftZ+36.),V(351,224.+J*48.,LoftZ+46.),J==1?Icing:Cloth);
                Pad(Id,V(128.+J*42.,318,LoftZ+36.),V(168.+J*42.,361,LoftZ+46.),J==1?Icing:Cloth);
            }
        }
        {
            const int Id=Raise(Part::Prop,{Loft[1]});
            const V Foot(234.,254.,LoftZ);
            Table(Id,Foot,37.);
            Cake(Id,Foot+V(-6,8,76),12.,3,Rose);
            Cup(Id,Foot+V(18,-10,76),1.);
        }
        {
            const int Id=Raise(Part::Prop,{Loft[2]});
            const V Foot(70.,235.,LoftZ);
            Table(Id,Foot,37.);
            Stool(Id,Foot+V(0.,-66.,0.),Cloth);
            Stool(Id,Foot+V(0.,66.,0.),Cloth);
            Jar(Id,Foot+V(4,4,76),11.,34.,Sweet(1));
            Cup(Id,Foot+V(-16,-14,76),-1.);
        }
        {
            // A sideboard with its back to the stairwell.
            const int Id=Raise(Part::Prop,{Loft[2]},110);
            Body(Id,V(-58,-172,LoftZ),V(68,-126,LoftZ+80.));
            Slab(Id,V(-58,-172,LoftZ),V(68,-126,LoftZ+80.),Enamel,2.2);
            Slab(Id,V(-63,-174,LoftZ+80.),V(73,-120,LoftZ+87.),Honey,2.,true);
            const FBay F(V(5,-126,0),Pi*.5);
            for(int J:{0,1})
            {
                const double Y=J*62.-31.;
                Raised(Id,F,Y,LoftZ+41.,27.,31.,Icing,2.4);
                Lozenge(Id,F,V(3.4,Y,LoftZ+41.),20.,27.,J?Treat:Sugar);
            }
            for(int J=0;J<4;++J)Jar(Id,V(-44.+J*33.,-148,LoftZ+87.),13.,42.-J%2*8.,Sweet(J+2));
        }
        Lamp(Deck[1],V(234,254,596),54.,14.);
        Lamp(Deck[1],V(70,235,596),54.,14.);
        Lamp(Deck[0],V(40,-272,596),72.,15.);
    }
    // A striped cane with a lamp in its crook. Yaw is where the crook points.
    void Cane(int Id,V Foot,double Tall,double Yaw)
    {
        constexpr double Bend=27.;
        Body(Id,Foot+V(-9,-9,-10),Foot+V(9,9,Tall+20.));
        Slab(Id,Foot+V(-14,-14,-12),Foot+V(14,14,20),Enamel,2.6);
        if(!Ornate)return;
        const V Ahead=Compass(Yaw),Heart=Foot+Ahead*Bend+Lift(Tall),Flat=V::UpVector^Ahead;
        const Paint Dark=Shaded(Enamel,.58);
        Spin(Id,Foot,16,{{13.,19.,Dark},{12.8,23.,Enamel},{11.,27.,Gilt},{8.8,31.,Toffee},
            {8.8,31.,Enamel},{10.9,39.,Enamel},{9.,48.,Dark},{9.,48.,Gilt},{11.2,50.,Gilt},{10.6,53.,Foil},{7.,54.,Gilt}});
        // The stick and its crook are one piece. The stripes wind round both at the same rate.
        constexpr int Crook=16;
        const double Climb=Tall-18.;
        const int Shaft=FMath::CeilToInt32(Climb/18.);
        Skin(Id,Shaft+Crook,6,3,true,[&](int J,int K)
        {
            const double Up=Climb*FMath::Min(double(J)/Shaft,1.),T=J>Shaft?Pi*(J-Shaft)/Crook:0.;
            const double A=K*Pi/9.+.02*(Up+Bend*T);
            const V Run=Ahead*sin(T)+Lift(cos(T)),Middle=Foot+Lift(18.+Up+Bend*sin(T))+Ahead*(Bend*(1.-cos(T)));
            return Middle+(Flat*cos(A)+(Run^Flat)*sin(A))*(8.*Strand(K));
        },[&](int S,int)->const Paint&{return S%2?Sugar:Icing;},V::ZeroVector,true);
        Ball(Id,Heart+Ahead*Bend,V(9.5),Gilt);
        Spin(Id,Foot+Lift(Tall-23.),14,{{7.8,0.,Toffee},{11.,4.,Gilt},{10.8,8.,Foil},{8.,10.,Gilt}});
        // Tied at the crook, where the bowed post meets the ankle of the lamp.
        Tube(Id,{Foot+Lift(Tall-17.),Heart+Lift(-4.),Heart+Ahead*12.+Lift(11.),Heart+Lift(18.),Heart-Ahead*10.+Lift(12.),Heart-Ahead*8.},
            Flat,2.15,1.65,Gilt,7);
        Ball(Id,Heart-Ahead*8.,V(3.1),Foil,8);
        Lamp(Id,Heart+Ahead*Bend-Lift(6.),5.,12.);
    }
    void Planter(int Id,V Lo,V Hi,int Count,double R)
    {
        Mass(Id,Lo,Hi,Enamel);
        Slab(Id,V(Lo.X-4.,Lo.Y-4.,Hi.Z-5.),V(Hi.X+4.,Hi.Y+4.,Hi.Z+3.),Icing,2.6);
        const bool Long=Hi.X-Lo.X>Hi.Y-Lo.Y;
        const V Heart((Lo.X+Hi.X)*.5,(Lo.Y+Hi.Y)*.5,Hi.Z+R*.6);
        const V Reach=Long?V((Hi.X-Lo.X)*.5-6.,0.,0.):V(0.,(Hi.Y-Lo.Y)*.5-6.,0.);
        Blooms(Id,Heart-Reach,Heart+Reach,Count,R);
    }

    // A macaron has two rounded caps, a crinkled foot and a pale layer of cream.
    void Macaron(int Id,V Foot,double R,const Paint& Colour,double Phase)
    {
        const Paint Shell=Blend(Colour,Icing,.19),Baked=Shaded(Colour,.69);
        Spin(Id,Foot,16,{{R*.65,0.,Baked},{R*.93,R*.09,Colour},{R,R*.23,Shell},{R*.97,R*.31,Colour},
            {R*.85,R*.32,Baked},{R*.85,R*.32,Fold},{R*.94,R*.41,Icing},{R*.91,R*.49,Fold},
            {R*.91,R*.49,Baked},{R,R*.59,Colour},{R*.98,R*.73,Shell},{R*.78,R*.84,Shell},{0.,R*.88,Shell}});
        for(double H:{.29,.55})
            Skin(Id,2,1,20,true,[&](int J,int K)
            {
                const double Wave=sin(13.*K+Phase);
                return Foot+Compass(.1*Pi*K+Phase)*(R*(J==1?1.02+.03*Wave:.91))+Lift(R*(H+.067*(J-1)+.019*Wave));
            },[&](int,int J)->const Paint&{return J==1?Colour:Baked;});
    }
    // Outdoors: the patio, the street and the open decks.
    void Yard()
    {
        {
            const int Id=Raise(Part::Prop);
            // Bedded a little into the lawn, so every foot meets the ground.
            const V Foot(452.,474.,-3.);
            Table(Id,Foot,37.);
            Stool(Id,Foot+V(62,-4,0),Cloth);
            Stool(Id,Foot+V(-6,-62,0),Cloth);
            // Beside the pole of the parasol, and not round it.
            Cake(Id,Foot+V(15,11,76),13.,2,Sugar);
            Bar(Id,Foot+Lift(75.),Foot+Lift(328.),3.,Icing,10);
            Swirl(Id,Foot+Lift(273.),FQuat::Identity,12,6,0.,
                [](double U){return FVector2D(98.*FMath::Pow(1.-U,.85)+1.5,56.*U);},
                [&](int J)->const Paint&{return J%2?Icing:Cloth;},.07);
            // As many cuts as the cloth over it, or the sky would show between the two. It is a
            // little darker up in the peak, and its light turns round that without a seam.
            Spin(Id,Foot,24,{{0.,327.,Shaded(Fold,.86)},{99.,271.,Fold}});
            Frill(Id,Foot+Lift(274.),FQuat(V::RightVector,Pi),98.,101.,15.,12,Cloth,Icing);
            Finial(Id,Foot+Lift(326.),7.);
        }
        const FBay Lawn(V(592,0,0),0.);
        {
            const int Id=Raise(Part::Masonry,{},180);
            Mass(Id,V(560,402,-20),V(592,510,66),Brick);
            Coping(Id,Lawn,402.,510.,62.,32.,6,Sugar,Icing);
            Blooms(Id,V(576,416,77),V(576,496,77),6,15.);
            for(int J=0;J<2;++J)Lozenge(Id,Lawn,V(1.,432.+J*48.,30.),17.,24.,Treat);
        }
        {
            const int Id=Raise(Part::Masonry,{},180);
            Mass(Id,V(560,690,-20),V(592,800,66),Brick);
            Coping(Id,Lawn,690.,800.,62.,32.,6,Sugar,Icing);
            for(int J=0;J<2;++J)Lozenge(Id,Lawn,V(1.,721.+J*48.,30.),17.,24.,Treat);
            const int Post=Raise(Part::Timber,{Id},90);
            Cane(Post,V(576,745,68),188.,Pi);
            // Paper flags from the parlour wall to the cane over the patio.
            const int Cord=Kit.Tether(UpLane[0],Post);
            const V Tack(300.,389.,536.),Tie(549.,745.,290.);
            constexpr int Flags=11;
            auto Hang=[&](int J){const double U=double(J)/Flags;return FMath::Lerp(Tack,Tie,U)-Lift(170.*U*(1.-U));};
            for(int K=0;K<Flags;++K)
            {
                const V A=Hang(K),B=Hang(K+1),Along=B-A,Out=(Along^V::UpVector).GetSafeNormal();
                Bar(Cord,A,B,1.2,Icing,3);
                Chip(Cord,A+Along*.1,A+Along*.9,A+Along*.5-Lift(29.),Out,Sweet(K));
            }
        }
        for(double S:{-1.,1.})Cane(Raise(Part::Timber,{},110),V(720.,S*215.,0.),236.,-S*Pi*.5);
        {
            // The barrow that goes to the fair.
            constexpr double Slew=.35;
            const int Id=Raise(Part::Timber,{},120);
            const FBay F(V(566.,-520.,0.),Slew);
            Kit.Block(Id,F.At(Lift(50.)),V(72.,38.,56.),F.Turn);
            Trim(Id,F,V(-70,-36,32),V(70,36,96),Enamel,2.8);
            Trim(Id,F,V(-76,-42,96),V(76,42,106),Honey,2.4,true);
            // Its awning hangs a little between the eaves and the ridge. T runs up to the ridge.
            auto Fall=[](double T){return 199.+36.*T-14.*T*(1.-T);};
            for(double S:{-1.,1.})
            {
                const FBay Wheel(F.At(V(-26.,S*43.,32.)),Slew+S*Pi*.5),Flank(F.At(V(0.,S*36.,0.)),Slew+S*Pi*.5);
                Ring(Id,Wheel,V(0.),24.,8.,5.,14,Icing,Sugar);
                Pinwheel(Id,Wheel,V(1.,0.,0.),25.,8,0.,Honey,Icing);
                const FQuat Axle=FQuat::FindBetweenNormals(V::UpVector,Wheel.Out());
                Spin(Id,Wheel.Base,28,{{31.,-7.,Oak},{33.,-6.,Cassis},{33.,2.,Cassis},{31.,5.,Gilt},{30.,4.,Toffee}},Axle);
                Spin(Id,Wheel.Base,12,{{7.,0.,Toffee},{8.,5.,Gilt},{6.,7.,Foil},{2.,10.,Gilt},{0.,10.,Toffee}},Axle);
                Stud(Id,Flank,V(1.,-S*38.,66.),25.,26.,18.,19.,Gilt,Treat);
                Bar(Id,F.At(V(56.,S*30.,-4.)),F.At(V(56.,S*30.,40.)),4.,Honey,8);
                // Turned handles, thick where they are held and round at the end.
                const V Grip=F.At(V(-68.,S*30.,86.));
                Spin(Id,Grip,8,{{3.3,0.,Honey},{3.1,30.,Honey},{4.2,38.,Honey},{4.,45.,Shaded(Honey,1.1)},{2.4,48.4,Honey},{0.,49.2,Honey}},
                    FQuat::FindBetweenNormals(V::UpVector,(F.At(V(-116.,S*30.,96.))-Grip).GetSafeNormal()));
                // The posts go up into the cloth.
                for(double X:{-64.,64.})Bar(Id,F.At(V(X,S*34.,104.)),F.At(V(X,S*34.,208.)),3.5,Icing,10);
                for(double Out:{-1.,1.})
                {
                    Skin(Id,3,6,2,false,[&](int J,int K)
                    {
                        return F.At(V(K*13.5-81.,S*52.*(1.-J/3.),Fall(J/3.)+Out+(K%2?1.8*sin(Pi*J/3.):0.)));
                    },[&](int N,int)->const Paint&{return N%2?Icing:Cloth;},F.Turn.RotateVector(V(0.,S*.7,1.))*Out);
                    // The end is cut to the same line, from the middle of its foot.
                    V Cheek[8]={F.At(V(S*79.+Out*.3,0.,199.))};
                    for(int J=0;J<7;++J)
                    {
                        const double T=1.-FMath::Abs(J-3)/3.;
                        Cheek[J+1]=F.At(V(S*79.+Out*.3,52.*(3-J)/3.,Fall(T)));
                    }
                    Plate(Id,Cheek,F.Out()*Out,Icing);
                }
                // The striped valance is turned under, stitched and weighted at each seam.
                const FBay Hem(F.At(V(0.,S*52.,199.)),Slew+S*Pi*.5);
                Skin(Id,4,6,6,false,[&](int J,int K)
                {
                    const double Drop=7.+10.*sin(Pi*(K%6)/6.);
                    static constexpr double X[]={-2.,1.,1.8,.2,-1.4};
                    static constexpr double Up[]={1.2,-.9,2.9,0.,2.};
                    return Hem.At(V(X[J],-81.+4.5*K,Up[J]-(J>=2?Drop:0.)));
                },[&](int N,int J)->const Paint&{return J>=3?Gilt:N%2?Icing:Cloth;},Hem.Out());
                for(double X:{-64.,64.})
                    Spin(Id,F.At(V(X,S*34.,173.)),8,{{3.,0.,Toffee},{5.,3.,Gilt},{4.1,6.,Foil},{7.1,14.,Gilt},{5.7,17.,Toffee},{0.,17.,Toffee}});
            }
            Bar(Id,F.At(V(-82.,0.,235.)),F.At(V(82.,0.,235.)),2.7,Gilt,8);
            for(double S:{-1.,1.})Finial(Id,F.At(V(S*76.,0.,236.)),5.4);
            for(int J=0;J<3;++J)Jar(Id,F.At(V(J*32.-48.,(J%2)*22.-11.,106.)),13.,38.,Sweet(J+1));
            if(Ornate)for(int J:{0,1})
            {
                const V Tray=F.At(V(J?45.:51.,J?-16.:13.,106.));
                Spin(Id,Tray,16,{{9.,0.,Toffee},{15.,1.,Gilt},{15.5,2.8,Foil},{11.,2.,Marble},{0.,2.,Marble}});
                for(int K=0;K<(J?2:3);++K)
                    Macaron(Id,Tray+F.Turn.RotateVector(V(1.12*cos(K*3.1),1.5*sin(K*3.7),2.+K*9.5)),10.9,Sweet(2*K+J),K*.37);
            }
        }
        {
            const int Id=Raise(Part::Prop,{Terrace[2]},110);
            Planter(Id,V(-694,436,LoftZ),V(-560,484,LoftZ+48.),7,17.);
        }
        {
            // Crates of sugar loaves, stacked where the terrace needs cover.
            const int Id=Raise(Part::Prop,{Terrace[3]},120);
            Mass(Id,V(-650,790,LoftZ),V(-566,862,LoftZ+64.),Honey);
            Mass(Id,V(-560,806,LoftZ),V(-508,862,LoftZ+44.),Honey);
            for(double Z:{8.,48.})Slab(Id,V(-652,788,LoftZ+Z),V(-564,864,LoftZ+Z+8.),Oak);
            for(double Z:{6.,30.})Slab(Id,V(-562,804,LoftZ+Z),V(-506,864,LoftZ+Z+8.),Oak);
            for(int J=0;J<3;++J)Spin(Id,V(-534.+J%2*4.,820.+J*15.,LoftZ+44.),12,
                {{7.8,0.,Fold},{8.2,2.,Icing},{6.6,13.,Icing},{3.8,21.4,Icing},{1.7,24.4,Icing},{0.,25.,Icing}});
            Lozenge(Id,FBay(V(-608,790,0),-Pi*.5),V(1.,0.,LoftZ+32.),17.,14.,Sugar);
        }
        {
            const int Id=Raise(Part::Prop,{Deck[3]},110);
            Planter(Id,V(-462,70,RoofZ),V(-420,250,RoofZ+50.),8,18.);
        }
    }

    // Loot, each with the walk to it from the street. The routes share the
    // doors but every storey has its own way in.
    void Sockets()
    {
        constexpr double L=LoftZ,T=RoofZ;
        // Behind the counter, in the lee of the staircase.
        Kit.Chest(V(-392,-290,0),Pi*.5);
        Kit.Walk({V(1620,0,0),V(366,0,0),V(160,-30,0),V(-60,-96,0),V(-392,-96,0),V(-392,-148,0)});
        // In the kitchen, by way of the patio.
        Kit.Chest(V(-620,500,0),0.);
        Kit.Walk({V(1620,0,0),V(900,420,0),V(650,600,0),V(26,600,0),V(-140,600,0),V(-300,500,0),V(-478,500,0)});
        // In the parlour, up the outside stair and across the terrace.
        Kit.Chest(V(-390,290,L),0.,Loft[5]);
        Kit.Walk({V(1620,0,0),V(900,500,0),V(700,920,0),V(560,920,0),V(40,920,L),V(-60,925,L),V(-60,376,L),V(-60,290,L),V(-248,290,L)});
        // Behind the sign, in the open all the way.
        Kit.Chest(V(290,54,T),Pi,Deck[1]);
        Kit.Walk({V(1620,0,0),V(900,500,0),V(700,920,0),V(560,920,0),V(40,920,L),V(-60,933,L),V(-260,933,L),V(-260,870,L),
            V(-260,390,T),V(-260,200,T),V(0,54,T),V(148,54,T)});

        // The other ways through: patio door, kitchen arch, postern and the
        // inside stair.
        Kit.Walk({V(1300,600,0),V(650,600,0),V(300,560,0),V(160,470,0),V(160,376,0),V(160,250,0),V(100,40,0),V(-60,-96,0),
            V(-392,-96,0),V(-392,-148,0)});
        Kit.Walk({V(1620,0,0),V(366,0,0),V(170,40,0),V(-90,240,0),V(-225,300,0),V(-225,376,0),V(-225,460,0),V(-330,500,0),V(-478,500,0)});
        Kit.Walk({V(-1300,740,0),V(-726,740,0),V(-560,700,0),V(-440,600,0),V(-478,500,0)});
        Kit.Walk({V(1620,0,0),V(366,0,0),V(279,-70,0),V(279,-272,0),V(206,-272,0),V(-314,-272,L),V(-393,-272,L),V(-393,-60,L),
            V(-248,110,L),V(-248,290,L)});
    }

    void Build()
    {
        Shell();
        Floors();
        Storey();
        Roof();
        Wing();
        Flights();
        Shopfront();
        Sign();
        Pavilion();
        Stack();
        Fittings();
        Parlour();
        Yard();
        Sockets();
    }
};
}

void Bonbon(FNightLandscape& Site,FVector Origin,double Yaw,int Edition)
{
    BonbonArt::FBonbon(Site,Origin,Yaw,Edition).Build();
}
}
