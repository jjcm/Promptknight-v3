#include "NightSledge.h"
#include "NightLandscape.h"

// Two travelling households on the lantern road. A camp is one signature
// build, up to two companions across the lane and a marker that can be read
// from the road. All of them run on every machine. Layout and paint have
// separate streams, so a colour can never move a collider.
namespace ShoalArt
{
namespace SledgeYard
{
using V=FVector;
using V2=FVector2D;
using Path=TArray<V2,TInlineAllocator<20>>;
using Coat=Reef::FPaint;
using Part=ENightPart;
constexpr double Round=UE_DOUBLE_TWO_PI;
constexpr double Quarter=UE_DOUBLE_HALF_PI;
// Half width of the run through the camp, free of legs, ropes and colliders.
constexpr double Lane=142.;
// Legs, skirts and stakes start below the turf to hide a sloping triangle.
constexpr double Sunk=-9.;

static FQuat Yawed(double A){return FQuat(V::UpVector,A);}
// Positive Nod carries the top towards +X, positive Roll towards -Y.
static FQuat Nod(double A){return FQuat(V::RightVector,A);}
static FQuat Roll(double A){return FQuat(V::ForwardVector,A);}

struct FDyes
{
    Coat Cloth,Accent,Pale,Timber,Dark,Brass;
};

// The brief of a camp counts triangles, and the table of acts below holds what each build
// may cost. Round light and rich paint cost nothing. So a build leaves out every face that
// its own panel or the ground hides for good, and spends that on its curves.

// Faces of a box that never show. Front looks along +X and right along +Y.
constexpr int NoFront=1,NoBack=2,NoRight=4,NoLeft=8,NoTop=16,NoFoot=32,NoEnds=NoRight|NoLeft;

// The same paint in more light or in less. Its glow stays what it was.
static Coat Lit(Coat Dye,double Light)
{
    const float Shine=Dye.Color.A;
    Dye.Color*=float(Light);
    Dye.Color.A=Shine;
    return Dye;
}

// One ring of something turned: its height, its distance from the axis and its paint.
struct FRing
{
    double Z,R;
    Coat Dye;
};
// One ring that does not leave its light to its neighbours: its height, its distance from the
// axis, how far it looks out and how far up, its paint, how many corners it has, and by what
// share of a side they are turned. A ring with a single corner is a point.
struct FRim
{
    double Z,R,Out,Up;
    Coat Dye;
    int Sides=1;
    double Step=0.;
};
// One section of something that grows along a line: its middle, half its breadth along the
// side of the whole, half its depth square to that, and its paint.
struct FGirth
{
    V At;
    double Wide,Deep;
    Coat Dye;
};

// One corner of a rectangle that reaches 1 from its middle and is rounded off as far as
// Sides can follow. Corners run clockwise. A small Bulk leaves only a narrow chamfer.
static V2 Rounded(int Col,int Sides,double Bulk=.55)
{
    const double A=-(Col+.5)*Round/Sides,X=cos(A),Y=sin(A),Size=1./FMath::Max(FMath::Abs(X),FMath::Abs(Y));
    return V2(FMath::Sign(X)*FMath::Pow(FMath::Min(1.,FMath::Abs(X)*Size),Bulk),
              FMath::Sign(Y)*FMath::Pow(FMath::Min(1.,FMath::Abs(Y)*Size),Bulk));
}

// Reef triangles run clockwise around the side that shows. This lays one that shows the
// side its corners are lit on. Corners in one place leave nothing to lay.
static void Stitch(Reef::FReefMesh& M,int A,int B,int D)
{
    const V Area=(M.P[D]-M.P[A])^(M.P[B]-M.P[A]);
    if(Area.SizeSquared()<1.e-4)return;
    if((Area|(M.N[A]+M.N[B]+M.N[D]))<0.)M.Tri(A,D,B);
    else M.Tri(A,B,D);
}
// Joins all rows of corners since First into one skin that is lit as a curve. Seen from the
// side that shows, columns run to the right when the rows run up. A closed skin goes on
// from the end of a row to its start. A row may draw together into a point, which makes a
// clean fan, and a row that is laid twice changes the paint but not the light.
static void Knit(Reef::FReefMesh& M,int First,int Cols,bool Closed)
{
    auto& P=M.P;
    auto& N=M.N;
    const int Rows=(P.Num()-First)/Cols,Spans=Closed?Cols:Cols-1;
    for(int K=First;K<N.Num();++K)N[K]=V::ZeroVector;
    auto Sew=[&](int A,int B,int D)
    {
        const V Area=(P[D]-P[A])^(P[B]-P[A]);
        if(Area.SizeSquared()<1.e-4)return;
        N[A]+=Area;
        N[B]+=Area;
        N[D]+=Area;
        M.Tri(A,B,D);
    };
    // From the last row down. The mason takes a triangle of new corners for a new piece,
    // and this way the whole skin stays one piece wherever its paint changes.
    for(int Row=Rows-1;Row>0;--Row)for(int K=0;K<Spans;++K)
    {
        const int A=First+(Row-1)*Cols+K,B=First+(Row-1)*Cols+(K+1)%Cols;
        Sew(A,B+Cols,A+Cols);
        Sew(A,B,B+Cols);
    }
    for(int K=First+Cols;K<P.Num();++K)
    {
        if(!P[K].Equals(P[K-Cols],.001))continue;
        N[K]+=N[K-Cols];
        N[K-Cols]=N[K];
    }
    for(const int Edge:{First,First+(Rows-1)*Cols})
    {
        if(!P[Edge].Equals(P[Edge+1],.001))continue;
        V Sum=V::ZeroVector;
        for(int K=0;K<Cols;++K)Sum+=N[Edge+K];
        for(int K=0;K<Cols;++K)N[Edge+K]=Sum;
    }
    for(int K=First;K<N.Num();++K)N[K]=N[K].GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
}

// One object, built around its own foot. Local +X is the side shown to the
// lane. Art and colliders always go to the panel that was opened last.
struct FStand
{
    FNightBuild& Build;
    V Foot;
    FQuat Spin;
    int Id=INDEX_NONE;

    FStand(FNightBuild& Kit,V Base,double Angle):Build(Kit),Foot(Base),Spin(Yawed(Angle)){}

    int Open(Part Type,int Strength=0){return Id=Build.Panel(Type,Strength);}
    int Upon(int Support,Part Type,int Strength=0)
    {
        Open(Type,Strength);
        Build.RestOn(Id,Support);
        return Id;
    }
    V Map(V P) const {return Build.At(Foot+Spin.RotateVector(P));}
    FQuat Turn(FQuat R) const {return Build.Turn(Spin*R);}
    Reef::FReefMesh& Mesh() const {return Build.Art(Id);}

    void Block(V P,V Half,FQuat R=FQuat::Identity) const
    {
        Build.Block(Id,Foot+Spin.RotateVector(P),Half,Spin*R);
    }

    // ---- Joinery. The number behind each tool is what it costs in triangles.

    // A box with a scaled lid that can also slide: timber, trunks, stone and canvas. The
    // light leans over every edge by Ease, and the paint darkens towards the ground. 2 for
    // every face that shows.
    void Wedge(V P,V Half,V2 Lid,Coat Dye,int Hidden=0,FQuat R=FQuat::Identity,V2 Push=V2::ZeroVector,double Ease=.14) const
    {
        // Corners count X, Y and Z in bits. Faces follow the order of the names above.
        static constexpr int Faces[6][4]={{1,3,7,5},{2,0,4,6},{3,2,6,7},{0,1,5,4},{4,5,7,6},{2,3,1,0}};
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        V Corner[8];
        double Reach=1.;
        for(int K=0;K<8;++K)
        {
            const double X=K&1?Half.X:-Half.X,Y=K&2?Half.Y:-Half.Y;
            Corner[K]=Q.RotateVector(K&4?V(X*Lid.X+Push.X,Y*Lid.Y+Push.Y,Half.Z):V(X,Y,-Half.Z));
            Reach=FMath::Max(Reach,FMath::Abs(Corner[K].Z));
        }
        auto& M=Mesh();
        for(int F=0;F<6;++F)
        {
            if((Hidden>>F)&1)continue;
            const V A=Corner[Faces[F][0]],B=Corner[Faces[F][1]],D=Corner[Faces[F][2]],E=Corner[Faces[F][3]];
            const V Across=(B+D-A-E).GetSafeNormal(),Rise=(D+E-A-B).GetSafeNormal(),Out=(Across^Rise).GetSafeNormal();
            const int K=M.P.Num();
            for(int J=0;J<4;++J)
            {
                const V& At=Corner[Faces[F][J]];
                const V Lean=Across*(J==1 || J==2?Ease:-Ease)+Rise*(J>1?Ease:-Ease);
                M.Vertex(Hub+At,(Out+Lean).GetSafeNormal(),Lit(Dye,.96+.1*At.Z/Reach));
            }
            Stitch(M,K,K+1,K+2);
            Stitch(M,K,K+2,K+3);
        }
    }
    void Box(V P,V Half,Coat Dye,int Hidden=0,FQuat R=FQuat::Identity,double Ease=.14) const
    {
        Wedge(P,Half,V2(1,1),Dye,Hidden,R,V2::ZeroVector,Ease);
    }
    void Solid(V P,V Half,Coat Dye,int Hidden=0,FQuat R=FQuat::Identity) const
    {
        Box(P,Half,Dye,Hidden,R);
        Block(P,Half,R);
    }
    // The foot of a post, cut in two stages. A bed lies in the ground, and on its ledge a smaller
    // shoe draws in to the post, so the light breaks twice. Bed and Shoe give half their width
    // and the height that they reach. Neck is half the width of the shoe up there. As long as it
    // ends inside the post, nobody misses its top. Slide moves it out along local X, or in, for a
    // post that leans. A shoe that is turned by Skew has to stay on the bed. 18, or 20 with a top.
    void Footing(V P,V2 Bed,V2 Shoe,double Neck,Coat Low,Coat High,double Angle=0.,double Skew=0.,int Hidden=NoTop,double Slide=0.) const
    {
        const double Root=Bed.Y-.3;
        Wedge(P+V(0,0,(Bed.Y+Sunk)*.5),V(Bed.X,Bed.X,(Bed.Y-Sunk)*.5),V2(.93,.93),Low,NoFoot,Yawed(Angle),V2::ZeroVector,.22);
        Wedge(P+V(0,0,(Shoe.Y+Root)*.5),V(Shoe.X,Shoe.X,(Shoe.Y-Root)*.5),V2(Neck,Neck)/Shoe.X,High,NoFoot|Hidden,Yawed(Angle+Skew),V2(Slide,0),.22);
    }
    // One flat face whose light leans over its edges, by little enough that the mason still
    // carves it. A and B are the lower corners, and D and E the upper ones on the way back.
    // From -Y to +Y makes a face that looks along +X. 2.
    void Pane(V A,V B,V D,V E,Coat Low,Coat High,double Ease=.24) const
    {
        auto& M=Mesh();
        const int K=M.P.Num();
        const V Spot[]={Map(A),Map(B),Map(D),Map(E)};
        const V Across=(Spot[1]+Spot[2]-Spot[0]-Spot[3]).GetSafeNormal(),Rise=(Spot[2]+Spot[3]-Spot[0]-Spot[1]).GetSafeNormal();
        const V Out=(Across^Rise).GetSafeNormal();
        for(int J=0;J<4;++J)
            M.Vertex(Spot[J],(Out+Across*(J==1 || J==2?Ease:-Ease)+Rise*(J>1?Ease:-Ease)).GetSafeNormal(),J<2?Low:High);
        Stitch(M,K,K+1,K+2);
        Stitch(M,K,K+2,K+3);
    }
    // One corner of cloth or of a sail, lit as if it were a little full. 1.
    void Facet(V A,V D,V E,Coat Dye,double Swell=0.) const
    {
        auto& M=Mesh();
        const int K=M.P.Num();
        const V Spot[]={Map(A),Map(D),Map(E)},Middle=(Spot[0]+Spot[1]+Spot[2])/3.;
        const V Out=((Spot[1]-Spot[0])^(Spot[2]-Spot[0])).GetSafeNormal();
        for(const V& P:Spot)M.Vertex(P,(Out+(P-Middle).GetSafeNormal()*Swell).GetSafeNormal(),Dye);
        M.Tri(K,K+2,K+1);
    }

    // ---- Shaped work.

    // A skin of Rows by Cols cells over any form shares its corners and is lit as a curve.
    // A sheet shows the side that looks along Toward. Without one the skin closes around
    // its rows. 2 for every cell.
    template<class WhereType,class DyeType>
    void Weave(int Rows,int Cols,const WhereType& Where,const DyeType& Dye,V Toward=V::ZeroVector) const
    {
        auto& M=Mesh();
        const bool Closed=Toward.IsZero();
        const int First=M.P.Num(),Start=M.I.Num(),Wide=Closed?Cols:Cols+1;
        for(int Row=0;Row<=Rows;++Row)for(int Col=0;Col<Wide;++Col)
            M.Vertex(Map(Where(Row,Col)),V::UpVector,Dye(Row,Col));
        Knit(M,First,Wide,Closed);
        if(Closed)return;
        V Sum=V::ZeroVector;
        for(int K=First;K<M.N.Num();++K)Sum+=M.N[K];
        if((Sum|Build.Heading.RotateVector(Spin.RotateVector(Toward)))>=0.)return;
        for(int K=First;K<M.N.Num();++K)M.N[K]=-M.N[K];
        for(int K=Start;K+2<M.I.Num();K+=3)Swap(M.I[K+1],M.I[K+2]);
    }
    // Turned in one piece. The rings run up the outside, over the rim and down within it.
    // 2 for every side between two rings, or 1 where one of them is a point. Twist turns each
    // ring by that share of a side against the one before. At a half, the corners of one fill
    // the gaps of the next and round off the outline for nothing. That suits whatever swells.
    // A long straight shaft would only waver. A ring that is laid twice stays in step with
    // itself, so the paint may still change along it.
    void Thrown(V P,std::initializer_list<FRing> Rings,int Sides,FQuat R=FQuat::Identity,double Twist=0.) const
    {
        auto& M=Mesh();
        const int First=M.P.Num();
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        const FRing* Last=nullptr;
        double Step=0.;
        for(const FRing& Each:Rings)
        {
            if(Last && FMath::Abs(Each.Z-Last->Z)+FMath::Abs(Each.R-Last->R)>.001)Step+=Twist;
            Last=&Each;
            for(int K=0;K<Sides;++K)
            {
                const double A=(Step-K)*Round/Sides;
                M.Vertex(Hub+Q.RotateVector(V(Each.R*cos(A),Each.R*sin(A),Each.Z)),V::UpVector,Each.Dye);
            }
        }
        Knit(M,First,Sides,true);
    }
    // Upright rings again, but each of them has as many corners as it needs and is lit just the
    // way it says. One that is laid twice leaves a keen edge. A band costs the corners of both
    // its rings, or those of one where the other is a point.
    void Spun(V P,std::initializer_list<FRim> Rings) const
    {
        auto& M=Mesh();
        const V Hub=Map(P);
        const FQuat Q=Turn(FQuat::Identity);
        const FRim* Last=nullptr;
        int Near=0;
        for(const FRim& Each:Rings)
        {
            const int Far=M.P.Num();
            for(int K=0;K<Each.Sides;++K)
            {
                const double A=(K+Each.Step)*Round/Each.Sides,X=cos(A),Y=sin(A);
                M.Vertex(Hub+Q.RotateVector(V(Each.R*X,Each.R*Y,Each.Z)),Q.RotateVector(V(Each.Out*X,Each.Out*Y,Each.Up).GetSafeNormal()),Each.Dye);
            }
            // Both rings are walked together, always along the shorter of the two ways across.
            for(int I=0,J=0;Last && (I<Last->Sides || J<Each.Sides);)
            {
                const double Here=(I+Last->Step)/Last->Sides,There=(J+Each.Step)/Each.Sides;
                const bool Low=J==Each.Sides || (I<Last->Sides && Here+1./Last->Sides-There<=There+1./Each.Sides-Here);
                const int A=Near+I%Last->Sides,B=Far+J%Each.Sides;
                if(Low)++I;
                else ++J;
                Stitch(M,A,B,Low?Near+I%Last->Sides:Far+J%Each.Sides);
            }
            Last=&Each;
            Near=Far;
        }
    }
    // The same rings with flat sides and a keen rib between every two of them, like a hood that
    // is folded from panels. Every ring has the same corners or is a point. It costs as much.
    void Ribbed(V P,int Sides,std::initializer_list<FRim> Rings) const
    {
        auto& M=Mesh();
        const V Hub=Map(P);
        const FQuat Q=Turn(FQuat::Identity);
        for(int K=0;K<Sides;++K)
        {
            const int First=M.P.Num();
            for(const FRim& Each:Rings)
            {
                for(double Edge:{-.5,.5})
                {
                    // The light of a panel turns only a little towards its ribs.
                    const double A=(K+.5+Edge)*Round/Sides,Look=(K+.5+.4*Edge)*Round/Sides;
                    M.Vertex(Hub+Q.RotateVector(V(Each.R*cos(A),Each.R*sin(A),Each.Z)),
                             Q.RotateVector(V(Each.Out*cos(Look),Each.Out*sin(Look),Each.Up).GetSafeNormal()),Each.Dye);
                }
                const int End=M.P.Num()-1;
                if(End-First<2)continue;
                Stitch(M,End-3,End-2,End);
                Stitch(M,End-3,End,End-1);
            }
        }
    }
    // Grows along a line that stays in one plane, with Side square to it. A rope that leaves
    // its plane has no such side. It passes zero, and may then never run along local X. An
    // end closes where its section has no size, and one that is laid twice only changes the
    // paint. It costs as much as something turned.
    void Grown(TConstArrayView<FGirth> Line,V Side,int Sides) const
    {
        const int Last=Line.Num()-1;
        Weave(Last,Sides,[&](int Row,int Col)
            {
                const FGirth& Here=Line[Row];
                int Lo=Row,Hi=Row;
                while(Lo>0 && Line[Lo].At.Equals(Here.At,.001))--Lo;
                while(Hi<Last && Line[Hi].At.Equals(Here.At,.001))++Hi;
                const V Run=Line[Hi].At-Line[Lo].At;
                const V Across=Side.IsZero()?(Run^V::ForwardVector).GetSafeNormal():Side;
                const V Down=(Across^Run).GetSafeNormal();
                const double A=Col*Round/Sides-Quarter;
                return Here.At+Across*(cos(A)*Here.Wide)+Down*(sin(A)*Here.Deep);
            },
            [&](int Row,int){return Line[Row].Dye;});
    }
    // A round stick. None, one or both of its ends close in a low dome. An open end has to
    // disappear into a knot, a ring or a post. 2 for every side and 1 more for each dome.
    // The tube is laid in pairs like any lathe of the kit, so the mason still finds the
    // grain of a wooden one. The far end is the first to get a dome.
    void Stick(V A,V E,double R0,double R1,Coat Dye,int Sides=6,int Domes=0) const
    {
        const V Start=Map(A),Run=Map(E)-Start,Way=Run.GetSafeNormal();
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Way);
        auto& M=Mesh();
        const int First=M.P.Num();
        M.Lathe(Start,0,Run.Size(),R0,R1,Dye,Sides,0,Round,Q);
        for(int K=First;K<M.P.Num();K+=2)M.Colors[K]=Lit(Dye,.88).Color;
        for(int End=0;End<Domes;++End)
        {
            const double Girth=End?R0:R1;
            const V Out=End?-Way:Way,Hub=End?Start:Start+Run;
            const int K=M.P.Num();
            for(int J=0;J<Sides;++J)
            {
                const V Arm=Q.RotateVector(V(cos(Round*J/Sides),sin(Round*J/Sides),0));
                M.Vertex(Hub+Arm*Girth,(Arm+Out*.5).GetSafeNormal(),Dye);
            }
            M.Vertex(Hub+Out*(.45*Girth),Out,Lit(Dye,1.06));
            for(int J=0;J<Sides;++J)Stitch(M,K+Sides,K+J,K+(J+1)%Sides);
        }
    }
    // A sawn log along the local Z of R. It has eight sides. The two that look along -Y of R
    // lie on the ground or in the bed between two other logs and get no bark. The two pale
    // faces need no middle. The corner they fan from is laid three times, because the mason
    // only cuts end grain into a face of more than eight. 24.
    void Log(V P,double Half,double Radius,Coat Bark,Coat Wood,FQuat R) const
    {
        constexpr int Sides=8;
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        auto& M=Mesh();
        M.Lathe(Hub,-Half,Half,Radius,Radius*.96,Bark,Sides-2,-Round/Sides,Round-3.*Round/Sides,Q);
        for(int End:{-1,1})
        {
            const V Out=Q.GetAxisZ()*End;
            const int K=M.P.Num();
            for(int J=-2;J<Sides;++J)
            {
                const double A=Round*FMath::Max(J,0)/Sides;
                const V Arm=Q.RotateVector(V(cos(A),sin(A),0));
                M.Vertex(Hub+Out*Half+Arm*(End>0?Radius*.96:Radius),(Out+Arm*.3).GetSafeNormal(),Lit(Wood,J%2?1.04:.96));
            }
            for(int J=2;J<Sides;++J)Stitch(M,K+FMath::Clamp(J-3,0,2),K+J+1,K+J+2);
        }
    }
    // An open tube of one gauge: ropes and wires. 2 for every side.
    void Cord(V A,V E,double Radius,Coat Dye,int Sides=3) const {Stick(A,E,Radius,Radius,Dye,Sides);}
    // A string that is too thin to have sides, from its lower end to its upper one. One narrow
    // strip looks along local X and is lit too round for the mason. 2.
    void Thread(V A,V E,double Half,Coat Dye) const
    {
        const V Side(0,Half,0);
        Pane(A-Side,A+Side,E+Side,E-Side,Lit(Dye,.88),Dye,.36);
    }
    // A coil of rope that lies on something or hangs before it, along the local Z of R. The
    // side that looks back there is left out. The crest is half a step ahead of both edges,
    // and three strands of light and shade wind around it. A plain ring of metal has a Lay of
    // zero. Steps go by threes. 4 for every step.
    void Coil(V P,double Radius,double Gauge,Coat Dye,int Steps,FQuat R=FQuat::Identity,double Lay=.1) const
    {
        Weave(2,Steps,[&](int Row,int Col)
            {
                const double A=(Row*.5-Col)*Round/Steps,Reach=Radius+Gauge*(1-Row);
                return P+R.RotateVector(V(Reach*cos(A),Reach*sin(A),Gauge*(Row==1?.87:-.65)));
            },
            [&](int Row,int Col){return Lit(Dye,(Row==1?1.04:Row==0?.84:.74)+Lay*(1-Col%3));});
    }
    // One plain band, open at both ends, or only the part of it between two angles. Its light
    // rolls over either edge by Ease, the way it does on a hoop or on a strap. One of boards or
    // of plaster takes none, because the mason only knows a wall by its even light. 2 for every
    // side.
    void Turned(V P,double Lo,double Hi,double R0,double R1,Coat Dye,int Sides=8,FQuat R=FQuat::Identity,double Ease=.35,double From=0.,double To=Round) const
    {
        auto& M=Mesh();
        const int First=M.P.Num();
        const FQuat Q=Turn(R);
        const V Over=Q.GetAxisZ()*Ease;
        M.Lathe(Map(P),Lo,Hi,R0,R1,Dye,Sides,From,To,Q);
        // The kit lays a band in pairs, the lower corner first.
        for(int K=First;K<M.N.Num();++K)M.N[K]=(M.N[K]+((K-First)%2?Over:-Over)).GetSafeNormal();
    }
    // A soft roll along the local Z of R, drawn in at both ends, which are out of step. From
    // there it shows twice as many corners as it has sides. A strap around it needs a little
    // room for them. 4 for every side.
    void Bale(V P,double Radius,double Depth,Coat Dye,int Sides=8,FQuat R=FQuat::Identity) const
    {
        const double H=Depth*.5;
        Thrown(P,{{-H,0.,Lit(Dye,.56)},{-H*.92,Radius,Dye},{H*.92,Radius,Dye},{H,0.,Lit(Dye,.56)}},Sides,R,.5);
    }
    // A round face in one piece, along the local Z of R. The mason lays his boards right across
    // a wide wooden one, as long as its light leans over the rim by no more than an Ease of
    // .39. Rise lifts the middle, for a boss or a cymbal. The fan is the cheapest way to fill
    // a circle, even one with a middle that nobody will see. 1 for every side.
    void Disc(V P,double Radius,Coat Middle,Coat Rim,int Sides,FQuat R=FQuat::Identity,double Rise=0.,double Ease=.34) const
    {
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        const V Up=Q.GetAxisZ();
        auto& M=Mesh();
        const int K=M.P.Num();
        for(int J=0;J<Sides;++J)
        {
            const V Arm=Q.RotateVector(V(cos(Round*J/Sides),sin(Round*J/Sides),0));
            M.Vertex(Hub+Arm*Radius,(Up+Arm*Ease).GetSafeNormal(),Rim);
        }
        M.Vertex(Hub+Up*Rise,Up,Middle);
        for(int J=0;J<Sides;++J)Stitch(M,K+Sides,K+J,K+(J+1)%Sides);
    }
    // A soft heap: snow, cushions, sacks and cobbles. It rises from a foot of four, six or
    // eight corners over a shoulder, scaled by Lid, to its crown. Its underside stays open.
    // 3 for every corner.
    void Mound(V P,V Half,V2 Lid,Coat Dye,int Sides=8,FQuat R=FQuat::Identity,V2 Push=V2::ZeroVector,double Bulk=.55) const
    {
        Weave(2,Sides,[&](int Row,int Col)
            {
                const V2 Rim=Rounded(Col,Sides,Bulk),Reach=Row==0?V2(1,1):Row==1?Lid:V2::ZeroVector;
                const double Slide=Row*.5,Up=Row==0?-1.:Row==1?.36:1.;
                return P+R.RotateVector(V(Rim.X*Half.X*Reach.X+Push.X*Slide,Rim.Y*Half.Y*Reach.Y+Push.Y*Slide,Up*Half.Z));
            },
            [&](int Row,int){return Lit(Dye,Row==0?.84:Row==1?1.:1.05);});
    }

    // ---- Cloth.

    // Cloth in folds. Where gives a point for a row and for U across it. Every gore keeps
    // its own corners and turns its light from one side to the other, out like a roll or,
    // with a Swell below zero, in like canvas between two ribs. It shows the side that
    // looks along Toward. A ring has no such side, so it runs anticlockwise and looks out.
    // The first Bowed rows get a corner in the middle of every gore as well, so a long hem
    // bends there. 2 for every gore and row, and 1 more for each edge of it that is bowed.
    template<class WhereType>
    void Folds(int Rows,int Gores,const WhereType& Where,Coat One,Coat Two,V Toward,double Swell=.6,double Low=.84,double High=1.04,int Bowed=0) const
    {
        auto& M=Mesh();
        const V Face=Build.Heading.RotateVector(Spin.RotateVector(Toward));
        for(int J=0;J<Gores;++J)
        {
            int Below=0;
            const double U0=J/double(Gores),U1=(J+1.)/Gores,U=(U0+U1)*.5;
            for(int Row=0;Row<=Rows;++Row)
            {
                const int Here=M.P.Num();
                const V A=Map(Where(Row,U0)),E=Map(Where(Row,U1)),Across=(E-A).GetSafeNormal();
                const V Rise=Map(Where(FMath::Min(Row+1,Rows),U))-Map(Where(FMath::Max(Row-1,0),U));
                V Out=(Across^Rise).GetSafeNormal();
                if((Out|Face)<0.)Out=-Out;
                const Coat Shade=Lit(J%2?Two:One,FMath::Lerp(Low,High,Row/double(Rows)));
                M.Vertex(A,(Out-Across*Swell).GetSafeNormal(),Shade);
                if(Row<Bowed)M.Vertex(Map(Where(Row,U)),Out,Shade);
                M.Vertex(E,(Out+Across*Swell).GetSafeNormal(),Shade);
                if(Row)
                {
                    // Where a row has no middle its first corner stands in, and that half of the
                    // gore leaves nothing to lay.
                    const int Mid=Row<=Bowed?Below+1:Below,Top=Row<Bowed?Here+1:Here,End=M.P.Num()-1;
                    Stitch(M,Below,Mid,Top);
                    Stitch(M,Below,Top,Here);
                    Stitch(M,Mid,Here-1,End);
                    Stitch(M,Mid,End,Top);
                }
                Below=Here;
            }
        }
    }
    // Folds between a straight lower and a straight upper edge. From outside, the edges run
    // left to right, so -Y to +Y makes a face that looks along +X.
    void Pleats(V Low0,V Low1,V High0,V High1,int Count,Coat One,Coat Two,double Swell=.6) const
    {
        Folds(1,Count,[&](int Row,double U){return Row?FMath::Lerp(High0,High1,U):FMath::Lerp(Low0,Low1,U);},One,Two,(Low1-Low0)^(High0-Low0),Swell);
    }
    // Cloth on a staff, or a plume, in the local Y/Z plane of R. Every rib gives its
    // distance and its upper and lower edge. The cloth swings more towards the fly, where
    // Notch cuts a tail, and Keel raises the quill of a feather. The first Band ribs take
    // the paint of the hem. 4 for every length, or 2 for one that runs out into a point.
    void Flag(V P,std::initializer_list<V> Ribs,double Notch,double Swing,Coat Dye,Coat Hem,FQuat R=FQuat::Identity,int Band=1,double Keel=0.) const
    {
        const int Last=int(Ribs.size())-1;
        const V* Rib=Ribs.begin();
        const double Near=Rib[0].X,Long=Rib[Last].X-Near;
        Weave(Last,2,[&](int Row,int Col)
            {
                const V& Here=Rib[Row];
                const double Y=Here.X-(Row==Last && Col==1?Notch:0.),U=(Y-Near)/Long;
                return P+R.RotateVector(V(Swing*U*sin(U*5.2)+(Col==1?Keel*(1.-U):0.),Y,Col==0?Here.Y:Col==1?(Here.Y+Here.Z)*.5:Here.Z));
            },
            [&](int Row,int){return Row<Band?Hem:Lit(Dye,1.+.1*cos((Rib[Row].X-Near)/Long*5.2));},R.RotateVector(V::ForwardVector));
    }

    // ---- Sawn work. All of it lies in the local Y/Z plane and is 2*Half thick in X.

    // A sawn silhouette, anticlockwise and fully visible from its hub. Puff leans the light
    // out towards the rim, so a painted player looks carved and not flat. The sawn edge is
    // lit as a curve wherever the outline turns gently. 4 for every corner, or 3 for one
    // that stands before a wall and shows no back.
    void Cut(V P,const Path& Shape,double Half,Coat Face,Coat Edge,FQuat R=FQuat::Identity,double Puff=0.,bool Back=true) const
    {
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        const int Count=Shape.Num();
        auto Put=[&](double X,V2 Spot){return Hub+Q.RotateVector(V(X,Spot.X,Spot.Y));};
        auto Away=[&](int J)
        {
            const V2 Run=Shape[(J+1)%Count]-Shape[J%Count];
            return V2(Run.Y,-Run.X).GetSafeNormal();
        };
        auto& M=Mesh();
        for(int Sign:{-1,1})
        {
            if(Sign<0 && !Back)continue;
            const int K=M.P.Num();
            const V Out=Q.GetAxisX()*Sign;
            M.Vertex(Hub+Out*Half,Out,Puff>0.?Lit(Face,1.1):Face);
            for(int J=0;J<Count;++J)
            {
                const V2 Lean=(Away(J)+Away(J+Count-1)).GetSafeNormal()*Puff;
                M.Vertex(Put(Sign*Half,Shape[J]),Q.RotateVector(V(Sign,Lean.X,Lean.Y)).GetSafeNormal(),Puff>0.?Lit(Face,.88):Face);
            }
            for(int J=0;J<Count;++J)
            {
                const int A=K+1+J,E=K+1+(J+1)%Count;
                if(Sign>0)M.Tri(K,E,A);
                else M.Tri(K,A,E);
            }
        }
        for(int J=0;J<Count;++J)
        {
            const V2 A=Shape[J],E=Shape[(J+1)%Count],Own=Away(J);
            const int K=M.P.Num();
            M.Quad(Put(-Half,A),Put(-Half,E),Put(Half,E),Put(Half,A),Edge);
            for(int I=0;I<4;++I)
            {
                const V2 Other=Away(I==0 || I==3?J+Count-1:J+1),Look=(Own|Other)>.4?Own+Other:Own;
                M.N[K+I]=Q.RotateVector(V(0,Look.X,Look.Y).GetSafeNormal());
            }
        }
    }
    // Follows a line: runners, toboggans, beams. Alternate segments take the second dye.
    // The outer face is on the left of travel. Either broad side is lit as one curve. The
    // length that lies on the Ground has no face below. 8 for every length and 4 for both ends.
    void Bend(V P,const Path& Line,double Half,double Gauge,Coat Face,Coat Next,FQuat R=FQuat::Identity,bool Ends=true,int Ground=INDEX_NONE) const
    {
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        const int Last=Line.Num()-1;
        auto Out=[&](int I)
        {
            const V2 T=(Line[FMath::Min(I+1,Last)]-Line[FMath::Max(I-1,0)]).GetSafeNormal();
            return V2(-T.Y,T.X);
        };
        auto Put=[&](double Side,int I,double Rim)
        {
            const V2 Spot=Line[I]+Out(I)*(Rim*Gauge*.5);
            return Hub+Q.RotateVector(V(Side*Half,Spot.X,Spot.Y));
        };
        auto& M=Mesh();
        auto Curve=[&](int I,double Rim,Coat Dye)
        {
            const int K=M.P.Num();
            M.Quad(Put(Rim,I,Rim),Put(Rim,I+1,Rim),Put(-Rim,I+1,Rim),Put(-Rim,I,Rim),Dye);
            for(int J=0;J<4;++J)
            {
                const V2 N=Out(J==0 || J==3?I:I+1)*Rim;
                M.N[K+J]=Q.RotateVector(V(0,N.X,N.Y));
            }
        };
        for(int I=0;I<Last;++I)
        {
            const Coat Dye=I%2?Next:Face,Sawn=Lit(Dye,.84);
            Curve(I,1.,Lit(Dye,1.04));
            if(I!=Ground)Curve(I,-1.,Dye);
            M.Quad(Put(1,I,-1),Put(1,I+1,-1),Put(1,I+1,1),Put(1,I,1),Sawn);
            M.Quad(Put(-1,I,1),Put(-1,I+1,1),Put(-1,I+1,-1),Put(-1,I,-1),Sawn);
        }
        if(!Ends)return;
        M.Quad(Put(-1,0,-1),Put(1,0,-1),Put(1,0,1),Put(-1,0,1),Face);
        M.Quad(Put(1,Last,-1),Put(-1,Last,-1),Put(-1,Last,1),Put(1,Last,1),Face);
    }
    // Fills down from a line to a flat foot: stage waves and hills. The paint deepens below
    // the crest, and the light runs along its sawn edge. 6 for every length and 4 for ends.
    void Ridge(V P,const Path& Crest,double Low,double Half,Coat Face,Coat Edge,FQuat R=FQuat::Identity) const
    {
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        const int Last=Crest.Num()-1;
        const Coat Deep=Lit(Face,.62),Crown=Lit(Face,1.14);
        auto Put=[&](double X,double Y,double Z){return Hub+Q.RotateVector(V(X*Half,Y,Z));};
        auto Away=[&](int J)
        {
            const V2 Run=Crest[FMath::Min(J+1,Last)]-Crest[FMath::Max(J-1,0)];
            return Q.RotateVector(V(0,-Run.Y,Run.X).GetSafeNormal());
        };
        auto& M=Mesh();
        auto Tone=[&](int K){for(int J=0;J<4;++J)M.Colors[K+J]=(J<2?Deep:Crown).Color;};
        for(int J=0;J<Last;++J)
        {
            const V2 A=Crest[J],E=Crest[J+1];
            const int K=M.P.Num();
            M.Quad(Put(1,A.X,Low),Put(1,E.X,Low),Put(1,E.X,E.Y),Put(1,A.X,A.Y),Face);
            M.Quad(Put(-1,E.X,Low),Put(-1,A.X,Low),Put(-1,A.X,A.Y),Put(-1,E.X,E.Y),Face);
            Tone(K);
            Tone(K+4);
            M.Quad(Put(1,A.X,A.Y),Put(1,E.X,E.Y),Put(-1,E.X,E.Y),Put(-1,A.X,A.Y),Edge);
            for(int I=0;I<4;++I)M.N[K+8+I]=Away(I==0 || I==3?J:J+1);
        }
        const V2 A=Crest[0],E=Crest.Last();
        M.Quad(Put(-1,A.X,Low),Put(1,A.X,Low),Put(1,A.X,A.Y),Put(-1,A.X,A.Y),Edge);
        M.Quad(Put(1,E.X,Low),Put(-1,E.X,Low),Put(-1,E.X,E.Y),Put(1,E.X,E.Y),Edge);
    }

    // ---- Shared festival hardware. P is always the hook or the point of contact.

    // A blown lantern in a brass cup, under a lacquered hood. Three rings shape the glass, at even
    // turns, so it has no waist and no corner of its own. The widest is the outline from below
    // and gets Sides corners, and the rings before and after it get Ends. Every one of them has a
    // corner on either hand of the lane, which keeps the belly as full on the left as on the
    // right. The glass runs up under the brim and needs no top, and the cup keeps a keen edge
    // against it. A hood of six sides is folded from panels with a rib between them, and any
    // other is round. A plain cone is only lit like a dome. With a Crown it really bends, at as
    // many corners as that says. The glass takes twice the sides of the cup and of the widest
    // ring and three times Ends, 56 in all. The hood takes 1 for every side of the brim and 2 for
    // every side of the crown.
    void Lamp(V P,double Size,const FDyes& D,int Brim=6,int Crown=0,int Sides=10,int Ends=8) const
    {
        const Coat Glow(0xffa648,.36f,.06f,1.35f);
        const int Cup=FMath::Max(6,Ends-2);
        auto Square=[](int Count){return Count%4?.5:0.;};
        Spun(P,{{-1.98*Size,0.,0.,-1.,Lit(D.Brass,.7)},{-1.78*Size,.5*Size,.62,-.78,D.Brass,Cup,Square(Cup)},
                {-1.78*Size,.5*Size,.5,-.87,Lit(Glow,.74),Cup,Square(Cup)},{-1.5*Size,.865*Size,.83,-.56,Glow,Ends,Square(Ends)},
                {-1.07*Size,.985*Size,1.,.06,Lit(Glow,1.05),Sides,Square(Sides)},{-.49*Size,.74*Size,.87,.5,Lit(Glow,.78),Ends,Square(Ends)}});
        // A folded brim is closer in between its ribs, and has to clear the glass there as well.
        const bool Folded=Brim==6;
        const FRim Edge{-.5*Size,(Folded?.9:.88)*Size,.78,.63,D.Dark,Brim,Square(Brim)},
                   Bow{-.2*Size,.56*Size,.45,.89,Lit(D.Dark,1.18),Crown,Square(Crown)},
                   Hook{0.,0.,Folded?.25:0.,1.,Lit(D.Dark,1.3)};
        auto Hood=[&](std::initializer_list<FRim> Rings)
        {
            if(Folded)Ribbed(P,Brim,Rings);
            else Spun(P,Rings);
        };
        if(Crown)Hood({Edge,Bow,Hook});
        else Hood({Edge,Hook});
    }
    // A stovepipe with a brass cowl, upright on P. It is made of two lengths, and the upper one is
    // let into the lower. So the joint is a real step, with a bright lip above a dark socket. The
    // cowl keeps twelve corners for its brim, because that is what stands against the sky, and a
    // sooty disc closes it from below. The pipe runs from Lo over the Joint to Hi. 68.
    void Stovepipe(V P,double Lo,double Joint,double Hi,const FDyes& D) const
    {
        Thrown(P,{{Lo,9.2,Lit(D.Dark,.76)},{Joint,8.9,Lit(D.Dark,1.35)}},8);
        Thrown(P,{{Joint-2.,7.6,Lit(D.Dark,.62)},{Hi,7.4,Lit(D.Dark,1.1)}},8);
        Spun(P,{{Hi+1.,0.,0.,-1.,Lit(D.Dark,.4)},{Hi-2.,20.,.3,-.95,Lit(D.Dark,.62),12},{Hi-2.,20.,.86,.5,Lit(D.Brass,.7),12},
                {Hi+9.5,13.6,.58,.81,D.Brass,6},{Hi+23.,0.,0.,1.,Lit(D.Brass,1.12)}});
    }
    // A knot over a silk skirt. The knot is a little bell, and the skirt closes out of sight
    // within it. 2 for every side.
    void Tassel(V P,double Size,int Sides=6) const
    {
        const Coat Silk(0xc4232f,.78f),Knot(0xf2ad49,.38f,.42f);
        Thrown(P,{{-Size,.27*Size,Silk},{.02*Size,0.,Lit(Silk,.5)}},Sides);
        Thrown(P,{{-.21*Size,.19*Size,Lit(Knot,.84)},{.04*Size,0.,Lit(Knot,1.08)}},Sides);
    }
    // A painted sunburst that faces along the local Z of R. It is lit like a taut skin, a
    // little full, or a little hollow where Dome is below zero. 1 for every ray.
    void Rays(V P,double Radius,int Count,Coat One,Coat Two,FQuat R=FQuat::Identity,double Dome=.3) const
    {
        const V Hub=Map(P);
        const FQuat Q=Turn(R);
        auto Arm=[&](int J){return Q.RotateVector(V(cos(Round*J/Count),sin(Round*J/Count),0));};
        auto& M=Mesh();
        for(int J=0;J<Count;++J)
        {
            const Coat Dye=J%2?Two:One;
            const V Up=Q.GetAxisZ(),A=Arm(J),E=Arm(J+1);
            const int K=M.P.Num();
            M.Vertex(Hub,Up,Lit(Dye,1.05));
            M.Vertex(Hub+A*Radius,(Up+A*Dome).GetSafeNormal(),Lit(Dye,.92));
            M.Vertex(Hub+E*Radius,(Up+E*Dome).GetSafeNormal(),Lit(Dye,.92));
            Stitch(M,K,K+1,K+2);
        }
    }
    // The axle runs along local X, and only the side that looks Out is made. It is the outline
    // that gives a wheel away, so most of the triangles go there. The tyre is one skin of brass
    // rolled over the rim. It has sixteen corners in front and sixteen behind, each between two
    // of the others, so from the front they add up. It slopes in and runs on below the boards,
    // and the line where those cut across it is finer than any of its own edges. The foot of the
    // tread looks at the ground and is left out. 75.
    void Wheel(V P,double Radius,double Width,Coat One,Coat Two,const FDyes& D,int Out) const
    {
        constexpr int Sides=16,Roots=8,Boards=12;
        const double Rim=Width*.5;
        const V Hub=Map(P),Way(Out,0,0);
        const FQuat Q=Turn(FQuat::Identity);
        auto& M=Mesh();
        // Every angle is counted from the top.
        auto Arm=[](double A){return V(0,sin(A),cos(A));};
        auto Put=[&](V At,V Light,Coat Dye){M.Vertex(Hub+Q.RotateVector(At),Q.RotateVector(Light.GetSafeNormal()),Dye);};

        const int Root=M.P.Num(),Front=Root+Roots,Back=Front+Sides;
        for(int J=0;J<Roots;++J)
        {
            const V Up=Arm(J*Round/Roots);
            Put(Up*(.6*Radius)+Way*(Rim-.126*Radius),Way*.2-Up,Lit(D.Brass,.4));
        }
        for(int Edge:{0,1})for(int J=0;J<Sides;++J)
        {
            const V Up=Arm((J+Edge*.5)*Round/Sides);
            Put(Up*Radius+Way*(Edge?-Rim:Rim),Edge?Up:Way+Up*.7,Edge?Lit(D.Brass,.5):D.Brass);
        }
        for(int J=0;J<Sides;++J)
        {
            // Two corners of the edge share one of the root. The tread runs to and fro between
            // its edges, but not at the bottom.
            const int Next=(J+1)%Sides,Near=Root+(J+1)/2%Roots;
            Stitch(M,Near,Front+J,Front+Next);
            if(J%2)Stitch(M,Root+J/2,Front+J,Near);
            if(J!=Sides/2-1 && J!=Sides/2)Stitch(M,Front+J,Back+J,Front+Next);
            if(J!=Sides/2)Stitch(M,Back+(J+Sides-1)%Sides,Back+J,Front+J);
        }
        // Lacquered boards. Every other one is a spoke, planed round, that climbs to the hub. The
        // ones between are hollowed out, and reach below their neighbours so that no gap shows.
        // All of them are lit too round for the mason, who would lay plaster on the pale ones.
        for(int J=0;J<Boards;++J)
        {
            const bool Spoke=J%2==0;
            const double Middle=(J+.5)*Round/Boards,Half=(Spoke?.5:.73)*Round/Boards;
            const V Across=Arm(Middle+Quarter)*(Spoke?.55:-.6);
            Coat Dye=Spoke?One:Two;
            Dye.Rough=FMath::Min(Dye.Rough,.6f);
            const int K=M.P.Num();
            Put(Way*(Rim+(Spoke?.012:-.016)*Radius),Way,Lit(Dye,Spoke?1.06:.9));
            for(int End:{-1,1})
                Put(Arm(Middle+End*Half)*(.965*Radius)+Way*(Rim-.0465*Radius),Way+Across*End,Lit(Dye,Spoke?.96:.8));
            Stitch(M,K,K+1,K+2);
        }
        // The cap of the axle has its foot below the boards.
        Thrown(P+Way*(Rim-.045*Radius),{{0.,.25*Radius,Lit(D.Brass,.6)},{11.+.045*Radius,0.,Lit(D.Brass,1.08)}},10,Nod(Out*Quarter));
    }
    // A strapped trunk. The straps are leather, lit too round for the mason to find a grain in
    // them. 38.
    void Crate(V P,V Half,Coat Dye,const FDyes& D,double Angle=0.) const
    {
        const FQuat Q=Yawed(Angle);
        Box(P,Half,Dye,NoTop|NoFoot,Q);
        Box(P+V(0,0,Half.Z*.82),Half*V(1.045,1.045,.2),D.Pale,NoFoot,Q);
        for(int S:{-1,1})
            Box(P+Q.RotateVector(V(0,S*Half.Y*.56,0)),V(Half.X*1.07,5.,Half.Z*1.03),D.Dark,NoFoot,Q,.36);
    }
    // Upright ski with a crowned face, a waist and a pointed tip. Its upturned nose follows
    // local -Y after rotation by R. 28, or 32 with a closed heel for one that lies down.
    void Ski(V P,double Length,Coat Dye,Coat Tip,FQuat R=FQuat::Identity,bool Heel=false) const
    {
        TArray<FGirth,TInlineAllocator<9>> Line;
        auto Rib=[&](double Along,double Rise,double Wide,double Deep,Coat Tone)
        {
            Line.Add({P+R.RotateVector(V(0,-Along*Length,Rise*Length)),Wide*Length,Deep,Tone});
        };
        if(Heel)Rib(0.,-.004,0.,0.,Lit(Dye,.8));
        Rib(0.,0.,.027,1.8,Lit(Dye,.86));
        Rib(0.,.44,.0225,2.,Dye);
        Rib(0.,.83,.031,1.8,Dye);
        Rib(0.,.83,.031,1.8,Tip);
        Rib(.025,.93,.026,1.7,Tip);
        Rib(.025,.93,.026,1.7,Dye);
        Rib(.085,1.,0.,0.,Lit(Dye,1.1));
        Grown(Line,R.GetAxisX(),4);
    }
};

// ---- Beacon Hill: scarlet expedition gear -------------------------------

static const Coat Snow(0xf0f6ff,.94f),Ice(0xc3d9f2,.72f),Stone(0x6f6b8b,.9f),Slate(0x575473,.9f);

// A canvas wall tent. The gable and its rolled door look down local +X.
static void WallTent(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const int Walls=S.Open(Part::Timber,130);
    S.Block(V(0,0,56),V(150,141,66));
    // Taut canvas over a sod cloth that closes on it.
    S.Wedge(V(0,0,56),V(150,142,66),V2(.985,.965),D.Pale,NoFoot,FQuat::Identity,V2::ZeroVector,.5);
    S.Wedge(V(0,0,12),V(153,146,22),V2(.975,.96),D.Accent,NoTop|NoFoot,FQuat::Identity,V2::ZeroVector,.5);
    for(int End:{-1,1})
    {
        for(int Side:{-1,1})
        {
            S.Stick(V(151*End,144*Side,Sunk),V(150*End,139*Side,128),5.8,4.8,D.Timber,5,1);
            // Half a gable hangs between the middle post and either slope.
            const V Peak(148.4*End,0,224),Heart(148.4*End,0,121.4),Corner(148.4*End,139*Side,121.4);
            S.Facet(Peak,End*Side>0?Heart:Corner,End*Side>0?Corner:Heart,D.Pale,-.45);
        }
        S.Stick(V(155*End,0,Sunk),V(155*End,0,229),5.6,4.6,D.Timber,6,1);
    }
    // The doorway is dark, and its two flaps are rolled up and tied beside it.
    S.Wedge(V(152.4,0,61),V(1.6,50,63),V2(1.,.36),Coat(0x2b2340,.95f),NoBack|NoEnds|NoTop|NoFoot,FQuat::Identity,V2::ZeroVector,0.);
    for(int Side:{-1,1})
    {
        const FGirth Rolled[]={{V(156,57*Side,1),7.6,7.6,Lit(D.Cloth,.78)},{V(157,42*Side,53),9.,9.,D.Cloth},
                               {V(156,25*Side,111),6.6,6.6,D.Cloth},{V(155,19.5*Side,129),0.,0.,Lit(D.Cloth,1.1)}};
        S.Grown(Rolled,V::ForwardVector,6);
    }
    // The stove pipe stands on the cook box inside and outlives the roof.
    S.Stovepipe(V(-74,-62*Hand,100),0.,127.,167.,D);

    S.Upon(Walls,Part::Roof,110);
    // A child's toboggan leans on the eave, so it goes when the roof does.
    S.Bend(V(48,0,0),{V2(Hand*199,0),V2(Hand*171,108),V2(Hand*167,137),V2(Hand*171,153),V2(Hand*183,161),V2(Hand*194,153)},
           19.,4.,D.Cloth,D.Brass);
    const double Rake=atan2(114.,164.);
    for(int Side:{-1,1})
    {
        const FQuat Q=Roll(-Side*Rake);
        const V Up=Q.GetAxisZ();
        const V Middle(0,82*Side,169);
        S.Block(Middle,V(166,99.9,5),Q);
        // One sheet from ridge to eave, with a pale stripe sewn in. It sags between them.
        S.Weave(6,3,[&](int Row,int Col)
            {
                static constexpr double Seams[]={-166.,-52.,53.,53.,83.,83.,166.};
                const double X=Seams[Row],T=Col/3.,Belly=6.5*sin(UE_DOUBLE_PI*T)*(1.-.4*FMath::Square(X/166.));
                return Middle+Q.RotateVector(V(X,Side*(199.8*T-99.9),5.2-Belly));
            },
            [&](int Row,int Col){return Lit(Row==3 || Row==4?D.Pale:D.Cloth,1.06-.05*Col);},Up);
        S.Mound(V(-34,46*Side,194)+Up*8.,V(112,45,9),V2(.86,.66),Snow,8,Q);
        S.Pleats(V(166*Side,166.9*Side,91),V(-166*Side,166.9*Side,91),
                 V(166*Side,166.9*Side,116),V(-166*Side,166.9*Side,116),7,D.Cloth,D.Pale);
        for(int End:{-1,1})
        {
            const V Stake(184*End,195*Side,0),Lean=Roll(-Side*.3).GetAxisZ();
            S.Cord(V(165*End,163*Side,113),Stake+V(0,0,5),1.7,D.Pale);
            S.Stick(Stake-Lean*13.,Stake+Lean*11.,2.4,3.3,D.Timber,3,1);
        }
    }
    S.Block(V(0,0,150),V(146,66,24));
    S.Stick(V(-184,0,230),V(186,0,230),6.7,6.2,D.Timber,6,2);
    S.Lamp(V(180,0,223),16.,D,10);
}

// The mountain shelter proper. Two sides stay open. The roof rests on the
// dry-stone back, the plank windbreak and a single corner post.
static void Refuge(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const FQuat Shed=Nod(-.1);
    const int Rear=S.Open(Part::Masonry,230);
    S.Solid(V(-138,0,121),V(17,212,131),Stone,NoTop|NoFoot);
    S.Box(V(-138,0,256),V(21,216,6),D.Timber,NoFoot);
    // Fieldstones swell out of the wall, none of them quite level.
    for(int J=0;J<6;++J)
        S.Wedge(V(-121,-170+J*68,28+(J*83)%190),V(14,27+(J*7)%12,4),V2(.76,.84),J%2?Slate:Coat(0x86809f,.9f),
                NoFoot,Nod(Quarter)*Yawed(.09*(J%3-1)),V2::ZeroVector,.24);
    S.Box(V(-92,0,40),V(30,170,7),D.Timber,NoBack);
    for(int Side:{-1,1})S.Box(V(-92,132*Side,12),V(25,8,21),D.Dark,NoBack|NoTop|NoFoot);
    S.Block(V(-92,0,19),V(30,170,28));
    // Strapped sleeping rolls, two coils on pegs and the crossed axes of the house.
    for(int J:{0,1})
    {
        const V Berth(-90,-Hand*(128-68*J),64);
        S.Bale(Berth,17.,60.,J?D.Accent:D.Cloth,8,Roll(Quarter));
        S.Turned(Berth,-3.5,3.5,18.2,18.2,D.Pale,8,Roll(Quarter));
    }
    for(int J:{0,1})
    {
        const V Peg(-114,Hand*(152-66*J),188);
        S.Box(Peg,V(9,3,3),D.Brass,NoBack);
        S.Coil(Peg+V(5,0,-25),24.,5.,J?D.Pale:D.Cloth,15,Nod(Quarter));
    }
    for(int Side:{-1,1})
    {
        const V Axe(-118.6,-Hand*62,168);
        const V Slant=V(0,Side*.55,.835),Beak=Roll(-Side*.58).GetAxisY(),Eye=Axe+Slant*47.5;
        S.Stick(Axe+Slant*50,Axe-Slant*50,2.3,3.,D.Timber,5,1);
        // A curved pick on one side of the eye, a broad blade on the other.
        const FGirth Head[]={{Eye-Beak*22.-Slant*5.,0.,0.,Lit(D.Dark,1.4)},{Eye-Beak*10.+Slant*.6,1.6,2.4,D.Dark},
                             {Eye,2.4,4.,D.Dark},{Eye+Beak*21.,.4,7.2,Lit(D.Dark,1.4)}};
        S.Grown(Head,V::ForwardVector,4);
    }

    // Half of the refuges have a low windbreak, 112 cm tall. A standing shot
    // leaves at 136 and clears it. Crouch and it is cover again.
    const double Tall=Trait&2?128.:61.;
    const int Break=S.Open(Part::Timber,150);
    S.Solid(V(10,212*Hand,Tall-10.),V(135,9,Tall),D.Timber,NoTop|NoFoot);
    S.Solid(V(140,212*Hand,140),V(11,12,149),D.Dark,NoFoot);
    // Both posts stand on a flat stone, wedged in a second one.
    S.Footing(V(140,212*Hand,0),V2(21,6),V2(15.5,15),9.6,Stone,Slate);
    for(int J=0;J<3;++J)S.Box(V(-96+J*88,200*Hand,Tall-12.),V(9,4,Tall-4.),D.Dark,NoFoot|(Hand>0.?NoRight:NoLeft));
    S.Box(V(3,212*Hand,2*Tall-14.),V(127.5,13,5),D.Pale,NoFoot);

    const int Prop=S.Open(Part::Timber,120);
    const V Post(140,-212*Hand,140);
    S.Solid(Post,V(10,10,149),D.Dark,NoFoot);
    S.Footing(V(Post.X,Post.Y,0),V2(21,6),V2(15.5,15),9.6,Stone,Slate);
    // Somebody's scarf, wound round the post and left to hang.
    S.Wedge(Post-V(0,0,40),V(11.2,11.2,14),V2(1.12,1.12),D.Cloth,NoTop|NoFoot,FQuat::Identity,V2::ZeroVector,.6);
    const V Loop=Post+V(13,2,-44);
    S.Facet(Loop+V(0,-6,0),Loop+V(1.5,-8,-41),Loop+V(0,6,2),D.Cloth,.5);
    S.Facet(Loop+V(0,6,2),Loop+V(1.5,-8,-41),Loop+V(2.5,3,-36),D.Cloth,.5);

    S.Upon(Rear,Part::Roof,170);
    S.Build.RestOn(S.Id,Break);
    S.Build.RestOn(S.Id,Prop);
    const V Slab(-6,0,281),Up=Shed.GetAxisZ();
    S.Solid(Slab,V(170,244,8),D.Timber,NoFront,Shed);
    S.Mound(Slab+Up*18.,V(159,234,11.5),V2(.94,.95),Snow,8,Shed,V2::ZeroVector,.2);
    S.Box(Slab+Shed.RotateVector(V(172,0,1)),V(5,249,12),D.Cloth,NoBack,Shed);
    for(int J=-1;J<=1;++J)S.Box(Slab+Shed.RotateVector(V(0,J*120,-13)),V(164,6,6),D.Dark,NoTop,Shed);
    for(int J=0;J<4;++J)
        S.Turned(V(163,Hand*(-196+J*41),287),-17.-(J*31)%19,2.,0.,4.6,Ice,5);
    S.Lamp(V(118,Hand*26,286),17.,D,12);
}

// The great freight sledge, broadside to the lane. Stores on the bed give
// chest-high cover. A lashed bundle stands head-high over the tail.
static void Freight(const FDyes& D,FStand& S,int Trait)
{
    // The nose curls up in even steps around the push bar.
    const Path Runner={V2(-214,34),V2(-200,5),V2(112,5),V2(166,14),V2(200,35),V2(217,62),V2(218,89.5),V2(204.5,112.5),V2(176.5,122),V2(158,102)};
    // The mirrored sledge turns around its foot instead of flipping faces.
    if(Trait&1)S.Spin=S.Spin*Yawed(UE_DOUBLE_PI);
    const double Near=Trait&1?-1.:1.;
    const int Bed=S.Open(Part::Timber,170);
    S.Block(V(0,-16,57),V(64,194,66));
    for(int Side:{-1,1})
    {
        // The long length rests on the snow, and the stanchions show no side to the dark below
        // the bed. That pays for the curl.
        S.Bend(V(58*Side,0,0),Runner,5.,10.,D.Dark,D.Dark,FQuat::Identity,true,1);
        for(int J=0;J<3;++J)S.Wedge(V(58*Side,-150+J*126,27),V(4.2,9.5,21),V2(1.15,.68),D.Timber,NoTop|NoFoot|(Side>0?NoBack:NoFront));
    }
    S.Stick(V(-60,177,121),V(60,177,121),4.2,4.2,D.Brass);
    S.Box(V(0,-24,50),V(66,180,6),D.Timber,NoFoot);
    for(int J=0;J<3;++J)S.Box(V(0,-174+J*150,51),V(71,9,8),D.Dark,NoFoot);
    S.Crate(V(0,-128,90),V(50,60,34),D.Accent,D,.03);
    S.Crate(V(3,8,85),V(48,52,29),D.Pale,D,-.05);
    // A keg on its side. The staves swell between the heads. Their rings are half a stave out of
    // step, so from the lane the belly is a curve. The hoops and the heads follow the ring that
    // they sit on.
    const V Keg(0,100,83);
    const FQuat Lie=Nod(Quarter),Next=Yawed(Round/20.);
    S.Thrown(Keg,{{-53.,22.4,Lit(D.Cloth,.78)},{-20.,27.4,D.Cloth},{20.,27.4,D.Cloth},{53.,22.4,Lit(D.Cloth,.78)}},10,Lie,.5);
    for(int Side:{-1,1})
    {
        S.Rays(Keg+V(51.5*Side,0,0),22.4,10,Lit(D.Cloth,.7),Lit(D.Cloth,.6),Side>0?Lie*Next:Nod(-Quarter),-.2);
        S.Turned(Keg+V(29*Side,0,0),-4,4,27.2+.6*Side,27.2-.6*Side,D.Brass,10,Side>0?Lie:Lie*Next);
    }

    S.Upon(Bed,Part::Prop,95);
    S.Block(V(0,-118,152),V(49,71,31));
    // The load is lashed under a tarpaulin, which bulges below and draws in on top.
    S.Weave(3,8,[&](int Row,int Col)
        {
            static constexpr double Tier[][2]={{1.,122.},{1.03,144.},{.81,178.},{0.,186.}};
            const V2 Rim=Rounded(Col,8)*Tier[Row][0];
            return V(Rim.X*56.,-118.+Rim.Y*80.,Tier[Row][1]);
        },
        [&](int Row,int){return Lit(D.Cloth,Row==0?.8:Row==3?1.08:1.);});
    S.Mound(V(0,-116,186),V(38,57,6.5),V2(.82,.84),Snow,6);
    for(int J:{-1,1})for(int Side:{-1,1})
        S.Weave(3,1,[&](int Row,int Col)
            {
                static constexpr double Web[][2]={{58.4,121.},{59.6,144.},{46.8,179.6},{33.,183.2}};
                return V(Side*Web[Row][0],-118.+J*31.+(Col?2.8:-2.8),Web[Row][1]);
            },
            [&](int Row,int){return Lit(D.Pale,.84+.1*Row);},V(Side,0,0));
    S.Mound(V(6,9,127.5),V(38,42,14),V2(.9,.9),D.Accent);
    for(int J:{0,1})
        S.Ski(V((52.5-2.5*J)*Near,-206+J*9,143+J*15),208.,J?D.Brass:D.Pale,D.Cloth,Roll(-Quarter)*Yawed(Near*Quarter),true);
    S.Stick(V(0,-188,116),V(0,-188,344),3.6,3.,D.Dark,6,1);
    S.Flag(V(0,-150,318),{V(-37,20,-18),V(-29,20,-18),V(-29,20,-18),V(-6,20.5,-19.5),V(18,21,-21.5),V(42,21,-23)},
           22.,7.,D.Cloth,D.Pale,FQuat::Identity,2);
}

// A hoisted beacon. Three spars meet over a hand winch, whose scarlet rope
// runs up across the sheave and down to a lantern as big as a drum.
static void Hoist(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const V Apex(0,0,432);
    // Two feet open towards the lane, the third braces the pull of the rope.
    auto Shoe=[](int J)
    {
        const double A=UE_DOUBLE_PI+(J-1)*Round/3.;
        return V(186.*cos(A),186.*sin(A),0);
    };
    const int Frame=S.Open(Part::Timber,180);
    for(int J=0;J<3;++J)
    {
        const V Low=Shoe(J),Along=(Apex-Low).GetSafeNormal();
        const FQuat Lean=FQuat::FindBetweenNormals(V::UpVector,Along);
        S.Block((Low+Apex)*.5,V(9,9,236),Lean);
        S.Stick(Low-Along*7.,Low+Along*513.,9.4,7.,D.Timber,7,1);
        S.Thrown(Low,{{127.,9.,Lit(D.Cloth,.76)},{154.,11.6,D.Cloth},{181.,8.8,Lit(D.Cloth,.76)}},6,Lean,.5);
        // A pad and a shoe, square to the spar. The shoe follows it in, and braces it from outside.
        S.Footing(Low,V2(20,4),V2(14.5,17),5.9,D.Timber,D.Dark,UE_DOUBLE_PI+(J-1)*Round/3.,0.,NoTop,-7.3);
        S.Cord(FMath::Lerp(Low,Apex,.63),FMath::Lerp(Shoe(J+1),Apex,.63),2.2,D.Pale);
    }
    S.Thrown(Apex,{{-16.,18.4,Lit(D.Cloth,.78)},{-2.,20.6,D.Cloth},{14.,15.,D.Cloth}},6,FQuat::Identity,.5);
    // The sheave hangs where the spars have opened wider than its cheeks. The rope runs in
    // its groove.
    const FQuat Axle=Roll(Quarter);
    S.Thrown(V(0,0,352),{{-5.2,17.,D.Brass},{0.,13.,Lit(D.Brass,.56)},{5.2,17.,D.Brass}},8,Axle);
    for(int Side:{-1,1})
    {
        S.Rays(V(0,5.2*Side,352),17.,8,D.Brass,D.Brass,Roll(-Side*Quarter));
        // Two hangers, a hand apart. The sides that look at each other are left out.
        S.Box(V(0,8*Side,386),V(6,2.4,46),D.Dark,NoTop|(Side>0?NoLeft:NoRight));
    }
    S.Block(V(-32,0,51),V(38,58,60));
    S.Box(V(-32,0,25),V(33,46,34),D.Timber,NoFoot);
    for(int Side:{-1,1})
    {
        S.Wedge(V(-32,50*Side,54),V(24,6,63),V2(.42,1.),D.Dark,NoFoot);
        // Rim and face of a cheek are one casting, whose edge rolls over.
        S.Thrown(V(-32,39*Side,88),{{-3.,29.,Lit(D.Brass,.7)},{3.,29.,D.Brass},{4.4,0.,Lit(D.Brass,1.08)}},10,Roll(-Side*Quarter),.5);
    }
    S.Turned(V(-32,0,88),-37,37,25.,25.,D.Cloth,12,Axle);
    S.Stick(V(-32,52*Hand,88),V(-32,71*Hand,88),5.,5.,D.Dark,5);
    S.Stick(V(-34,69*Hand,85),V(-7,69*Hand,122.5),4.4,4.,D.Dark,5,2);
    S.Stick(V(-9,66*Hand,120),V(-9,91*Hand,120),4.2,5.,D.Brass,6,1);
    S.Cord(V(-55,0,96),V(-15,0,352),2.6,D.Cloth);
    S.Cord(V(17,0,352),V(17,0,321),2.6,D.Cloth);
    S.Lamp(V(17,0,326),30.,D,16,8,16,10);

    // The rescue litter leans on a front spar and falls with it.
    const double A=-Hand*Round/6.;
    const V Heel(204*cos(A),204*sin(A),0);
    const FQuat Lie=Yawed(A)*Nod(-.41);
    S.Upon(Frame,Part::Prop);
    const V Mid=Heel+Lie.RotateVector(V(0,0,92));
    S.Block(Mid,V(8,31,99),Lie);
    S.Wedge(Mid,V(7,31,99),V2(.8,.72),D.Cloth,NoFoot,Lie,V2::ZeroVector,.55);
    for(int J=-1;J<=1;++J)S.Box(Mid+Lie.RotateVector(V(0,0,J*46-6)),V(8.4,30-J*4,4.5),D.Pale,NoTop|NoFoot,Lie,.4);
    S.Stick(Mid+Lie.RotateVector(V(7,-32,-88)),Mid+Lie.RotateVector(V(7,32,-88)),5.,5.,D.Brass,5,2);
}

// A retired lift cabin on sleepers, reglazed as a warming hut. The hanger
// still grips a last piece of its line.
static void Gondola(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const Coat Amber(0xffc26b,.25f,.08f,.4f);
    const int Cradle=S.Open(Part::Timber,170);
    S.Block(V(0,0,17),V(92,118,28));
    // Two layers of sleepers, crossed. Every one is hewn narrower towards its top, so each layer
    // keeps a ledge and flanks of its own. The tread covers the whole top of the step.
    for(int Side:{-1,1})
    {
        S.Wedge(V(0,82*Side,5),V(94,14,15),V2(.95,.8),D.Dark,NoFoot);
        S.Wedge(V(54*Side,0,32),V(13,119,13),V2(.8,.97),D.Timber,NoFoot);
    }
    S.Solid(V(115,8*Hand,13),V(23,46,23),D.Timber,NoTop|NoFoot);
    S.Box(V(115,8*Hand,36),V(25,48,2.4),D.Pale,NoFoot);

    S.Upon(Cradle,Part::Timber,190);
    S.Block(V(0,0,141),V(84,130,97));
    // The shell is pressed from sheet, so its light runs round all four corners. Every tier
    // gives a height, half the depth and half the width.
    auto Shell=[&](std::initializer_list<V> Tiers,Coat Lower,Coat Upper,int Split)
    {
        const V* Tier=Tiers.begin();
        S.Weave(int(Tiers.size())-1,8,[&](int Row,int Col)
            {
                const V2 Rim=Rounded(Col,8,.17);
                return V(Rim.X*Tier[Row].Y,Rim.Y*Tier[Row].Z,Tier[Row].X);
            },
            [&](int Row,int){return Row<Split?Lit(Lower,.8+.2*Row):Lit(Upper,.9+.06*Row);});
    };
    Shell({V(43,72,116),V(52,81,125),V(52,81,125),V(124,85,130)},D.Dark,D.Cloth,2);
    Shell({V(122,84,129.4),V(129,88.6,134.6),V(136,82.6,128)},D.Brass,D.Brass,0);
    S.Wedge(V(0,0,168),V(82,127,34),V2(.96,.97),Amber,NoTop|NoFoot,FQuat::Identity,V2::ZeroVector,.3);
    for(int X:{-1,1})
    {
        // A corner post is only laid where it stands out of the glass, and all five sides go
        // there.
        for(int Y:{-1,1})
        {
            const double Out=atan2(double(Y),double(X));
            S.Turned(V(79*X,123*Y,133),0,71,10.,9.4,D.Cloth,5,FQuat::FindBetweenNormals(V::UpVector,V(-2*X,-2*Y,71).GetSafeNormal()),
                     0.,Out-.35*Round,Out+.35*Round);
        }
        for(int Y:{-1,1})S.Box(V(81*X,41*Y,168),V(4,4,35),D.Dark,NoTop|NoFoot|(X>0?NoBack:NoFront));
        S.Box(V(0,125*X,168),V(5,4,35),D.Dark,NoTop|NoFoot|(X>0?NoLeft:NoRight));
    }
    Shell({V(199,86,132),V(207,90,136.4),V(236,60,104),V(239,0,0)},D.Pale,D.Pale,0);
    S.Mound(V(0,0,241),V(61,104,9),V2(.8,.86),Snow,4);
    S.Box(V(82,8*Hand,88),V(6,37,39),D.Accent,NoBack);
    S.Box(V(89,34*Hand,96),V(4,3,12),D.Brass,NoBack);
    S.Block(V(0,12,322),V(9,26,86));
    S.Bend(V(0,0,0),{V2(0,230),V2(1,296),V2(9,328),V2(22,354),V2(24,400)},7.,17.,D.Dark,D.Dark,FQuat::Identity,false);
    for(int J:{0,1})
    {
        const V Hub(0,2+J*44,404);
        S.Thrown(Hub,{{-8.4,0.,Lit(D.Brass,1.06)},{-6.5,19.,Lit(D.Brass,.92)},{6.5,19.,Lit(D.Brass,.92)},{8.4,0.,Lit(D.Brass,1.06)}},8,Nod(Quarter),.5);
    }
    S.Stick(V(0,-94,427),V(0,140,427),4.6,4.6,D.Dark,5,2);
    // Stove cowl and a crew rack on the blind end.
    S.Stovepipe(V(-45,-76,0),220.,264.,294.,D);
    const FQuat Away=Yawed(Hand>0?UE_DOUBLE_PI:0.);
    S.Box(V(0,136*Hand,74),V(44,14,17),D.Timber,NoFoot|(Hand>0.?NoLeft:NoRight));
    for(int J=-1;J<=1;++J)
        S.Ski(V(J*27,138*Hand,60),204+J*9,J?D.Accent:D.Pale,D.Brass,Away);
}

// Three lengths of cut snow keep the wind off a kettle. The lowest, 78 cm,
// is fired over from a crouch and the next, 117 cm, standing up. The last
// hides a player whole. Their order around the ring changes.
static void SnowRing(const FDyes& D,FStand& S,int Trait)
{
    constexpr double Course=39.;
    constexpr int Rows[3][3]={{2,5,3},{5,3,2},{3,2,5}};
    const Coat Packed(0xe2ecfb,.92f),Shade(0xb4cbec,.86f);
    for(int K=0;K<3;++K)
    {
        const double A=(K-1)*.95;
        const int Tall=Rows[Trait%3][K];
        const FQuat Face=Yawed(-A);
        const V Base(40.-172.*cos(A),172.*sin(A),0);
        S.Open(Part::Masonry,170);
        const double High=Tall*Course;
        S.Block(Base+V(0,0,High*.5-5.),V(21,82,High*.5+5.),Face);
        for(int J=0;J<Tall;++J)
        {
            // The first course is cut deeper and beds into the drift. Two blocks meet
            // without a gap, so only their outer faces show, worn round by the wind.
            const double Joint=(J%2?26.:-26.)+(K-1)*7.;
            const double Sit=J?Course*(J+.5):15.;
            for(int Side:{-1,1})
            {
                const double Half=(82.-Side*Joint)*.5;
                const V P=Base+Face.RotateVector(V(0,Joint+Side*Half,Sit));
                S.Wedge(P,V(22.-J,Half,J?Course*.5:24.),V2(.9,1.),(J+K+(Side>0))%3?Packed:Shade,
                        NoFoot|(Side>0?NoLeft:NoRight)|(J+1<Tall?NoTop:0),Face,V2::ZeroVector,.5);
            }
        }
        if(Tall==5)
        {
            // House colours, thrown over the tallest length in one piece of cloth.
            S.Weave(5,3,[&](int Row,int Col)
                {
                    static constexpr double Hang[][2]={{24.2,-94.},{22.4,-42.},{17.6,1.6},{-17.6,1.6},{-22.4,-42.},{-24.2,-94.}};
                    const double Hem=Row%5==0?(Col%3?3.:-3.):0.,Wave=Row>1 && Row<4?0.:Col%2?1.3:-.5;
                    return Base+Face.RotateVector(V(Hang[Row][0]+(Row<3?Wave:-Wave),Col*20.6-31.,High+Hang[Row][1]+Hem));
                },
                [&](int Row,int Col){return Lit(D.Cloth,(Row%5==0?.8:Row%5==1 || Row==4?.96:1.08)+(Col%2?.05:0.));},V::UpVector);
            for(int Side:{-1,1})
                S.Box(Base+Face.RotateVector(V(24.2*Side,0,High-46.)),V(1.6,17,17),D.Brass,
                      (Side>0?NoBack:NoFront)|NoEnds|NoTop|NoFoot,Face*Roll(UE_DOUBLE_PI*.25),.4);
        }
    }

    S.Open(Part::Prop);
    const V Hearth(34,0,0);
    S.Block(Hearth+V(0,0,46),V(31,31,55));
    // The fire is laid on two flat stones, one turned against the other. The bowl is one casting and
    // gives most of its corners to the rolled rim, which is what shows from above. The embers
    // begin right at the iron, dull at first, and are heaped towards the middle.
    const Coat Coal(0xff7a2c,.7f,0.f,2.1f),Fire(0xffc04a,.6f,0.f,2.6f);
    S.Footing(Hearth,V2(30,6),V2(21,12),19.5,Stone,Slate,.2,.4,0);
    S.Spun(Hearth,{{10.5,18.5,.72,-.7,Lit(D.Dark,.7),8},{21.5,34.6,.86,-.5,D.Dark,8,.5},{30.,38.6,.8,.6,Lit(D.Dark,1.5),16},
                   {26.5,33.8,-.55,.83,Lit(D.Dark,.8),16,.5},{26.5,33.8,0.,1.,Lit(Coal,.55),16,.5},{31.,0.,0.,1.,Lit(Coal,1.15)}});
    // Three tongues of fire. Each of them sways out, in and out again on its way up.
    for(int J=0;J<3;++J)
    {
        const double A=J*2.1,Tall=34.-J*6.;
        const V Way(cos(A),sin(A),0),Seat=Hearth+Way*13.+V(0,0,26);
        const FGirth Tongue[]={{Seat,6.2,6.2,Lit(Coal,1.1)},{Seat+Way*2.2+V(0,0,Tall*.27),8.4,8.4,Fire},
                               {Seat-Way*1.6+V(0,0,Tall*.62),4.4,4.4,Lit(Fire,1.06)},{Seat+Way*3.+V(0,0,Tall),0.,0.,Lit(Coal,1.3)}};
        S.Grown(Tongue,V(-Way.Y,Way.X,0),4);
    }
    for(int Side:{-1,1})
        S.Stick(Hearth+V(0,47*Side,Sunk),Hearth+V(0,40*Side,112),4.,3.,D.Timber,5,1);
    S.Stick(Hearth+V(0,-50,108),Hearth+V(0,50,108),3.2,3.2,D.Dark,5,2);
    // The kettle is beaten round, with a seam at its shoulder, a lid and a spout. Its belly has
    // two rings out of step, which are rounder than one with more sides.
    S.Thrown(Hearth+V(0,0,78),{{-15.,0.,Lit(D.Brass,.6)},{-12.6,13.,Lit(D.Brass,.78)},{-5.,18.3,Lit(D.Brass,.95)},{3.,17.7,D.Brass},{10.,12.2,D.Brass},{12.4,5.,Lit(D.Brass,.8)},{16.,0.,Lit(D.Brass,1.1)}},8,FQuat::Identity,.5);
    const FGirth Spout[]={{Hearth+V(15,0,74),4.2,4.2,Lit(D.Brass,.8)},{Hearth+V(24,0,80),2.8,2.8,D.Brass},{Hearth+V(28.5,0,90),2.,2.2,Lit(D.Brass,1.1)}};
    S.Grown(Spout,V::RightVector,4);
    // It hangs from the spit by its bail, which is let into the shoulder before and behind.
    TArray<FGirth,TInlineAllocator<6>> Bail;
    for(int J=0;J<6;++J)
    {
        const double A=J*UE_DOUBLE_PI/5.;
        Bail.Add({Hearth+V(12.4*cos(A),0,85.5+26.7*sin(A)),1.15,1.15,Lit(D.Dark,1.2)});
    }
    S.Grown(Bail,V::RightVector,3);

    // Wind cups and a filled sock over the lee end of the wall.
    const double Hand=Trait&4?1.:-1.;
    S.Open(Part::Timber,120);
    const V Mast(38,190*Hand,0);
    S.Block(Mast+V(0,0,186),V(8,8,196));
    S.Stick(Mast+V(0,0,Sunk),Mast+V(0,0,418),6.4,4.8,D.Timber,6,1);
    S.Footing(Mast,V2(23,8),V2(15.5,19),12.,Stone,Slate,.4,.5,0);
    // The sock is one tube of four sewn bands. It draws in and droops towards its tail.
    const FQuat Wind=Yawed(Hand*.5)*Nod(-Quarter-.16);
    const V Sock=Mast+V(0,0,374);
    TArray<FGirth,TInlineAllocator<8>> Bands;
    for(int J=0;J<8;++J)
    {
        const int Seam=(J+1)/2;
        const double Girth=25.-3.9*Seam;
        Bands.Add({Sock+Wind.GetAxisZ()*(8.+Seam*31.)-V(0,0,1.3*Seam*Seam),Girth,Girth,Lit((J/2)%2?D.Pale:D.Cloth,J%2?1.04:.9)});
    }
    S.Grown(Bands,Wind.GetAxisY(),7);
    for(int J=0;J<3;++J)
    {
        const FQuat Q=Yawed(J*Round/3.);
        S.Cord(Mast+V(0,0,414),Mast+V(0,0,414)+Q.RotateVector(V(29,0,0)),1.8,D.Dark);
        S.Thrown(Mast+V(0,0,414)+Q.RotateVector(V(31,0,0)),{{-6.,0.,Lit(D.Brass,.7)},{-1.,7.6,D.Brass},{9.,9.6,Lit(D.Brass,1.1)}},6,Q*Roll(Quarter),.5);
    }
}

// ---- Beacon Hill companions: one panel, two blocks at most --------------

static void SkiFence(const FDyes& D,FStand& S,int Trait)
{
    S.Open(Part::Timber,130);
    S.Block(V(0,0,88),V(13,122,97));
    for(int J=-1;J<=1;++J)S.Box(V(-7,J*112,62),V(6,7,72),D.Dark,NoFoot);
    for(double Z:{54.,124.})S.Box(V(-1,0,Z),V(5,126,6),D.Timber);
    S.Mound(V(2,0,0),V(27,130,12),V2(.6,.94),Snow);
    for(int J=0;J<6;++J)
    {
        // Pairs share a colour. The odd pair out belongs to somebody tall.
        const int Pair=(J/2+Trait)%3;
        const double Y=-94+J/2*76+J%2*20;
        S.Ski(V(7,Y,-5),187+Pair*19,Pair==0?D.Cloth:Pair==1?D.Accent:D.Pale,D.Brass,Yawed(Quarter));
    }
    for(int J=0;J<2;++J)
    {
        const V Tip(12,-46+J*76,0);
        S.Stick(Tip,Tip+V(-6,2,142),1.7,2.1,D.Dark,4,1);
        S.Turned(Tip,8,13,9.4,2.6,D.Brass,6);
    }
}

// A spool of climbing rope, chocked, with its free end made fast to a ring.
static void RopeSpool(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Timber,140);
    S.Block(V(0,0,71),V(64,55,73));
    for(int Side:{-1,1})
    {
        // A flange is sawn from boards, with a face on either side. The rim between them leaves
        // out its foot, which is under the turf.
        constexpr int Sides=20;
        const FQuat Out=Roll(-Side*Quarter);
        const double Nadir=Side*Quarter,Step=Round/Sides;
        S.Disc(V(0,42.5*Side,73),76.,Lit(D.Timber,.5),Lit(D.Timber,.94),Sides,Roll(Side*Quarter));
        S.Turned(V(0,47*Side,73),-4.5,4.5,76.,74.8,Lit(D.Timber,.84),Sides-2,Out,0.,Nadir+Step,Nadir+Round-Step);
        S.Disc(V(0,51.5*Side,73),74.8,Lit(D.Timber,1.06),Lit(D.Timber,.92),Sides,Out);
        for(int J=0;J<3;++J)
            S.Box(V(0,51.3*Side,73),V(9,1.4,66),J?D.Pale:D.Accent,NoFront|NoBack|NoTop|NoFoot|(Side>0?NoLeft:NoRight),Nod(J*Round/6.),.3);
        S.Disc(V(0,51.5*Side,73),25.,Lit(D.Brass,1.1),Lit(D.Brass,.74),12,Out,9.5,1.);
        // The chock is wide enough on top to touch both flanges.
        S.Wedge(V(62*Side,0,6),V(17,60,16),V2(.62,1.),D.Dark,NoFoot,FQuat::Identity,V2(3.5*Side,0));
    }
    // The rope is wound fuller in the middle.
    S.Thrown(V(0,0,73),{{-43.,54.,Lit(D.Cloth,.62)},{0.,59.,D.Cloth},{43.,54.,Lit(D.Cloth,.62)}},12,Roll(Quarter));
    const V Post(8,104*Hand,0);
    S.Solid(Post+V(0,0,31),V(12,12,40),D.Dark,NoTop|NoFoot);
    S.Wedge(Post+V(0,0,76),V(15,15,6),V2(.6,.6),D.Brass,NoFoot,FQuat::Identity,V2::ZeroVector,.4);
    // A mooring ring leans out of the post. The part inside the wood is left out, and so is the
    // back of the bar.
    const FQuat Hang=Nod(Quarter-.32);
    S.Weave(9,2,[&](int Row,int Col)
        {
            const double A=(Row/9.-.5)*Round*5./6.,Reach=13.+2.3*(Col-1);
            return Post+V(13,0,49)+Hang.RotateVector(V(Reach*cos(A),Reach*sin(A),Col==1?2.6:-1.2));
        },
        [&](int,int Col){return Lit(D.Brass,Col==1?1.08:.74);},V::ForwardVector);
    // The free end is the last turn. It rises out of the winding, goes through the flange, hangs
    // across to the ring and ends in a knot. As long as it lies on the winding it bends where
    // that has its corners, or it would sink in between them.
    const FGirth Free[]={{V(44,12*Hand,98.5),3.2,3.2,Lit(D.Cloth,.8)},{V(58.7,16*Hand,73),3.2,3.2,Lit(D.Cloth,1.12)},
                         {V(49.7,33*Hand,46.6),3.2,3.2,D.Cloth},{V(38.5,47*Hand,34.5),3.2,3.2,Lit(D.Cloth,.84)},
                         {V(34.5,66*Hand,27.5),3.2,3.2,Lit(D.Cloth,1.06)},{V(29.5,86*Hand,27.5),3.2,3.2,Lit(D.Cloth,.96)},
                         {V(25.5,103.5*Hand,36.6),4.6,4.6,Lit(D.Cloth,1.12)},{V(24,109.6*Hand,39.8),0.,0.,Lit(D.Cloth,.8)}};
    S.Grown(Free,V::ZeroVector,3);
}

// A leaning practice face with resin holds and a mat. The holds rise along
// a line that a climber could really follow.
static void ClimbBoard(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const FQuat Lean=Nod(-.22);
    const V Mid(-16,0,126);
    S.Open(Part::Timber,150);
    S.Solid(Mid,V(7,112,141),D.Pale,NoFoot,Lean);
    for(int Side:{-1,1})
    {
        S.Box(Mid+Lean.RotateVector(V(0,116*Side,0)),V(10,6,143),D.Timber,NoFoot,Lean);
        S.Stick(V(-104,92*Side,Sunk),V(-46,92*Side,238),5.8,6.4,D.Dark,6,1);
    }
    S.Box(Mid+Lean.RotateVector(V(1,0,143)),V(13,124,6),D.Cloth,0,Lean,.4);
    constexpr double Hold[11][2]={{-78,-86},{-31,-73},{34,-88},{-55,-31},{9,-22},{66,-40},{-19,19},{41,27},{-62,50},{8,72},{58,93}};
    for(int J=0;J<11;++J)
    {
        // Cast resin, no two alike. Two of them have a corner more.
        const V P=Mid+Lean.RotateVector(V(11,Hand*Hold[J][0],Hold[J][1]));
        S.Mound(P,V(12-J%3,14-J%4,6),V2(.68,.72),J%3==0?D.Cloth:J%3==1?D.Accent:D.Brass,J==2 || J==6?6:5,
                Lean*Nod(Quarter)*Yawed(J*.8),V2(1.6,.8*(J%3-1)));
    }
    S.Block(V(63,0,5),V(46,102,13));
    S.Wedge(V(63,0,5),V(46,102,13),V2(.97,.985),D.Accent,NoFoot,FQuat::Identity,V2::ZeroVector,.5);
    S.Box(V(63,0,12),V(47,13,7),D.Pale,NoEnds|NoFoot,FQuat::Identity,.4);
    const V Bolt=Mid+Lean.RotateVector(V(9,Hand*22,128));
    S.Coil(Bolt,8.,2.,D.Brass,7,Lean*Nod(Quarter),0.);
    S.Cord(Bolt,V(24,Hand*30,16),2.5,D.Cloth);
}

static void Woodpile(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Timber,150);
    S.Block(V(0,0,46),V(50,116,55));
    int Log=0;
    for(int Row=0;Row<3;++Row)
        for(int J=0;J<4-Row;++J,++Log)
        {
            // Bark is an open tube, closed by the pale sawn faces. No log lies like the next.
            const V P((J-(3-Row)*.5)*35.5,(Log*37)%13-6.,17+Row*31);
            const double Half=107.+(Log*29)%9;
            S.Log(P,Half,18.6,Log%3?Coat(0x8a4e43,.9f):D.Timber,Coat(0xf0bd86,.85f),Roll(Quarter)*Yawed(((Log*5)%7-3)*.06));
        }
    for(int X:{-1,1})for(int Y:{-1,1})S.Box(V(75*X,82*Y,30),V(5,6,40),D.Dark,NoFoot);
    S.Mound(V(0,-Hand*18,101),V(34,84,8),V2(.7,.88),Snow);
    const V Haft(6,Hand*82,97);
    S.Stick(Haft,Haft+V(6,Hand*22,58),2.5,3.1,D.Pale,5,1);
    S.Wedge(Haft+V(0,0,3),V(4,19,10),V2(1.,.6),D.Cloth,0,Roll(-Hand*.36),V2::ZeroVector,.3);
}

// Stores stacked by the path, with a toboggan stood up against the lid.
static void Stores(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Prop,130);
    S.Block(V(0,-44*Hand,35),V(47,55,45));
    S.Block(V(-3,51*Hand,60),V(42,40,69));
    S.Crate(V(0,-44*Hand,33),V(44,52,42),D.Accent,D,.04);
    S.Crate(V(-3,51*Hand,42),V(40,38,51),D.Pale,D,-.03);
    S.Bale(V(-3,51*Hand,113),21.,84.,D.Cloth,9,Nod(Quarter));
    for(int Side:{-1,1})S.Turned(V(-3+25*Side,51*Hand,113),-3,3,22.4,22.4,D.Dark,9,Nod(Quarter));
    S.Coil(V(-4,-56*Hand,80),25.,6.,D.Cloth,15);
    S.Coil(V(-1,-54*Hand,89),21.,5.4,D.Brass,12);
    // Yawed so the curled nose looks over the lane, resting on the lid.
    S.Bend(V(66,-26*Hand,0),{V2(0,-6),V2(25.5,116),V2(28,137),V2(24,151),V2(13,158),V2(-1,151)},20.,4.,D.Cloth,D.Pale,Yawed(Quarter));
}

// ---- Beacon Hill markers, near the road ---------------------------------

static void Cairn(const FDyes& D,FStand& S,int Trait)
{
    S.Open(Part::Masonry,190);
    S.Block(V(0,0,46),V(35,35,56));
    // Three boulders. Levels are the bed, the belly and the shoulder of each. The next one
    // beds in below that shoulder, wide enough to hide that nothing closes it.
    auto Boulder=[&](V Levels,V2 Half,double Share,V2 Shift,Coat Dye,double Angle)
    {
        const FQuat Q=Yawed(Angle);
        auto On=[&](int Row,int Col)
        {
            const V2 Rim=Rounded(Col%5,5)*(Row==0?.9:Row==1?1.:Share);
            return V(Shift.X,Shift.Y,Row==0?Levels.X:Row==1?Levels.Y:Levels.Z)+Q.RotateVector(V(Rim.X*Half.X,Rim.Y*Half.Y,0));
        };
        for(int Row=0;Row<2;++Row)for(int Col=0;Col<5;++Col)
        {
            // Every face was split at its own angle and has weathered in its own way.
            const double Light=.8+.13*Row+.03*(Col*2%5);
            // Columns run clockwise, so the next one is the near corner of a face that looks out.
            S.Pane(On(Row,Col+1),On(Row,Col),On(Row+1,Col),On(Row+1,Col+1),Lit(Dye,Light),Lit(Dye,Light+.1));
        }
    };
    Boulder(V(-9,10,34),V2(49,46),.62,V2(0,0),Slate,.2);
    Boulder(V(25,44,67),V2(38,40),.56,V2(3,-2),Stone,-.35);
    Boulder(V(58,78,97),V2(31,28),.6,V2(-1,2),Slate,.6);
    S.Mound(V(-1,2,100),V(21,20,5.5),V2(.8,.8),Snow,4,Yawed(.6));
    S.Stick(V(0,0,90),V(0,0,354),4.9,4.2,D.Timber);
    S.Thrown(V(0,0,352),{{0.,9.,D.Brass},{17.,0.,Lit(D.Brass,1.1)}},4);
    // Pennants snap out from the staff, sewn to a band of another colour.
    if(Trait&1)
        S.Flag(V(0,0,303),{V(-3,32,-31),V(6,31,-30),V(6,31,-30),V(42,20,-26.5),V(80,10,-18),V(118,-3,-3)},0.,9.,D.Cloth,D.Pale,Yawed(.35),2);
    else for(int J=0;J<3;++J)
        S.Flag(V(0,0,331-J*37),{V(-3,15,-15),V(34-J*4,7.4,-7.4),V(70-J*9,0,0)},0.,6.,J%2?D.Pale:D.Cloth,D.Accent,Yawed(.35+J*.11));
    // The lamp hangs from a forged peg that runs out into a point.
    S.Thrown(V(0,-2,214.6),{{0.,3.8,D.Dark},{33.,0.,Lit(D.Dark,1.3)}},4,Roll(Quarter+.07));
    S.Lamp(V(0,-27,212),15.,D);
}

// Two outsized parade skis, lashed at the cross and planted in a drift.
static void CrossedSkis(const FDyes& D,FStand& S,int)
{
    S.Open(Part::Timber,130);
    S.Block(V(0,0,152),V(11,33,162));
    S.Mound(V(0,0,4),V(40,74,15),V2(.62,.74),Snow,6);
    for(int Side:{-1,1})
        S.Ski(V(5*Side,56*Side,-12),338.,Side>0?D.Cloth:D.Accent,D.Pale,Roll(Side*.29)*Yawed(Quarter));
    S.Bale(V(0,0,176),16.,22.,D.Pale,5,Nod(Quarter));
    S.Thrown(V(9,0,176),{{0.,3.4,D.Brass},{19.,0.,Lit(D.Brass,1.1)}},6,Nod(Quarter+.08));
    S.Lamp(V(23,0,174),16.,D);
}

// The start gate spans the run. Posts and beam break as one object, so no
// half of it can be left hanging over the lane.
static void StartGate(const FDyes& D,FStand& S,int)
{
    S.Open(Part::Timber,190);
    for(int Side:{-1,1})
    {
        const V Base(0,167*Side,0);
        S.Block(Base+V(0,0,180),V(13,15,190));
        S.Ski(Base+V(0,0,Sunk),438.,D.Cloth,D.Pale,Yawed(Quarter));
        // The post is let into the beam, and the back of the ski closes its front.
        S.Box(Base+V(-6.95,0,172.5),V(6.55,8,181.5),D.Timber,NoFront|NoTop|NoFoot);
        S.Mound(Base+V(0,0,5),V(31,24,16),V2(.66,.7),Snow,6);
        S.Box(Base+V(0,0,92),V(16,16,9),D.Brass,NoFoot,FQuat::Identity,.4);
        S.Lamp(V(-8,122*Side,328),19.,D);
    }
    S.Block(V(-8,0,341),V(9,186,16));
    S.Box(V(-8,0,341),V(8,190,14),D.Dark);
    // The pale stripe ends inside either ski.
    S.Box(V(-.2,0,341),V(2,167,7),D.Pale,NoBack|NoEnds);
    // The crest is a cut jewel in a brass setting.
    S.Cut(V(3,0,344),{V2(-40,0),V2(0,-32),V2(40,0),V2(0,32)},3.,D.Brass,D.Dark,FQuat::Identity,.35,false);
    const V Crest(13,0,344),Points[]={V(6.2,-29,344),V(6.2,0,321),V(6.2,29,344),V(6.2,0,367)};
    for(int J=0;J<4;++J)S.Facet(Crest,Points[J],Points[(J+1)%4],Lit(D.Cloth,J%2?1.12:.9));
}

// ---- Night Market: the travelling puppet theatre ------------------------

static const Coat Dusk(0x23264f,.88f),Paper(0xffd08a,.52f,0.f,.42f);

// Sawn and painted players. All of them are drawn in the local Y/Z plane. One that hangs right
// before a wall needs no back.
static void Fish(const FStand& S,V P,double Size,Coat Skin,Coat Edge,double Half=1.6,FQuat R=FQuat::Identity,bool Back=true)
{
    constexpr double Line[10][2]={{1,0},{.55,.42},{0,.52},{-.5,.28},{-1.05,.5},{-.85,.02},{-1.05,-.45},{-.5,-.26},{0,-.48},{.55,-.36}};
    Path Shape;
    for(const auto& At:Line)Shape.Add(V2(At[0],At[1])*Size);
    S.Cut(P,Shape,Half,Skin,Edge,R,.65,Back);
}
static void Moon(const FStand& S,V P,double Radius,Coat Face,Coat Edge,double Half=1.6,int Sides=10,bool Back=true)
{
    Path Shape;
    for(int J=0;J<Sides;++J)Shape.Add(V2(cos(Round*J/Sides),sin(Round*J/Sides))*Radius);
    S.Cut(P,Shape,Half,Face,Edge,FQuat::Identity,.85,Back);
}
static void Boat(const FStand& S,V P,double Size,Coat Hull,Coat Sail,double Half=1.6,FQuat R=FQuat::Identity,bool Back=true)
{
    S.Cut(P,{V2(-1.,.13)*Size,V2(-.8,-.2)*Size,V2(-.42,-.38)*Size,V2(.42,-.38)*Size,V2(.8,-.2)*Size,V2(1.,.13)*Size},Half,Hull,Sail,R,.6,Back);
    S.Cut(P+R.RotateVector(V(0,.12,.52)*Size),{V2(-.24,-.38)*Size,V2(.48,-.38)*Size,V2(-.16,.62)*Size},Half*.8,Sail,Hull,R,.75,Back);
}
// A pair of stage curtains, gathered and tied back. P is the middle of the top edge. 60.
static void Drapes(const FStand& S,V P,double Wide,double Drop,Coat Silk,Coat Edge)
{
    for(int Side:{-1,1})
    {
        S.Folds(3,4,[&](int Row,double U)
            {
                // From the hem up: the inner edge, the outer edge, the height and how full.
                static constexpr double Tier[][4]={{.83,1.,-1.,2.2},{.84,.985,-.65,.4},{.62,1.,-.36,3.2},{.32,1.,0.,0.}};
                return P+V(Tier[Row][3],Side*Wide*FMath::Lerp(Tier[Row][0],Tier[Row][1],U),Tier[Row][2]*Drop);
            },Silk,Lit(Silk,.8),V::ForwardVector,.75,.8,1.1);
        S.Box(P+V(1.5,Side*Wide*.915,-.65*Drop),V(3.4,Wide*.095,3),Edge,NoEnds|NoBack,FQuat::Identity,.6);
    }
}

// The little opera: a skirted booth, two boards and a tented crown.
static void Booth(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const int House=S.Open(Part::Timber,170);
    S.Block(V(-4,0,60),V(82,113,71));
    S.Box(V(-4,0,0),V(83,116,9),D.Dark,NoFoot);
    S.Pleats(V(77,-112,8),V(77,112,8),V(77,-112,122),V(77,112,122),8,D.Cloth,D.Pale);
    S.Pleats(V(-85,112,8),V(-85,-112,8),V(-85,112,122),V(-85,-112,122),4,D.Cloth,D.Pale);
    for(int Side:{-1,1})
        S.Pleats(V(-4+81*Side,112*Side,8),V(-4-81*Side,112*Side,8),
                 V(-4+81*Side,112*Side,122),V(-4-81*Side,112*Side,122),5,D.Cloth,D.Pale);
    S.Box(V(2,0,127),V(92,122,6),D.Timber);
    S.Box(V(95,0,127),V(2.4,123,4.4),D.Brass,NoBack,FQuat::Identity,.7);
    // The backdrop is drawn a little wider than it stands, to cover the ends of both boards.
    S.Box(V(-72,0,214),V(8,114.6,83),Dusk,NoFoot);
    S.Block(V(-72,0,214),V(8,112,83));
    for(int Side:{-1,1})
    {
        S.Solid(V(6,109*Side,214),V(73,5,83),D.Accent,NoBack|NoFoot);
        // A turned pillar on a brass shoe frames the stage on either hand.
        S.Stick(V(72,107*Side,134),V(72,107*Side,297),11.,9.4,D.Dark,6,1);
        S.Wedge(V(72,107*Side,142),V(13,14,9),V2(.82,.82),D.Brass,NoFoot,FQuat::Identity,V2::ZeroVector,.6);
        S.Tassel(V(86,99*Side,281),31.);
    }
    // The pelmet runs into the pillars.
    S.Box(V(73,0,284),V(7,106,13),D.Cloth,NoEnds,FQuat::Identity,.4);
    for(int J=0;J<6;++J)
    {
        const double Y=-96+J*32;
        S.Facet(V(77,Y,273),V(77,Y+16,242),V(77,Y+32,273),J%2?D.Pale:D.Accent,.6);
    }
    Drapes(S,V(64,0,272),99.,138.,Coat(0xa8283a,.86f),D.Brass);
    // A beaten moon on the backdrop.
    S.Rays(V(-62.8,52*Hand,246),23.,12,D.Brass,D.Brass,Nod(Quarter),.9);
    // The cast hangs from a rail between the boards, not from the crown.
    S.Box(V(6,0,291),V(4,105,4),D.Timber,NoEnds);
    Fish(S,V(6,-33*Hand,196),32.,D.Accent,D.Brass,2.4,Roll(Hand*.16));
    S.Thread(V(6,-33*Hand,208),V(6,-33*Hand,288),1.,D.Pale);
    Boat(S,V(6,42*Hand,164),27.,D.Timber,D.Pale,2.2,Roll(-Hand*.1));
    for(int Side:{-1,1})S.Thread(V(6,42*Hand+19*Side,164),V(6,42*Hand+9*Side,288),1.,D.Pale);

    S.Upon(House,Part::Roof,140);
    S.Block(V(-2,0,337),V(66,88,40));
    S.Box(V(-2,0,303),V(101,127,7),D.Dark);
    const double Top=Trait&2?422.:392.;
    // The crown sweeps up from a wide eave, and every gore hangs a little between its ribs.
    for(int Side:{-1,1})for(int Flank:{0,1})
        S.Folds(2,Flank?4:6,[&](int Row,double U)
            {
                static constexpr double Tier[][3]={{90.,124.,0.},{42.,57.,.44},{11.,13.,1.}};
                const double X=Tier[Row][0],Y=Tier[Row][1],W=2.*U-1.;
                return V(-2.+Side*(Flank?-W*X:X),Side*(Flank?Y:W*Y),FMath::Lerp(310.,Top,Tier[Row][2]));
            },Flank?D.Pale:D.Cloth,Flank?D.Cloth:D.Pale,Flank?V(0,Side,.5):V(Side,0,.5),-.5,.86,1.06);
    for(int Side:{-1,1})
    {
        S.Lamp(V(95,118*Side,297),14.,D,8);
        S.Tassel(V(-88,120*Side,297),26.);
    }
    S.Thrown(V(-2,0,Top),{{-4.,19.,Lit(D.Brass,.7)},{9.,9.,D.Brass},{45.,0.,Lit(D.Brass,1.1)}},6,FQuat::Identity,.5);
}

// A bow-top show wagon. Its hatch has become the stage door, and the pleated
// platform in front is a separate piece that can be broken away.
static void ShowWagon(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const int Body=S.Open(Part::Timber,210);
    S.Block(V(0,0,102),V(87,186,112));
    S.Box(V(0,0,62),V(80,190,8),D.Dark,NoFoot);
    S.Box(V(0,0,33),V(62,116,25),D.Dark,NoTop|NoFoot);
    S.Wedge(V(0,0,138),V(80,182,68),V2(1.09,1.),D.Cloth,NoFoot,FQuat::Identity,V2::ZeroVector,.32);
    for(int X:{-1,1})for(int Y:{-1,1})
        S.Wheel(V(93*X,129*Y,53),54.,12.,D.Pale,D.Accent,D,X);
    for(int Side:{-1,1})
    {
        S.Box(V(85,177*Side,138),V(5,8,68),D.Brass,NoBack|NoFoot,FQuat::Identity,.4);
        S.Box(V(-85,177*Side,138),V(5,8,68),D.Brass,NoFront|NoFoot,FQuat::Identity,.4);
        // A brass pillar before the boards. It shows them no side.
        S.Turned(V(90,98*Side,103),0,93,6.8,5.8,D.Brass,5,FQuat::Identity,0.,-.36*Round,.36*Round);
        S.Stick(V(45*Side,190*Hand,62),V(37*Side,207*Hand,196),5.,4.,D.Timber,5,1);
    }
    // The rail and the sill close the stage above and below, and the players hang a finger's
    // breadth before the lit paper. Nothing that this hides is made, which pays for the wheels.
    S.Box(V(84,0,150),V(5,93,45),Dusk,NoBack|NoTop|NoFoot);
    S.Box(V(87.5,0,148),V(3,82,37),Paper,NoBack|NoEnds|NoTop|NoFoot);
    S.Box(V(91,0,198),V(6,104,5),D.Brass,NoBack,FQuat::Identity,.6);
    S.Box(V(93,0,102),V(10,105,5),D.Timber,NoBack|NoFoot);
    Fish(S,V(94,-31*Hand,150),27.,D.Cloth,D.Dark,1.6,Roll(Hand*.2),false);
    Boat(S,V(94,36*Hand,136),25.,D.Dark,D.Accent,1.6,FQuat::Identity,false);
    S.Thread(V(94,-31*Hand,160),V(94,-31*Hand,195),1.1,D.Dark);
    S.Thread(V(94,36*Hand,105),V(94,36*Hand,130),1.5,D.Dark);
    Drapes(S,V(95,0,194),92.,88.,Coat(0xa8283a,.86f),D.Brass);
    S.Box(V(-88,0,150),V(3,46,34),D.Accent,NoFront);
    S.Box(V(-90,0,150),V(3,4,34),D.Pale,NoFront|NoTop|NoFoot);

    S.Upon(Body,Part::Roof,150);
    S.Block(V(0,0,247),V(72,200,34));
    // Canvas is stretched over the bows in seven sewn stripes, each of them two lengths of
    // the curve. At either end it is turned in over the last bow.
    S.Weave(20,3,[&](int Row,int Col)
        {
            const double A=UE_DOUBLE_PI*(Row/3+(Row%3)*.5)/7.;
            const bool Hem=Col%3==0;
            return V((Hem?94.:102.)*cos(A),Col<2?-201.:201.,204.+(Hem?78.:86.)*sin(A));
        },
        [&](int Row,int Col){return Lit((Row/3)%2?D.Pale:D.Accent,Col%3?1.:.72);},V::UpVector);
    for(int Side:{-1,1})
    {
        // Gathered cloth closes each end below it.
        S.Folds(1,7,[&](int Row,double U)
            {
                const double A=UE_DOUBLE_PI*(1.-U);
                return V(92.*cos(A),183.*Side,203.+Row*77.*sin(A));
            },D.Cloth,Lit(D.Cloth,.86),V(0,Side,0));
        S.Box(V(97*Side,0,203),V(5,203,6),D.Brass,Side>0?NoBack:NoFront,FQuat::Identity,.5);
        S.Lamp(V(105,190*Side,203),14.,D,10);
        S.Box(V(100,190*Side,205),V(8,3,3),D.Dark,NoBack);
    }
    for(int J=-1;J<=1;++J)S.Tassel(V(103,J*132,199),23.,8);

    S.Open(Part::Timber,120);
    S.Block(V(139,0,34),V(34,99,43));
    S.Box(V(139,0,72),V(36,101,5),D.Timber,NoFoot);
    S.Pleats(V(173,-98,Sunk),V(173,98,Sunk),V(173,-98,67),V(173,98,67),8,D.Pale,D.Cloth);
    for(int Side:{-1,1})
        S.Pleats(V(139+34*Side,98*Side,Sunk),V(139-34*Side,98*Side,Sunk),V(139+34*Side,98*Side,67),V(139-34*Side,98*Side,67),3,D.Cloth,D.Pale);
    S.Box(V(175.5,0,72),V(1.6,101,4),D.Brass,NoBack,FQuat::Identity,.7);
}

// The lamplit shadow play. The players are cut right through the sheet, so
// the scene also works from the working side behind it.
static void ShadowPlay(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Glass,150);
    S.Block(V(0,0,146),V(9,217,156));
    // The lamp behind the sheet leaves its corners in the dusk. A gathered skirt hangs below.
    for(int Side:{-1,1})
    {
        S.Weave(2,4,[&](int Row,int Col){return V(3.2*Side,103.*(Col-2),70.+108.*Row);},
            [&](int Row,int Col){return Lit(Paper,1.16-.2*FMath::Abs(Row-1)-.13*FMath::Abs(Col-2));},V(Side,0,0));
        S.Pleats(V(7.2*Side,-206*Side,-9),V(7.2*Side,206*Side,-9),V(7.2*Side,-206*Side,70),V(7.2*Side,206*Side,70),8,D.Cloth,Lit(D.Cloth,.86));
    }
    S.Box(V(0,0,71),V(10,208,4),D.Brass,NoEnds,FQuat::Identity,.6);
    S.Box(V(0,0,291),V(8,208,8),D.Accent,NoEnds);
    for(int Side:{-1,1})
    {
        S.Box(V(0,214*Side,146),V(11,11,155),D.Dark,NoFoot,FQuat::Identity,.24);
        // The foot is planed narrower towards its top, and a shoe on it draws in to the post.
        S.Wedge(V(0,214*Side,0),V(62,9,9),V2(.97,.78),D.Timber,NoFoot);
        S.Wedge(V(0,214*Side,17),V(20,12.5,9),V2(.53,.86),D.Timber,NoTop|NoFoot);
        S.Stick(V(-55,214*Side,7),V(-7,214*Side,136),5.,4.4,D.Timber,5);
        S.Tassel(V(13,205*Side,297),36.);
    }
    S.Bend(V::ZeroVector,{V2(-240,297),V2(-168,308.5),V2(-86,316.5),V2(0,320),V2(86,316.5),V2(168,308.5),V2(240,297)},14.,13.,D.Dark,D.Dark);
    S.Box(V(0,0,307),V(7,122,8),D.Dark,NoEnds|NoTop|NoFoot);
    for(int J=-2;J<=2;++J)
        S.Box(V(0,J*78,32),V(8.8,17,17),J%2?D.Pale:D.Accent,NoEnds|NoTop|NoFoot,Roll(UE_DOUBLE_PI*.25),.5);
    Path Hills;
    for(int J=0;J<=8;++J)
        Hills.Add(V2(-205+J*51.25,94.+13.*sin(J*1.9+Trait)+(J%3==1?16.:0.)));
    S.Ridge(V::ZeroVector,Hills,74.,4.8,Dusk,Dusk);
    Moon(S,V(0,126*Hand,238),30.,Coat(0xffefb4,.4f,0.f,1.15f),D.Brass,4.4,12);
    if(Trait&2)
    {
        Fish(S,V(0,-86*Hand,206),62.,Dusk,Dusk,5.,Roll(Hand*.24));
        Fish(S,V(0,52*Hand,152),36.,Dusk,Dusk,5.,Roll(Hand*.12));
    }
    else
    {
        Boat(S,V(0,-54*Hand,146),78.,Dusk,Dusk,5.,Roll(Hand*.07));
        Fish(S,V(0,104*Hand,158),31.,Dusk,Dusk,5.,Roll(-Hand*.3));
    }

    // The lamp stands on its own trunk behind the sheet.
    S.Open(Part::Prop);
    const V Stand(-116,24*Hand,0);
    S.Block(Stand+V(0,0,56),V(31,42,65));
    S.Crate(Stand+V(0,0,27),V(29,39,36),D.Accent,D);
    S.Stick(Stand+V(0,0,58),Stand+V(0,0,90),7.4,5.,D.Dark);
    // A spun reflector, deep behind the flame. It opens into a straight mouth, whose two rings
    // are out of step and together draw a round one.
    S.Thrown(Stand+V(-16,0,100),{{0.,8.,Lit(D.Brass,.66)},{13.,22.6,Lit(D.Brass,.9)},{29.,31.6,D.Brass},{38.,32.2,Lit(D.Brass,1.12)}},8,Nod(Quarter),.5);
    S.Rays(Stand+V(18,0,100),28.,10,Coat(0xffc65e,.4f,0.f,2.4f),Coat(0xffdf9a,.4f,0.f,2.4f),Nod(Quarter));
}

// A hand-turned ring of sawn fish. The deck is low enough to step onto and
// the painted canopy keeps full headroom above it.
static void Carousel(const FDyes& D,FStand& S,int Trait)
{
    const double Start=Trait*.37;
    const int Deck=S.Open(Part::Timber,210);
    // Two crossed squares stand in for the round deck. Their corners meet its
    // rim, and a capsule on the edge rides over the notches between them.
    for(int J:{0,1})S.Block(V(0,0,11),V(120,120,20),Yawed(J*Round/8.));
    S.Block(V(0,0,91),V(100,100,61));
    S.Block(V(0,0,232),V(35,35,80));
    // Sixteen sides put a corner of the deck over every corner of the squares. A brass nosing
    // closes on the painted boards and rolls over their edge. Its foot stands half a side ahead,
    // so from any side the rim has twice as many corners.
    S.Turned(V::ZeroVector,Sunk,31,166.,166.,D.Dark,16,FQuat::Identity,0.);
    S.Spun(V::ZeroVector,{{18.,170.2,1.,-.2,Lit(D.Brass,.82),16,.5},{31.,169.2,.75,.66,Lit(D.Brass,1.08),16}});
    S.Rays(V(0,0,31),169.2,16,D.Pale,D.Accent,FQuat::Identity,0.);
    // The pedestal wears a gathered skirt under a rolled brass collar.
    S.Folds(1,8,[&](int Row,double U)
        {
            const double R=Row?40.:47.;
            return V(R*cos(U*Round),R*sin(U*Round),Row?130.:31.);
        },D.Cloth,Lit(D.Cloth,.84),V::ZeroVector,.7);
    S.Thrown(V::ZeroVector,{{127.5,48.4,Lit(D.Brass,.68)},{135.,49.6,D.Brass},{140.5,31.,Lit(D.Brass,1.05)}},10,FQuat::Identity,.5);
    S.Turned(V::ZeroVector,138,316,33.,29.,D.Pale,10,FQuat::Identity,0.);
    for(int J=0;J<4;++J)
    {
        const double A=Start+J*Quarter;
        const FQuat Q=Yawed(A);
        const double Lift=J%2?121.:94.;
        const V P=Q.RotateVector(V(104,0,Lift));
        S.Stick(V(P.X,P.Y,28),V(P.X,P.Y,309),3.4,3.2,D.Brass,5);
        Fish(S,P,45.,J%2?D.Accent:D.Cloth,D.Pale,8.5,Q*Roll(J%2?.13:-.09));
        S.Wedge(P+V(0,0,22),V(12,13,5),V2(.8,.84),D.Dark,NoFoot,Q,V2::ZeroVector,.6);
    }

    S.Upon(Deck,Part::Roof,150);
    S.Block(V(0,0,352),V(112,112,38));
    for(int J:{0,1})S.Box(V(0,0,310),V(183,5,5),D.Dark,NoFront|NoBack|NoTop,Yawed(Start+J*Quarter));
    // Canvas hangs between twelve ribs, a little hollow, and is laced to a round hoop at the
    // eave. So the rim bends in the middle of every gore as well. The valance is fuller there,
    // and swags down from rib to rib.
    constexpr int Gores=12;
    auto Hang=[&](double Radius,double U,double Z){return V(Radius*cos(U*Round),Radius*sin(U*Round),Z);};
    S.Folds(2,Gores,[&](int Row,double U){return Row==0?Hang(188.,U,314.):Row==1?Hang(88.,U,364.):Hang(17.,U,414.);},
            D.Cloth,D.Pale,V::ZeroVector,-.5,.88,1.06,1);
    S.Folds(1,Gores,[&](int Row,double U)
        {
            const double Swag=FMath::Abs(sin(U*Gores*UE_DOUBLE_PI));
            return Row?Hang(188.,U,314.):Hang(190.+2.*Swag,U,294.-8.*Swag);
        },D.Pale,D.Accent,V::ZeroVector,.55,.84,1.04,2);
    for(int J=0;J<Gores;J+=2)S.Tassel(Hang(188.,J/double(Gores),294.),20.);
    // The finial is a bud that swells before it runs out.
    S.Thrown(V::ZeroVector,{{409.,19.,Lit(D.Brass,.7)},{426.,22.5,D.Brass},{462.,0.,Lit(D.Brass,1.1)}},8,FQuat::Identity,.5);
}

// A processional heron, twice the height of its players. Three working rods
// carry the breast and head up from the cart.
static void Heron(const FDyes& D,FStand& S,int Trait)
{
    // Face either way along the lane by turning the whole float around.
    if(Trait&1)S.Spin=S.Spin*Yawed(UE_DOUBLE_PI);
    const int Cart=S.Open(Part::Timber,170);
    S.Block(V(0,-14,42),V(58,108,51));
    S.Box(V(0,-14,82),V(60,109,7),D.Timber,NoFoot);
    S.Box(V(0,-14,72),V(62,111,3.4),D.Brass,NoFoot,FQuat::Identity,.6);
    for(int Side:{-1,1})
    {
        S.Pleats(V(52*Side,-14-104*Side,16),V(52*Side,-14+104*Side,16),
                 V(56*Side,-14-104*Side,70),V(56*Side,-14+104*Side,70),6,D.Cloth,D.Pale);
        S.Pleats(V(52*Side,-14+104*Side,16),V(-52*Side,-14+104*Side,16),
                 V(56*Side,-14+104*Side,70),V(-56*Side,-14+104*Side,70),3,D.Cloth,D.Pale);
        S.Wheel(V(63*Side,-34,46),47.,11.,D.Pale,D.Accent,D,Side);
        S.Box(V(38*Side,72,25),V(6,6,35),D.Dark,NoTop|NoFoot);
        S.Stick(V(34*Side,-114,77),V(29*Side,-197,97),5.,4.2,D.Dark,5);
    }
    S.Stick(V(-33,-196,97),V(33,-196,97),5.,5.,D.Brass,6,2);

    S.Upon(Cart,Part::Prop,130);
    S.Block(V(0,-18,146),V(38,76,55));
    S.Block(V(0,66,270),V(15,34,88));
    for(int Side:{-1,1})S.Stick(V(25*Side,-22,86),V(17*Side,-26,138),4.8,4.2,D.Brass,5);
    S.Stick(V(0,76,86),V(0,72,224),4.4,3.8,D.Brass,5);
    // Tail, breast, neck, head and bill are one skin of paper over hoops. The neck is still
    // banded, every band brightens on its way up, and it lets each household choose its own
    // bend.
    const double Bow=Trait&2?16.:0.;
    const Coat Belly=Lit(D.Pale,.9),Deep=Lit(D.Cloth,.86);
    const FGirth Bird[]=
    {
        {V(0,-97,138),0.,0.,Belly},{V(0,-84,141.5),13.,11.,Belly},{V(0,-56,148),28.,27.,D.Pale},{V(0,-18,158),37.,41.,D.Pale},
        {V(0,20,168),33.5,37.,D.Pale},{V(0,46,181),20.,22.,D.Pale},{V(0,68,196),12.6,13.6,D.Pale},{V(0,68,196),12.6,13.6,Deep},
        {V(0,78,232),11.2,11.8,D.Cloth},{V(0,78,232),11.2,11.8,Belly},{V(0,60-Bow,270),10.8,11.4,D.Pale},{V(0,60-Bow,270),10.8,11.4,Deep},
        {V(0,46-Bow,306),10.8,11.4,D.Cloth},{V(0,46-Bow,306),10.8,11.4,Belly},{V(0,55,338),11.4,12.,D.Pale},{V(0,55,338),11.4,12.,Deep},
        {V(0,76,356),13.6,14.6,D.Cloth},{V(0,76,356),13.6,14.6,D.Pale},{V(0,96,362),15.6,17.,D.Pale},{V(0,114,360.6),9.6,10.6,Belly},
        {V(0,114,360.6),9.6,10.6,D.Brass},{V(0,186,351),0.,0.,Lit(D.Brass,1.12)}
    };
    S.Grown(Bird,V::ForwardVector,10);
    // The saddle cloth lies 3 cm over the back and hangs down either flank. Every tier gives
    // its place, the middle of the body there, and how wide and how high the cloth runs.
    S.Weave(3,4,[&](int Row,int Col)
        {
            static constexpr double Tier[][4]={{-58.,147.5,30.5,32.},{-34.,154.,36.5,44.},{-8.,160.6,39.,43.2},{14.,166.4,37.,39.4}};
            const double A=(Col-2)*.42;
            return V(Tier[Row][2]*sin(A),Tier[Row][0],Tier[Row][1]+Tier[Row][3]*cos(A));
        },
        [&](int Row,int Col){return Lit(D.Accent,Row%3==0 || Col%4==0?.8:1.06);},V::UpVector);
    // Beaded eyes, round and polished. The base of each sits inside the head.
    Coat Bead=D.Dark;
    Bead.Rough=.28f;
    for(int Side:{-1,1})S.Disc(V(9*Side,101,367),6.4,Lit(Bead,1.6),Bead,6,Nod(Side*Quarter),7.5,1.3);
    // Every plume is one leaf, cupped along its quill, that runs out into a point.
    for(int J=0;J<3;++J)
    {
        const Coat Crest=J==1?D.Cloth:D.Accent,Wing=J==0?D.Cloth:J==1?D.Pale:D.Accent;
        S.Flag(V(0,72,371),{V(8,6,-5),V(-12,9+J*6,J*3.5),V(-34,12+J*12,4+J*9),V(-52+J*8,14+J*17,14+J*17)},0.,-3.,Crest,D.Dark,FQuat::Identity,1,2.);
        const double Droop=.22+J*.23;
        S.Flag(V((J-1)*13,-86,164),{V(5,13,-13),V(-40,18,-15),V(-80,17,-13),V(-118+J*11,0,0)},0.,4.*(J-1),Crest,Lit(Crest,.7),Roll(Droop),1,5.);
        for(int Side:{-1,1})
        {
            const FQuat Q=Yawed(Side*.17)*Roll(.62-J*.3)*Nod(Side*(-.13-J*.06));
            S.Flag(V((38+J*4)*Side,12-J*10,170-J*8),{V(8,13,-12),V(-27,20,-15),V(-64,22,-14),V(-98+J*8,16,-4),V(-124+J*17,6,6)},0.,5.*Side,Wing,Lit(Wing,.66),Q,1,7.*Side);
        }
    }
    for(int Side:{-1,1})S.Tassel(V(17*Side,54,183),27.,8);
}

// The sea machine. Three rows of sawn scenery and a rocking boat turn on a
// crank. From behind they are honest braces and boards.
static void SeaMachine(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    const Coat Foam(0xffefd0,.8f),Deep(0x1d5c78,.8f),Swell(0x2a8c96,.78f);
    auto Surf=[&](double X,double Tall,double Shift,Coat Face)
    {
        Path Crest;
        for(int J=0;J<=16;++J)
        {
            constexpr double Curl[]={0.,18.,31.,9.};
            const int K=Hand>0?J:16-J;
            Crest.Add(V2(-224+J*28,Tall+Curl[(K+int(Shift))%4]));
        }
        S.Ridge(V(X,0,0),Crest,Sunk,5.,Face,Foam);
        for(int J=-1;J<=1;++J)
            S.Wedge(V(X-23,J*150,30),V(19,4,40),V2(.12,1.),D.Timber,NoFoot,FQuat::Identity,V2(16,0));
    };
    S.Open(Part::Timber,140);
    S.Block(V(86,0,46),V(9,225,55));
    Surf(86,72,0,Swell);
    // The crank is on the open end, where nobody has to pass it.
    const V Crank(95,-196*Hand,58);
    S.Wheel(Crank,29.,7.,D.Brass,D.Cloth,D,1);
    S.Stick(Crank+V(1,0,20),Crank+V(27,0,20),3.4,4.4,D.Dark,5,1);

    S.Open(Part::Timber,150);
    S.Block(V(0,0,66),V(9,225,75));
    Surf(0,110,2,Deep);
    S.Stick(V(9,42*Hand,60),V(9,42*Hand,146),4.6,4.,D.Dark,5);
    Boat(S,V(9,42*Hand,172),76.,D.Timber,D.Cloth,4.4,Roll(Hand*.16));
    S.Box(V(9,42*Hand,168),V(5.4,61,3.4),D.Brass,0,Roll(Hand*.16),.5);

    S.Open(Part::Timber,160);
    S.Block(V(-86,0,96),V(9,206,105));
    S.Block(V(-86,-70*Hand,252),V(8,52,58));
    // The cloud bank billows through the heights of its nine posts.
    Path Cloud;
    constexpr double Bank[]={128.,168.,196.,186.,203.,214.,196.,176.,142.};
    for(int J=0;J<=12;++J)
    {
        const double T=J*8./12.;
        const int I=FMath::Min(int(T),7);
        auto Post=[&](int N){const int K=FMath::Clamp(N,0,8);return Bank[Hand>0?K:8-K];};
        const double A=T-I,B=1.-A,Lean0=(Post(I+1)-Post(I-1))*.5,Lean1=(Post(I+2)-Post(I))*.5;
        Cloud.Add(V2(-206.+412.*J/12.,Post(I)*B*B*(1.+2.*A)+Lean0*A*B*B-Lean1*A*A*B+Post(I+1)*A*A*(1.+2.*B)));
    }
    S.Ridge(V(-86,0,0),Cloud,Sunk,5.,Dusk,D.Pale);
    Moon(S,V(-88,-70*Hand,250),66.,D.Brass,D.Pale,4.2,14);
    S.Box(V(-96,-70*Hand,125),V(5,9,134),D.Timber,NoFront|NoFoot);
    for(int J=-1;J<=1;++J)
        S.Wedge(V(-111,J*142,62),V(20,5,71),V2(.12,1.),D.Timber,NoFoot,FQuat::Identity,V2(17,0));
    for(int J=0;J<4;++J)
    {
        const double Y=(38+J*40)*Hand,Z=116+(J*53)%47;
        S.Box(V(-86,Y,Z),V(6.4,6.5,6.5),D.Brass,NoEnds|NoTop|NoFoot,Roll(UE_DOUBLE_PI*.25),.6);
    }
}

// ---- Night Market companions: one panel, two blocks at most -------------

// The one-player band: a parade drum in a cradle with cymbals on its crown.
static void BandDrum(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Prop,120);
    S.Block(V(0,0,80),V(34,66,89));
    const V Hub(0,0,94);
    S.Turned(Hub,-31,31,72.,72.,D.Cloth,14,Nod(Quarter));
    for(int Side:{-1,1})
    {
        // The hoop is rolled over in one skin with a deep bowl. The painted head cuts across
        // that bowl, and its own corners end out of sight below the brass. The corners of the
        // two rings alternate. Over the usual length of the camera boom both of them look
        // equally large, so together they draw the outline. The lane gets the finer end.
        const FQuat Out=Nod(Side*Quarter);
        S.Thrown(Hub,{{23.5,75.,Lit(D.Brass,.8)},{36.,73.,Lit(D.Brass,1.06)},{-18.75,0.,Lit(D.Brass,.4)}},Side>0?24:20,Out,.5);
        S.Rays(Hub+V(31*Side,0,0),69.,14,D.Pale,D.Accent,Out);
        S.Disc(Hub+V(30.5*Side,0,0),25.9,Lit(D.Brass,1.1),Lit(D.Brass,.8),12,Out,4.5,.7);
        S.Wedge(V(0,51*Side,20),V(39,22,29),V2(.86,.4),D.Dark,NoFoot,FQuat::Identity,V2(0,11*Side));
    }
    // Two cymbals meet rim to rim and hide the end of their stick. The lower one shows its
    // underside, which is what a player on the ground can see of it.
    S.Stick(V(0,0,164),V(0,0,204),3.8,3.,D.Dark,5);
    S.Disc(V(0,0,195),29.,Lit(D.Brass,.72),Lit(D.Brass,.88),16,Roll(UE_DOUBLE_PI-Hand*.03),7.,.35);
    S.Disc(V(0,0,201),29.,Lit(D.Brass,1.1),D.Brass,16,Roll(Hand*.12),7.,.35);
    // The beater leans on the painted head with its own felt one.
    const Coat Felt(0xc4232f,.85f);
    S.Cord(V(47,78*Hand,Sunk),V(40.2,27*Hand,69),3.,D.Timber,4);
    S.Thrown(V(39.3,24*Hand,73),{{-9.,0.,Lit(Felt,.7)},{-4.2,8.2,Lit(Felt,.9)},{4.2,8.2,Felt},{9.,0.,Lit(Felt,1.08)}},6,Roll(Hand*.6),.5);
}

// The company wardrobe stands open. Two of the cast are waiting on the lid.
static void CostumeTrunk(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Timber,140);
    S.Block(V(8,0,34),V(47,84,43));
    S.Block(V(-52,0,113),V(9,84,50),Nod(-.16));
    S.Crate(V(8,0,31),V(45,82,40),D.Cloth,D);
    const FQuat Lid=Nod(-.16);
    const V Mid(-52,0,114);
    S.Box(Mid,V(6,82,48),D.Accent,NoFoot,Lid);
    S.Box(Mid+Lid.RotateVector(V(5,0,0)),V(3,73,39),Dusk,NoBack|NoEnds|NoTop|NoFoot,Lid);
    for(int Side:{-1,1})
        S.Box(Mid+Lid.RotateVector(V(0,82*Side,0)),V(8,5,50),D.Brass,NoFoot,Lid,.5);
    Fish(S,Mid+Lid.RotateVector(V(10,-33*Hand,4)),31.,D.Brass,D.Dark,1.8,Lid*Roll(Hand*.3));
    Boat(S,Mid+Lid.RotateVector(V(10,38*Hand,-6)),27.,D.Timber,D.Pale,1.8,Lid);
    // Silks are heaped in the trunk and spill over its front edge, each in one length.
    for(int J=0;J<3;++J)
    {
        const double Y=(-44+J*41)*Hand;
        const Coat Dye=J==0?D.Pale:J==1?D.Brass:D.Accent;
        S.Weave(5,3,[&](int Row,int Col)
            {
                // Depth and height, from the back of the heap to the hem in front.
                static constexpr double Tier[][2]={{-31.,72.},{-13.,85.},{17.,88.5},{45.,82.},{57.2,68.},{58.2,34.}};
                const bool Inner=Col%3!=0;
                const double Fold=Row>3?(Col%2?1.6:-.6):0.,Up=Row<1 || Row>3?Tier[Row][1]:Inner?Tier[Row][1]:72.4;
                return V(Tier[Row][0]+Fold,Y+(Row>3?10.:12.)*(Col-1.5),Row==5?Up-9.*J+(Inner?-3.:0.):Up);
            },
            [&](int Row,int Col){return Lit(Dye,(Row%5==0?.8:Row==4?.92:1.04)+(Col%2?.06:0.));},V(.6,0,1));
    }
}

// Players at rest on a painted screen, each under its own control bar.
static void Greenroom(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Timber,130);
    S.Block(V(0,0,104),V(9,126,113));
    S.Box(V(-2,0,116),V(3,116,92),Dusk,NoBack|NoEnds|NoTop|NoFoot);
    S.Pleats(V(1.8,-116,24),V(1.8,116,24),V(1.8,-116,78),V(1.8,116,78),8,D.Cloth,D.Pale);
    S.Pleats(V(-5.6,116,24),V(-5.6,-116,24),V(-5.6,116,208),V(-5.6,-116,208),6,D.Cloth,D.Pale);
    for(int Side:{-1,1})
    {
        S.Box(V(0,120*Side,106),V(7,7,115),D.Dark,NoFoot,FQuat::Identity,.24);
        S.Wedge(V(0,120*Side,0),V(44,8,9),V2(.84,.8),D.Timber,NoFoot);
        S.Thrown(V(0,120*Side,221),{{-1.,7.,Lit(D.Brass,.7)},{6.,10.4,D.Brass},{19.,0.,Lit(D.Brass,1.1)}},8,FQuat::Identity,.5);
    }
    S.Bend(V::ZeroVector,{V2(-134,207),V2(-60,219),V2(0,214),V2(60,219),V2(134,207)},9.,11.,D.Dark,D.Dark);
    for(int J=-1;J<=1;++J)
    {
        const double Y=J*73,Hang=J==0?138.:156.;
        S.Box(V(13,Y,205),V(3,21,3),D.Timber,0,FQuat::Identity,.4);
        S.Box(V(7,Y,208),V(8,3,3),D.Dark,NoFront|NoBack);
        for(int Side:{-1,1})S.Thread(V(13,Y+12*Side,Hang),V(13,Y+17*Side,204),1.,D.Pale);
        if(J==0)Moon(S,V(13,Y,Hang-14),25.,D.Brass,D.Accent,2.4,12);
        else if(J*Hand>0.)Fish(S,V(13,Y,Hang-2),31.,D.Accent,D.Brass,2.4,Roll(J*.13));
        else Boat(S,V(13,Y,Hang-2),29.,D.Timber,D.Pale,2.4,Roll(J*.1));
    }
}

// A ticket turret. Slender, striped and tall enough to stand behind.
static void Turret(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Timber,150);
    S.Block(V(0,0,103),V(48,48,112));
    S.Block(V(0,0,241),V(43,43,26));
    // Two steps, and the upper one closes on the foot of the skirt.
    S.Footing(V::ZeroVector,V2(60,6),V2(52.5,15),47.6,D.Dark,D.Timber);
    for(int J=0;J<4;++J)
    {
        const FQuat Q=Yawed(J*Quarter);
        const V A=Q.RotateVector(V(48,-48,12)),E=Q.RotateVector(V(48,48,12));
        S.Pleats(A,E,A+V(0,0,200),E+V(0,0,200),4,J%2?D.Pale:D.Cloth,J%2?D.Cloth:D.Pale);
        S.Tassel(Q.RotateVector(V(52.5,52.5,206)),23.);
    }
    S.Box(V(48,0,150),V(3,30,31),Dusk,NoBack);
    S.Box(V(50,0,150),V(2.4,24,25),Paper,NoBack|NoEnds|NoTop|NoFoot);
    Moon(S,V(53,-6*Hand,149),14.,D.Accent,D.Accent,1.2,10,false);
    S.Box(V(55,0,114),V(11,37,4),D.Brass,NoBack,FQuat::Identity,.6);
    S.Box(V(51,0,184),V(4,34,3.4),D.Brass,NoBack,FQuat::Identity,.6);
    S.Turned(V::ZeroVector,205,218,75.,75.,D.Brass,8);
    // The roof is a little bell of canvas. Its eight gores hang between their ribs.
    S.Folds(2,8,[&](int Row,double U)
        {
            static constexpr double Tier[][2]={{76.,216.},{36.,256.},{7.,304.}};
            return V(Tier[Row][0]*cos(U*Round),Tier[Row][0]*sin(U*Round),Tier[Row][1]);
        },D.Accent,D.Pale,V::ZeroVector,-.5,.88,1.06);
    S.Thrown(V::ZeroVector,{{299.,8.6,Lit(D.Brass,.7)},{308.,11.,D.Brass},{334.,0.,Lit(D.Brass,1.1)}},8,FQuat::Identity,.5);
}

// A high-backed settle for the front row. The carved crest is a wave.
static void Settle(const FDyes& D,FStand& S,int Trait)
{
    const double Hand=Trait&1?1.:-1.;
    S.Open(Part::Timber,140);
    S.Block(V(6,0,20),V(38,112,29));
    S.Block(V(-36,0,72),V(7,114,81));
    S.Box(V(6,0,42),V(39,113,5),D.Timber,NoBack,FQuat::Identity,.24);
    S.Box(V(-1,0,14),V(29,106,24),D.Dark,NoBack|NoTop|NoFoot);
    Path Crest;
    for(int J=0;J<=8;++J)
    {
        constexpr double Lift[]={126.,133.,146.,141.,151.,162.,157.,142.,128.};
        Crest.Add(V2(-114+J*28.5,Lift[Hand>0?J:8-J]));
    }
    S.Ridge(V(-36,0,0),Crest,Sunk,6.,D.Cloth,D.Brass);
    for(int Side:{-1,1})
    {
        S.Box(V(3,110*Side,54),V(37,5,17),D.Dark,NoFoot,FQuat::Identity,.24);
        // The arm ends in a turned scroll, cast in one piece.
        S.Thrown(V(40,110*Side,63),{{-8.8,0.,Lit(D.Brass,1.08)},{-7.,12.,Lit(D.Brass,.94)},{7.,12.,Lit(D.Brass,.94)},{8.8,0.,Lit(D.Brass,1.08)}},11,Roll(Quarter),.5);
    }
    for(int J=-1;J<=1;++J)
    {
        S.Mound(V(7,J*70,53.5),V(31,32,7.5),V2(.92,.92),J?D.Accent:D.Pale,4);
        S.Box(V(-30,J*70,97),V(1.6,20,20),J?D.Pale:D.Accent,NoBack|NoEnds|NoTop|NoFoot,Roll(UE_DOUBLE_PI*.25),.6);
    }
}

// ---- Night Market markers, near the road --------------------------------

// Paper windmills on one lacquered stem, weighted by a banded keg.
static void Pinwheels(const FDyes& D,FStand& S,int Trait)
{
    S.Open(Part::Prop,110);
    S.Block(V(0,0,27),V(27,27,36));
    S.Block(V(0,0,196),V(6,6,133));
    S.Thrown(V::ZeroVector,{{Sunk,27.,Lit(D.Cloth,.76)},{28.,33.,D.Cloth},{62.,26.,Lit(D.Cloth,.92)}},10,FQuat::Identity,.5);
    S.Rays(V(0,0,62),26.,10,D.Dark,D.Dark,FQuat::Identity,-.25);
    for(double Z:{7.,48.})S.Turned(V(0,0,Z),-4,4,Z<28.?30.2:31.6,Z<28.?31.4:30.,D.Brass,10);
    S.Stick(V(0,0,58),V(0,0,352),5.4,4.4,D.Dark,6,1);
    constexpr double Set[4][3]={{0,344,52},{-47,268,37},{46,226,33},{-38,176,27}};
    for(int J=0;J<4;++J)
    {
        const double Y=Trait&1?-Set[J][0]:Set[J][0],Size=Set[J][2];
        const V P(12,Y,Set[J][1]);
        S.Stick(V(0,0,P.Z-(J?24:6)),V(9,Y,P.Z),3.,2.4,D.Timber,J?5:4);
        for(int K=0;K<6;++K)
        {
            // Every sail lifts one edge into the wind and bellies out to its rim.
            const FQuat Q=Roll(K*Round/6.+J*.31);
            const Coat Dye=K%2?D.Pale:J%2?D.Accent:D.Cloth;
            S.Weave(2,1,[&](int Row,int Col)
                {
                    static constexpr double Rim[][3]={{0.,1.,0.},{.17,.9,.33},{.26,.62,.56}};
                    return Col?P+Q.RotateVector(V(Rim[Row][0],Rim[Row][1],Rim[Row][2])*Size):P;
                },
                [&](int Row,int Col){return Lit(Dye,Col?.94+.08*Row:.8);},V::ForwardVector);
        }
        S.Disc(P+V(1,0,0),Size*.17,Lit(D.Brass,1.1),Lit(D.Brass,.82),8,Nod(Quarter),9.,.9);
    }
}

// A long processional banner on a braced standard.
static void Banner(const FDyes& D,FStand& S,int Trait)
{
    S.Open(Part::Timber,120);
    S.Block(V(0,0,26),V(27,27,35));
    S.Block(V(4,0,273),V(8,34,145));
    // A hewn stone with a ledge all round, and on it the block that holds the mast.
    S.Footing(V::ZeroVector,V2(39,13),V2(26,60),12.5,Slate,D.Dark,.3,0.,0);
    S.Stick(V(0,0,50),V(0,0,431),6.,5.,D.Dark);
    S.Thrown(V(0,0,430),{{-2.,6.,Lit(D.Brass,.7)},{7.,10.6,D.Brass},{26.,0.,Lit(D.Brass,1.1)}},6);
    // The bar is a brass pipe, open at both ends.
    S.Stick(V(9,-54,411),V(9,54,411),3.8,3.8,D.Brass,5);
    // One long cloth with a pale header sewn in. It hangs straight from the bar and stirs
    // more towards its two tails.
    S.Weave(7,4,[&](int Row,int Col)
        {
            static constexpr double Fall[][2]={{409.,0.},{401.,0.},{401.,0.},{383.,0.},{383.,0.},{300.,.8},{214.,2.6},{134.,6.}};
            const double Tail=Row==7?35.-17.5*FMath::Abs(Col-2):0.;
            return V(9.+Fall[Row][1]*sin(Col*Quarter),(Col-2)*(16.5-.14*Row),Fall[Row][0]+Tail);
        },
        [&](int Row,int Col){return Lit(Row==2 || Row==3?D.Pale:D.Cloth,(Row==7?.86:1.)+(Row>4?.07*sin(Col*Quarter):0.));},V::ForwardVector);
    if(Trait&1)Moon(S,V(9,0,310),22.,D.Brass,D.Brass,2.4);
    else Fish(S,V(9,0,310),27.,D.Brass,D.Brass,2.4,Roll(.5));
    S.Box(V(9,0,232),V(3.8,15,15),D.Accent,NoEnds|NoTop|NoFoot,Roll(UE_DOUBLE_PI*.25),.6);
    for(int Side:{-1,1})
    {
        S.Tassel(V(9,30*Side,137),28.);
        S.Lamp(V(9,50*Side,409),13.,D,6,0,8,6);
    }
}

// The proscenium spans the run. Everything on it falls together, and the
// lowest silk still leaves the full height of the road open.
static void Proscenium(const FDyes& D,FStand& S,int Trait)
{
    S.Open(Part::Timber,190);
    for(int Side:{-1,1})
    {
        const V Base(0,166*Side,0);
        S.Block(Base+V(0,0,165),V(14,14,175));
        S.Footing(Base,V2(23,10),V2(17.5,27),8.,D.Dark,Lit(D.Dark,1.25));
        // One turned column in five painted bands, each of them laid on thicker at its foot. It
        // rises out of the slope of its base and draws in towards its capital.
        const Coat Deep=Lit(D.Cloth,.84),Thick=Lit(D.Pale,.88);
        S.Thrown(Base,{{13.,13.4,Deep},{84.,13.1,D.Cloth},{84.,13.1,Thick},{144.,12.7,D.Pale},{144.,12.7,Deep},
                       {204.,12.3,D.Cloth},{204.,12.3,Thick},{264.,11.9,D.Pale},{264.,11.9,Deep},{324.,13.2,D.Cloth}},6);
        S.Lamp(Base+V(9,-34*Side,326),17.,D,6,0,8,6);
    }
    S.Block(V(0,0,347),V(9,192,19));
    Path Crest;
    for(int J=0;J<=8;++J)
    {
        constexpr double Lift[]={364.,372.,367.,384.,398.,384.,367.,372.,364.};
        Crest.Add(V2(-192+J*48,Lift[J]));
    }
    S.Ridge(V::ZeroVector,Crest,324.,8.,D.Cloth,D.Brass);
    S.Box(V(0,0,330),V(10,190,5),D.Brass,NoEnds,FQuat::Identity,.6);
    if(Trait&1)Moon(S,V(0,0,364),25.,D.Brass,D.Pale,10.5);
    else Fish(S,V(0,0,361),33.,D.Brass,D.Pale,10.5);
    for(int J=-2;J<=2;++J)if(J)S.Tassel(V(0,J*58,327),26.);
}

// ---- Composition --------------------------------------------------------

struct FAct
{
    void (*Build)(const FDyes&,FStand&,int);
    // Footprint from the foot: towards the lane, away from it, either side.
    double Deep,Back,Wide;
    // Fixed cost, so a camp is budgeted before anything is built.
    int Panels,Boxes,Tris;
};
// Beacon Hill first, the Night Market second. The last number also decides which companions still
// fit. On Beacon Hill all of them do, since its largest camp plans 1620 of 1690. In the Night
// Market it turns some away, so another number there would move whole builds.
static const FAct Leads[2][6]=
{
    {{&WallTent,200,190,204,2,4,566},{&Refuge,172,180,250,4,6,676},{&Freight,74,74,224,2,2,636},
     {&Hoist,138,208,204,2,5,634},{&Gondola,142,98,160,2,4,556},{&SnowRing,84,158,232,5,5,678}},
    {{&Booth,112,104,134,2,5,622},{&ShowWagon,178,111,214,3,3,950},{&ShadowPlay,66,150,242,2,2,544},
     {&Carousel,196,196,196,2,5,616},{&Heron,82,82,204,2,3,789},{&SeaMachine,128,134,228,3,4,600}}
};
static const FAct Company[2][5]=
{
    {{&SkiFence,30,28,132,1,1,296},{&RopeSpool,80,80,122,1,2,352},{&ClimbBoard,111,112,126,1,2,300},
     {&Woodpile,82,82,124,1,1,308},{&Stores,76,52,102,1,2,300}},
    {{&BandDrum,54,42,86,1,1,308},{&CostumeTrunk,60,74,92,1,2,236},{&Greenroom,46,46,136,1,1,352},
     {&Turret,78,78,78,1,2,250},{&Settle,54,44,118,1,2,220}}
};
// The last marker of each family is an arch over the run.
static const FAct Markers[2][3]=
{
    {{&Cairn,56,66,120,1,1,172},{&CrossedSkis,42,42,76,1,1,162},{&StartGate,40,32,192,1,3,284}},
    {{&Pinwheels,40,36,88,1,2,226},{&Banner,52,52,70,1,2,274},{&Proscenium,30,30,194,1,3,408}}
};

static FDyes Palette(int Town,FRandomStream& Brush)
{
    // Cloth, accent, canvas, timber and lacquered wood.
    static constexpr uint32 Set[2][4][5]=
    {
        {{0xc32a3b,0x2f4a86,0xf3ead8,0x9c5d42,0x4b2d42},{0xb4243f,0x1f8f88,0xf5e6cd,0x8d5040,0x432a40},
         {0xcf3a30,0xe2a03a,0xefe9dd,0x95583c,0x51303a},{0xa5213f,0x6d7fd2,0xf4e9dc,0xa0644a,0x3f2b49}},
        {{0x1d7480,0xd54a35,0xffe6b6,0x87473c,0x402740},{0x643580,0xe7a33a,0xffe9c4,0x7d4140,0x38264a},
         {0x2a4a93,0xdf5a3c,0xffe2b0,0x8b4b3a,0x332a4c},{0x93294d,0x2a9d8c,0xffe8bd,0x7f423a,0x45263a}}
    };
    const uint32* Hex=Set[Town][Brush.RandRange(0,3)];
    FDyes D{Coat(Hex[0],.84f),Coat(Hex[1],.76f),Coat(Hex[2],.88f),Coat(Hex[3],.8f),Coat(Hex[4],.72f),Coat(0xf2ad49,.36f,.46f,.1f)};
    // Sun and weather have not been equally kind to every camp.
    D.Cloth.Color*=Brush.FRandRange(.9f,1.07f);
    D.Timber.Color*=Brush.FRandRange(.86f,1.1f);
    return D;
}

// Stand a footprint against the edge of the run. Give up some of its turn,
// then some distance along the lane, until it is inside the clearing.
static FStand Place(FNightBuild& B,const FAct& Act,double X,int Flank,double Turn,double Gap)
{
    constexpr double Rim=745.;
    double Y=0.,Room=0.;
    for(int Pass=0;Pass<8;++Pass)
    {
        const double Along=cos(Turn),Skew=FMath::Abs(sin(Turn));
        Y=Lane+Gap+Act.Deep*Along+Act.Wide*Skew;
        const double Far=Y+Act.Back*Along+Act.Wide*Skew;
        Room=FMath::Sqrt(FMath::Max(0.,Rim*Rim-Far*Far))-FMath::Max(Act.Deep,Act.Back)*Skew-Act.Wide*Along;
        if(Room>=FMath::Abs(X))break;
        Turn*=.7;
    }
    return FStand(B,V(FMath::Clamp(X,-Room,Room),Flank*Y,0),-Flank*(Quarter-Turn));
}

#if !UE_BUILD_SHIPPING
// Proves the brief for each camp as it is drawn: cost, rim, open run, and
// that every root really reaches the ground.
static void Audit(const FNightBuild& B,int FirstPanel,int FirstBox,int Edition,bool Second)
{
    const auto& Parts=B.Site.Architecture.Panels;
    const auto& Solids=B.Site.Obstacles;
    int Tris=0,Loose=0;
    double Rim=0.,Run=BIG_NUMBER;
    auto Mark=[&](V World)
    {
        const V P=B.Heading.UnrotateVector(World-B.Origin);
        Rim=FMath::Max(Rim,P.Size2D());
        if(P.Z<245.)Run=FMath::Min(Run,FMath::Abs(P.Y));
        return P.Z;
    };
    for(int I=FirstPanel;I<Parts.Num();++I)
    {
        double Low=BIG_NUMBER;
        for(const V& P:Parts[I].Paint->P)Low=FMath::Min(Low,Mark(P));
        for(int K:Parts[I].Boxes)
            for(int J=0;J<8;++J)
            {
                const V Corner(J&1?1.:-1.,J&2?1.:-1.,J&4?1.:-1.);
                Low=FMath::Min(Low,Mark(Solids[K].Center+Solids[K].Rotation.RotateVector(Solids[K].Extent*Corner)));
            }
        if(Parts[I].Boxes.IsEmpty() || (Parts[I].Supports.IsEmpty() && Low>0.))++Loose;
        Tris+=Parts[I].Paint->I.Num()/3;
    }
    const int Panels=Parts.Num()-FirstPanel,Boxes=Solids.Num()-FirstBox;
    const bool Good=Tris<=1700 && Panels<=7 && Boxes<=12 && Loose==0 && Rim<=755. && Run>=122.5;
    UE_CLOG(!Good,LogTemp,Warning,TEXT("Camp %d/%d breaks its brief. %d tris, %d panels, %d boxes, %d loose, rim %.1f, run %.1f"),
        int(Second),Edition,Tris,Panels,Boxes,Loose,Rim,Run);
}
#endif

static void Compose(FNightLandscape& Site,V Origin,double Yaw,int Edition,bool Second)
{
    FNightBuild B(Site,Origin,Yaw);
#if !UE_BUILD_SHIPPING
    const int FirstPanel=Site.Architecture.Panels.Num(),FirstBox=Site.Obstacles.Num();
#endif
    const int Town=Second?1:0;
    const uint32 Key=uint32(Edition)*2654435761u+(Second?40503u:0u);
    FRandomStream Plan{int32(Key)};
    FRandomStream Brush{int32(Key^0x5bd1e995u)};
    const FDyes D=Palette(Town,Brush);

    // A golden-ratio step spreads the signature builds evenly, whether the
    // editions arrive as neighbours, with a stride or at random.
    const FAct& Lead=Leads[Town][FMath::Min(5,int(FMath::Frac(Edition*.6180339887498949)*6.))];
    const int Sign=Plan.RandRange(0,2);
    const FAct& Marker=Markers[Town][Sign];
    const int Flank=Plan.FRand()<.5f?-1:1;
    int Panels=7-Lead.Panels-Marker.Panels;
    int Boxes=12-Lead.Boxes-Marker.Boxes;
    int Tris=1690-Lead.Tris-Marker.Tris;

    // The signature build sits just behind the middle and looks to the road.
    // Every draw is its own statement. Argument order is up to the compiler
    // and must not decide where a collider goes.
    const double Seat=Plan.FRandRange(-120.,15.);
    const double Welcome=Plan.FRandRange(.06,.36);
    FStand Main=Place(B,Lead,Seat,Flank,Welcome,0.);
    Lead.Build(D,Main,Plan.RandRange(0,7));

    const double Approach=Plan.FRandRange(540.,600.);
    const double Glance=Plan.FRandRange(0.,.3);
    const double Verge=Plan.FRandRange(0.,40.);
    FStand Post=Sign==2?FStand(B,V(Approach,0,0),0.):Place(B,Marker,Approach-15.,Flank,Glance,Verge);
    Marker.Build(D,Post,Plan.RandRange(0,7));

    // Its company stands across the run, turned in towards the middle. The
    // two depths are staggered, which leaves a flanking gap between them.
    int Pick=Plan.RandRange(0,4);
    int End=Plan.FRand()<.5f?-1:1;
    for(int Placed=0,Tried=0;Placed<2 && Tried<5;++Tried,Pick=(Pick+2)%5)
    {
        const FAct& Act=Company[Town][Pick];
        if(Act.Panels>Panels || Act.Boxes>Boxes || Act.Tris>Tris)continue;
        Panels-=Act.Panels;
        Boxes-=Act.Boxes;
        Tris-=Act.Tris;
        const double Away=Plan.FRandRange(240.,330.);
        const double Turn=Plan.FRandRange(.05,.45);
        const double Deeper=Plan.FRandRange(0.,100.);
        FStand Mate=Place(B,Act,End*Away,-Flank,-End*Turn,Deeper);
        Act.Build(D,Mate,Plan.RandRange(0,7));
        End=-End;
        ++Placed;
    }
    Site.Caches.Add(B.At(V::ZeroVector));
#if !UE_BUILD_SHIPPING
    Audit(B,FirstPanel,FirstBox,Edition,Second);
#endif
}
}

void Sledge(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    SledgeYard::Compose(Site,Origin,Yaw,Edition,Second);
}
}
