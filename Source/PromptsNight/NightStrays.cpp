#include "NightLandscape.h"
#include "NightAtlas.h"
#include "Misc/App.h"

// Souvenirs in the open country. Deliberately sparse, at the edge of
// the fighting space. They share the same damage ledger as the houses.
namespace NightFinds
{
void Artifact(FNightBuild& Kit,int Field,int Variation,float Damp,FLinearColor Earth);

namespace
{
using Vec=FVector;
using Paint=Reef::FPaint;
using Reef::Dye;

struct FCairnSite
{
    int Field,Variation,X,Y,Degrees;
};
constexpr FCairnSite Sites[]={
#include "NightDrifts.inl"
};

constexpr double Lap=UE_DOUBLE_TWO_PI;

// ---- Colour. Alpha is light in these materials, so rock and soil have none.

FLinearColor Hue(uint32 Hex){return Dye(Hex,0.f);}
FLinearColor Blend(FLinearColor A,FLinearColor B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
FLinearColor Dim(FLinearColor A,double K){return FLinearColor(float(A.R*K),float(A.G*K),float(A.B*K),A.A);}
Paint Shaded(Paint Ink,double K)
{
    Ink.Color=Dim(Ink.Color,K);
    return Ink;
}
Paint Mixed(Paint Ink,FLinearColor Other,double T)
{
    Ink.Color=Blend(Ink.Color,Other,T);
    return Ink;
}

// ---- What the chisel works with.

// One corner of a surface: where it is, which way it looks, and its paint.
struct FNick
{
    Vec At,Out;
    Paint Tone;
};
// One step on the outline of something turned, or of a course laid round the stone: how
// far out it is, how high, and its paint. The same place twice running is a sharp edge. A
// turned step can do with a Share of the sides, since corners show less towards the middle.
struct FTurn
{
    double Out,Up;
    Paint Tone;
    int Share=1;
};
// One place along a raised line: its two edges, and the height of the crest between them.
struct FStroke
{
    FVector2D Left,Right;
    double Crest;
};
// A flat place to work on: its middle, the way it looks, and what is right and up on it.
struct FBench
{
    Vec Heart,Out,Right,Rise;
    Vec At(double X,double Y,double Up=0.) const {return Heart+Right*X+Rise*Y+Out*Up;}
};

// A waystone, drawn around its one box. The two broad sides are dressed and carry a
// medallion. The narrow ones and the corners are as the quarry left them, and two old
// beds show there as ledges. Sides and arrises are numbered anticlockwise from the +X
// side, and arris K is where side K begins. Nothing here is solid or left to chance.
struct FWaystone
{
    // Courses of corners, from just under the soil up to the collar.
    static constexpr int Rows=7;
    // A place round the head of the stone, on side K.
    struct FPost
    {
        int K;
        double U;
        Vec At,Out;
    };

    FNightBuild& Kit;
    Reef::FReefMesh& Mesh;
    const bool Blossom, Wind;
    const Vec Size;
    const double High,Middle,Wet;
    const FLinearColor Soil,Silt,Dusk,Body,Lit,Worn;
    const Paint Glaze,Line,Pearl;
    double Stack[8][Rows+1];
    TArray<FPost,TInlineAllocator<32>> Posts;

    FWaystone(FNightBuild& Build,int Id,bool Flower,bool Breeze,Vec Half,double Top,double Damp,FLinearColor Earth)
        :Kit(Build),Mesh(Build.Art(Id)),Blossom(Flower),Wind(Breeze),Size(Half),High(Top),Middle(Top*.47),Wet(Damp),
         Soil(Earth.R,Earth.G,Earth.B,0.f),
         Silt(Dim(Blend(Soil,Hue(Flower?0x46405a:0x9cc3c8),.2),.78-.16*Damp)),
         Dusk(Blend(Hue(Flower?0x352c48:0x24405a),Soil,.1)),
         Body(Blend(Hue(Flower?0x5d4f70:0x4c6b81),Soil,.16)),
         Lit(Blend(Hue(Flower?0x7f7093:0x7597a8),Soil,.1)),
         Worn(Hue(Flower?0xb9a6b6:0xb7d3d6)),
         Glaze(Flower?0xdf3953:Breeze?0xf29c22:0x07b8bf,.26f),
         Line(0xffd67b,.38f,.37f,.14f),
         Pearl(Flower?0xffdfcf:Breeze?0xffefd2:0xbff5ed,.36f,0.f,.08f)
    {
        for(int K=0;K<8;++K)for(int J=0;J<=Rows;++J)Stack[K][J]=Course(J,Arris(K,60.));
        for(int K=0;K<8;++K)
        {
            const int Cells=K%4==0?4:K%2?2:3;
            const double Near=7./Long(K);
            for(int I=0;I<=Cells;++I)
            {
                const double U=FMath::Lerp(Near,1.-Near,double(I)/Cells);
                const Vec P=Side(K,U,High-31.,1);
                Posts.Add({K,U,Vec(P.X,P.Y,0.),Look(K,U,High-31.).GetSafeNormal2D()});
            }
        }
    }

    // ---- The form.

    // The real ground under a local point. The limit only matters on a test bench,
    // where a stone may stand far off the island's own surface.
    double Ground(double X,double Y) const
    {
        const Vec P=Kit.At(Vec(X,Y,0.));
        return FMath::Clamp(Kit.Site.Height(P.X,P.Y)-Kit.Origin.Z,-64.,64.);
    }
    static Vec Plan(int K)
    {
        static const Vec Rim[]={{1,-.81,0},{1,.82,0},{.68,1,0},{-.74,1,0},{-1,.77,0},{-1,-.73,0},{-.75,-1,0},{.71,-1,0}};
        return Rim[K&7];
    }
    double Long(int K) const {return ((Plan(K+1)-Plan(K))*Size).Size();}
    // The stone leans in a little towards its collar and spreads at the foot.
    double Spread(double Z) const
    {
        const double Foot=FMath::Max(0.,(15.-Z)/103.);
        return FMath::Lerp(1.02,.98,FMath::Clamp((Z-15.)/(High-45.),0.,1.))+.09*Foot*FMath::Sqrt(Foot);
    }
    Vec Arris(int K,double Z) const {return Plan(K)*Size*Spread(Z)+Vec(0.,0.,Z);}
    // How rough a side is at U along it: nothing where it is dressed, one where it is raw.
    // The corners run from one to the other.
    static double Raw(int K,double U)
    {
        switch(K&7)
        {
        case 0:case 4:return 0.;
        case 2:case 6:return 1.;
        case 1:case 5:return U;
        default:return 1.-U;
        }
    }
    double Grain(Vec P) const
    {
        const double Turn=Blossom?0.:2.1;
        return 1.1*FMath::Sin(.043*P.X+.051*P.Z+Turn)*FMath::Cos(.038*P.Y-.029*P.Z)+.6*FMath::Sin(.031*(P.X-P.Y)+.062*P.Z);
    }
    // A place on a side. Every side is a little full in the middle. Bed is 0 to 2 from the
    // ground up, and raw rock steps back from one bed to the next.
    Vec Side(int K,double U,double Z,int Bed) const
    {
        const Vec A=Arris(K,Z),B=Arris(K+1,Z),P=FMath::Lerp(A,B,U);
        const double Full=(K&1?2.2:K&2?3.:1.6)*FMath::Sin(UE_DOUBLE_PI*U);
        return P+((B-A)^Vec::UpVector).GetSafeNormal()*(Full+Raw(K,U)*(2.4*(1-Bed)+Grain(P)));
    }
    Vec Look(int K,double U,double Z) const
    {
        return ((Side(K,U+.01,Z,1)-Side(K,U-.01,Z,1))^(Side(K,U,Z+1.,1)-Side(K,U,Z-1.,1))).GetSafeNormal();
    }
    // The height of a course of corners over a place on the plan. The lowest two go with the
    // real ground, and the first of them is always covered, because the bank of soil is
    // nowhere less than 5 deep. The two beds cross the stone on a slant, with a course on
    // either side of each.
    double Course(int J,Vec At) const
    {
        const double Floor=Ground(At.X,At.Y),Dip=.06*At.X-.045*At.Y,Lower=High*.3+Dip,Upper=High*.66+Dip;
        const double Shin=FMath::Min(Floor+28.,Lower-8.),Toe=FMath::Min(Floor+2.,Shin-6.);
        const double Level[]={Toe,Shin,Lower-1.1,Lower+1.1,(Lower+Upper)*.5,Upper-1.1,Upper+1.1,High-31.};
        return Level[J];
    }
    static int BedOf(int J){return J<3?0:J<6?1:2;}
    // How much of an arris is worn away. Each has lost one whole flake as well. The two
    // courses of a ledge keep together.
    static double Bevel(int K,int J)
    {
        static constexpr int Flake[]={4,7,2,5,1,7,5,2};
        const int Arm=K&7,Row=J==3?2:J==6?5:J;
        return 5.+1.7*FMath::Sin(2.3*Arm+1.9*Row+1.9)+(Row==Flake[Arm]?4.+1.8*(Arm*3%4):0.);
    }
    // One corner of a side that is Cols cells wide, as the share of the way along it and
    // the height. The first and the last column stop at the worn arrises.
    FVector2D Cell(int K,int I,int Cols,int J) const
    {
        if(I==0)return FVector2D(Bevel(K,J)/Long(K),Stack[K&7][J]);
        if(I==Cols)return FVector2D(1.-Bevel(K+1,J)/Long(K),Stack[(K+1)&7][J]);
        const double U=double(I)/Cols;
        return FVector2D(U,Course(J,FMath::Lerp(Arris(K,60.),Arris(K+1,60.),U)));
    }
    // Rock at one place, from a damp cleft (0) to a rubbed edge (1). It darkens towards the
    // ground and takes on the soil there. Moss climbs a stone in the wood and dry lichen one
    // in the pasture, and on the flats the tide has left its line of salt.
    Paint Rock(Vec P,double T,double Shade=1.) const
    {
        const double Above=P.Z-Ground(P.X,P.Y),Grime=FMath::Square(1.-FMath::Clamp(Above/34.,0.,1.));
        const double Mark=FMath::Exp(-FMath::Square((Above-27.)/11.))*(Blossom || Wind?.2+.18*FMath::Sin(.05*P.Y+.04*P.X):.34);
        FLinearColor Tint=T<.42?Blend(Dusk,Body,T/.42):T<.76?Blend(Body,Lit,(T-.42)/.34):Blend(Lit,Worn,(T-.76)/.24);
        Tint=Blend(Blend(Tint,Hue(Blossom?0x6f8650:Wind?0xcbb98c:0xd3ebe6),Mark),Silt,.72*Grime);
        return Paint(Dim(Tint,Shade*(.86+.18*FMath::SmoothStep(0.,150.,Above))),float(FMath::Lerp(.88,.92-.36*Wet,Grime)));
    }

    // ---- The chisel.

    int Put(const FNick& Nick)
    {
        Mesh.Vertex(Kit.At(Nick.At),Kit.Turn().RotateVector(Nick.Out.GetSafeNormal()),Nick.Tone);
        return Mesh.P.Num()-1;
    }
    // The side that shows is the one its corners look out of.
    void Face(int A,int B,int D)
    {
        const Vec Front=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if(Front.SizeSquared()<1.e-4)return;
        if((Front|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.)Mesh.Tri(A,D,B);
        else Mesh.Tri(A,B,D);
    }
    // A grid of corners. They belong to it alone, so each call makes one piece, and a flat
    // piece of rock is given one grain from edge to edge.
    template<class FShape>
    void Weave(int Down,int Cols,const FShape& Shape)
    {
        const int First=Mesh.P.Num();
        for(int J=0;J<=Down;++J)for(int I=0;I<=Cols;++I)Put(Shape(J,I));
        for(int J=0;J<Down;++J)for(int I=0;I<Cols;++I)
        {
            const int A=First+J*(Cols+1)+I,B=A+Cols+1;
            Face(A,A+1,B+1);
            Face(A,B+1,B);
        }
    }
    // The same for a small soft shape, which is lit by the lie of its own neighbours. Front
    // is the way its middle looks. Every edge has the same say, however short it is.
    template<class FPoint,class FInk>
    void Mould(int Down,int Cols,bool Ring,Vec Front,const FPoint& Point,const FInk& Ink)
    {
        TArray<Vec,TInlineAllocator<128>> Grid;
        for(int J=0;J<=Down;++J)for(int I=0;I<=Cols;++I)Grid.Add(Point(J,I));
        auto At=[&](int J,int I){return Grid[J*(Cols+1)+I];};
        auto Light=[&](int J,int I)
        {
            Vec Along=Vec::ZeroVector,Across=Vec::ZeroVector;
            for(int S:{-1,0})
            {
                const int Col=Ring?(I+S+Cols)%Cols:I+S;
                if(J+S>=0 && J+S<Down)Along+=(At(J+S+1,I)-At(J+S,I)).GetSafeNormal();
                if(Col>=0 && Col<Cols)Across+=(At(J,Col+1)-At(J,Col)).GetSafeNormal();
            }
            return (Along^Across).GetSafeNormal();
        };
        const double Hand=(Light(Down/2,Cols/2)|Front)<0.?-1.:1.;
        Weave(Down,Cols,[&](int J,int I){return FNick{At(J,I),Light(J,I)*Hand,Ink(J,I)};});
    }
    // How a step of an outline is lit, out and up: between the one before it and the one
    // after. A sharp edge has no length, so it has no say.
    static FVector2D Slope(const FTurn* Step,int Count,int J)
    {
        FVector2D Sum(0.,0.);
        for(int K:{J-1,J})
            if(K>=0 && K+1<Count)Sum+=FVector2D(Step[K+1].Up-Step[K].Up,Step[K].Out-Step[K+1].Out).GetSafeNormal();
        return Sum.GetSafeNormal();
    }
    // Something turned and let into a bench, from its rim to its middle. A step is one loop of
    // corners that the bands on either side of it share, so there is no seam anywhere.
    void Turned(const FBench& F,int Sides,std::initializer_list<FTurn> Outline)
    {
        const FTurn* Step=Outline.begin();
        const int Count=int(Outline.size());
        TArray<double,TInlineAllocator<48>> Near,Far;
        for(int J=0,Last=0;J<Count;++J)
        {
            const int First=Mesh.P.Num(),Points=Step[J].Out>0.?Sides/Step[J].Share:1;
            const FVector2D Lean=Slope(Step,Count,J);
            Far.Reset();
            for(int I=0;I<Points;++I)
            {
                Far.Add(Lap*I/Points);
                const Vec D=F.Right*FMath::Cos(Far[I])+F.Rise*FMath::Sin(Far[I]);
                Put({F.Heart+D*Step[J].Out+F.Out*Step[J].Up,Step[J].Out>0.?D*Lean.X+F.Out*Lean.Y:F.Out,Step[J].Tone});
            }
            if(J)Lace(Last,Near,First,Far);
            Near=Far;
            Last=First;
        }
    }
    // A course laid round the head of the stone, from its foot up.
    void Belt(std::initializer_list<FTurn> Outline)
    {
        const FTurn* Step=Outline.begin();
        const int Count=int(Outline.size());
        Weave(Count-1,Posts.Num(),[&](int J,int I)
        {
            const FPost& Post=Posts[I%Posts.Num()];
            const FVector2D Lean=Slope(Step,Count,J);
            return FNick{Post.At+Post.Out*Step[J].Out+Vec(0.,0.,Step[J].Up),Post.Out*Lean.X+Vec(0.,0.,Lean.Y),Step[J].Tone};
        });
    }
    // A raised line with a keen crest, as a chaser leaves it. Lay puts a place on the flat
    // onto the surface that the line belongs to.
    template<class FPath,class FLay>
    void Ridge(int Steps,const FPath& Path,const FLay& Lay,const Paint& Ink)
    {
        auto Crest=[&](int J)
        {
            const FStroke S=Path(double(FMath::Clamp(J,0,Steps))/Steps);
            return Lay((S.Left+S.Right)*.5,S.Crest);
        };
        for(int Flank:{0,1})Weave(Steps,1,[&](int J,int I)
        {
            const FStroke S=Path(double(J)/Steps);
            const FVector2D Brim=Flank?S.Right:S.Left;
            const Vec Low=Lay(Brim,-.5),Top=Crest(J),Out=(Top-Low)^(Crest(J+1)-Crest(J-1));
            return FNick{I?Top:Low,(Out|(Lay(Brim,1.)-Lay(Brim,0.)))<0.?-Out:Out,I?Ink:Shaded(Ink,.72)};
        });
    }
    // Bearings have to climb all the way round a loop.
    static double Climb(TConstArrayView<double> Loop,double Bearing)
    {
        if(Loop.IsEmpty())return Bearing;
        while(Bearing<Loop.Last()-.5)Bearing+=Lap;
        return FMath::Max(Bearing,Loop.Last());
    }
    // Fills the space between two loops of corners that run the same way round one middle.
    // Near and Far are their bearings, and A and B their first corners.
    void Lace(int A,TConstArrayView<double> Near,int B,TConstArrayView<double> Far)
    {
        const int N=Near.Num(),M=Far.Num();
        for(int I=0,J=0;I<N || J<M;)
        {
            const double Next=I+1<N?Near[I+1]:Near[0]+Lap,Other=J+1<M?Far[J+1]:Far[0]+Lap;
            const int Here=A+I%N,There=B+J%M;
            if(J==M || (I<N && Next<=Other))
            {
                Face(Here,A+(I+1)%N,There);
                ++I;
            }
            else
            {
                Face(Here,There,B+(J+1)%M);
                ++J;
            }
        }
    }

    // ---- The dressed sides.

    // The glaze of a medallion stands up like the back of a spoon. R is out from its middle.
    static double Dome(double R){return 6.6-6.2*R*R/2809.;}

    void Dressed(int K)
    {
        constexpr int Cols=6,Sides=44;
        // The medallion goes on the middle line of the stone, not of the side.
        const double U0=Plan(K).Y/(Plan(K).Y-Plan(K+1).Y),Wide=Long(K),Lip=FMath::Min(66.,High-32.4-Middle);
        const Vec Out=Look(K,U0,Middle),Right=(Plan(K+1)-Plan(K)).GetSafeNormal();
        const FBench F{Side(K,U0,Middle,1),Out,Right,(Out^Right).GetSafeNormal()};

        TArray<double,TInlineAllocator<48>> Near,Far;
        const int First=Mesh.P.Num();
        auto Edge=[&](int I,int J)
        {
            const FVector2D Spot=Cell(K,I,Cols,J);
            const Vec P=Side(K,Spot.X,Spot.Y,BedOf(J)),D=P-F.Heart;
            Near.Add(Climb(Near,FMath::Atan2(D|F.Rise,D|F.Right)));
            Put({P,Look(K,Spot.X,Spot.Y),Rock(P,.53+.04*FMath::Sin(.06*P.Y+.05*P.Z),J==Rows?.72:1.)});
        };
        // All round the side, from its upper right corner. Clean rock comes first, since
        // the first corner of a piece decides what the whole of it is made of.
        for(int I=Cols;I>=0;--I)Edge(I,Rows);
        for(int J=Rows-1;J>=0;--J)Edge(0,J);
        for(int I=1;I<=Cols;++I)Edge(I,0);
        for(int J=1;J<Rows;++J)Edge(Cols,J);
        const double Notch=Lap/Sides,Start=FMath::CeilToDouble(Near[0]/Notch)*Notch;
        const int Inner=Mesh.P.Num();
        for(int J=0;J<Sides;++J)
        {
            Far.Add(Start+J*Notch);
            const Vec P=F.At(Lip*FMath::Cos(Far[J]),Lip*FMath::Sin(Far[J]));
            Put({P,F.Out,Rock(P,.5,.94)});
        }
        Lace(First,Near,Inner,Far);

        // A hollow cut for it with a rubbed lip, a gold bead, and the glaze.
        // It pools darker round its edge, and there the sunny one burns to orange.
        const Paint Rubbed=Rock(F.At(0.,Lip),.9),Cleft=Rock(F.At(0.,Lip),.2,.8);
        const Paint Deep=Wind?Paint(0xb9521a,.26f):Shaded(Glaze,.55);
        Turned(F,Sides,{{Lip,0.,Rubbed},{59.4,-2.6,Cleft}});
        Turned(F,Sides,{{59.7,-2.7,Shaded(Line,.55)},{58.6,2.2,Line},{54.6,2.5,Line},{52.9,.1,Shaded(Line,.6)}});
        Turned(F,Sides,{{53.3,Dome(53.3),Deep},{40.,Dome(40.),Shaded(Glaze,.92),2},{20.,Dome(20.),Glaze,4},{0.,Dome(0.),Glaze}});
        if(Wind)Mill(F);
        else if(Blossom)Flower(F);
        else Tide(F);

        // A gold bar runs out to either side with a pearl set in it. The line is not quite
        // half way along the side, so both keep off the arris they are nearer to.
        auto Lay=[&](FVector2D P,double Up){return Side(K,U0+P.X/(Wide*Spread(Middle+P.Y)),Middle+P.Y,1)+F.Out*Up;};
        for(double D:{-1.,1.})
        {
            const double Room=(D>0.?(1.-U0)*Wide-Bevel(K+1,4):U0*Wide-Bevel(K,4))*Spread(Middle);
            const double Seat=FMath::Min(Size.Y*.65,Room-10.6),End=FMath::Min(Size.Y*.74,Room-2.);
            Ridge(4,[&](double T)
            {
                const double X=D*FMath::Lerp(Lip+1.,End,T),Fade=1.-T*T*T*T;
                return FStroke{FVector2D(X,-.3-3.2*Fade),FVector2D(X,.3+3.2*Fade),.4+2.6*Fade};
            },Lay,Line);
            Turned({Lay(FVector2D(D*Seat,0.),0.),F.Out,F.Right,F.Rise},16,{{9.8,-.4,Shaded(Line,.6)},{9.,2.4,Line},{7.5,2.6,Line},
                {7.5,2.6,Shaded(Pearl,.7)},{7.,5.,Pearl},{4.2,7.2,Pearl,2},{0.,8.,Pearl}});
        }
    }
    // Five notched petals round a gold boss, with a gold thread in every gap.
    void Flower(const FBench& F)
    {
        // Rows run from the root to the tip, and columns from one edge to the other. Broad is half
        // of a row. The tip has two round lobes with the notch between them.
        static constexpr double Reach[]={0.,.36,.72,1.},Broad[]={1.1,5.,7.,5.7};
        static constexpr double Aslant[]={-1.,-.72,-.36,0.,.36,.72,1.},Tip[]={39.2,44.6,46.8,42.6,46.8,44.6,39.2},Full[]={-.5,2.7,3.5,2.3,3.5,2.7,-.5};
        auto Lay=[&](FVector2D P,double Up){return F.At(P.X,P.Y,Dome(P.Size())+Up);};
        for(int K=0;K<5;++K)
        {
            const double T=Lap*K/5.,Gap=T+Lap*.1;
            const FVector2D Way(-FMath::Sin(T),FMath::Cos(T)),Aside(Way.Y,-Way.X);
            Mould(3,6,false,F.Out,[&](int J,int I)
            {
                // The edges are let into the glaze, and a crease runs up the middle.
                return Lay(Way*FMath::Lerp(6.,Tip[I],Reach[J])+Aside*(Broad[J]*Aslant[I]),J%3?Full[I]:-.5);
            },[&](int J,int){return Mixed(Pearl,Glaze.Color,J==0?.55:J==1?.22:.05);});
            const FVector2D Thread(-FMath::Sin(Gap),FMath::Cos(Gap)),Cross(Thread.Y,-Thread.X);
            Ridge(2,[&](double S)
            {
                const FVector2D P=Thread*FMath::Lerp(11.,23.,S);
                const double Thin=1.3-.9*S;
                return FStroke{P+Cross*Thin,P-Cross*Thin,1.6-.9*S};
            },Lay,Line);
        }
        Turned(F,20,{{12.6,5.4,Shaded(Line,.6)},{11.8,8.6,Line},{7.4,10.9,Line,2},{0.,11.8,Line}});
    }
    // The moon is what one circle leaves of another. Three waves go by under it.
    void Tide(const FBench& F)
    {
        auto Lay=[&](FVector2D P,double Up){return F.At(P.X,P.Y,Dome(P.Size())+Up);};
        auto Ray=[](double A){return FVector2D(FMath::Cos(A),FMath::Sin(A));};
        Ridge(16,[&](double T)
        {
            // The horns stop just short of the points where the circles meet.
            const double S=FMath::Lerp(.012,.988,T);
            return FStroke{FVector2D(-6.,8.)+Ray(1.539+4.492*S)*30.,FVector2D(2.,14.)+Ray(1.857+3.857*S)*25.,.4+4.2*FMath::Sqrt(FMath::Sin(UE_DOUBLE_PI*S))};
        },Lay,Line);
        for(int I=0;I<3;++I)Ridge(8,[&](double T)
        {
            const double S=2.*T-1.,Swell=FMath::Sqrt(FMath::Max(0.,1.-S*S)),Thick=.3+4.6*Swell*(1.1-.5*T);
            const FVector2D Mid(-23.+22.*I+17.5*S,-19.-6.*I-5.*S+2.6*FMath::Sin(UE_DOUBLE_PI*S)),Across=FVector2D(.27,.963)*Thick;
            return FStroke{Mid+Across,Mid-Across,.4+3.*Swell};
        },Lay,Shaded(Pearl,1.-.08*I));
    }
    // A tower mill on the downs, with the wind going round after its sails. It is written down
    // the way it is seen, so X is turned about here: a bench counts it to the reader's left.
    void Mill(const FBench& F)
    {
        auto Lay=[&](FVector2D P,double Up){return F.At(-P.X,P.Y,Dome(P.Size())+Up);};
        auto Ray=[](double A){return FVector2D(FMath::Cos(A),FMath::Sin(A));};
        const Paint Breath(0xd9eef2,.36f,0.f,.08f),Ashen(0xc9d1d0,.87f),Rouge(0xdb4330,.3f),Azure(0x2858b0,.3f);
        const FVector2D Axle(0.,7.);

        // Three sweeps of wind follow the frame. Each comes up out of the glaze and goes back
        // into it. Two of them curl in on themselves first, and the tower stands on the third.
        struct FGust
        {
            double From,Way,Wide;
            int Run,Hook;
        };
        static constexpr FGust Gusts[]={{1.885,.986,1.9,4,7},{5.55,.873,1.9,3,7},{4.05,1.326,2.9,5,0}};
        for(const FGust& Gust:Gusts)
        {
            const int Steps=Gust.Run+Gust.Hook;
            const FVector2D Focus=Ray(Gust.From+Gust.Way)*36.8;
            auto Swell=[&](int J){return FMath::Sin(UE_DOUBLE_PI*J/Steps);};
            Mould(Steps,2,false,F.Out,[&](int J,int I)
            {
                const double Curl=FMath::Max(0,J-Gust.Run)/7.,R=Curl>0.?8.6-3.2*Curl:45.4;
                const double A=Gust.From+Gust.Way*FMath::Min(1.,double(J)/Gust.Run)+3.93*Curl;
                const FVector2D Spine=Ray(A)*(R+(I-1)*(.3+Gust.Wide*Swell(J)));
                return Lay(Curl>0.?Focus+Spine:Spine,I==1?1.45*Gust.Wide*Swell(J)-.5:-.5);
            },[&](int J,int I){return Shaded(Mixed(Breath,Glaze.Color,.6*FMath::Square(1.-Swell(J))),I==1?1.:.84);});
        }

        // The tower is dressed stone, not glaze. Only a flat piece of rock is given its grain,
        // so it is laid as six of them. They share their light, and together they look round.
        static constexpr double Waist[]={12.,8.,5.9},Level[]={-45.2,-17.,9.},Lean[]={.55,.26,-.26,-.55};
        for(int Floor:{0,1})for(int Flank:{0,1,2})Weave(1,1,[&](int J,int I)
        {
            const int Row=Floor+J,Col=Flank+I;
            const bool Brim=Col%3==0;
            // Its foot follows the curve of the wind that it stands on.
            const double X=(Col<2?-1.:1.)*(Waist[Row]-(Brim?0.:4.6)),Y=Row?Level[Row]:-FMath::Sqrt(FMath::Square(Level[0])-X*X);
            return FNick{Lay(FVector2D(X,Y),Brim?-.5:2.),F.Out+F.Right*Lean[Col]+F.Rise*(.0034*Y-.01),
                Shaded(Ashen,(Row?1.:.7)*(Brim?.8:1.))};
        });
        // A door and one window, each a drop of blue let into the stone.
        static constexpr double Gaps[][3]={{-37.,3.4,7.1},{-9.,1.9,4.2}};
        for(const auto& Gap:Gaps)Mould(2,2,false,F.Out,[&](int J,int I)
        {
            const bool Arch=J==2 && I!=1;
            return Lay(FVector2D((I-1)*Gap[1]*(Arch?.7:1.),Gap[0]+(J-1)*Gap[2]-(Arch?.28*Gap[2]:0.)),J==1 && I==1?2.5:1.1);
        },[&](int J,int I){return Shaded(Azure,J==1 && I==1?1.:.6);});
        // A round cap, tucked in under the eaves.
        static constexpr double Eave[]={8.6,7.9,5.2,.9},Tier[]={1.2,9.2,16.,21.6},Bulge[]={.2,1.9,1.8,-.5};
        Mould(3,3,false,F.Out,[&](int J,int I)
        {
            return Lay(FVector2D((I<2?-1.:1.)*(I%3?.45:1.)*Eave[J],Tier[J]),I%3?Bulge[J]:-.5);
        },[&](int J,int I){return Shaded(Rouge,J==0?.6:I%3?1.:.8);});

        // Four sails. The arms bend a little under the load, and each sail hangs full behind
        // its own. Most of the corners go to its free edge, because a mill is known by that.
        static constexpr double Bound[]={9.5,14.2,19.6,24.6,28.8,32.,35.1},Free[]={9.5,13.5,19.5,25.,29.8,33.,35.};
        static constexpr double Broad[]={2.8,5.6,8.4,10.,10.2,8.5,5.3},Full[]={-.5,1.9,2.8,3.,2.8,1.9,-.5};
        auto Arm=[](double S){return .0026*S*FMath::Abs(S);};
        for(int K=0;K<4;++K)
        {
            const FVector2D Way=Ray(.925+Lap*K/4.),Lee(Way.Y,-Way.X);
            Mould(6,2,false,F.Out,[&](int J,int I)
            {
                const double S=FMath::Lerp(Bound[J],Free[J],.5*I);
                return Lay(Axle+Way*S+Lee*(Arm(S)+.5*I*Broad[J]),I==1?Full[J]:I==0 && J%6!=0?.1:-.5);
            },[&](int J,int I){return Shaded(Mixed(Pearl,Glaze.Color,J==0?.5:J==1?.16:0.),I?1.:.76);});
            // One spar goes right through the hub and is the arm on the far side as well. It
            // tapers, and its tips run out into the glaze just past the cloth.
            if(K<2)Mould(3,2,false,F.Out,[&](int J,int I)
            {
                const double S=26.*J-39.,Reach=FMath::Abs(S);
                return Lay(Axle+Way*S+Lee*(Arm(S)+(I-1)*(1.6-.02*Reach)),I==1?5.65-.1577*Reach:-.5);
            },[&](int,int I){return I==1?Line:Shaded(Line,.55);});
        }
        Turned({Lay(Axle,0.),F.Out,F.Right,F.Rise},16,{{5.7,-.9,Shaded(Line,.55)},{4.8,3.9,Line},{0.,4.6,Line}});
    }

    // ---- The raw sides and the edges.

    void Quarried()
    {
        // Every bed is a piece of its own, from its head down to its foot.
        static constexpr int Span[][2]={{2,0},{5,3},{7,6}};
        for(int K:{1,2,3,5,6,7})
        {
            const int Cols=K&1?2:4;
            auto Nook=[&](int J,int I)
            {
                const FVector2D Spot=Cell(K,I,Cols,J);
                return Side(K,Spot.X,Spot.Y,BedOf(J));
            };
            for(const auto& Bed:Span)Weave(Bed[0]-Bed[1],Cols,[&](int Down,int I)
            {
                // Rubbed along its head, and dark in the angle at its foot.
                const int J=Bed[0]-Down;
                const FVector2D Spot=Cell(K,I,Cols,J);
                const Vec P=Nook(J,I);
                const double Tone=(BedOf(J)==1?.52:.47)+.05*FMath::Sin(.05*P.X+.06*P.Y+.04*P.Z)+(J==2 || J==5?.2:0.);
                return FNick{P,Look(K,Spot.X,Spot.Y),Rock(P,Tone,J==Rows?.7:J==3 || J==6?.76:1.)};
            });
            // The ledges between them look up into the light.
            const Vec Along=Arris(K+1,60.)-Arris(K,60.);
            for(int J:{2,5})Weave(1,Cols,[&](int Up,int I)
            {
                const Vec Head=Nook(J,I),Foot=Nook(J+1,I),P=Up?Foot:Head;
                return FNick{P,Along^(Foot-Head),Rock(P,Up?.55:.9)};
            });
        }
    }
    // Every arris is worn round. Its light turns from one side into the next, and its ridge
    // is the palest rock on the stone.
    void Arrises()
    {
        for(int K=0;K<8;++K)Weave(Rows,2,[&](int Down,int I)
        {
            const int J=Rows-Down;
            const FVector2D Before=Cell(K-1,1,1,J),After=Cell(K,0,1,J);
            const Vec A=Side(K-1,Before.X,Before.Y,BedOf(J)),B=Side(K,After.X,After.Y,BedOf(J));
            const Vec Near=Look(K-1,Before.X,Before.Y),Far=Look(K,After.X,After.Y),Out=(Near+Far).GetSafeNormal();
            const Vec P=I==0?A:I==1?(A+B)*.5+Out*(.1*(B-A).Size()):B;
            return FNick{P,I==0?Near:I==1?Out:Far,Rock(P,I==1?.93:.64,J==Rows?.72:1.)};
        });
    }
    // A vein of quartz crosses the middle bed. It stands a little proud, where softer rock
    // has gone from beside it.
    void Vein(int K)
    {
        const double Wide=Long(K);
        Ridge(9,[&](double T)
        {
            const double U=FMath::Lerp(.1,.9,T);
            const Vec Spot=FMath::Lerp(Arris(K,60.),Arris(K+1,60.),U);
            const double Z=FMath::Lerp(Course(3,Spot)+7.,Course(5,Spot)-7.,FMath::SmoothStep(0.,1.,T))+2.5*FMath::Sin(7.*T);
            const double Half=.5+.9*FMath::Sin(UE_DOUBLE_PI*T)+.3*FMath::Sin(11.*T);
            return FStroke{FVector2D(U*Wide,Z-Half),FVector2D(U*Wide,Z+Half),.2+.8*FMath::Sin(UE_DOUBLE_PI*T)};
        },[&](FVector2D P,double Up){return Side(K,P.X/Wide,P.Y,1)+Look(K,P.X/Wide,P.Y)*Up;},Paint(Blend(Worn,Hue(0xfff4ea),.4),.46f));
    }

    // ---- The head.

    void Collar()
    {
        // The glaze is thick in the belly of the roll and breaks to a paler line above.
        const Paint Thin=Mixed(Glaze,Pearl.Color,.4);
        Belt({{-3.6,High-31.4,Shaded(Glaze,.4)},{1.6,High-28.6,Shaded(Glaze,.82)},{3.9,High-19.,Glaze},{2.,High-9.9,Thin},{-2.6,High-9.1,Shaded(Thin,.6)}});

        const int Count=Posts.Num();
        auto Spot=[&](int I,double Out,double Up){return Posts[I%Count].At+Posts[I%Count].Out*Out+Vec(0.,0.,Up);};
        auto Slant=[&](int I){return Posts[I%Count].Out*8.4+Vec(0.,0.,7.4);};
        // A planed edge. It is laid in pairs of corners that look the same way, and rock laid
        // like that is given its grain.
        Weave(Count,1,[&](int I,int Upper)
        {
            const Vec P=Spot(I,Upper?-8.6:-1.2,High-(Upper?1.2:9.6));
            return FNick{P,Slant(I),Rock(P,.76+.07*FMath::Sin(1.9*(I%Count)))};
        });
        // Pale lichen has the top to itself. It is just full enough to shed the rain.
        const Paint Crust(Blend(Lit,Hue(Blossom?0xffdfcf:Wind?0xf0dca6:0xbff5ed),.34),.96f);
        Weave(1,Count,[&](int J,int I)
        {
            const Vec P=Spot(I,J?-11.5:-8.6,High-(J?.2:1.2));
            return FNick{P,J?Vec::UpVector:Slant(I),J?Crust:Rock(P,.8)};
        });
        TArray<double,TInlineAllocator<32>> Near,Far;
        const int Outer=Mesh.P.Num();
        for(int I=0;I<Count;++I)
        {
            const Vec P=Spot(I,-11.5,High-.2);
            Near.Add(Climb(Near,FMath::Atan2(P.Y,P.X)));
            Put({P,Vec::UpVector,Crust});
        }
        constexpr int Ring=10;
        const int Inner=Mesh.P.Num();
        for(int J=0;J<Ring;++J)
        {
            const double A=Near[0]+Lap*J/Ring,X=FMath::Cos(A),Y=FMath::Sin(A);
            const double R=.5/FMath::Sqrt(FMath::Square(X/Size.X)+FMath::Square(Y/Size.Y));
            Far.Add(A);
            Put({Vec(X*R,Y*R,High+.9+.5*FMath::Sin(3.*A)),Vec::UpVector,Shaded(Crust,.92+.1*FMath::Sin(2.3*J))});
        }
        Lace(Outer,Near,Inner,Far);
        const int Core=Put({Vec(0.,0.,High+1.4),Vec::UpVector,Crust});
        for(int J=0;J<Ring;++J)Face(Core,Inner+J,Inner+(J+1)%Ring);
    }
    // Where the glaze ran in the kiln. Each run starts behind the collar and ends in a round
    // bead. Those on the dressed sides keep clear of the medallion.
    void Runs()
    {
        struct FRun
        {
            int K;
            double U,Drop,Half;
        };
        static constexpr FRun Every[]={{0,.1,25.,4.2},{0,.87,14.,3.4},{2,.32,18.,3.8},{2,.7,29.,4.6},
            {4,.15,16.,3.6},{4,.9,27.,4.4},{6,.2,21.,4.4},{6,.62,13.,3.6}};
        static constexpr double Fall[]={0.,.5,.84,.95,1.},Broad[]={1.,.66,.88,.72,.3},Thick[]={1.8,1.3,2.5,2.,-.4};
        for(const FRun& Run:Every)
        {
            const double Wide=Long(Run.K);
            Mould(4,2,false,Look(Run.K,Run.U,High-40.),[&](int J,int I)
            {
                const double Z=High-26.-(Run.Drop+5.)*Fall[J],U=Run.U+(I-1)*Run.Half*Broad[J]/Wide;
                return Side(Run.K,U,Z,2)+Look(Run.K,U,Z)*(I==1?Thick[J]:-.5);
            },[&](int J,int I){return Shaded(Glaze,I!=1?.66:J==2?1.12:.9);});
        }
    }

    // ---- The ground.

    // Soil has settled against the stone. It lies on the real ground, deepest on the uphill
    // side, and runs out just under the lawn.
    void Bank()
    {
        const int Count=Posts.Num();
        Mould(3,Count,true,Vec::UpVector,[&](int J,int I)
        {
            const FPost& Post=Posts[I%Count];
            const double Floor=Ground(Post.At.X,Post.At.Y),Turn=I%Count;
            const double Deep=FMath::Clamp(9.+.16*Floor+2.4*FMath::Sin(2.2*Turn),5.,17.),Skirt=36.+8.*FMath::Sin(1.3*Turn+Size.X);
            const double Out=J==0?Skirt:J==1?.44*Skirt:J==2?3.:-9.,Up=J==0?-5.:J==1?.4*Deep:J==2?Deep:Deep+1.5;
            const Vec P=Side(Post.K,Post.U,Floor,0)+Post.Out*Out;
            return Vec(P.X,P.Y,Ground(P.X,P.Y)+Up);
        },[&](int J,int){return Paint(Blend(Soil,Silt,J==0?0.:J==1?.25:J==2?.7:1.),.95f);});
    }
    // One of the broken pieces round the foot, sunk in at the slope of its own ground. The
    // bigger ones have a planed edge round the top. The small ones flew further, and lie on the
    // lawn beyond the soil. Every fifth has kept its glaze, which has gone pale along the edges.
    // A face is a flat piece of rock with a grain of its own, but at each corner its light leans
    // towards the others there, so that the breaks look worn.
    void Shard(int Index)
    {
        const double A=Index*2.39996323,R=14+9*FMath::Sin(A*3);
        const bool Big=R>=14.,Glazed=Index%5==0;
        const double Flung=Big?0.:18.,X=(Size.X+30+Flung)*FMath::Cos(A),Y=(Size.Y+25+Flung)*FMath::Sin(A);
        const Vec Spot=Kit.At(Vec(X,Y,0.)),Heart(X,Y,Ground(X,Y)-(Big?6.:.3*R));
        const Vec Up=Kit.Heading.UnrotateVector(Kit.Site.Normal(Spot.X,Spot.Y));
        const Vec Right=(Up^Vec(FMath::Cos(1.7*A),FMath::Sin(1.7*A),0.)).GetSafeNormal(),Fore=Right^Up;
        constexpr int Most=7;
        const int Sides=Big?Most:5,Tiers=Big?2:1;
        // A number from 0 to 1 that belongs to one corner.
        auto Jot=[&](int I,int Kind){return FMath::Frac(FMath::Sin(Index*12.9898+I*78.233+Kind*37.719)*43758.5453);};

        // Loops of corners from the buried foot to the top, no two broken off at the same distance.
        Vec Nook[3][Most],Flat[2][Most],Soft[3][Most];
        for(int Tier=0;Tier<=Tiers;++Tier)for(int I=0;I<Sides;++I)
        {
            const double B=Lap*(I+.5*Jot(I,0))/Sides;
            const double Reach=R*(.88+.22*Jot(I,6))*(Tier==0?1.:Tier==1?.84+.12*Jot(I,1):.6+.12*Jot(I,2));
            const double Rise=1.03*R*(Tier==0?-.25:Tier==1?.5+.24*Jot(I,3):.84+.12*Jot(I,4));
            Nook[Tier][I]=Heart+Fore*(1.45*Reach*FMath::Cos(B))+Right*(Reach*FMath::Sin(B))+Up*Rise;
        }
        Vec Core=Vec::ZeroVector,Crown=Vec::ZeroVector;
        for(int I=0;I<Sides;++I)
        {
            const int Next=(I+1)%Sides;
            for(int Tier=0;Tier<Tiers;++Tier)
                Flat[Tier][I]=((Nook[Tier+1][Next]-Nook[Tier][I])^(Nook[Tier+1][I]-Nook[Tier][Next])).GetSafeNormal();
            Core+=Nook[Tiers][I]/Sides;
            Crown+=(Nook[Tiers][I]-Heart)^(Nook[Tiers][Next]-Heart);
        }
        Crown=Crown.GetSafeNormal();
        for(int Tier=0;Tier<=Tiers;++Tier)for(int I=0;I<Sides;++I)
        {
            const int Prior=(I+Sides-1)%Sides;
            Vec Sum=Tier<Tiers?Flat[Tier][I]+Flat[Tier][Prior]:Crown;
            if(Tier)Sum+=Flat[Tier-1][I]+Flat[Tier-1][Prior];
            Soft[Tier][I]=Sum.GetSafeNormal()*.7;
        }

        auto Ink=[&](Vec P,double Tone,bool Kept){return Kept?Mixed(Glaze,Pearl.Color,1.1*(Tone-.6)):Rock(P,Tone);};
        for(int Tier=0;Tier<Tiers;++Tier)for(int I=0;I<Sides;++I)
        {
            // From the head of the face, which is rubbed, down to its foot.
            const int Next=(I+1)%Sides,First=Mesh.P.Num();
            const int Loop[]={Tier+1,Tier+1,Tier,Tier},Col[]={I,Next,Next,I};
            const double Foot=Tier?.92:.3+.2*Jot(I,5),Head=Tier?.76:Foot+.26;
            for(int J=0;J<4;++J)
            {
                const Vec P=Nook[Loop[J]][Col[J]];
                Put({P,Flat[Tier][I]+Soft[Loop[J]][Col[J]],Ink(P,J<2?Head:Foot,Glazed && Tier)});
            }
            Face(First,First+1,First+2);
            Face(First,First+2,First+3);
        }
        Core+=Crown*(.045*R);
        const int First=Put({Core,Crown,Ink(Core,.62,Glazed)});
        for(int I=0;I<Sides;++I)Put({Nook[Tiers][I],Crown+Soft[Tiers][I],Ink(Nook[Tiers][I],.76,Glazed)});
        for(int I=0;I<Sides;++I)Face(First,First+1+I,First+1+(I+1)%Sides);
    }

    void Carve()
    {
        for(int K:{0,4})Dressed(K);
        Quarried();
        Arrises();
        for(int K:{2,6})Vein(K);
        Collar();
        Runs();
        Bank();
        for(int K=0;K<17;++K)Shard(K);
    }
};

// Smaller breaks in cover use a sculpted waystone, with a local emblem.
// Each stone and everything set in its face share one breakable panel.
void Waystone(FNightBuild& Kit,bool Blossom,bool Wind,float Damp,FLinearColor Soil)
{
    const int Id=Kit.Panel(ENightPart::Masonry,225);
    const Vec Size=Blossom?Vec(84,146,0):Vec(104,126,0);
    const double High=Blossom?201.:179.;
    Kit.Block(Id,Vec(0,0,(High-70)*.5),Vec(Size.X*.962,Size.Y*.95,(High+70)*.5));
    if(!FApp::CanEverRender())return;
    FWaystone(Kit,Id,Blossom,Wind,Size,High,Damp,Soil).Carve();
}
}

void Place(FNightLandscape& Site)
{
    for(const auto& Spot:Sites)
    {
        const Vec Base=Site.At(Spot.X,Spot.Y);
        const auto Climate=NightReach::Climate(FVector2D(Base));
        FNightBuild Kit(Site,Base,FMath::DegreesToRadians(double(Spot.Degrees)));
        const float Damp=FMath::Clamp(1.f-float(Base.Z-35.)/475.f,0.f,1.f);
        if((Spot.Field==2 && Spot.Variation==3) || (Spot.Field==6 && Spot.Variation==4) ||
           (Spot.Field==5 && Spot.Variation==3))
            Waystone(Kit,Spot.Field==2,Spot.Field==5,Damp,Climate.Paint);
        else Artifact(Kit,Spot.Field,Spot.Variation,Damp,Climate.Paint);
    }
}
}
