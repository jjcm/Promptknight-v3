#include "NightTideHouse.h"
#include "NightLandscape.h"

// Nothing here asks whether this machine can render. Panels, blocks, supports,
// sockets and random draws run in the same order on every host.
namespace ShoalArt
{
namespace TideHouseKit
{
using V=FVector;
using Q=FQuat;
using Dab=Reef::FPaint;
using Part=ENightPart;

static Dab Mix(const Dab& From,const Dab& To,float T)
{
    return Dab(FMath::Lerp(From.Color,To.Color,T),FMath::Lerp(From.Rough,To.Rough,T),FMath::Lerp(From.Metal,To.Metal,T));
}
static Q Yawed(double Angle){return Q(V::UpVector,Angle);}
// Lays the axis of a lathe or hoop outward along a plan angle.
static Q Facing(double Angle){return Yawed(Angle)*Q::FindBetweenNormals(V::UpVector,V::ForwardVector);}
static V Polar(double Angle,double Radius,double Z){return V(Radius*cos(Angle),Radius*sin(Angle),Z);}
// The same paint in more light or in less. Its glow stays what it was.
static Dab Lit(Dab Tone,double Light)
{
    const float Shine=Tone.Color.A;
    Tone.Color*=float(Light);
    Tone.Color.A=Shine;
    return Tone;
}

// One ring of something turned: its height, its distance from the axis and its paint.
struct FRing
{
    double Z,R;
    Dab Tone;
};
// One section of something that grows along a line: its middle, half its breadth along the
// side of the whole, half its depth square to that, and its paint.
struct FGirth
{
    V At;
    double Wide,Deep;
    Dab Tone;
};
// One corner of a face: its place, the way it looks and its paint.
struct FCorner
{
    V At,Out;
    Dab Tone;
};

// Reef triangles run clockwise around the side that shows. This lays one that shows the
// side its corners are lit on. Corners in one place leave nothing to lay.
static void Stitch(Reef::FReefMesh& Mesh,int A,int B,int D)
{
    const V Area=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
    if(Area.SizeSquared()<1.e-4)return;
    if((Area|(Mesh.N[A]+Mesh.N[B]+Mesh.N[D]))<0.)Mesh.Tri(A,D,B);
    else Mesh.Tri(A,B,D);
}
// Joins all rows of corners since First into one skin that is lit as a curve. Seen from
// the side that shows, columns run to the right when the rows run up, and to the left in
// a mirrored plan. A closed skin goes on from the end of a row to its start. A row may
// draw together into a point, which makes a clean fan, and a row that is laid twice
// changes the paint but not the light.
static void Knit(Reef::FReefMesh& Mesh,int First,int Cols,bool Closed,bool Mirrored)
{
    auto& P=Mesh.P;
    auto& N=Mesh.N;
    const int Rows=(P.Num()-First)/Cols,Spans=Closed?Cols:Cols-1;
    for(int K=First;K<N.Num();++K)N[K]=V::ZeroVector;
    auto Sew=[&](int A,int B,int D)
    {
        if(Mirrored)Swap(B,D);
        const V Area=(P[D]-P[A])^(P[B]-P[A]);
        if(Area.SizeSquared()<1.e-4)return;
        N[A]+=Area;
        N[B]+=Area;
        N[D]+=Area;
        Mesh.Tri(A,B,D);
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

// Each plan is authored once and built left or right handed. Mirroring Y maps
// a rotation (x,y,z,w) to (-x,y,-z,w), and flips the winding of open surfaces.
struct FJoiner
{
    FNightBuild& Kit;
    double Hand;

    V Flip(V P) const {return V(P.X,P.Y*Hand,P.Z);}
    Q Flip(Q R) const {return Hand>0.?R:Q(-R.X,R.Y,-R.Z,R.W);}
    int Panel(Part Type,int Strength=0) const {return Kit.Panel(Type,Strength);}
    void Rest(int Upper,std::initializer_list<int> Lower) const {for(int Id:Lower)Kit.RestOn(Upper,Id);}
    // Core is seen and solid, Lay is only seen and Bulk is only solid.
    void Core(int Id,V At,V Half,const Dab& Paint,Q R=Q::Identity) const {Kit.Solid(Id,Flip(At),Half,Paint,Flip(R));}
    void Lay(int Id,V At,V Half,const Dab& Paint,Q R=Q::Identity) const {Kit.Box(Id,Flip(At),Half,Paint,Flip(R));}
    void Bulk(int Id,V At,V Half,Q R=Q::Identity) const {Kit.Block(Id,Flip(At),Half,Flip(R));}
    void Spun(int Id,V At,double Lo,double Hi,double R0,double R1,const Dab& Paint,int Sides,Q R=Q::Identity) const
    {
        Kit.Art(Id).Lathe(Kit.At(Flip(At)),Lo,Hi,R0,R1,Paint,Sides,0.,UE_DOUBLE_TWO_PI,Kit.Turn(Flip(R)));
    }
    // A ball or an egg. Either pole is a single corner, and each ring is set half a step round
    // from the one below it, so a few corners already make a round outline.
    void Bead(int Id,V At,V Size,const Dab& Paint,int Steps=8) const
    {
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Flip(At));
        const Q Pose=Kit.Turn();
        const int Rings=FMath::Max(4,Steps/2-1),Foot=Mesh.P.Num(),Head=Foot+1+Rings*Steps;
        for(int Ring=0;Ring<=Rings+1;++Ring)
        {
            const double Tilt=UE_DOUBLE_PI*(double(Ring)/(Rings+1)-.5);
            for(int K=0;K<(Ring%(Rings+1)?Steps:1);++K)
            {
                const V Way=Polar(-(K+.5*Ring)*UE_DOUBLE_TWO_PI/Steps,cos(Tilt),sin(Tilt));
                Mesh.Vertex(Base+Pose.RotateVector(Size*Way),Pose.RotateVector((Way/Size).GetSafeNormal()),Paint);
            }
        }
        // From the head down, like all other round work.
        auto On=[&](int Ring,int K){return Foot+1+(Ring-1)*Steps+K%Steps;};
        for(int K=0;K<Steps;++K)Mesh.Tri(On(Rings,K),On(Rings,K+1),Head);
        for(int Ring=Rings-1;Ring>0;--Ring)for(int K=0;K<Steps;++K)
        {
            Mesh.Tri(On(Ring,K),On(Ring,K+1),On(Ring+1,K));
            Mesh.Tri(On(Ring,K+1),On(Ring+1,K+1),On(Ring+1,K));
        }
        for(int K=0;K<Steps;++K)Mesh.Tri(Foot,On(1,K+1),On(1,K));
    }
    // A blown float. Its rings lie round Pole. Seen from there the widest of them is the outline
    // and has all the corners, so Pole looks at whoever comes close. The glass is deep round the
    // belly and pales towards both ends, and a seal covers the one where the pipe came off.
    void Blown(int Id,V At,V Size,V Pole,const Dab& Glass,int Sides) const
    {
        static constexpr double Rings[]={.26,.74,1.17,UE_DOUBLE_HALF_PI,2.03,2.53,UE_DOUBLE_PI};
        constexpr int Last=UE_ARRAY_COUNT(Rings)-1;
        auto& Mesh=Kit.Art(Id);
        const Q Lean=Q::FindBetweenNormals(V::UpVector,Pole.GetSafeNormal()),Pose=Flip(Lean);
        // Corners stand out by a hair, and the flats between them fall short by as much.
        const V Full=Size/FMath::Sqrt(cos(UE_DOUBLE_PI/Sides));
        const Dab Pale=Mix(Glass,Dab(FLinearColor(1.f,1.f,1.f,Glass.Color.A),Glass.Rough,Glass.Metal),.4f);
        const int First=Mesh.P.Num();
        for(int Ring=0;Ring<=Last;++Ring)for(int K=0;K<(Ring<Last?Sides:1);++K)
        {
            const double Along=cos(Rings[Ring]),Near=Along*Along;
            const V Way=Pose.RotateVector(Polar(-K*UE_DOUBLE_TWO_PI/Sides,sin(Rings[Ring]),Along));
            Mesh.Vertex(Kit.At(Flip(At)+Full*Way),Kit.Heading.RotateVector((Way/Size).GetSafeNormal()),
                Lit(Mix(Glass,Pale,float(Near*Near*Near)),.84+.26*Near+.07*Way.Z));
        }
        for(int Ring=0;Ring<Last;++Ring)for(int K=0;K<Sides;++K)
        {
            const int Head=First+Ring*Sides,Foot=Head+Sides,Next=(K+1)%Sides;
            if(Ring==Last-1)Mesh.Tri(Foot,Head+Next,Head+K);
            else
            {
                Mesh.Tri(Foot+K,Head+Next,Head+K);
                Mesh.Tri(Foot+K,Foot+Next,Head+Next);
            }
        }
        const double R=Size.X;
        Thrown(Id,At+Size*Lean.GetAxisZ(),{{-.06*R,.285*R,Lit(Pale,.86)},{.028*R,.245*R,Pale},{.07*R,0.,Lit(Pale,1.06)}},8,Lean);
    }
    void Bow(int Id,V At,double Radius,double Gauge,const Dab& Paint,int Steps,Q R,double From,double To) const
    {
        Kit.Art(Id).Hoop(Kit.At(Flip(At)),Radius,Gauge,Paint,Steps,6,Kit.Turn(Flip(R)),Hand>0.?From:-To,Hand>0.?To:-From);
    }
    // One face, visible from the side of (B-A)^(D-A). A and B take the low
    // paint, D and E the high one. It splits along A-D in either hand, so a
    // concave outline only has to start at the corner that sees all others.
    void Pane(int Id,V A,V B,V D,V E,const Dab& Low,const Dab& High) const
    {
        auto& Mesh=Kit.Art(Id);
        const V P[]={Kit.At(Flip(A)),Kit.At(Flip(B)),Kit.At(Flip(D)),Kit.At(Flip(E))};
        const V Normal=((P[1]-P[0])^(P[2]-P[0])).GetSafeNormal()*Hand;
        const int K=Mesh.P.Num();
        for(int I=0;I<4;++I)Mesh.Vertex(P[I],Normal,I<2?Low:High);
        if(Hand>0.){Mesh.Tri(K,K+2,K+1);Mesh.Tri(K,K+3,K+2);}
        else {Mesh.Tri(K,K+1,K+2);Mesh.Tri(K,K+2,K+3);}
    }
    void Pane(int Id,V A,V B,V D,V E,const Dab& Paint) const {Pane(Id,A,B,D,E,Paint,Paint);}
    // Finished floor laid along X, facing up. It hides the slab, or bare
    // ground, and never carries a collider of its own.
    void Boards(int Id,double X0,double X1,double Y0,double Y1,double Z,int Strips,const Dab& Pale,const Dab& Dull) const
    {
        for(int I=0;I<Strips;++I)
        {
            const double A=FMath::Lerp(Y0,Y1,double(I)/Strips)+1.,B=FMath::Lerp(Y0,Y1,(I+1.)/Strips)-1.;
            Pane(Id,V(X0,A,Z),V(X1,A,Z),V(X1,B,Z),V(X0,B,Z),I%2?Dull:Pale);
        }
    }
    // Pleated glass. Along^Up has to point the same way as Out.
    template<class TopType>
    void Pleat(int Id,V Start,V Along,V Out,int Folds,double Wide,double Deep,double Low,
               const TopType& Top,const Dab& Foot,const Dab& Tip) const
    {
        auto Spot=[&](double S,double Depth,double Z){V P=Start+Along*S+Out*Depth;P.Z=Z;return P;};
        for(int I=0;I<Folds;++I)
        {
            const double S0=Wide*I,S1=S0+Wide*.5,S2=S0+Wide;
            Pane(Id,Spot(S0,0.,Low),Spot(S1,Deep,Low),Spot(S1,Deep,Top(S1)),Spot(S0,0.,Top(S0)),Foot,Tip);
            Pane(Id,Spot(S1,Deep,Low),Spot(S2,0.,Low),Spot(S2,0.,Top(S2)),Spot(S1,Deep,Top(S1)),Foot,Tip);
        }
    }
    // A smooth sheet. U follows increasing angle and T climbs, facing out.
    template<class ShapeType>
    void Sheet(int Id,int Slices,int Bands,const Dab& Low,const Dab& High,const ShapeType& Shape) const
    {
        constexpr double Tiny=.004;
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Wide=Slices+1;
        for(int Band=0;Band<=Bands;++Band)
        for(int Slice=0;Slice<=Slices;++Slice)
        {
            const double U=double(Slice)/Slices,T=double(Band)/Bands;
            const V Across=Shape(FMath::Min(U+Tiny,1.),T)-Shape(FMath::Max(U-Tiny,0.),T);
            const V Climb=Shape(U,FMath::Min(T+Tiny,1.))-Shape(U,FMath::Max(T-Tiny,0.));
            const V Normal=Kit.Turn().RotateVector(Flip((Across^Climb).GetSafeNormal()));
            Mesh.Vertex(Kit.At(Flip(Shape(U,T))),Normal,Mix(Low,High,float(T)));
            if(!Band || !Slice)continue;
            const int D=First+Band*Wide+Slice,E=D-1,B=D-Wide,A=B-1;
            if(Hand>0.){Mesh.Tri(A,D,B);Mesh.Tri(A,E,D);}
            else {Mesh.Tri(A,B,D);Mesh.Tri(A,D,E);}
        }
    }
    // Shaped work. A skin of Rows by Cols cells over any form shares its corners and is lit
    // as a curve. A sheet shows the side that looks along Toward. Without one the skin
    // closes around its rows. It returns its first corner.
    template<class WhereType,class DyeType>
    int Weave(int Id,int Rows,int Cols,const WhereType& Where,const DyeType& Dye,V Toward=V::ZeroVector) const
    {
        auto& Mesh=Kit.Art(Id);
        const bool Closed=Toward.IsZero();
        const int First=Mesh.P.Num(),Start=Mesh.I.Num(),Wide=Closed?Cols:Cols+1;
        for(int Row=0;Row<=Rows;++Row)for(int Col=0;Col<Wide;++Col)
            Mesh.Vertex(Kit.At(Flip(Where(Row,Col))),V::UpVector,Dye(Row,Col));
        Knit(Mesh,First,Wide,Closed,Hand<0.);
        if(Closed)return First;
        V Sum=V::ZeroVector;
        for(int K=First;K<Mesh.N.Num();++K)Sum+=Mesh.N[K];
        if((Sum|Kit.Heading.RotateVector(Flip(Toward)))>=0.)return First;
        for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=-Mesh.N[K];
        for(int K=Start;K+2<Mesh.I.Num();K+=3)Swap(Mesh.I[K+1],Mesh.I[K+2]);
        return First;
    }
    // Lets the light run on over a joint between two panels that mirror each other. The
    // normals along that edge are set square to it within the plane of the joint, so that
    // both panels come to the same ones. Across points through the joint.
    void Share(int Id,int First,int Rows,int Wide,int Col,V Across) const
    {
        auto& Mesh=Kit.Art(Id);
        const V Cut=Kit.Heading.RotateVector(Flip(Across));
        auto On=[&](int Row){return First+FMath::Clamp(Row,0,Rows-1)*Wide+Col;};
        for(int Row=0;Row<Rows;++Row)
        {
            const V Own=((Mesh.P[On(Row+1)]-Mesh.P[On(Row-1)])^Cut).GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
            V& Normal=Mesh.N[On(Row)];
            Normal=(Own|Normal)<0.?-Own:Own;
        }
    }
    // Turned in one piece. The rings run up the outside, over the rim and down within it. One
    // without a radius is a single corner, and one that is laid twice changes the paint but
    // not the light. Of a piece that is half buried only a part can show. Then its corners
    // crowd together within that angle around X of R, and one flat side closes the back.
    void Thrown(int Id,V At,std::initializer_list<FRing> Rings,int Sides,Q R=Q::Identity,double Show=0.) const
    {
        auto& Mesh=Kit.Art(Id);
        const V Base=Kit.At(Flip(At));
        const Q Pose=Kit.Turn(Flip(R));
        const FRing* Ring=Rings.begin();
        const int Last=int(Rings.size())-1;
        const double Step=Show>0.?Show/(Sides-1):UE_DOUBLE_TWO_PI/Sides;
        auto Point=[&](int I){return Ring[I].R<.01;};
        auto Same=[&](int I,int K){return FMath::Abs(Ring[I].Z-Ring[K].Z)<.001 && FMath::Abs(Ring[I].R-Ring[K].R)<.001;};
        TArray<int,TInlineAllocator<16>> First;
        for(int I=0;I<=Last;++I)
        {
            // Both bands that meet here turn the light, each by its area, as in any other skin.
            int Lower=I,Upper=I;
            while(Lower>0 && Same(Lower,I))--Lower;
            while(Upper<Last && Same(Upper,I))++Upper;
            double Side=0.,Rise=0.;
            for(const int Next:{Lower,Upper})
            {
                const double Weight=(2.*Ring[I].R+Ring[Next].R)*(Next<I?1.:-1.);
                Side+=Weight*(Ring[I].Z-Ring[Next].Z);
                Rise-=Weight*(Ring[I].R-Ring[Next].R);
            }
            First.Add(Mesh.P.Num());
            for(int K=0;K<(Point(I)?1:Sides);++K)
            {
                const double A=.5*Show-K*Step;
                Mesh.Vertex(Base+Pose.RotateVector(Polar(A,Ring[I].R,Ring[I].Z)),
                    Pose.RotateVector(Polar(A,Point(I)?0.:Side,Rise).GetSafeNormal(UE_SMALL_NUMBER,V::UpVector)),Ring[I].Tone);
            }
        }
        // From the last band down, so that the mason takes it all for one piece.
        for(int I=Last;I>0;--I)
        {
            if(Same(I,I-1))continue;
            for(int K=0;K<Sides;++K)
            {
                const int Next=(K+1)%Sides,Foot=First[I-1],Head=First[I];
                const int A=Point(I-1)?Foot:Foot+K,B=Point(I-1)?Foot:Foot+Next,D=Point(I)?Head:Head+Next,E=Point(I)?Head:Head+K;
                if(D!=E)Mesh.Tri(A,D,E);
                if(A!=B)Mesh.Tri(A,B,D);
            }
        }
    }
    // One band laid as the kit lays a lathe, so that the mason still wraps bricks round it.
    void Band(int Id,V At,double Lo,double Hi,double R0,double R1,const Dab& Low,const Dab& High,int Sides) const
    {
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        Spun(Id,At,Lo,Hi,R0,R1,Low,Sides);
        for(int K=First+1;K<Mesh.P.Num();K+=2)Mesh.Colors[K]=High.Color;
    }
    // Grows along a line that stays in one plane, with Side square to it. An end closes
    // where its section has no size.
    void Grown(int Id,TConstArrayView<FGirth> Line,V Side,int Sides) const
    {
        const int Last=Line.Num()-1;
        Weave(Id,Last,Sides,[&](int Row,int Col)
            {
                const FGirth& Here=Line[Row];
                const V Ahead=Line[FMath::Min(Row+1,Last)].At-Line[FMath::Max(Row-1,0)].At,Down=(Side^Ahead).GetSafeNormal();
                const double A=Col*UE_DOUBLE_TWO_PI/Sides-UE_DOUBLE_HALF_PI;
                return Here.At+Side*(cos(A)*Here.Wide)+Down*(sin(A)*Here.Deep);
            },
            [&](int Row,int){return Line[Row].Tone;});
    }
    // A round stick without end faces, for one that is let in at both ends.
    void Stick(int Id,V From,V To,double R0,double R1,const Dab& Paint,int Sides=6) const
    {
        const V Way=(To-From).GetSafeNormal();
        const V Side=(Way^(FMath::Abs(Way.Z)>.7?V::ForwardVector:V::UpVector)).GetSafeNormal(),Over=Way^Side;
        Weave(Id,1,Sides,[&](int Row,int Col)
            {
                const double A=-Col*UE_DOUBLE_TWO_PI/Sides;
                return (Row?To:From)+(Side*cos(A)+Over*sin(A))*(Row?R1:R0);
            },
            [&](int,int){return Paint;});
    }
    // A rail that hands have rubbed round, half as Wide and as High as it says. It is laid in
    // pairs along its length like any lathe of the kit, so that the mason still finds its grain.
    // Both ends close in a low dome.
    void Banister(int Id,V From,V To,double Wide,double High,const Dab& Paint) const
    {
        constexpr int Sides=8;
        auto& Mesh=Kit.Art(Id);
        const V Way=(To-From).GetSafeNormal(),Side=(Way^V::UpVector).GetSafeNormal(),Up=Side^Way;
        auto Rim=[&](int K)
        {
            const double A=(K+.5)*UE_DOUBLE_TWO_PI/Sides,X=cos(A),Z=sin(A);
            return Side*(Wide*FMath::Sign(X)*FMath::Pow(FMath::Abs(X),.6))+Up*(High*FMath::Sign(Z)*FMath::Pow(FMath::Abs(Z),.7));
        };
        auto Look=[&](int K){return (Way^(Rim(K+1)-Rim(K-1))).GetSafeNormal();};
        auto Put=[&](V At,V Out){Mesh.Vertex(Kit.At(Flip(At)),Kit.Heading.RotateVector(Flip(Out.GetSafeNormal())),Lit(Paint,1.+.14*Out.Z));};
        for(int K=0;K<=Sides;++K)
        {
            const int Here=Mesh.P.Num();
            Put(From+Rim(K),Look(K));
            Put(To+Rim(K),Look(K));
            if(!K)continue;
            Stitch(Mesh,Here-2,Here-1,Here+1);
            Stitch(Mesh,Here-2,Here+1,Here);
        }
        for(const bool Far:{false,true})
        {
            const V End=Far?To:From,Out=Far?Way:-Way;
            const int First=Mesh.P.Num();
            for(int K=0;K<Sides;++K)Put(End+Rim(K),Look(K)+Out*.6);
            Put(End+Out*(.4*High),Out);
            for(int K=0;K<Sides;++K)Stitch(Mesh,First+Sides,First+K,First+(K+1)%Sides);
        }
    }
    // A skin of Rows by Cols cells whose corners say for themselves which way they look. That
    // suits an edge that has to take over the light of the flat faces beside it.
    template<class CornerType>
    void Skin(int Id,int Rows,int Cols,const CornerType& Corner) const
    {
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num(),Wide=Cols+1;
        for(int Row=0;Row<=Rows;++Row)for(int Col=0;Col<=Cols;++Col)
        {
            const FCorner Here=Corner(Row,Col);
            Mesh.Vertex(Kit.At(Flip(Here.At)),Kit.Heading.RotateVector(Flip(Here.Out.GetSafeNormal())),Here.Tone);
        }
        // From the last row down, like all other shaped work.
        for(int Row=Rows-1;Row>=0;--Row)for(int Col=0;Col<Cols;++Col)
        {
            const int A=First+Row*Wide+Col,D=A+Wide;
            Stitch(Mesh,A,A+1,D+1);
            Stitch(Mesh,A,D+1,D);
        }
    }

    // Joinery. One face keeps four corners of its own, so that the mason works it as a flat
    // board, while the light may turn over its edge. Corners go round it, either way.
    void Cell(int Id,const FCorner& A,const FCorner& B,const FCorner& D,const FCorner& E) const
    {
        auto& Mesh=Kit.Art(Id);
        const int First=Mesh.P.Num();
        for(const FCorner* Each:{&A,&B,&D,&E})Mesh.Vertex(Kit.At(Flip(Each->At)),Kit.Heading.RotateVector(Flip(Each->Out)),Each->Tone);
        Stitch(Mesh,First,First+1,First+2);
        Stitch(Mesh,First,First+2,First+3);
    }
    // One flat face that looks along Toward, washed from its first two corners to its last.
    void Facet(int Id,V A,V B,V D,V E,V Toward,const Dab& Low,const Dab& High) const
    {
        V Out=((B-A)^(D-A)).GetSafeNormal();
        if((Out|Toward)<0.)Out=-Out;
        Cell(Id,{A,Out,Low},{B,Out,Low},{D,Out,High},{E,Out,High});
    }
    // One flat triangle that looks along Toward.
    void Shard(int Id,V A,V B,V D,V Toward,const Dab& Low,const Dab& High) const
    {
        auto& Mesh=Kit.Art(Id);
        V Out=((B-A)^(D-A)).GetSafeNormal();
        if((Out|Toward)<0.)Out=-Out;
        const V Normal=Kit.Heading.RotateVector(Flip(Out));
        const int First=Mesh.P.Num();
        Mesh.Vertex(Kit.At(Flip(A)),Normal,Low);
        Mesh.Vertex(Kit.At(Flip(B)),Normal,Low);
        Mesh.Vertex(Kit.At(Flip(D)),Normal,High);
        Stitch(Mesh,First,First+1,First+2);
    }
    // One flat face of any outline that looks straight along Toward. Its first corner has to
    // see all the others.
    void Fan(int Id,TConstArrayView<V> Line,V Toward,const Dab& Paint) const
    {
        auto& Mesh=Kit.Art(Id);
        const V Out=Kit.Heading.RotateVector(Flip(Toward));
        const int First=Mesh.P.Num();
        for(const V& Each:Line)Mesh.Vertex(Kit.At(Flip(Each)),Out,Paint);
        for(int K=2;K<Line.Num();++K)Stitch(Mesh,First,First+K-1,First+K);
    }
    // A slab with eased upper edges. The light turns over them, and every face stays flat.
    void Slab(int Id,V At,V Half,double Ease,const Dab& Paint,Q R=Q::Identity) const
    {
        const V Up=R.GetAxisZ();
        const double Edge=Half.Z-.8*Ease;
        const Dab Low=Lit(Paint,.82);
        static constexpr double Corners[][2]={{1.,-1.},{1.,1.},{-1.,1.},{-1.,-1.}};
        auto On=[&](int K,double In,double Z)
        {
            const auto& P=Corners[K%4];
            return At+R.RotateVector(V(P[0]*(Half.X-In),P[1]*(Half.Y-In),Z));
        };
        Facet(Id,On(0,Ease,Half.Z),On(1,Ease,Half.Z),On(2,Ease,Half.Z),On(3,Ease,Half.Z),Up,Paint,Paint);
        Facet(Id,On(0,0.,-Half.Z),On(1,0.,-Half.Z),On(2,0.,-Half.Z),On(3,0.,-Half.Z),-Up,Low,Low);
        for(int K=0;K<4;++K)
        {
            const V Out=R.RotateVector(Polar(K*UE_DOUBLE_HALF_PI,1.,0.));
            Cell(Id,{On(K,Ease,Half.Z),Up,Paint},{On(K+1,Ease,Half.Z),Up,Paint},{On(K+1,0.,Edge),Out,Paint},{On(K,0.,Edge),Out,Paint});
            Cell(Id,{On(K,0.,Edge),Out,Paint},{On(K+1,0.,Edge),Out,Paint},{On(K+1,0.,-Half.Z),Out,Low},{On(K,0.,-Half.Z),Out,Low});
        }
    }
    // An upright timber with eased arrises. Both of its ends are let in.
    void Upright(int Id,V At,V Half,double Ease,const Dab& Paint) const
    {
        static constexpr double Corners[][2]={{1.,-1.},{1.,1.},{-1.,1.},{-1.,-1.}};
        const Dab Pale=Lit(Paint,1.14);
        // Every corner is cut off, so it has one place on either of the faces that meet there.
        auto On=[&](int Corner,int Face,double Z)
        {
            const auto& P=Corners[Corner%4];
            return At+V(P[0]*(Half.X-(Face%2?Ease:0.)),P[1]*(Half.Y-(Face%2?0.:Ease)),Z);
        };
        for(int K=0;K<4;++K)
        {
            const V Out=Polar(K*UE_DOUBLE_HALF_PI,1.,0.);
            Facet(Id,On(K,K,-Half.Z),On(K+1,K,-Half.Z),On(K+1,K,Half.Z),On(K,K,Half.Z),Out,Paint,Paint);
        }
        for(int K=0;K<4;++K)
        {
            const V Out=Polar(K*UE_DOUBLE_HALF_PI,1.,0.),Beyond=Polar((K+1)*UE_DOUBLE_HALF_PI,1.,0.);
            Cell(Id,{On(K+1,K,-Half.Z),Out,Pale},{On(K+1,K+1,-Half.Z),Beyond,Pale},{On(K+1,K+1,Half.Z),Beyond,Pale},{On(K+1,K,Half.Z),Out,Pale});
        }
    }
    // A mitred frame round an opening. X of R looks out of the wall, and Half and High
    // measure the opening. Its face is Broad and stands Front out of Mid, its outer edge
    // goes Back into the wall and its inner edge Deep into the opening. Both edges of the
    // face are eased. Without a foot it stands on a sill.
    void Casing(int Id,V Mid,Q R,double Half,double High,double Broad,double Front,double Back,double Deep,const Dab& Paint,bool Foot=true) const
    {
        constexpr double Ease=1.8;
        // Outward from the opening, and out of the wall.
        const double Section[][2]={{Broad,-Back},{Broad,Front-Ease},{Broad-Ease,Front},{Ease,Front},{0.,Front-Ease},{0.,-Deep}};
        static constexpr double Corners[][2]={{1.,-1.},{1.,1.},{-1.,1.},{-1.,-1.}};
        const V Facing=R.GetAxisX();
        const Dab Shade=Lit(Paint,.66);
        for(int K=0;K<(Foot?4:3);++K)
        {
            const V Out=R.RotateVector(V(0,cos(K*UE_DOUBLE_HALF_PI),sin(K*UE_DOUBLE_HALF_PI)));
            const V Looks[]={Out,Out,Facing,Facing,-Out,-Out};
            auto On=[&](int Step,int Corner)
            {
                const auto& P=Corners[(K+Corner)%4];
                return Mid+R.RotateVector(V(Section[Step][1],P[0]*(Half+Section[Step][0]),P[1]*(High+Section[Step][0])));
            };
            for(int Step=0;Step<5;++Step)
            {
                const Dab& From=Step?Paint:Shade;
                const Dab& To=Step<4?Paint:Shade;
                Cell(Id,{On(Step,0),Looks[Step],From},{On(Step,1),Looks[Step],From},{On(Step+1,1),Looks[Step+1],To},{On(Step+1,0),Looks[Step+1],To});
            }
        }
    }
    // A moulding along a wall. Its outline runs from the wall over the front and back to the
    // wall, X out of the wall and Y up from Foot. It is lit as a curve wherever it turns
    // gently, and both of its ends are closed.
    void Ledge(int Id,V Foot,Q R,double Half,TConstArrayView<FVector2D> Line,const Dab& Paint) const
    {
        const int Last=Line.Num()-1;
        auto On=[&](int K,double Side){return Foot+R.RotateVector(V(Line[K].X,Side*Half,Line[K].Y));};
        auto Plain=[&](int K){return V(Line[K].Y-Line[K+1].Y,0,Line[K+1].X-Line[K].X).GetSafeNormal();};
        auto Look=[&](int K,int Beyond)
        {
            const V Own=Plain(K),Other=Beyond<0 || Beyond>=Last?Own:Plain(Beyond);
            return (Own|Other)>.72?(Own+Other).GetSafeNormal():Own;
        };
        auto Dye=[&](V Out){return Lit(Paint,1.+(Out.Z>0.?.08:.24)*Out.Z);};
        for(int K=0;K<Last;++K)
        {
            const V Upper=Look(K,K-1),Lower=Look(K,K+1),Up=R.RotateVector(Upper),Down=R.RotateVector(Lower);
            Cell(Id,{On(K,-1.),Up,Dye(Upper)},{On(K,1.),Up,Dye(Upper)},{On(K+1,1.),Down,Dye(Lower)},{On(K+1,-1.),Down,Dye(Lower)});
        }
        auto& Mesh=Kit.Art(Id);
        for(const double Side:{-1.,1.})
        {
            const V Out=Kit.Heading.RotateVector(Flip(R.RotateVector(V(0,Side,0))));
            const int First=Mesh.P.Num();
            for(int K=0;K<=Last;++K)Mesh.Vertex(Kit.At(Flip(On(K,Side))),Out,Lit(Paint,.9));
            // It closes on the wall, straight below its first corner.
            Mesh.Vertex(Kit.At(Flip(Foot+R.RotateVector(V(Line[0].X,Side*Half,Line[Last].Y)))),Out,Lit(Paint,.9));
            for(int K=1;K<=Last;++K)Stitch(Mesh,First,First+K,First+K+1);
        }
    }
    // Cut glass. Every facet is flat and catches the light in its own way.
    void Crystal(int Id,V Foot,double Radius,double Tall,const Dab& Body,const Dab& Tip,Q Lean=Q::Identity) const
    {
        auto On=[&](int K,double R,double Z){return Foot+Lean.RotateVector(Polar(K*UE_DOUBLE_TWO_PI/5.,R,Z));};
        const V Point=Foot+Lean.RotateVector(V(0,0,Tall)),Heart=Foot+Lean.RotateVector(V(0,0,Tall*.4));
        for(int K=0;K<5;++K)
        {
            const double Light=.9+.07*(K*2%5);
            const V A=On(K,Radius*.8,0.),B=On(K+1,Radius*.8,0.),D=On(K+1,Radius,Tall*.7),E=On(K,Radius,Tall*.7);
            Facet(Id,A,B,D,E,A+B-Heart*2.,Lit(Body,.8*Light),Lit(Body,1.1*Light));
            Shard(Id,E,D,Point,E+D-Heart*2.,Lit(Tip,.86*Light),Lit(Tip,1.1*Light));
        }
    }
    void Chest(V Foot,double Yaw,int Floor=INDEX_NONE) const {Kit.Chest(Flip(Foot),Yaw*Hand,Floor);}
    void Walk(TArray<V> Feet) const
    {
        for(V& P:Feet)P=Flip(P);
        Kit.Walk(MoveTemp(Feet));
    }
};

// Saltglass. One long roof swells out of the flats, breaks above the deck and
// drips fishing floats from its foam. Section across the house, in cm:
//
//   y -650 eave | -500 wall, kiln hall open to the roof | 45 | packing room
//   under the sun deck | 500 wall | 520..700 barrow stair and landing
//
// Front door y 50..270 and back door y -240..-20, both 220 wide and clear to
// the floor above at 278. The stair climbs 300 in 400, a ratio of .75.
static void Breaker(FNightBuild& Kit,uint32 Seed)
{
    struct FGlaze {uint32 Deep,Body,Crest,Prism,Gleam,Cloth,Door;};
    static constexpr FGlaze Glazes[]={
        {0x17566f,0x2290a0,0x7fd8c9,0x2fc3cf,0xc4faf0,0xf4704f,0xe09a3c},
        {0x2c3f80,0x4a74c4,0xa9cdf4,0x6f8cf2,0xdbe4ff,0xf6b04a,0xc9504c},
        {0x5d3a7c,0xb2588c,0xf7b39f,0x4fc9d3,0xd0fbf0,0x2a8f97,0x3d5fa6},
        {0x1c6660,0x3cab8b,0xb4ecc4,0x967ff0,0xe9e0ff,0xf2c04c,0xb84a63}};
    const FGlaze& Glaze=Glazes[Seed%UE_ARRAY_COUNT(Glazes)];
    const FJoiner J{Kit,(Seed+Seed/4u)%2u?-1.:1.};
    FRandomStream Plan(int32(Seed*7919u+401u)),Grain(int32(Seed*104729u+77u));
    const double Lift=Plan.FRandRange(0.f,54.f),Curl=Plan.FRandRange(-16.f,24.f),Flue=Plan.FRandRange(850.f,965.f);
    const bool PansAhead=Plan.FRand()<.5f,Shuttered=Plan.FRand()<.5f;
    const int Finial=int((Seed+Seed/3u)%3u);

    const Dab Salt(0xe6f0ea,.9f),Rime(0xb7ced4,.9f),Basalt(0x363f5a,.76f),Flint(0x5f6f93,.7f),Slate(0x515f80,.8f),Brick(0x94525a,.8f);
    const Dab Timber(0x5a3846,.78f),Board(0xd2bf9f,.84f),Grey(0xb8a58c,.86f),Iron(0x2c2b3d,.5f,.4f),Brass(0xf0b352,.34f,.5f,.08f);
    const Dab Ember(0xff8438,.4f,0.f,1.7f),Amber(0xffc066,.3f,.1f,1.25f),Backlight(0xffcf96,.7f,0.f,.3f);
    const Dab Prism(Glaze.Prism,.24f,.12f,.24f),Gleam(Glaze.Gleam,.2f,.1f,.58f),Cloth(Glaze.Cloth,.8f),Leaf(Glaze.Door,.7f);
    const Dab Deep(Glaze.Deep,.32f,.16f),Body(Glaze.Body,.3f,.16f),Shine(Glaze.Crest,.28f,.12f,.04f),Foam(0xf4fbf3,.55f,0.f,.1f);
    const Dab Floats[]={Dab(0xff9d4d,.2f,.1f,.42f),Dab(0x3fd0c6,.2f,.1f,.34f),Dab(0xf3678b,.2f,.1f,.34f),Dab(0x8f9cf5,.2f,.1f,.36f)};

    // The wave as (y, z) along its walking surface. Its lowest edge is 262 and
    // every extra centimetre of Lift only adds headroom over the gallery.
    const FVector2D Swell[]={{-650.,262.},{-450.,335.},{-230.,500.},{-20.,710.+Lift},{115.,795.+Lift*1.2},{238.+Curl,768.+Lift}};
    auto Wave=[&](double Y)
    {
        int Leg=0;
        while(Leg<4 && Y>Swell[Leg+1].X)++Leg;
        return FMath::Lerp(Swell[Leg].Y,Swell[Leg+1].Y,(Y-Swell[Leg].X)/(Swell[Leg+1].X-Swell[Leg].X));
    };
    // The same wave without its corners, for the glaze, which is only seen. Every corner is
    // averaged over a short reach to either side, so the line fills the hollows and rounds
    // the crest. Hollows are lowered and crests lifted a little to make up for that, which
    // keeps it within 7 cm of the profile that carries.
    double Grade[5];
    for(int I=0;I<5;++I)Grade[I]=(Swell[I+1].Y-Swell[I].Y)/(Swell[I+1].X-Swell[I].X);
    auto Flow=[&](double Y)
    {
        static constexpr double Reach[]={52.,44.,62.,42.},Raise[]={-2.,-2.,3.,4.5};
        double Z=Wave(Y);
        for(int I=0;I<4;++I)
        {
            const double Gap=FMath::Abs(Y-Swell[I+1].X);
            if(Gap<Reach[I])Z+=(Grade[I+1]-Grade[I])*FMath::Square(Reach[I]-Gap)/(4.*Reach[I]);
            if(Gap<110.)Z+=Raise[I]*FMath::Square(1.-FMath::Square(Gap/110.));
        }
        return Z;
    };
    // A point over that line, Up from it and square to it.
    auto Over=[&](double X,double Y,double Up)
    {
        const double Slope=(Flow(Y+2.)-Flow(Y-2.))*.25;
        return V(X,Y,Flow(Y))+V(0,-Slope,1).GetSafeNormal()*Up;
    };
    // A damp basalt foot with a weathered top and an eased timber wall plate tie the ground
    // bays together.
    const FVector2D Plinth[]={{0,68.6},{6.4,66},{9,62},{9,-8}},Plate[]={{0,278},{9,278},{11,275.6},{11,260},{0,260}};
    auto Course=[&](int Id,double Angle,V Foot,double Half)
    {
        const Q Face=Yawed(Angle);
        J.Ledge(Id,Foot,Face,Half,Plinth,Basalt);
        J.Ledge(Id,Foot,Face,Half,Plate,Timber);
    };
    // Battered basalt buttress, fixed to the wall it props. The block takes
    // the average depth, so foot and head are never more than 22 cm off it.
    auto Fin=[&](int Id,double Angle,V Foot,double Wide,double Reach,double Tall)
    {
        const Q Face=Yawed(Angle);
        const double W=Wide*.5,Neck=Reach*.44;
        auto At=[&](double X,double Y,double Z){return Foot+Face.RotateVector(V(X,Y,Z));};
        J.Pane(Id,At(Reach,-W,-6),At(Reach,W,-6),At(Neck,W,Tall),At(Neck,-W,Tall),Basalt,Flint);
        J.Pane(Id,At(Reach,W,-6),At(0,W,-6),At(0,W,Tall),At(Neck,W,Tall),Basalt,Flint);
        J.Pane(Id,At(0,-W,-6),At(Reach,-W,-6),At(Neck,-W,Tall),At(0,-W,Tall),Basalt,Flint);
        J.Slab(Id,At(Neck*.5,0,Tall+4),V(Neck*.5+5.,W+4.,6),2.4,Salt,Face);
        J.Bulk(Id,At(Reach*.36,0,Tall*.5+2.),V(Reach*.36,W,Tall*.5+8.),Face);
    };
    // Folded prism window in a 30 cm wall. Mid is on the outside face. The glass is let into
    // a mitred timber frame, which stands on a basalt sill with a rounded nose.
    const FVector2D Sill[]={{0,14},{18.4,14},{21.4,12.8},{23,10},{22.4,6},{18,.6},{0,0}},Shelf[]={{0,10},{14,10},{16,7.6},{16,2},{0,0}};
    auto Bay=[&](int Id,double Angle,V Mid,double Half,double High,int Folds)
    {
        const Q Face=Yawed(Angle),Inside=Yawed(Angle+UE_DOUBLE_PI);
        auto At=[&](double X,double Y,double Z){return Mid+Face.RotateVector(V(X,Y,Z));};
        J.Casing(Id,Mid,Face,Half,High,12.,17.,1.,9.,Timber,false);
        J.Ledge(Id,At(0,0,-High-14.),Face,Half+14.,Sill,Basalt);
        J.Pleat(Id,At(1,-Half,0),Face.GetAxisY(),Face.GetAxisX(),Folds,2.*Half/Folds,17.,Mid.Z-High,
                [&](double){return Mid.Z+High;},Prism,Gleam);
        J.Pane(Id,At(-31,Half,-High),At(-31,-Half,-High),At(-31,-Half,High),At(-31,Half,High),Prism,Gleam);
        J.Ledge(Id,At(-30,0,-High-10.),Inside,Half+8.,Shelf,Board);
        const V In=-Face.GetAxisX();
        J.Facet(Id,At(-36,-4,-High),At(-36,4,-High),At(-36,4,High+4.),At(-36,-4,High+4.),In,Timber,Timber);
        for(double S:{-1.,1.})
            J.Facet(Id,At(-30,4.*S,-High),At(-30,4.*S,High+4.),At(-36,4.*S,High+4.),At(-36,4.*S,-High),Face.GetAxisY()*S,Lit(Timber,.7),Timber);
    };
    // Round lens in a brass sleeve that shows on both faces of a wall. Rim and glass are
    // turned in one piece on either side.
    const Dab Polish=Mix(Brass,Dab(0xfff0c8,.34f,.5f,.08f),.35f),Tarnish=Lit(Brass,.5);
    auto Lens=[&](int Id,double Angle,V Mid,double Radius)
    {
        const double R=Radius;
        J.Thrown(Id,Mid,{{-2.,R+4.,Tarnish},{5.,R+4.6,Brass},{8.8,R+1.6,Polish},{8.,R-2.4,Brass},{4.,R-4.4,Tarnish},{4.,R-4.4,Lit(Gleam,.72)},{15.,R*.62,Gleam},{21.,0.,Lit(Gleam,1.12)}},18,Facing(Angle));
        J.Thrown(Id,Mid-Yawed(Angle).GetAxisX()*30.,{{-2.,R+3.,Tarnish},{6.,R+2.4,Polish},{4.,R-3.,Brass},{4.,R-3.,Lit(Prism,.8)},{6.,0.,Prism}},16,Facing(Angle+UE_DOUBLE_PI));
    };

    // Room floors and doorsteps are flush paint on the terrain. They belong to
    // the ground, so no wall or kiln takes them along when it breaks.
    const int Ground=Kit.Paving();

    // Ground walls. Every one is rooted 24 cm down and tops out at 278, where
    // the floors sit. The low south wall runs up to the first roof slope.
    const int FrontS=J.Panel(Part::Masonry),FrontN=J.Panel(Part::Masonry);
    J.Core(FrontS,V(400,-232.5,127),V(15,282.5,151),Salt);
    Course(FrontS,0.,V(415,-232.5,0),282.5);
    Bay(FrontS,0.,V(415,-238,158),112,72,5);
    Fin(FrontS,0.,V(415,-482,0),60,78,226);
    Fin(FrontS,0.,V(415,12,0),50,62,238);
    J.Upright(FrontS,V(402,45,126),V(21,6,152),1.8,Timber);
    // A lamp stands on the buttress by the door, blown glass between a foot and a hood that
    // sweeps up to its point. Each of the three is turned by itself, so iron and glass meet at a
    // keen line. Its back is close to the wall.
    const V Wick(429,12,247);
    constexpr double Fronted=1.56*UE_DOUBLE_PI;
    J.Thrown(FrontS,Wick,{{0.,13.,Lit(Iron,.7)},{3.,13.2,Iron},{5.4,11.,Lit(Iron,1.4)},{8.,7.,Iron}},12,Q::Identity,Fronted);
    J.Thrown(FrontS,Wick,{{7.,7.6,Lit(Amber,.7)},{13.,11.2,Lit(Amber,.88)},{21.,13.,Amber},{31.,12.4,Lit(Amber,1.1)},{39.4,8.6,Amber}},12,Q::Identity,Fronted);
    J.Thrown(FrontS,Wick,{{38.8,7.6,Lit(Iron,.6)},{38.,16.6,Iron},{40.8,17.2,Lit(Iron,1.4)},{46.,10.8,Iron},{52.,4.8,Iron},
                          {57.6,0.,Lit(Iron,1.3)}},12,Q::Identity,Fronted);
    // The shop door rides a brass rail and parks flat against its wall. Its boards are let
    // into a mitred frame with two ledges across.
    J.Core(FrontN,V(400,392.5,127),V(15,122.5,151),Salt);
    Course(FrontN,0.,V(415,392.5,0),122.5);
    J.Upright(FrontN,V(402,275,126),V(21,6,152),1.8,Timber);
    J.Lay(FrontN,V(428,391,124),V(4,107,118),Leaf);
    J.Casing(FrontN,V(432,391,124),Yawed(0.),95.,106.,12.,4.,1.,.5,Timber);
    for(double Z:{54.,194.})J.Slab(FrontN,V(433.6,391,Z),V(9,95,2.4),1.,Timber,Q(V::RightVector,UE_DOUBLE_HALF_PI));
    const Q Forward=Facing(0.);
    J.Thrown(FrontN,V(429,278,257),{{-236.,0.,Polish},{-235.,6.,Polish},{-229.,6.,Brass},{-227.,4.5,Tarnish},{227.,4.5,Brass},{229.,6.,Brass},{235.,6.,Polish},{236.,0.,Polish}},10,Q::FindBetweenNormals(V::UpVector,V::RightVector));
    for(double Y:{322.,460.})
        J.Thrown(FrontN,V(422,Y,249),{{0.,13.,Lit(Iron,.7)},{3.,14.2,Iron},{7.,12.,Lit(Iron,.7)},{11.,14.2,Iron},{14.,12.6,Iron},{14.6,4.,Tarnish},{17.,0.,Polish}},12,Forward);
    J.Thrown(FrontN,V(432,391,124),{{-1.,39.,Tarnish},{5.,39.4,Brass},{8.4,36.,Polish},{7.,31.6,Brass},{4.,30.6,Tarnish},{4.,30.6,Lit(Gleam,.76)},{8.6,0.,Lit(Gleam,1.1)}},20,Forward);
    J.Pane(Ground,V(384,50,1.6),V(470,50,1.6),V(470,270,1.6),V(384,270,1.6),Slate);

    const int BackS=J.Panel(Part::Masonry),BackN=J.Panel(Part::Masonry);
    J.Core(BackS,V(-400,-377.5,127),V(15,137.5,151),Salt);
    Course(BackS,UE_DOUBLE_PI,V(-415,-377.5,0),137.5);
    Fin(BackS,UE_DOUBLE_PI,V(-415,-482,0),60,78,226);
    J.Upright(BackS,V(-402,-245,126),V(21,6,152),1.8,Timber);
    J.Core(BackN,V(-400,247.5,127),V(15,267.5,151),Salt);
    Course(BackN,UE_DOUBLE_PI,V(-415,247.5,0),267.5);
    Bay(BackN,UE_DOUBLE_PI,V(-415,250,158),84,72,3);
    Fin(BackN,UE_DOUBLE_PI,V(-415,8,0),50,62,238);
    Fin(BackN,UE_DOUBLE_PI,V(-415,482,0),60,78,240);
    J.Upright(BackN,V(-402,-15,126),V(21,6,152),1.8,Timber);
    J.Pane(Ground,V(-470,-240,1.6),V(-384,-240,1.6),V(-384,-20,1.6),V(-470,-20,1.6),Slate);
    if(Shuttered)for(double S:{-1.,1.})
        J.Slab(BackN,V(-425,250.+S*140.,158),V(70,41,3),1.4,Leaf,Q(V::RightVector,-UE_DOUBLE_HALF_PI));

    const int SouthF=J.Panel(Part::Masonry),SouthB=J.Panel(Part::Masonry),North=J.Panel(Part::Masonry);
    for(double S:{-1.,1.})
    {
        const int Id=S>0.?SouthF:SouthB;
        J.Core(Id,V(192.5*S,-500,133),V(192.5,15,157),Salt);
        Course(Id,-UE_DOUBLE_HALF_PI,V(192.5*S,-515,0),192.5);
        Bay(Id,-UE_DOUBLE_HALF_PI,V(199.*S,-515,158),34,64,2);
        for(double X:{98.,300.})Fin(Id,-UE_DOUBLE_HALF_PI,V(X*S,-515,0),54,72,216);
    }
    J.Core(North,V(0,500,127),V(385,15,151),Salt);
    Course(North,UE_DOUBLE_HALF_PI,V(0,515,0),385);
    Lens(North,UE_DOUBLE_HALF_PI,V(236,515,204),40);
    J.Boards(Ground,-385,385,45,485,1.5,4,Board,Grey);
    J.Lay(North,V(60,473,172),V(130,13,3),Timber);
    for(int I=0;I<4;++I)
    {
        const double R=Grain.FRandRange(11.f,16.f);
        J.Blown(North,V(-34.+62.*I,472,175.+R),V(R),V(.6*sin(2.3*I+Seed),-1,.3+.3*(I%2)),Floats[(I+Seed)%4],16);
    }

    // The glass store is also the load-bearing pier between the two rooms.
    const int Rack=J.Panel(Part::Timber,220);
    J.Bulk(Rack,V(235,32,127),V(105,20,151));
    J.Lay(Rack,V(235,32,136),V(101,2,104),Backlight);
    for(double X:{135.,235.,335.})J.Upright(Rack,V(X,32,137),V(5,20,141),1.4,Timber);
    for(int Row=0;Row<4;++Row)J.Lay(Rack,V(235,32,30.+70.*Row),V(102,20,3),Board);
    // Both rooms see these against the lit board, half of each on either side. They take turns to
    // show a room their seal.
    static constexpr double Perch[]={164,207,286,185,264,307,163,208,284};
    for(int I=0;I<9;++I)
    {
        const double R=Grain.FRandRange(13.f,19.f);
        J.Blown(Rack,V(Perch[I],32,33.+70.*(I/3)+R*1.1),V(R,R,R*1.1),V(.22*sin(4.1*I+Seed),(I+Seed)%2?1.:-1.,.2*cos(2.7*I+Seed)),
            Floats[(I+I/3+Seed)%4],16);
    }

    // Beehive kiln. Its flue goes straight through the second roof slope, so
    // either can fall without cutting a hole in the other.
    const V Hearth(130,-300,0);
    const int Kiln=J.Panel(Part::Masonry,340),Stack=J.Panel(Part::Masonry);
    J.Bulk(Kiln,Hearth+V(0,0,113),V(98,98,137));
    // Stone and brick are laid in bands, which keep their courses. All that lies between is
    // turned. The mason only lays bricks on a band that is at least 24 long and leans in by no
    // more than 31 degrees. So the dome closes in three such bands of two courses each, and
    // turns by the same angle from one to the next. A roll of clay ends it.
    static constexpr double Hive[][2]={{162.,101.5},{187.7,97.7},{212.1,88.8},{233.1,76.2}};
    constexpr int Staves=36;
    J.Band(Kiln,Hearth,-6.,29.,123.,119.,Lit(Basalt,.8),Basalt,Staves);
    J.Thrown(Kiln,Hearth,{{28.,119.2,Basalt},{34.,116.8,Flint},{37.,111.,Flint},{37.4,102.,Lit(Flint,.66)}},Staves);
    J.Band(Kiln,Hearth,36.,150.,106.,102.,Lit(Brick,.84),Brick,Staves);
    J.Thrown(Kiln,Hearth,{{148.6,101.,Tarnish},{150.,108.6,Brass},{154.,111.2,Polish},{159.,110.6,Polish},{162.6,106.,Brass},{163.4,97.,Tarnish}},Staves);
    for(int I=0;I<3;++I)J.Band(Kiln,Hearth,Hive[I][0],Hive[I+1][0],Hive[I][1],Hive[I+1][1],Lit(Brick,1.-.1*I),Lit(Brick,.9-.1*I),Staves);
    J.Thrown(Kiln,Hearth,{{231.2,75.4,Lit(Brick,.5)},{233.2,79.,Lit(Brick,.78)},{237.6,76.6,Lit(Brick,.9)},{241.8,67.,Lit(Brick,.7)},{242.6,58.,Lit(Brick,.5)}},Staves);
    // The collar closes round the flue, and inside it the throat is black with soot. That only
    // shows once the flue is gone.
    J.Thrown(Kiln,Hearth,{{240.8,60.,Lit(Basalt,.6)},{243.4,66.4,Basalt},{247.4,65.4,Lit(Basalt,1.12)},{254.,57.,Basalt},{263.6,51.2,Lit(Basalt,.9)},
                          {265.6,48.8,Lit(Basalt,1.1)},{262.,44.,Lit(Basalt,.35)},{250.,0.,Lit(Basalt,.16)}},24);
    // The fire lies behind a mitred iron frame.
    J.Casing(Kiln,V(26,-300,96),Yawed(UE_DOUBLE_PI),32.,31.,11.,13.,11.,1.,Iron);
    J.Facet(Kiln,V(23,-332,65),V(23,-268,65),V(23,-268,127),V(23,-332,127),V(-1,0,0),Dab(0x72231a,.8f,0.f,.3f),Lit(Basalt,.55));
    J.Kit.Ignite(Kiln,J.Kit.At(J.Flip(V(16,-300,63))),26.,76.,15.);
    J.Slab(Kiln,V(9,-366,96),V(34,28,3),1.2,Iron,Yawed(-.61)*Q(V::RightVector,-UE_DOUBLE_HALF_PI));
    J.Slab(Kiln,V(22,-300,46),V(14,46,6),2.,Flint);
    J.Boards(Ground,-385,385,-485,45,1.5,4,Flint,Slate);
    J.Rest(Stack,{Kiln});
    J.Bulk(Stack,Hearth+V(0,0,(250.+Flue)*.5),V(43,43,(Flue-250.)*.5));
    // The shaft stands a metre from the gallery rail. Its head is only met on the roof.
    J.Band(Stack,Hearth,258.,Flue-150.,50.,42.,Lit(Brick,.8),Brick,24);
    J.Thrown(Stack,Hearth,{{Flue-153.,41.,Lit(Flint,.6)},{Flue-147.,44.4,Flint},{Flue-122.,51.,Flint},{Flue-104.,58.,Flint},{Flue-97.,59.6,Lit(Flint,1.12)},{Flue-88.,57.,Basalt},{Flue-21.,47.,Basalt}},20);
    J.Thrown(Stack,Hearth,{{Flue-23.,46.6,Tarnish},{Flue-20.,54.,Brass},{Flue-16.,55.6,Polish},{Flue-4.,55.6,Brass},{Flue,52.6,Polish},{Flue,36.,Brass},{Flue-12.,33.6,Tarnish},{Flue-12.,33.6,Lit(Ember,.7)},{Flue-9.,0.,Ember}},20);
    // Three finials share the flue: a crystal crown, a fish vane or a net float.
    const V Rim(130,-300,Flue);
    if(Finial==0)
    {
        J.Crystal(Stack,Rim-V(0,0,18),17.,126.,Prism,Gleam);
        J.Crystal(Stack,Rim+V(6,22,-16),12.,84.,Prism,Gleam,Q(V::ForwardVector,-.36));
        J.Crystal(Stack,Rim+V(-14,-20,-16),11.,70.,Prism,Gleam,Q(V::ForwardVector,.42));
    }
    else if(Finial==1)
    {
        J.Stick(Stack,Rim-V(0,0,14),Rim+V(0,0,88),4.4,3.4,Iron);
        J.Thrown(Stack,Rim,{{17.,0.,Iron},{16.,60.,Lit(Iron,.8)},{18.,66.4,Lit(Cloth,.7)},{23.,64.,Cloth},{35.,40.,Cloth},{47.,17.,Lit(Cloth,.9)},{52.,9.,Iron},{58.,0.,Iron}},14);
        // A brass fish swims on its point, turned by the wind.
        const Q Swim=Yawed(Grain.FRandRange(-.9f,.9f));
        auto Along=[&](double Y,double Z){return Rim+V(0,0,92)+Swim.RotateVector(V(0,Y,Z));};
        const FGirth Fish[]={{Along(-42,-1),0.,0.,Tarnish},{Along(-33,0),2.,4.2,Brass},{Along(-18,1.4),4.2,9.4,Brass},{Along(2,2),5.2,12.6,Polish},{Along(20,1.4),4.4,10.4,Brass},{Along(31,0),2.8,6.,Brass},{Along(38,-1),0.,0.,Polish}};
        J.Grown(Stack,Fish,Swim.GetAxisX(),6);
        for(double S:{-1.,1.})J.Shard(Stack,Along(-37,0),Along(-52,1.*S),Along(-64,21.*S),Swim.GetAxisX(),Brass,Polish);
    }
    else
    {
        J.Stick(Stack,Rim-V(0,0,14),Rim+V(0,0,30),5.6,4.,Iron);
        // The seal looks at the street from the middle of its brass ring.
        J.Blown(Stack,Rim+V(0,0,62),V(34),V::ForwardVector,Floats[Seed%4],20);
        J.Bow(Stack,Rim+V(0,0,62),38.,5.,Brass,22,Forward,0.,UE_DOUBLE_TWO_PI);
    }

    // Upper floor. Its underside is 278 and the joists still leave 261. The
    // landing is one cantilevered piece with the rear deck, on two braces.
    const int DeckF=J.Panel(Part::Floor),DeckB=J.Panel(Part::Floor),Gallery=J.Panel(Part::Floor);
    J.Rest(DeckF,{FrontS,FrontN,North,Rack});
    J.Rest(DeckB,{BackN,North});
    J.Rest(Gallery,{FrontS,BackN,Rack});
    for(double S:{-1.,1.})
    {
        const int Id=S>0.?DeckF:DeckB;
        J.Core(Id,V(207.5*S,280,289),V(207.5,235,11),Grey);
        J.Boards(Id,S>0.?3.:-394.,S>0.?394.:-3.,56,494,300.7,4,Board,Grey);
        for(double X:{100.,300.})J.Lay(Id,V(X*S,265,270),V(7,219,9),Timber);
    }
    J.Core(DeckB,V(-257.5,610,289),V(157.5,95,11),Grey);
    J.Boards(DeckB,-394,-102,498,686,300.7,2,Board,Grey);
    for(double X:{-370.,-150.})J.Stick(DeckB,V(X,508,181.8),V(X,627.5,285),8.6,7.6,Timber,9);
    // The gallery rail breaks for 230 cm so a runner can vault to the kiln.
    J.Core(Gallery,V(0,-52.5,289),V(388,97.5,11),Timber);
    J.Boards(Gallery,-384,384,-134,34,300.7,2,Board,Grey);
    for(double S:{-1.,1.})
    {
        const double X=S>0.?205.:-295.,Span=S>0.?180.:90.;
        J.Bulk(Gallery,V(X,-142,345),V(Span,6,45));
        J.Slab(Gallery,V(X,-142,386),V(Span,8,4),2.,Timber);
        J.Lay(Gallery,V(X,-142,336),V(Span,2,30),Prism);
        for(double E:{-1.,1.})J.Lay(Gallery,V(X+E*(Span-6.),-142,341),V(6,7,41),Timber);
    }

    // Gable collision is a block beside the gallery and a raking band below
    // the rafters. At every Lift both stay under the roof surface, and the
    // band crosses the back door's jamb at 288 or higher.
    auto Gable=[&](int Id,double X)
    {
        J.Bulk(Id,V(X,-77.5,391.5),V(15,122.5,113.5));
        const double Drop=26.+Lift*.55;
        const V Lo(X,-440,Wave(-440.)-Drop),Hi(X,-30,Wave(-30.)-Drop),Rake=Hi-Lo;
        const double Slant=atan2(Rake.Z,Rake.Y);
        J.Bulk(Id,(Lo+Hi)*.5+V(0,sin(Slant),-cos(Slant))*70.,V(15,Rake.Size()*.5,70),Q(V::ForwardVector,Slant));
    };
    // Street gable. Basalt stumps of uneven height grow into crystal pipes,
    // and the pipes follow the wave.
    const int GableF=J.Panel(Part::Glass,130),GableB=J.Panel(Part::Timber);
    J.Rest(GableF,{FrontS});
    Gable(GableF,400.);
    static constexpr double Stumps[]={20,42,34,84,50,106,66,92};
    for(int I=0;I<8;++I)
    {
        const double Y0=-515.+70.*I,Y1=Y0+70.,Stump=278.+Stumps[I];
        const V Pipe(414,Y0,0);
        J.Pleat(GableF,Pipe,V::RightVector,V::ForwardVector,1,70.,30.,277.,[&](double){return Stump;},Basalt,Flint);
        J.Shard(GableF,V(414,Y0,Stump),V(414,Y1,Stump),V(444,Y0+35.,Stump),V(0,0,1),Flint,Flint);
        J.Shard(GableF,V(414,Y0,277),V(414,Y1,277),V(444,Y0+35.,277),V(0,0,-1),Basalt,Basalt);
        J.Pleat(GableF,Pipe,V::RightVector,V::ForwardVector,1,70.,23.,Stump,[&](double S){return Wave(Y0+S)-8.;},Prism,Gleam);
        J.Pane(GableF,V(384,Y1,277),V(384,Y0,277),V(384,Y0,Wave(Y0)-8.),V(384,Y1,Wave(Y1)-8.),Prism,Gleam);
    }
    for(double Y:{-340.,-200.,-60.})
    {
        const double Tall=(Wave(Y)-296.)*.5;
        J.Lay(GableF,V(380,Y,277.+Tall),V(5,5,Tall),Timber);
    }
    J.Lay(GableF,V(402,45,(Wave(45.)+270.)*.5),V(22,9,(Wave(45.)-286.)*.5),Timber);
    // Yard gable. Lime wash, two posts and a round vent.
    J.Rest(GableB,{BackS,BackN});
    Gable(GableB,-400.);
    static constexpr double Bends[]={-515,-450,-230,-20,45};
    for(int I=0;I<4;++I)
    {
        const double Y0=Bends[I],Y1=Bends[I+1];
        J.Pane(GableB,V(-415,Y1,277),V(-415,Y0,277),V(-415,Y0,Wave(Y0)-8.),V(-415,Y1,Wave(Y1)-8.),Rime,Salt);
        J.Pane(GableB,V(-385,Y0,277),V(-385,Y1,277),V(-385,Y1,Wave(Y1)-8.),V(-385,Y0,Wave(Y0)-8.),Rime,Salt);
        if(I%2==0)continue;
        J.Lay(GableB,V(-419,Y1,(Wave(Y1)+270.)*.5),V(7,9,(Wave(Y1)-290.)*.5),Timber);
    }
    J.Lay(GableB,V(-419,-235,285),V(8,280,8),Timber);
    Lens(GableB,UE_DOUBLE_PI,V(-415,-122,424),52.);

    // Glazed wall between gallery and deck, open from x -200 to 20. It holds
    // the crest up, and so do the gables.
    const int CurtainF=J.Panel(Part::Glass,120),CurtainB=J.Panel(Part::Glass,120);
    J.Rest(CurtainF,{DeckF,Gallery});
    J.Rest(CurtainB,{DeckB,Gallery});
    auto Curtain=[&](int Id,double X0,double X1,double Post,int Folds)
    {
        const double Head=Wave(45.)-24.,X=(X0+X1)*.5,Half=(X1-X0)*.5;
        J.Bulk(Id,V(X,45,(300.+Head)*.5),V(Half,10,(Head-300.)*.5));
        J.Lay(Id,V(X,45,342),V(Half,12,43),Basalt);
        J.Slab(Id,V(X,46,388),V(Half,19,4),2.,Salt);
        J.Pleat(Id,V(X1,53,0),V::BackwardVector,V::RightVector,Folds,(X1-X0)/Folds,18.,391.,[&](double){return Head+23.;},Prism,Gleam);
        J.Pane(Id,V(X0,36,391),V(X1,36,391),V(X1,36,Head+12.),V(X0,36,Head+12.),Prism,Gleam);
        J.Lay(Id,V(X,35,556),V(Half,4,5),Timber);
        J.Lay(Id,V(Post,45,(306.+Head)*.5),V(8,15,(Head-294.)*.5),Timber);
    };
    Curtain(CurtainF,20.,400.,28.,6);
    Curtain(CurtainB,-400.,-200.,-208.,3);
    // Where the slope turns, boards and rafters meet their neighbours in a mitre. This is
    // the point under corner I that lies Up from the slopes on either side of it.
    auto Miter=[&](double X,int I,double Up)
    {
        auto Square=[&](int Leg){return V(0,Swell[Leg].Y-Swell[Leg+1].Y,Swell[Leg+1].X-Swell[Leg].X).GetSafeNormal();};
        const V Own=Square(FMath::Min(I,4)),Mean=(Own+Square(FMath::Max(I-1,0))).GetSafeNormal();
        return V(X,Swell[I].X,Swell[I].Y)+Mean*(Up/(Mean|Own));
    };
    // Four roof sections, each a tilted slab under a flowing glaze. The collider's top is
    // the profile line. The glaze follows the smooth line over it and laps at most 8 cm
    // above that. Only faces that show are drawn. Every section is closed at both ends for
    // when its neighbour is gone. Corner 4 lies within the crest and needs no ends.
    auto Roofing=[&](int Id,int Leg,int Courses,const Dab& Low,const Dab& High)
    {
        const double Y0=Swell[Leg].X,Y1=Swell[Leg+1].X;
        const V Base(0,Y0,Swell[Leg].Y),Step(0,Y1-Y0,Swell[Leg+1].Y-Swell[Leg].Y);
        const double Length=Step.Size();
        const V Run=Step/Length,Rise(0,-Run.Z,Run.Y),Center=Base+Step*.5;
        J.Bulk(Id,Center-Rise*10.,V(455,Length*.5,10),Q(V::ForwardVector,atan2(Step.Z,Step.Y)));
        J.Facet(Id,Miter(-455,Leg,-20),Miter(455,Leg,-20),Miter(455,Leg+1,-20),Miter(-455,Leg+1,-20),-Rise,Board,Board);
        for(double S:{-1.,1.})
            J.Facet(Id,Miter(455.*S,Leg,-20),Miter(455.*S,Leg+1,-20),Miter(455.*S,Leg+1,-9),Miter(455.*S,Leg,-9),V(S,0,0),Timber,Timber);
        for(int End=0;End<2;++End)if(Leg+End!=4)
        {
            const int I=Leg+End;
            J.Facet(Id,Miter(-455,I,-20),Miter(455,I,-20),Over(455,Swell[I].X,-1),Over(-455,Swell[I].X,-1),Run*(2.*End-1.),Board,Board);
        }
        for(double X:{-330.,-110.,110.,330.})
        {
            // The tails stand clear of the slab at the eave and under the lip.
            auto Beam=[&](double Side,int End,double Up){return Miter(X+6.*Side,Leg+End,Up)+Run*(Leg+End==0?-4.:Leg+End==5?4.:0.);};
            J.Facet(Id,Beam(-1,0,-35),Beam(1,0,-35),Beam(1,1,-35),Beam(-1,1,-35),-Rise,Timber,Timber);
            for(double S:{-1.,1.})J.Facet(Id,Beam(S,0,-35),Beam(S,1,-35),Beam(S,1,-19.6),Beam(S,0,-19.6),V(S,0,0),Timber,Timber);
            for(int End=0;End<2;++End)if(Leg+End!=4)
                J.Facet(Id,Beam(-1,End,-35),Beam(1,End,-35),Beam(1,End,-19.6),Beam(-1,End,-19.6),Run*(2.*End-1.),Timber,Timber);
        }

        // The verge boards bend with the glaze. Their section runs up the inner face, over
        // the top and its eased edge, down the outer face and back beneath. The wave turns
        // hardest at its crest, so there they bend once more on either side.
        static constexpr double Verge[][2]={{453.,-1.},{453.,11.},{462.4,11.},{465.,8.4},{465.,-19.},{453.,-19.}};
        const double Bend=FMath::Min(60.,.4*(Y1-Y0));
        TArray<double,TInlineAllocator<5>> Stops{Leg?Y0:Y0-6.,Y0+Bend,Y1-Bend,Y1};
        if(Leg==3)Stops.Insert(Y1-.5*Bend,3);
        if(Leg==4)Stops.Insert(Y0+.5*Bend,1);
        const int Lengths=Stops.Num()-1;
        for(double S:{-1.,1.})
        {
            for(int K=0;K<5;++K)
            {
                const double Side=S*(Verge[K][1]-Verge[K+1][1]),Up=Verge[K+1][0]-Verge[K][0];
                const Dab Tone=Lit(Timber,K==4?.7:K==3?1.:1.14);
                auto Edge=[&](int Stop,int Corner){return Over(S*Verge[K+Corner][0],Stops[Stop],Verge[K+Corner][1]);};
                if(K%3==0)
                {
                    // Either broad face lies in one plane.
                    J.Weave(Id,Lengths,1,Edge,[&](int,int){return Tone;},V(Side,0,0));
                    continue;
                }
                // The narrow ones follow the bend. Their light does too, on into the next panel.
                for(int I=0;I<Lengths;++I)
                {
                    auto Look=[&](int Stop){return (V(Side,0,0)+(Over(0,Stops[Stop],1)-Over(0,Stops[Stop],0))*Up).GetSafeNormal();};
                    const V Near=Look(I),Far=Look(I+1);
                    J.Cell(Id,{Edge(I,0),Near,Tone},{Edge(I,1),Near,Tone},{Edge(I+1,1),Far,Tone},{Edge(I+1,0),Far,Tone});
                }
            }
            for(int End=0;End<2;++End)if(Leg+End!=4)
            {
                V Cut[5];
                for(int K=0;K<5;++K)Cut[K]=Over(S*Verge[K+1][0],Stops[Lengths*End],Verge[K+1][1]);
                J.Fan(Id,Cut,Run*(2.*End-1.),Timber);
            }
        }

        // Every course is one skin of seven tiles, or of eight where the joints are
        // staggered. A tile is arched between its joints, and its hem hangs down like the
        // rim of a shell. The shade of each runs on into the next, and both down the slope.
        // Every hem reaches over whatever lies below it, and the lowest over the eave.
        constexpr int Lanes=7,Fine=4;
        static constexpr double Rim4[]={-6.,5.,9.,5.},Arch4[]={-2.4,1.2,2.4,1.2};
        for(int Row=0;Row<Courses;++Row)
        {
            const int Shift=Row%2?Fine/2:0,Count=Lanes+Row%2;
            double Tint[Lanes+1];
            for(int Lane=0;Lane<Count;++Lane)Tint[Lane]=Grain.FRandRange(.87f,1.14f);
            const double From=double(Row)/Courses,To=(Row+1.)/Courses,Sink=Row || Leg?3.:6.5;
            J.Weave(Id,3,Lanes*Fine,[&](int Line,int Col)
                {
                    const int Phase=(Col+Shift)%Fine;
                    const double Hem=From-(Rim4[Phase]+Sink)/Length,Lap=Line==0?-1.2:Line==1?5.4+Arch4[Phase]:Line==2?3.2+Arch4[Phase]:.8+.6*Arch4[Phase];
                    const double T=Line==0?Hem:Line==1?Hem+1.6/Length:Line==2?(From+To)*.5:To+7./Length;
                    return Over(918.*Col/(Lanes*Fine)-459.,FMath::Lerp(Y0,Y1,T),Lap);
                },
                [&](int Line,int Col)
                {
                    static constexpr double Light[]={.55,1.16,1.,.74};
                    const int Lane=(Col+Shift)/Fine;
                    const double Own=Tint[FMath::Min(Lane,Count-1)];
                    const double Shade=(Col+Shift)%Fine?Own:.43*(Own+Tint[FMath::Max(Lane-1,0)]);
                    return Lit(Mix(Low,High,float((Row+.5*FMath::Max(Line-1,0))/Courses)),Light[Line]*Shade);
                },V(0,0,1));
        }
    };
    const int Apron=J.Panel(Part::Roof),Flank=J.Panel(Part::Roof),Shoulder=J.Panel(Part::Roof),Crest=J.Panel(Part::Roof);
    J.Rest(Apron,{SouthF,SouthB});
    J.Rest(Flank,{GableF,GableB});
    J.Rest(Shoulder,{GableF,GableB});
    J.Rest(Crest,{CurtainF,CurtainB,GableF,GableB});
    const Dab Shoal=Mix(Deep,Body,.5f);
    Roofing(Apron,0,2,Deep,Shoal);
    Roofing(Flank,1,3,Shoal,Body);
    Roofing(Shoulder,2,3,Body,Shine);
    Roofing(Crest,3,2,Shine,Foam);
    Roofing(Crest,4,1,Foam,Foam);
    // A brass roll runs along the eave and past the ends of both verge boards.
    J.Thrown(Apron,V(0,-654,251),{{-470.,0.,Tarnish},{-469.,8.4,Brass},{-466.,10.4,Polish},{-461.,8.8,Brass},{461.,8.8,Brass},{466.,10.4,Polish},{469.,8.4,Brass},{470.,0.,Tarnish}},10,Forward);
    // The foam curls over the lip in one skin and runs out into ten fingers, round at their
    // tips and parted by keen notches. The longest leaves more than 300 cm over the deck. Glass
    // floats hang between them.
    const V Lip(0,Swell[5].X,Swell[5].Y);
    constexpr int Fingers=10,Steps=6;
    auto Drip=[&](int Col)
    {
        static constexpr double Fall[]={0.,.5,.87,1.,.87,.5};
        const double Long=24.+15.*((Col/Steps*2+Seed)%3);
        return FMath::Max(2.,Fall[Col%Steps]*Long);
    };
    const Dab Wet=Mix(Foam,Shine,.5f);
    J.Weave(Crest,5,Steps*Fingers,[&](int Line,int Col)
        {
            // From the glaze over the curl, down to the tips and up again behind them.
            static constexpr double Curve[][2]={{-15.,6.6},{-3.,9.4},{8.,4.},{12.,-6.},{7.,-12.},{-8.,-11.}};
            const double Long=Drip(Col),Tail=Line==4?Long:Line==5?.3*Long:0.;
            return Lip+V(924.*Col/(Steps*Fingers)-462.,Curve[Line][0]-(Line==4?.07*Long:0.),Curve[Line][1]-Tail);
        },
        [&](int Line,int Col){return Line<4?Lit(Foam,Line?1.04:.94):Lit(Wet,Line==5?.7:Col%Steps==Steps/2?1.1:.96);},V(0,1,0));
    static constexpr double Cords[]={-368,-184,0,184,368};
    for(int I=0;I<5;++I)
    {
        const double R=Grain.FRandRange(12.f,18.f),Drop=Grain.FRandRange(40.f,92.f);
        const V Knot=Lip+V(Cords[I],-6,-12),Heart=Knot-V(0,0,Drop+R);
        // The cord ends in a hood that is lashed over the glass. The seal hangs down.
        J.Stick(Crest,Knot,Heart+V(0,0,1.2*R),1.6,1.6,Timber,3);
        J.Thrown(Crest,Heart,{{.82*R,.52*R,Lit(Timber,.8)},{1.03*R,.3*R,Timber},{1.3*R,1.9,Lit(Timber,1.2)}},8);
        J.Blown(Crest,Heart,V(R),V(.3*cos(2.4*I+Seed),.3*sin(2.4*I+Seed),-1),Floats[(I*3+Seed)%4],12);
    }
    // A shell closes the wave at each end. It winds one turn and a half into a brass eye,
    // and thins and deepens in colour all the way. Its lengths are shortest on the outer coil,
    // which shows against the sky.
    for(double S:{-1.,1.})
    {
        constexpr int Turns=24;
        const V Eye=Lip+V(465.*S,-4,-57);
        TArray<FGirth,TInlineAllocator<Turns+2>> Shell;
        for(int K=-1;K<=Turns;++K)
        {
            const double U=FMath::Pow(FMath::Max(double(K)/Turns,0.),1.2),Angle=10.2*U-(K<0?.45:.35),R=57.*FMath::Pow(1.-.96*U,.75),Gauge=K<0?0.:10.5-7.*U;
            Shell.Add({Eye+V(0,R*sin(Angle),R*cos(Angle)),1.1*Gauge,Gauge,Mix(Foam,Shine,float(.85*U))});
        }
        J.Grown(Crest,Shell,V::ForwardVector,7);
        J.Bead(Crest,Eye,V(9),Polish);
    }

    // Waist-high balustrades, open only where the landing joins the deck.
    const int GuardF=J.Panel(Part::Glass,110),GuardB=J.Panel(Part::Glass,110);
    J.Rest(GuardF,{DeckF});
    J.Rest(GuardB,{DeckB});
    // The rail is let into weathered posts. Two runs that meet share the post on their
    // corner, and Shared names the end that finds it already standing.
    auto Guard=[&](int Id,double Angle,V Foot,double Half,double Shared)
    {
        const Q Face=Yawed(Angle);
        J.Core(Id,Foot+V(0,0,43),V(7,Half,43),Rime,Face);
        J.Slab(Id,Foot+V(0,0,88),V(12,Half+1.,5),2.4,Timber,Face);
        for(double S:{-1.,0.,1.})
            if(S*Shared<.5)J.Slab(Id,Foot+Face.GetAxisY()*(S*(Half-9.))+V(0,0,47.5),V(13.4,11,48.5),2.8,Basalt,Face);
    };
    Guard(GuardF,0.,V(405,285,300),229.,0.);
    Guard(GuardF,UE_DOUBLE_HALF_PI,V(148,505,300),248.,-1.);
    Guard(GuardB,UE_DOUBLE_PI,V(-405,380,300),324.,0.);
    Guard(GuardB,UE_DOUBLE_HALF_PI,V(-249,696,300),149.,1.);
    J.Crystal(GuardF,V(405,505,394),12.,56.,Prism,Gleam);
    J.Crystal(GuardB,V(-405,696,394),12.,56.,Prism,Gleam);

    // A long prism lies on the deck as low cover and lights the room below.
    const int Skylight=J.Panel(Part::Glass);
    J.Rest(Skylight,{DeckF});
    J.Bulk(Skylight,V(130,420,326),V(88,35,26));
    J.Slab(Skylight,V(130,420,306),V(88,35,7),2.,Basalt);
    J.Pane(Skylight,V(46,389,313),V(214,389,313),V(214,420,356),V(46,420,356),Prism,Gleam);
    J.Pane(Skylight,V(214,451,313),V(46,451,313),V(46,420,356),V(214,420,356),Prism,Gleam);
    for(double S:{-1.,1.})J.Shard(Skylight,V(130.+84.*S,389,313),V(130.+84.*S,451,313),V(130.+84.*S,420,356),V(S,0,0),Prism,Gleam);
    J.Pane(Skylight,V(50,448,277.4),V(210,448,277.4),V(210,392,277.4),V(50,392,277.4),Gleam);

    // Shop awning on two braces from the walls beside the door. Its hem is 247
    // above the step.
    const int Awning=J.Panel(Part::Timber,90);
    J.Rest(Awning,{FrontS,FrontN});
    const Q Fall(V::RightVector,.234);
    const V Hang(502,160,284);
    J.Bulk(Awning,Hang,V(86,130,4),Fall);
    // The cloth sags a little within the slab that carries. It is one skin of five stripes,
    // each with seams of its own, which turns over the front rail into a scalloped hem.
    J.Weave(Awning,24,5,[&](int Line,int Col)
        {
            const double U=(Line%5)*.25,Y=52.*(Line/5+U)-130.,X=FMath::Min(172.*Col/3.,172.)-86.;
            const V Taut=Hang+Fall.RotateVector(V(X,Y,4.-3.*sin(UE_DOUBLE_PI*(X+86.)/172.)));
            return Col<4?Taut:Col==4?Taut+V(1.8,0,-3):Taut+V(1.2,0,-11.-9.5*sin(UE_DOUBLE_PI*U));
        },
        [&](int Line,int Col)
        {
            static constexpr double Light[]={.8,1.,1.04,1.1,1.,.86};
            return Lit((Line/5)%2?Cloth:Salt,Light[Col]);
        },V(0,0,1));
    for(double S:{-1.,1.})J.Stick(Awning,V(411.5,160.+S*122.,205.8),V(583,160.+S*122.,262.8),5.4,3.4,Timber,8);
    J.Thrown(Awning,V(583,160,263.6),{{-133.,0.,Timber},{-132.,3.4,Timber},{132.,3.4,Timber},{133.,0.,Timber}},8,Q::FindBetweenNormals(V::UpVector,V::RightVector));

    // Blowing bench with two irons and a hot gather.
    const int Bench=J.Panel(Part::Prop);
    J.Bulk(Bench,V(-110,-430,39),V(72,32,41));
    J.Slab(Bench,V(-110,-430,75),V(74,34,5),2.,Board);
    J.Lay(Bench,V(-110,-430,24),V(56,24,3),Timber);
    for(double S:{-1.,1.})J.Lay(Bench,V(-110.+58.*S,-430,35),V(6,28,36),Timber);
    // Blowing irons are hollow, and so are these. The second one leans over the first.
    J.Stick(Bench,V(-172,-442,82.6),V(-60,-419.2,82.6),2.6,2.4,Iron);
    J.Stick(Bench,V(-160,-422,82.4),V(-76,-446,96),2.4,2.8,Brass);
    // The gather hangs on the first like a pear and has sagged onto the bench.
    const FGirth Gather[]={{V(-69.8,-421.2,82.6),2.2,2.2,Lit(Ember,.6)},{V(-63,-419.8,83.4),4.4,4.2,Lit(Ember,.8)},{V(-56,-418.4,86.6),8.2,7.8,Ember},
        {V(-50,-417.2,88),9.4,9.,Lit(Ember,1.08)},{V(-44.6,-416.1,87.6),7.2,6.8,Lit(Ember,1.1)},{V(-41,-415.4,87),0.,0.,Lit(Ember,1.1)}};
    J.Grown(Bench,Gather,V(-.2,.98,0),12);
    J.Blown(Bench,V(-148,-452,93),V(12,12,14),V(-.35,.5,.8),Floats[(Seed+1u)%4],16);
    const int Crates=J.Panel(Part::Prop);
    J.Core(Crates,V(20,441,40),V(56,34,42),Leaf);
    for(double S:{-1.,1.})J.Lay(Crates,V(20.+32.*S,441,41),V(5,36,43),Timber);
    J.Core(Crates,V(114,444,25),V(32,29,27),Cloth,Yawed(.16));

    // Barrow stair. The landing at its head is part of the rear deck.
    const int Climb=Kit.Stairs(J.Flip(V(300,610,0)),UE_DOUBLE_PI*J.Hand,400.,300.,180.,Board,Basalt);
    for(double Y:{527.,693.})
    {
        J.Slab(Climb,V(305,Y,36),V(8.6,8.6,42),2.4,Basalt);
        J.Crystal(Climb,V(305,Y,77),9.,34.,Prism,Gleam);
    }

    // Brine pans with raked salt, beside the low wall or out by the street.
    // Either place is 400 cm or more from every door and stair approach.
    const int Pans=J.Panel(Part::Prop,120);
    const V Yard=PansAhead?V(700,-520,0):V(-20,-850,0);
    const Q Lie=Yawed(PansAhead?UE_DOUBLE_HALF_PI:0.);
    auto Plot=[&](double X,double Y,double Z){return Yard+Lie.RotateVector(V(X,Y,Z));};
    J.Bulk(Pans,Plot(0,0,1),V(220,80,8),Lie);
    J.Slab(Pans,Plot(0,0,1),V(220,80,8),2.6,Basalt,Lie);
    for(double S:{-1.,1.})
        J.Pane(Pans,Plot(S*108.-98.,-68,9.6),Plot(S*108.+98.,-68,9.6),Plot(S*108.+98.,68,9.6),Plot(S*108.-98.,68,9.6),Prism,Gleam);
    J.Bulk(Pans,Plot(-150,6,42),V(36,36,42),Lie);
    // Raked salt slumps while it drains. Both heaps are blunt and lean a little, and rills run
    // down them. On the side that Open names some of the salt has slid. It left an edge, and a
    // hollow under that, and lies in a fan at the foot. Every row has its reach and its height,
    // what a slide does to either of them, and how far it is rilled, all as shares of the
    // whole. Then follow how wet it is and how light.
    static constexpr double Slump[][7]={{1.05,-.022,.13,0.,.25,1.,.82},{.985,.03,.14,0.,.5,.8,.9},{.86,.115,.12,0.,.9,.4,.97},{.735,.25,-.01,0.,1.,.12,1.},
        {.57,.42,-.15,0.,1.,0.,1.},{.415,.595,-.155,.06,.9,0.,1.02},{.272,.765,0.,-.035,.6,0.,1.06},{.247,.8,0.,-.045,.5,0.,1.05},
        {.14,.92,0.,0.,.2,0.,1.07},{0.,1.,0.,0.,0.,0.,1.08}};
    auto Heap=[&](V Foot,double Wide,double Tall,FVector2D Lean,double Open,double Slide,int Cols)
    {
        constexpr int Last=UE_ARRAY_COUNT(Slump)-1;
        auto Way=[&](int Col){return -Col*UE_DOUBLE_TWO_PI/Cols;};
        auto Slid=[&](int Col){return Slide*FMath::SmoothStep(.7,.94,cos(Way(Col)-Open));};
        auto Rill=[&](int Row,int Col){return Slump[Row][4]*(.03*sin(2.5*Col+Wide)+.022*sin(4.1*Col+Open));};
        J.Weave(Pans,Last,Cols,[&](int Row,int Col)
            {
                const double* Here=Slump[Row];
                const double A=Way(Col),Up=Here[1]+Slid(Col)*Here[3];
                const double Reach=Wide*(Here[0]+Slid(Col)*Here[2])*(1.+.05*sin(2.*A)+.035*sin(3.*A+.8)+Rill(Row,Col));
                return Plot(Foot.X+Wide*Lean.X*Up+Reach*cos(A),Foot.Y+Wide*Lean.Y*Up+Reach*sin(A),Foot.Z+Tall*Up);
            },
            [&](int Row,int Col)
            {
                // What lay deeper is still damp.
                const double* Here=Slump[Row];
                const double Damp=Row==4 || Row==5?Slid(Col):0.;
                return Lit(Mix(Salt,Rime,float(Here[5]+.4*Damp)),Here[6]*(1.-.1*Damp)*(1.+1.6*Rill(Row,Col)));
            });
    };
    // The rake leans on the large one, so that one is whole there.
    Heap(V(-150,6,8),66.,92.,{.06,-.02},-1.83,1.,22);
    Heap(V(-62,-28,8),38.5,46.,{0.,-.12},-.5,.6,16);
    // A few lumps rolled on.
    static constexpr double Lumps[][3]={{-114.5,-55.5,4.6},{-211.,-55.,5.4},{-70.,-74.,3.4}};
    for(const auto& Each:Lumps)
        J.Thrown(Pans,Plot(Each[0],Each[1],9.),{{-1.5,Each[2],Rime},{.5*Each[2],.94*Each[2],Salt},{1.2*Each[2],0.,Lit(Salt,1.05)}},6,Q(V::ForwardVector,.04*Each[2]));
    J.Stick(Pans,Plot(46,-54,13),Plot(-136,2,79),2.8,2.3,Timber);
    J.Slab(Pans,Plot(46,-54,13),V(5,30,4),1.4,Timber,Lie);
    J.Crystal(Pans,Plot(192,50,6),16.,82.,Prism,Gleam,Lie*Q(V::ForwardVector,-.22));
    J.Crystal(Pans,Plot(204,16,6),11.,50.,Prism,Gleam,Lie*Q(V::ForwardVector,.3));

    // Everyday things. They are only seen. Each hangs on a wall or lies on a block that stood
    // there before, belongs to that panel and goes when it goes. None of them draws a number:
    // what differs from one house to the next is counted off the seed.
    {
        static constexpr uint32 Frits[]={0x2f5fd0,0x2fae8c,0xd8405f,0xf2a23a,0x8a63d2,0xeef2ea};
        const Dab Cork(0xb98a5c,.9f),Chalk(0xe9efe6,.95f),Straw(0xe0c06a,.95f);
        const Q Inward=Facing(UE_DOUBLE_HALF_PI);
        // Over the blowing bench the south wall keeps what the gaffer reaches for. Jars of
        // frit stand on a shelf, ground glass of one colour in each, under a cork.
        J.Slab(SouthB,V(-78,-476.5,170),V(64,9,2.2),1.,Board);
        for(double X:{-128.,-28.})J.Lay(SouthB,V(X,-479.5,162.8),V(2.4,5.6,5),Timber);
        for(int I=0;I<4;++I)
        {
            const Dab Frit(Frits[(I*5u+Seed)%6u],.46f,0.f,.07f);
            const double R=5.6+1.3*((I+Seed)%3u),Tall=13.+3.5*((I*2u+Seed/2u)%3u);
            J.Thrown(SouthB,V(-124.+30.*I,-476,172.2),{{0.,R,Lit(Frit,.72)},{Tall*.72,R,Lit(Frit,1.08)},{Tall*.9,R*.6,Lit(Frit,.86)},
                {Tall*.9,R*.6,Cork},{Tall+2.4,R*.56,Cork},{Tall+2.8,0.,Lit(Cork,1.16)}},7);
        }
        // Under it runs an iron rail, where the jacks and the charred paddle trade places.
        const double Jacks=Seed%2u?-52.:-112.,Paddle=Seed%2u?-108.:-48.;
        J.Stick(SouthB,V(-140,-480.5,132),V(-20,-480.5,132),1.3,1.3,Iron,5);
        for(double X:{-140.,-20.})J.Lay(SouthB,V(X,-482.5,132),V(1.7,3,1.9),Iron);
        for(double S:{-1.,1.})J.Stick(SouthB,V(Jacks+1.3*S,-481.6,134),V(Jacks+5.*S,-481.6,96),1.2,.7,Iron,4);
        J.Lay(SouthB,V(Jacks,-481.6,134.6),V(2.8,1.4,1.4),Iron);
        J.Lay(SouthB,V(Paddle,-482.2,120),V(1.8,1.3,10),Board);
        J.Lay(SouthB,V(Paddle,-482.2,102),V(7.5,1.3,10),Board);
        J.Lay(SouthB,V(Paddle,-482.1,93.2),V(7.7,1.5,1.8),Lit(Timber,.5));
        // Above the jars hangs a slate with the float that is on order and a stroke for each
        // one blown, and beside it a proof of every glaze on this roof.
        J.Lay(SouthB,V(-116,-484,218),V(22,1.2,15),Basalt);
        for(double Z:{202.,234.})J.Lay(SouthB,V(-116,-483.6,Z),V(23.6,1.8,1.5),Timber);
        J.Thrown(SouthB,V(-125,-482.7,218),{{0.,8.6,Chalk},{0.,7.3,Chalk}},10,Inward);
        for(uint32 I=0;I<2u+Seed%4u;++I)
        {
            const double X=-110.+3.6*I;
            J.Facet(SouthB,V(X-.5,-482.7,211),V(X+.5,-482.7,211),V(X+1.5,-482.7,225),V(X+.5,-482.7,225),V(0,1,0),Chalk,Chalk);
        }
        const Dab* Proofs[]={&Deep,&Body,&Shine,&Prism};
        J.Lay(SouthB,V(-46,-484,218),V(31,1.2,9),Timber);
        for(int I=0;I<4;++I)
            J.Thrown(SouthB,V(-68.+14.6*I,-482.8,218),{{0.,5.4,Lit(*Proofs[I],.7)},{1.9,4.,*Proofs[I]},{2.7,0.,Lit(*Proofs[I],1.16)}},7,Inward);

        // By the yard door hang the oilskin and the sou'wester, and three floats that wait
        // for the boat. The coat lies close to the wall at both sides and swells between.
        J.Lay(BackN,V(-383.6,104,207),V(1.6,50,4.4),Timber);
        for(double Y:{70.,104.,138.})J.Thrown(BackN,V(-383,Y,208),{{0.,1.7,Timber},{9.,2.3,Timber},{10.,0.,Lit(Timber,1.2)}},5,Forward);
        J.Weave(BackN,3,4,[&](int Line,int Col)
            {
                static constexpr double Cut[][3]={{205.,6.,.45},{196.,17.,1.},{152.,18.5,.86},{121.,21.,.74}},Belly[]={.3,5.2,7.6,5.2,.3};
                return V(-385.+Cut[Line][2]*Belly[Col],70.+Cut[Line][1]*(.5*Col-1.),Cut[Line][0]-(Col%2?0.:1.6*Line));
            },
            [&](int Line,int Col){return Lit(Cloth,(Col%2?1.06:.86)-.05*Line);},V(1,0,0));
        J.Thrown(BackN,V(-385,104,204),{{.4,13.2,Lit(Cloth,.66)},{2.6,7.6,Lit(Cloth,.9)},{9.5,6.4,Cloth},{13.,0.,Lit(Cloth,1.1)}},8,Forward);
        J.Stick(BackN,V(-378,138,209),V(-375.5,138,186),.7,.7,Timber,3);
        J.Bead(BackN,V(-374,133,176),V(10),Floats[(Seed+2u)%4u],8);
        J.Bead(BackN,V(-376,145,162),V(8),Floats[(Seed+3u)%4u],6);
        J.Bead(BackN,V(-375,132,152),V(7),Floats[Seed%4u],6);

        // Straw lies on the open crate, with the floats that go in next.
        J.Thrown(Crates,V(20,441,82),{{-.5,22.,Lit(Straw,.7)},{4.,18.,Straw},{6.4,0.,Lit(Straw,1.1)}},9);
        J.Bead(Crates,V(14,438,92.5),V(11),Floats[(Seed+1u)%4u],8);
        J.Bead(Crates,V(31,449,90.5),V(8.5),Floats[(Seed+3u)%4u],6);

        // The trade hangs over the street from the wall plate, clear of every head: a flask
        // of the house's own glass, tall on one house and stout on the next.
        const V Arm(415,-64,268);
        const double Squat=(Seed/2u)%2u?.74:1.,Stout=(Seed/2u)%2u?1.2:1.;
        J.Stick(FrontS,Arm-V(3,0,0),Arm+V(62,0,0),2.4,1.8,Iron,6);
        J.Stick(FrontS,Arm-V(3,0,31),Arm+V(41,0,-2),1.7,1.5,Iron,5);
        J.Thrown(FrontS,Arm+V(61,0,0),{{0.,1.8,Iron},{2.2,3.3,Lit(Iron,1.3)},{5.,2.4,Iron},{6.4,0.,Iron}},6,Forward);
        J.Stick(FrontS,Arm+V(46,0,1),Arm+V(46,0,-10),.9,.9,Iron,4);
        J.Thrown(FrontS,Arm+V(46,0,-9.6-50.4*Squat),{{0.,0.,Lit(Prism,.7)},{2.5*Squat,8.*Stout,Lit(Prism,.82)},{11.*Squat,14.6*Stout,Prism},
            {22.*Squat,15.6*Stout,Lit(Gleam,.9)},{32.*Squat,10.4*Stout,Gleam},{39.*Squat,5.*Stout,Lit(Gleam,1.1)},{46.*Squat,4.2,Gleam},
            {46.*Squat,4.2,Brass},{47.6*Squat,6.,Polish},{49.6*Squat,5.,Brass},{50.4*Squat,0.,Tarnish}},8);
    }

    // One socket and one route per room, in the same order. A 38 cm capsule
    // keeps at least 40 cm of clear air to each block beside these lines. The
    // tightest point is the landing rail, 79 from the centreline.
    J.Chest(V(-310,-405,0),UE_DOUBLE_HALF_PI);
    J.Walk({V(-1150,-130,0),V(-400,-130,0),V(-300,-130,0),V(-300,-262,0)});
    J.Chest(V(-300,385,0),0.);
    J.Walk({V(1200,160,0),V(400,160,0),V(100,200,0),V(-152,385,0)});
    J.Chest(V(320,415,300),-UE_DOUBLE_HALF_PI,DeckF);
    J.Walk({V(900,610,0),V(300,610,0),V(-100,610,300),V(-205,610,300),V(-205,440,300),V(-60,270,300),V(320,270,300)});
    J.Chest(V(310,-52,300),UE_DOUBLE_PI,Gallery);
    J.Walk({V(900,610,0),V(300,610,0),V(-100,610,300),V(-205,610,300),V(-205,440,300),V(-90,200,300),
            V(-90,-52,300),V(162,-52,300)});
}

// Moon Steps. Eight walls make the stem and eight petals make the cap. The
// front petal lifts like an eyelid over a balcony, whose floor is the porch
// roof. Petal K stands on wall K, so a breach below opens the cap above it.
//
// Wall centres are 460 from the middle and the room inside is 886 across.
// Moon gates face the street and the marsh, 220 wide and 250 high. The stair
// rises 300 in 400 through an open well on the +Y side.
static void Mooncap(FNightBuild& Kit,uint32 Seed)
{
    struct FGlow {uint32 Hem,Crown,Spot,Gill,Vein,Flesh,Root,Cloth;};
    static constexpr FGlow Glows[]={
        {0x45287f,0xab55c8,0xa9f3ff,0x53dbe0,0x6d52d6,0xf3e4ec,0x8a74a6,0xf4a94c},
        {0x213a84,0x5597dc,0xffe9ab,0xa78cfb,0x4a5fcf,0xe9e7f5,0x6c7dae,0xec6a7e},
        {0x70295f,0xe46d95,0xfff1c6,0xf392d2,0x8d4dc2,0xf9e6da,0xa27a93,0x43aaa3},
        {0x1f4a66,0x43ab9f,0xe4bdff,0x93f0b8,0x4581bb,0xecf1e4,0x7b93a0,0xe78d50}};
    const FGlow& Glow=Glows[Seed%UE_ARRAY_COUNT(Glows)];
    const FJoiner J{Kit,(Seed+Seed/4u)%2u?-1.:1.};
    FRandomStream Plan(int32(Seed*6151u+919u)),Grain(int32(Seed*98317u+35u));
    const double Brink=Plan.FRandRange(744.f,772.f),Swell=Plan.FRandRange(0.f,44.f);
    const bool StepsAhead=Plan.FRand()<.5f;
    const double Wane=Plan.FRand()<.5f?-1.:1.;
    const int Finial=int((Seed+Seed/3u)%3u);
    constexpr double Arc=UE_DOUBLE_PI*.25,Wall=2./3.;

    const Dab Flesh(Glow.Flesh,.88f),Root(Glow.Root,.9f),Hem(Glow.Hem,.42f,.05f,.02f),Dome(Glow.Crown,.4f,.05f,.06f);
    const Dab Vein(Glow.Vein,.6f,0.f,.16f),GillDim(Glow.Vein,.6f,0.f,.2f),GillLit(Glow.Gill,.5f,0.f,.68f);
    const Dab Halo(Glow.Spot,.5f,0.f,.3f),Spot(Glow.Spot,.36f,0.f,.8f),Cloth(Glow.Cloth,.84f);
    const Dab Bark(0x4a2f50,.8f),Plank(0xb58c8f,.84f),Dull(0xa07a82,.86f),Moss(0x4d6470,.95f);
    const Dab Amber(0xffbf68,.34f,.05f,1.f),Dusk(0x3b2c63,.6f),Gold(0xeeb65c,.36f,.45f,.08f);

    // Radius and height from hem to crown, measured on the flat of a petal.
    // The hem clears 258 at its lowest corner and the lid 240 over the balcony.
    const FVector2D Brim[]={{Brink,300.},{Brink-40.,373.},{Brink-122.,452.},{Brink-206.,520.},{470.,574.},
                            {310.,634.+Swell*.6},{150.,670.+Swell}};
    const FVector2D Lid[]={{Brink+34.,574.},{Brink+12.,596.},{Brink-74.,612.},{Brink-182.,621.},{470.,628.},
                           {310.,650.+Swell*.6},{150.,670.+Swell}};
    // U crosses one petal and T climbs it. T=2/3 is directly over the wall.
    auto Cap=[&](int K,double U,double T)
    {
        const FVector2D* Row=K==0?Lid:Brim;
        const double F=FMath::Clamp(T,0.,1.)*6.;
        const int I=FMath::Min(int(F),5);
        const FVector2D P=FMath::Lerp(Row[I],Row[I+1],F-I);
        const double E=2.*U-1.;
        return Polar(Arc*(K+U-.5),P.X*(1.014+.05*E*E),P.Y-20.*E*E*FMath::Cube(1.-FMath::Clamp(T,0.,1.)));
    };
    auto Under=[&](int K,double U,double T)
    {
        const bool Eave=T<Wall;
        const V A=Cap(K,U,Eave?0.:Wall),B=Cap(K,U,Eave?Wall:1.);
        return FMath::Lerp(A,B,Eave?T/Wall:(T-Wall)/(1.-Wall))-V(0,0,22);
    };
    // The high lip shades the porch. Above the wall its two edges meet
    // adjacent petals. Leave that lip at full height, so the top of
    // the door stays covered. Roll the inner edge of each neighbour up
    // to meet it. The first strip wraps steeply at the eave and widens
    // into a shallow shoulder up on the roof.
    // Cap and Under remain the original profiles for gameplay collision.
    auto Shoulder=[&](int K,double U,double T)
    {
        if(K!=1 && K!=7)return 0.;
        const double Width=FMath::Lerp(.155,.415,FMath::SmoothStep(.16,Wall,T));
        return 1.-FMath::SmoothStep(0.,Width,K==1?U:1.-U);
    };
    auto Lining=[&](int K,double U,double T)
    {
        const double Fold=Shoulder(K,U,T);
        const double Slope=T<Wall?T/Wall:(1.-T)/(1.-Wall);
        return Under(K,U,T)+V(0,0,(Lid[4].Y-Brim[4].Y)*Fold*Slope);
    };
    auto Glaze=[&](int K,double U,double T)
    {
        const double F=FMath::Clamp(T,0.,1.)*6.;
        const int I=FMath::Min(int(F),5);
        const double A=F-I,B=1.-A,E=2.*U-1.;
        const auto Sample=[&](const FVector2D* Row)
        {
            const auto Lean=[&](int N)
            {
                return (Row[FMath::Min(N+1,6)]-Row[FMath::Max(N-1,0)])*(N==0 || N==6?1.:.5);
            };
            return Row[I]*(B*B*(1.+2.*A))+Lean(I)*(A*B*B)-Lean(I+1)*(A*A*B)+Row[I+1]*(A*A*(1.+2.*B));
        };
        const double Fold=Shoulder(K,U,T);
        FVector2D P=Sample(K==0?Lid:Brim);
        if(Fold>0.)P=FMath::Lerp(P,Sample(Lid),Fold);
        return Polar(Arc*(K+U-.5),P.X*(1.014+.05*E*E),P.Y-20.*E*E*FMath::Cube(1.-FMath::Clamp(T,0.,1.)));
    };
    // The hem rolls under in three steps and hangs no lower than 22 below the rim.
    auto Cuff=[&](int K,double U,int Step)
    {
        static constexpr double Roll[][2]={{-9.,-20.5},{0.,-22.},{5.5,-12.}};
        return Glaze(K,U,0.)+Polar(Arc*(K+U-.5),Roll[Step][0],Roll[Step][1]);
    };
    // The underside runs straight from there to the wall, and on to the crown.
    auto Below=[&](int K,double U,double T)
    {
        return T<Wall?FMath::Lerp(Cuff(K,U,0),Lining(K,U,Wall),T/Wall):Lining(K,U,T);
    };
    // A small cap on a stem. The stem is thin and gets by with half as many corners, and
    // ends just inside the cap.
    auto Sprout=[&](int Id,V Foot,double Tall,double Radius,const Dab& Shade,int Sides=11)
    {
        J.Thrown(Id,Foot,{{0.,Radius*.3,Lit(Flesh,.72)},{Tall-1.5,Radius*.2,Flesh}},FMath::Max(6,Sides/2));
        J.Thrown(Id,Foot,{{Tall-2.,Radius*.15,Flesh},{Tall-3.,Radius*.94,Lit(Shade,.62)},{Tall+Radius*.12,Radius,Shade},
                          {Tall+Radius*.52,Radius*.66,Shade},{Tall+Radius*.8,0.,Lit(Shade,1.12)}},Sides);
    };
    // How much of a turn shows of round work that stands half inside a wall.
    constexpr double Exposed=1.09*UE_DOUBLE_PI;

    // The moss floor, its rug, the marsh doorstep and the porch boards are flush
    // paint on the terrain. No wall, stair or post takes them along.
    const int Ground=Kit.Paving();

    int Stem[8],Petal[8];
    for(int K=0;K<8;++K)
    {
        const bool Gate=K%4==0;
        const int Id=J.Panel(Gate?Part::Masonry:Part::Timber,Gate?0:190);
        Stem[K]=Id;
        const Q Face=Yawed(Arc*K);
        auto At=[&](double X,double Y,double Z){return Face.RotateVector(V(X,Y,Z));};
        // Each wall owns the rib that hides its far corner.
        J.Thrown(Id,Polar(Arc*(K+.5),504.,0.),{{-6.,33.,Lit(Root,.84)},{14.,27.,Root},{48.,21.,Mix(Root,Flesh,.35f)},{116.,18.,Mix(Root,Flesh,.75f)},{552.,14.,Flesh}},8,Yawed(Arc*(K+.5)),Exposed);
        if(Gate)
        {
            // Wall tops finish inside the thickness of the cap or its lid.
            const double Top=K==0?610.:560.;
            constexpr int Spans=6,Turns=14;
            for(double S:{-1.,1.})
            {
                J.Core(Id,At(460,S*154.,(Top-24.)*.5),V(17,44,(Top+24.)*.5),Flesh,Face);
                // Spandrels round the head of the doorway, with a smooth soffit.
                // They stay above 183, clear of a capsule walking anywhere
                // between the jambs.
                auto Bend=[&](double X,int I)
                {
                    const double A=FMath::Lerp(.4436,1.3265,double(I)/Spans);
                    return At(X,S*124.*cos(A),130.+124.*sin(A));
                };
                for(double X:{443.5,478.})
                {
                    V Cut[Spans+2];
                    Cut[0]=At(X,S*112.,252);
                    for(int I=0;I<=Spans;++I)Cut[I+1]=Bend(X,I);
                    J.Fan(Id,Cut,At(X>460.?1.:-1.,0,0),Flesh);
                }
                J.Weave(Id,Spans,1,[&](int Line,int Col){return Bend(Col?478.:443.5,Line);},[&](int,int){return Root;},At(0,-S,0));
            }
            // One round moulding climbs a jamb, bends about the moon and comes down the other.
            J.Weave(Id,Turns+2,5,[&](int Line,int Col)
                {
                    static constexpr double Round[][2]={{-10.,-2.},{-8.6,7.},{-3.4,12.},{3.4,12.},{8.6,7.},{10.,-2.}};
                    const double A=UE_DOUBLE_PI*FMath::Clamp(Line-1,0,Turns)/Turns,R=124.+Round[Col][0];
                    return At(478.+Round[Col][1],R*cos(A),Line==0 || Line==Turns+2?-4.:130.+R*sin(A));
                },
                [&](int,int Col)
                {
                    static constexpr double Light[]={.7,1.,1.24,1.24,1.,.7};
                    return Lit(Bark,Light[Col]);
                },At(1,0,0));
            if(K==0)
            {
                // The lintel's top is the balcony threshold. Both door leaves
                // are folded flat against the jambs. Each is a cloth panel let
                // into a mitred frame with one ledge across.
                J.Core(Id,At(460,0,275),V(17,110,25),Bark,Face);
                for(double S:{-1.,1.})
                {
                    J.Facet(Id,At(483,S*165.-25.,12),At(483,S*165.+25.,12),At(483,S*165.+25.,224),At(483,S*165.-25.,224),At(1,0,0),Lit(Cloth,.84),Cloth);
                    J.Casing(Id,At(484,S*165.,118),Face,24.6,105.6,6.4,4.,8.,1.6,Bark);
                    J.Slab(Id,At(484.4,S*165.,118),V(8,24.6,2.4),1.,Bark,Face*Q(V::RightVector,UE_DOUBLE_HALF_PI));
                }
            }
            else
            {
                J.Core(Id,At(460,0,405),V(17,110,155),Flesh,Face);
                J.Pane(Ground,At(440,-110,1.6),At(520,-110,1.6),At(520,110,1.6),At(440,110,1.6),Root);
            }
            continue;
        }
        // A flat block with a swelling skin. The two never part by more than
        // 11 cm above the flared foot. The visible slab stops short of the
        // corners, where the full block would show through that skin.
        J.Bulk(Id,At(460,0,268),V(17,198,292),Face);
        J.Lay(Id,At(456,0,268),V(13,184,292),Flesh,Face);
        J.Sheet(Id,4,5,Root,Flesh,[&](double U,double T)
        {
            const double E=2.*U-1.;
            return Polar(Arc*(K+U-.5),477.*(1.02+.044*E*E)+30.*FMath::Cube(1.-T),552.*T*T-4.);
        });
        // A skirt hangs round the stem. It is one skin, folded over a lip with two soft waves.
        J.Weave(Id,4,12,[&](int Line,int Col)
            {
                static constexpr double Fold[][2]={{0.,288.},{.5,267.5},{1.,255.5},{.52,281.},{0.,295.}};
                const double U=Col/12.,E=2.*U-1.,Ripple=cos(U*UE_DOUBLE_TWO_PI*2.),Out=Fold[Line][0];
                return Polar(Arc*(K+U-.5),FMath::Lerp(484.+20.*E*E,552.+9.*Ripple,Out),Fold[Line][1]+2.*Ripple*Out);
            },
            [&](int Line,int)
            {
                static constexpr float Blush[]={.1f,.55f,1.f,.5f,0.f};
                return Lit(Mix(Flesh,Vein,Blush[Line]),Line<2?.8:1.);
            },At(1,0,0));
        // Moon windows. A round frame and its pane are turned in one piece on
        // either face. A dark limb over the pane leaves an amber crescent.
        const double Disc=K%2?50.:41.,Sill=K%2?152.:166.;
        for(double S:{-1.,1.})
        {
            const Q Look=Facing(Arc*K+(S>0.?0.:UE_DOUBLE_PI));
            const int Sides=S>0.?18:16;
            auto On=[&](double Out,double Y,double Z){return At(S>0.?486.+Out:443.-Out,Y,Z);};
            J.Thrown(Id,On(0.,0.,Sill),{{-4.,Disc+11.,Lit(Bark,.7)},{6.5,Disc+10.,Bark},{10.,Disc+4.6,Lit(Bark,1.28)},{8.,Disc-.4,Lit(Bark,.8)},
                                        {8.,Disc-.4,Lit(Amber,.8)},{9.2,0.,Lit(Amber,1.1)}},Sides,Look);
            J.Thrown(Id,On(10.4,Disc*.24*Wane,Sill+Disc*.12),{{0.,Disc*.72,Dusk},{1.,0.,Lit(Dusk,1.25)}},Sides,Look);
        }
        if(K==5 || K==7)
        {
            J.Lay(Id,At(426,0,228),V(17,86,3),Bark,Face);
            for(int I=0;I<3;++I)
            {
                const double R=Grain.FRandRange(11.f,16.f);
                J.Bead(Id,At(425,-52.+52.*I,231.+R*1.2),V(R,R,R*1.2),I==1?Spot:GillLit);
            }
        }
        if(K!=2)
        {
            // Bracket fungus lights the upper room from half inside the wall.
            J.Thrown(Id,At(441,0,432),{{0.,0.,Spot},{-1.5,27.,Spot},{3.,37.,Mix(GillDim,Spot,.3f)},{10.,28.,GillDim},{16.,0.,Mix(GillDim,Flesh,.4f)}},8,Yawed(Arc*K+UE_DOUBLE_PI),Exposed);
        }
    }
    // Luminous spots sit proud of the glaze along its own normal and round off
    // toward the middle. The skirt is deep enough to stay buried where the cap
    // falls away beneath it.
    auto Dot=[&](int Id,int K,double U,double T,double Radius)
    {
        const V Here=Glaze(K,U,T);
        const V Out=((Glaze(K,U+.02,T)-Glaze(K,U-.02,T))^(Glaze(K,U,T+.02)-Glaze(K,U,T-.02))).GetSafeNormal();
        J.Thrown(Id,Here,{{-14.,Radius,Halo},{1.8,Radius*.995,Halo},
            {4.7,Radius*.935,Mix(Halo,Spot,.42f)},{7.3,Radius*.807,Spot},
            {9.4,Radius*.57,Spot},{11.,0.,Spot}},
            Radius>30.?28:20,Q::FindBetweenNormals(V::UpVector,Out));
    };
    static constexpr double Marks[8][3]={{.5,.37,46},{.34,.36,60},{.66,.56,40},{.38,.4,48},
                                         {.6,.42,62},{.32,.58,38},{.64,.36,54},{.4,.44,50}};
    // Every petal has a shade of its own, and where two of them touch both run
    // into one. A petal is a single skin. It starts at the wall, runs out along
    // the underside, turns round the hem in three steps and climbs to the crown.
    double Tint[8];
    for(double& Each:Tint)Each=Grain.FRandRange(.91f,1.1f);
    // Put extra rings around the shoulders where the flared hem rolls
    // into the crown. Use the very same knots on both sides of every cut.
    static constexpr double Climbs[]={0.,.07,1./6.,.25,1./3.,5./12.,.5,7./12.,2./3.,.75,5./6.,11./12.,1.};
    constexpr int Fine=16,Turned=4,Bands=UE_ARRAY_COUNT(Climbs)-1,Rows=Turned+Bands;
    for(int K=0;K<8;++K)
    {
        const int Id=J.Panel(Part::Roof);
        Petal[K]=Id;
        J.Rest(Id,{Stem[K]});
        const Q Face=Yawed(Arc*K);
        const FVector2D* Row=K==0?Lid:Brim;
        // Two slabs follow the chords, hem to wall and wall to crown. Proud
        // splits the bulge, so along the middle of a petal its glaze and its
        // collider stay within 16 cm. Half is the petal's average half width.
        auto Slab=[&](const FVector2D& Outer,const FVector2D& Inner,double Proud,double Half)
        {
            const FVector2D Drop=Outer-Inner;
            const double Pitch=atan2(-Drop.Y,Drop.X);
            const V Middle((Outer.X+Inner.X)*.5,0,(Outer.Y+Inner.Y)*.5);
            J.Bulk(Id,Face.RotateVector(Middle+V(sin(Pitch),0,cos(Pitch))*(Proud-10.)),
                   V(Drop.Size()*.5,Half,10),Face*Q(V::RightVector,Pitch));
        };
        Slab(Row[0],Row[4],K==0?9.:16.,250.);
        Slab(Row[4],Row[6],7.,165.);
        // The curved skirt flares past the chord at the two corners.
        // Follow its actual outer two facets. Each side owns only its
        // half of the ridge, so a broken petal leaves no invisible ledge.
        for(double S:{0.,1.})for(int I=0;I<2;++I)
        {
            const V Outer=Cap(K,S,I/6.),Inner=Cap(K,S,(I+1)/6.);
            const V EdgeVector=Outer-Inner;
            const double Pitch=atan2(-EdgeVector.Z,EdgeVector.Size2D());
            const Q Rim=Yawed(Arc*(K+S-.5))*Q(V::RightVector,Pitch);
            const V Offset=Rim.RotateVector(V(0,S>.5?-35.:35.,-6.));
            J.Bulk(Id,(Outer+Inner)*.5+Offset,V(.5*EdgeVector.Size()+1.,35,10),Rim);
        }
        const int First=J.Weave(Id,Rows,Fine,[&](int Line,int Col)
            {
                const double U=double(Col)/Fine;
                return Line==0?Lining(K,U,Wall):Line<Turned?Cuff(K,U,Line-1):Glaze(K,U,Climbs[Line-Turned]);
            },
            [&](int Line,int Col)
            {
                if(Line==0)return Flesh;
                const double E=2.*Col/Fine-1.;
                const int Next=(K+(Col?1:7))%8;
                const bool Joint=Col%Fine==0;
                const double Shade=(Joint?.5*(Tint[K]+Tint[Next]):Tint[K])*(.96+.08*E*E);
                return Lit(Line==1?Vein:Line==2?Mix(Vein,Hem,.6f):Mix(Hem,Dome,float(Climbs[FMath::Max(Line-Turned,0)])),Shade);
            },V(0,0,1));
        J.Sheet(Id,Fine,2,Flesh,Root,[&](double U,double T){return Lining(K,1.-U,FMath::Lerp(Wall,1.,T));});
        for(int S=0;S<2;++S)
        {
            const double Seam=Arc*(K+S-.5);
            const V Side=Polar(Seam+(S?UE_DOUBLE_HALF_PI:-UE_DOUBLE_HALF_PI),1.,0.);
            J.Share(Id,First,Rows+1,Fine+1,S*Fine,Side);
            J.Facet(Id,Cuff(K,S,0),Cuff(K,S,1),Cuff(K,S,2),Glaze(K,S,0.),Side,Lit(Flesh,.86),Flesh);
            J.Weave(Id,Bands,1,[&](int Line,int Col)
                {
                    const double T=Climbs[Line];
                    return Col?Glaze(K,S,T):Below(K,S,T);
                },
                [&](int,int Col){return Col?Flesh:Lit(Flesh,.86);},Side);
        }
        // Gills deepen and brighten toward the stem, each along a curved edge.
        for(int I=0;I<5;++I)
        {
            static constexpr double Depth[]={1.,13.,24.,32.,36.};
            const double U=(I+.5)/5.;
            J.Weave(Id,1,4,[&](int Line,int Col){return Under(K,U,FMath::Lerp(.05,.64,Col*.25))-V(0,0,Line?0.:Depth[Col]);},
                [&](int,int Col){return Mix(GillDim,GillLit,Col*.25f);},Polar(Arc*(K+U-.5)+UE_DOUBLE_HALF_PI,1.,0.));
        }
        // A rafter backs the joint and ends inside the crown.
        const V Low=Under(K,1.,.675)-V(0,0,4),High=Under(K,1.,1.)-V(0,0,4);
        J.Stick(Id,Low,High+(High-Low).GetSafeNormal()*85.,9.,8.,Bark,8);
        const auto& Mark=Marks[(K*3+Seed)%8u];
        Dot(Id,K,Mark[0],Mark[1],Mark[2]);
        Dot(Id,K,Mark[0]<.5?.76:.26,Mark[1]<.41?.58:.36,25.);
    }

    // The crown cap keys the petals together and carries a moon lamp on a
    // chain, 249 clear of the upper floor.
    const double Peak=670.+Swell;
    const int Crown=J.Panel(Part::Roof);
    for(int Id:Petal)Kit.RestOn(Crown,Id);
    J.Bulk(Crown,V(0,0,Peak),V(118,118,14));
    J.Thrown(Crown,V(0,0,Peak),{{-24.,0.,Root},{-24.,152.,Root},{-20.,179.,Vein},{-12.,188.,Mix(Hem,Dome,.35f)},{-2.,184.,Mix(Hem,Dome,.8f)},
                                {8.,152.,Dome},{20.,106.,Dome},{29.,58.,Dome},{34.,0.,Dome}},48);
    const V Moon(0,0,574);
    const Q Orbit(V::ForwardVector,.42);
    J.Stick(Crown,V(0,0,Peak-20.),Moon+V(0,0,22),1.9,1.9,Bark,5);
    J.Bead(Crown,Moon,V(25),Spot,12);
    J.Bow(Crown,Moon,37.,3.4,Gold,20,Orbit,0.,UE_DOUBLE_TWO_PI);
    for(double S:{-1.,1.})J.Bead(Crown,Moon+Orbit.RotateVector(V(0,37.*S,0)),V(7),GillLit);
    const V Tip(0,0,Peak+20.);
    if(Finial==0)
    {
        // A curled horn that bows to the street. It grows out of the crown and
        // lightens toward its lamp. Forward, up and radius at each section.
        static constexpr double Horn[][3]={{0,-8,60},{1,10,51},{4,31,40},{9,52,29},{17,72,20},{28,88,14},{41,99,10},{53,103,8}};
        TArray<FGirth,TInlineAllocator<UE_ARRAY_COUNT(Horn)>> Curve;
        for(const auto& Step:Horn)Curve.Add({Tip+V(Step[0],0,Step[1]),Step[2],Step[2],Lit(Dome,1.+.0024*(Step[1]+8.))});
        J.Grown(Crown,Curve,V::RightVector,22);
        J.Bead(Crown,Tip+V(62,0,101),V(15),Spot,10);
    }
    else if(Finial==1)
    {
        Sprout(Crown,Tip+V(-22,16,-6),70.,46.,Dome,26);
        Sprout(Crown,Tip+V(30,-14,-6),44.,34.,Spot,24);
        Sprout(Crown,Tip+V(8,44,-10),32.,24.,GillLit,20);
    }
    else
    {
        // A lantern under a wide hat.
        J.Thrown(Crown,Tip,{{-6.,33.,Lit(Amber,.7)},{8.,36.4,Amber},{24.,37.6,Lit(Amber,1.08)},{39.,36.,Lit(Amber,.9)},{39.,36.,Lit(Vein,.8)},{37.,66.,Vein},
                            {39.4,72.4,Hem},{44.,71.,Hem},{56.,52.,Mix(Hem,Dome,.3f)},{70.,30.,Mix(Hem,Dome,.5f)},{82.,11.,Mix(Hem,Dome,.6f)},{88.,5.,Hem}},30);
        J.Bead(Crown,Tip+V(0,0,92),V(11),Gold);
    }

    // Upper floor. An octagon out of four boxes, whose corners finish inside
    // the 34 cm walls. The well is open for the whole stair and its foot.
    const int Attic=J.Panel(Part::Floor),Alcove=J.Panel(Part::Floor);
    J.Rest(Attic,{Stem[0],Stem[1],Stem[4]});
    J.Rest(Alcove,{Stem[5],Stem[6],Stem[7]});
    J.Core(Attic,V(0,-27.5,289),V(443,187.5,11),Bark);
    J.Core(Attic,V(278.5,239,289),V(78.5,79,11),Bark);
    J.Core(Alcove,V(0,-272.5,289),V(345,57.5,11),Bark);
    J.Core(Alcove,V(0,-387.5,289),V(230,57.5,11),Bark);
    J.Boards(Attic,-442,442,-215,160,300.7,5,Plank,Dull);
    J.Pane(Attic,V(201,161,300.7),V(442,161,300.7),V(442,183,300.7),V(201,424,300.7),Plank);
    J.Pane(Attic,V(201,424,277.3),V(442,183,277.3),V(442,161,277.3),V(201,161,277.3),Bark);
    J.Pane(Alcove,V(-297,-329,300.7),V(297,-329,300.7),V(411,-216,300.7),V(-411,-216,300.7),Dull);
    J.Pane(Alcove,V(-183,-443,300.7),V(183,-443,300.7),V(297,-330,300.7),V(-297,-330,300.7),Plank);
    J.Pane(Alcove,V(-411,-215,277.3),V(411,-215,277.3),V(183,-443,277.3),V(-183,-443,277.3),Bark);
    J.Spun(Alcove,V(20,-268,301.5),0.,0.,46.,0.,Cloth,18);
    // Rail posts are stems. The foot spreads in a soft curve, and the head swells to the rail.
    auto Stalk=[&](int Id,V Foot,double Gauge,const Dab& Shade)
    {
        J.Thrown(Id,Foot,{{-1.,1.55*Gauge,Lit(Shade,.74)},{5.5,1.16*Gauge,Lit(Shade,.9)},{18.,.91*Gauge,Shade},{62.,.84*Gauge,Shade},
                          {83.,1.34*Gauge,Lit(Shade,1.04)}},9);
    };
    // Well rail. It stops at x 90, where the last few treads are a safe step.
    J.Bulk(Attic,V(-175,152,345),V(265,6,45));
    J.Banister(Attic,V(-440,152,386),V(90,152,386),8.,5.4,Bark);
    for(int I=0;I<5;++I)Stalk(Attic,V(-425.+100.*I,152,300),4.8,Flesh);
    // The newel is turned and stands proud of the rail, with a light on its head.
    J.Thrown(Attic,V(75,152,300),{{-1.,13.,Lit(Bark,.76)},{10.,9.2,Bark},{58.,8.4,Bark},{80.,9.6,Bark},{91.,11.,Lit(Bark,1.24)},{95.,8.6,Bark},{96.,0.,Bark}},12);
    Sprout(Attic,V(75,152,388),14.,17.,Spot,12);

    // Straight stair along the well, rooted at ground level. The moss and the
    // round rug beneath it stay with the terrain.
    const int Climb=Kit.Stairs(J.Flip(V(-200,260,0)),0.,400.,300.,180.,Plank,Bark);
    for(int I=0;I<3;++I)Sprout(Climb,V(-110.+110.*I,344,70.+82.*I),26.,14.,I==1?Spot:GillLit);
    J.Pane(Ground,V(-443,-183,1.5),V(443,-183,1.5),V(443,183,1.5),V(-443,183,1.5),Moss);
    J.Pane(Ground,V(-443,183,1.5),V(443,183,1.5),V(183,443,1.5),V(-183,443,1.5),Moss);
    J.Pane(Ground,V(-183,-443,1.5),V(183,-443,1.5),V(443,-183,1.5),V(-443,-183,1.5),Moss);
    J.Spun(Ground,V(-10,-30,2.6),0.,0.,138.,112.,Cloth,24);
    J.Spun(Ground,V(-10,-30,2.6),0.,0.,112.,0.,Vein,24);

    // Porch and balcony. Trumpet posts and planters flank a 400 cm approach;
    // the gate and either post will hold the balcony up.
    const int PorchL=J.Panel(Part::Timber),PorchR=J.Panel(Part::Timber),Balcony=J.Panel(Part::Floor);
    J.Rest(Balcony,{Stem[0],PorchL,PorchR});
    for(double S:{-1.,1.})
    {
        const int Id=S>0.?PorchR:PorchL;
        const V Post(696,S*226.,0);
        J.Bulk(Id,Post+V(0,0,127),V(15,15,151));
        J.Thrown(Id,Post,{{-4.,30.,Lit(Root,.84)},{12.,22.6,Root},{46.,16.6,Mix(Root,Flesh,.5f)},{98.,14.,Flesh},{196.,13.4,Flesh},{230.,16.,Flesh},
                          {254.,23.,Flesh},{269.,32.,Lit(Flesh,.96)},{276.4,41.,Lit(Flesh,.9)},{279.4,42.,Lit(Flesh,.86)},{279.4,0.,Flesh}},18);
        J.Boards(Ground,442,750,S>0.?0.:-252.,S>0.?252.:0.,1.6,3,Plank,Dull);
        J.Core(Id,V(590,S*226.,21),V(62,26,29),Bark);
        J.Slab(Id,V(590,S*226.,49),V(66,30,4),2.,Root);
        for(int I=0;I<4;++I)
        {
            const double Tall=Grain.FRandRange(16.f,44.f),Broad=Grain.FRandRange(13.f,21.f);
            Sprout(Id,V(544.+31.*I,S*(226.+8.*(I%2?1.:-1.)),52),Tall,Broad,I%2?Spot:GillLit);
        }
    }
    J.Core(Balcony,V(603,0,289),V(127,250,11),Bark);
    J.Boards(Balcony,480,729,-249,249,300.7,4,Plank,Dull);
    // Beyond the rail the floor runs out in a bowed lip, and its edge rolls under like the brim
    // of a cap. Boards and underside stay flat and only the edge between them turns. Every row of
    // that gives its share of the way out, its height, how far up it looks and how pale it is.
    constexpr int Bays=10;
    static constexpr double Turn[][4]={{.9,300.,1.45,1.},{.975,298.2,.8,.94},{1.,291.4,.05,.62},{.94,283.2,-.65,.24},{.78,278.,-1.35,0.}};
    auto Bowed=[&](int Col,double Share,double Z)
    {
        const double Y=500.*Col/Bays-250.;
        return V(730.+32.*Share*(1.-FMath::Pow(FMath::Abs(Y)/250.,2.6)),Y,Z);
    };
    V Upper[Bays+1],Lower[Bays+1];
    for(int I=0;I<=Bays;++I)
    {
        Upper[I]=Bowed(I,Turn[0][0],Turn[0][1]);
        Lower[I]=Bowed(I,Turn[4][0],Turn[4][1]);
    }
    J.Fan(Balcony,Upper,V(0,0,1),Plank);
    J.Fan(Balcony,Lower,V(0,0,-1),Bark);
    J.Skin(Balcony,4,Bays,[&](int Row,int Col)
        {
            const double* Here=Turn[Row];
            const V Run=Bowed(FMath::Min(Col+1,Bays),1.,0.)-Bowed(FMath::Max(Col-1,0),1.,0.),Out=(Run^V::UpVector).GetSafeNormal();
            return FCorner{Bowed(Col,Here[0],Here[1]),Out*cos(Here[2])+V(0,0,sin(Here[2])),Mix(Vein,Root,float(Here[3]))};
        });
    J.Bulk(Balcony,V(720,0,345),V(7,238,45));
    J.Banister(Balcony,V(720,-240,386),V(720,240,386),9.,5.4,Bark);
    for(int I=0;I<7;++I)Stalk(Balcony,V(720,-228.+76.*I,300),4.8,Flesh);
    J.Slab(Balcony,V(740,0,313),V(12,92,13),2.,Bark);
    for(int I=0;I<5;++I)Sprout(Balcony,V(740,-72.+36.*I,325),I%2?24.:36.,I%2?17.:14.,I%2?GillLit:Spot);
    // Blown lamps hang under the balcony. Each is let into a turned socket that keeps a light and
    // an outline of its own.
    for(double S:{-1.,1.})
    {
        const V Hook(640,S*142.,0);
        J.Thrown(Balcony,Hook,{{240.,0.,Lit(Amber,1.12)},{240.8,6.4,Lit(Amber,1.12)},{244.6,12.8,Lit(Amber,1.06)},{250.8,16.6,Amber},{257.8,16.7,Amber},
                               {264.8,13.2,Lit(Amber,.94)},{272.,8.4,Lit(Amber,.8)}},14);
        J.Thrown(Balcony,Hook,{{271.,7.6,Lit(Bark,.6)},{270.6,12.4,Lit(Bark,.8)},{273.6,13.6,Lit(Bark,1.3)},{279.,12.,Bark}},14);
    }

    // Toadstools. Three outside climb 78 at a time, within one jump, to the
    // hem of the cap. The low one indoors is the brewing table.
    auto Toadstool=[&](int Id,V Foot,double Tall,double Radius)
    {
        J.Bulk(Id,Foot+V(0,0,Tall*.5-6.),V(Radius*.72,Radius*.72,Tall*.5+6.));
        // Stem, gills and cap are one turned piece. The gills light the brim from below.
        J.Thrown(Id,Foot,{{-8.,Radius*.68,Lit(Root,.84)},{Tall*.25,Radius*.53,Root},{Tall-31.,Radius*.465,Mix(Root,Flesh,.35f)},
                          {Tall-31.,Radius*.465,GillDim},{Tall-27.,Radius*.88,GillLit},{Tall-22.,Radius*.99,Hem},{Tall-13.,Radius*.94,Mix(Hem,Dome,.25f)},
                          {Tall-5.8,Radius*.74,Mix(Hem,Dome,.75f)},{Tall-1.2,Radius*.4,Dome},{Tall+1.,0.,Dome}},18);
    };
    static constexpr double Stones[3][4]={{1000,-100,78,78},{930,-111,156,72},{872,-123,234,66}};
    for(const auto& Stone:Stones)
    {
        const int Id=J.Panel(Part::Prop,130);
        const V Foot=Polar(FMath::DegreesToRadians(Stone[1])+(StepsAhead?Arc:0.),Stone[0],0.);
        Toadstool(Id,Foot,Stone[2],Stone[3]);
        J.Thrown(Id,Foot+V(20,-24,Stone[2]-3.),{{-5.,15.6,Halo},{2.6,14.2,Halo},{4.6,8.6,Spot},{5.4,0.,Spot}},12);
    }
    const int Table=J.Panel(Part::Prop);
    const V Brew(238,-262,0);
    Toadstool(Table,Brew,78.,64.);
    J.Thrown(Table,Brew+V(-8,6,74),{{0.,13.,Lit(Gold,.55)},{7.,21.5,Gold},{14.,26.,Gold},{19.,27.4,Lit(Gold,1.16)},{20.,25.2,Gold},{15.6,23.2,Lit(Gold,.5)},
                                    {15.6,23.2,GillLit},{16.6,0.,GillLit}},16);
    J.Bead(Table,Brew+V(30,-22,87),V(10,10,15),Amber);
    J.Bead(Table,Brew+V(14,-38,83),V(8,8,11),Spot);

    // Bed in the south alcove, off to one side of both routes. Its headboard
    // is only 10 cm taller than the block.
    const int Bed=J.Panel(Part::Prop);
    J.Rest(Bed,{Alcove});
    J.Bulk(Bed,V(20,-376,325),V(92,48,25));
    J.Slab(Bed,V(20,-376,313),V(92,48,13),2.,Bark);
    // A quilt with a soft swell is tucked into the frame.
    J.Weave(Bed,5,5,[&](int Line,int Col)
        {
            static constexpr double Along[]={-84.,-82.,-46.,46.,82.,84.},Aside[]={-45.6,-44.,-25.,25.,44.,45.6};
            const bool Hung=Line%5==0 || Col%5==0;
            const double U=Along[Line]/84.,W=Aside[Col]/45.6;
            return V(26.+Along[Line],-376.+Aside[Col],Hung?322.5:339.+4.6*(1.-FMath::Square(FMath::Square(U)))*(1.-FMath::Square(FMath::Square(W))));
        },
        [&](int Line,int Col){return Lit(Cloth,Line%5==0 || Col%5==0?.72:1.);},V(0,0,1));
    J.Bead(Bed,V(-44,-376,346),V(20,34,10),Flesh,10);
    J.Slab(Bed,V(-69,-376,330),V(5,50,30),2.4,Hem);

    // Everyday things. They are only seen, belong to the wall or floor they hang on and go
    // when it goes. None of them draws a number: what differs from one house to the next is
    // counted off the seed.
    {
        // Over the chest upstairs a hanging counts the moon from thin to full and back. It is
        // one cloth over a rod, with a border in the colour of the quilt.
        J.Thrown(Stem[4],V(-438.6,0,503),{{-84.,0.,Gold},{-83.,3.2,Gold},{-79.,1.7,Bark},{79.,1.7,Bark},{83.,3.2,Gold},{84.,0.,Gold}},6,
            Q::FindBetweenNormals(V::UpVector,V::RightVector));
        for(double S:{-1.,1.})J.Lay(Stem[4],V(-440.6,78.*S,503),V(2.6,1.4,1.4),Bark);
        J.Weave(Stem[4],5,6,[&](int Line,int Col)
            {
                static constexpr double Drop[]={505.4,492.,492.,398.,398.,385.};
                return V(Line?-436.6+.8*cos(2.1*Col):-438.6,24.*Col-72.,Drop[Line]-(Line==5 && Col%2?13.:0.));
            },
            [&](int Line,int Col){return Lit(Line<2 || Line>3?Cloth:Dusk,Col%2?1.04:.9);},V(1,0,0));
        for(int I=0;I<5;++I)
        {
            const double Y=31.*(I-2),R=I==2?14.:11.,Bite=I%4?.4:.17;
            J.Thrown(Stem[4],V(-435.,Y,446),{{0.,R,I==2?Spot:Halo},{.4,0.,I==2?Spot:Halo}},12,Facing(0.));
            if(I!=2)J.Thrown(Stem[4],V(-434.5,Y+(I<2?-Wane:Wane)*Bite*R,446),{{0.,R*(1.-Bite),Dusk},{.4,0.,Dusk}},12,Facing(0.));
        }

        // A hoop hangs from the floor above the brewing table, inside the table's own
        // footprint, and what was gathered on the marsh dries on it. The hoop shows its inner
        // face, its underside and its outer face, and nobody sees it from above.
        const V Hoop=Brew+V(0,0,214);
        const Dab Herbs[]={Dab(0x7fae6b,.92f),Dab(0xb79ae0,.92f),GillLit,Cloth};
        J.Thrown(Alcove,Hoop,{{1.6,30.,Lit(Bark,1.1)},{-1.6,30.,Lit(Bark,.8)},{-1.6,33.4,Lit(Bark,.7)},{1.6,33.4,Bark}},10);
        for(int I=0;I<3;++I)J.Stick(Alcove,Hoop+Polar(2.1*I+.4,31.7,1.6),Brew+V(0,0,277.6),.6,.6,Bark,3);
        for(int I=0;I<5;++I)
        {
            const Dab& Herb=Herbs[(I+Seed)%4u];
            const double Long=17.+5.*((I*2u+Seed)%3u);
            J.Thrown(Alcove,Hoop+Polar(1.2566*I+.9,31.7,-1.6),{{-Long,0.,Lit(Herb,.7)},{4.5-Long,5.,Herb},{-5.,2.,Lit(Herb,.86)},{0.,.9,Bark}},5);
        }

        // A cap grows out of the wall over the marsh gate, above the arch, and lights the
        // doorstep from its gills.
        const V Bud(-516,0,306);
        const FGirth Shoot[]={{V(-474,0,270),4.2,4.2,Root},{V(-494,0,274),3.5,3.5,Mix(Root,Flesh,.5f)},{V(-510,0,287),2.8,2.8,Flesh},{Bud-V(0,0,1),2.2,2.2,Flesh}};
        J.Grown(Stem[4],Shoot,V::RightVector,6);
        J.Thrown(Stem[4],Bud,{{-2.,4.,GillDim},{-4.5,19.,GillLit},{-2.6,20.,Lit(Hem,.9)},{4.,15.,Mix(Hem,Dome,.5f)},{8.6,7.,Dome},{10.5,0.,Lit(Dome,1.1)}},10);
        J.Bead(Stem[4],Bud-V(0,0,9),V(5,5,7),Spot,6);
        // The gathering basket hangs on one jamb or the other, half let into the wall, with
        // the last find still in it.
        const double Jamb=(Seed/2u)%2u?-156.:156.;
        const Dab Wicker(0xc8a46a,.9f);
        J.Thrown(Stem[4],V(-477,Jamb,104),{{0.,8.5,Lit(Wicker,.7)},{9.,11.,Wicker},{18.,11.6,Lit(Wicker,1.1)},{18.,10.2,Lit(Wicker,.6)},{14.,0.,Lit(Wicker,.5)}},9,
            Yawed(UE_DOUBLE_PI),Exposed);
        J.Thrown(Stem[4],V(-476,Jamb,152),{{0.,1.7,Bark},{8.,2.3,Bark},{9.,0.,Lit(Bark,1.2)}},5,Facing(UE_DOUBLE_PI));
        for(double S:{-1.,1.})J.Stick(Stem[4],V(-480,Jamb+10.6*S,121),V(-482,Jamb,151),.7,.7,Bark,3);
        Sprout(Stem[4],V(-483,Jamb-3.,117),10.,5.5,GillLit,7);
    }

    // Ground room by the marsh gate, upper room by the street gate. The stair
    // foot and head both leave 38 cm beyond the capsule at the slanted walls.
    J.Chest(V(0,-350,0),UE_DOUBLE_HALF_PI);
    J.Walk({V(-1200,0,0),V(-460,0,0),V(-250,-40,0),V(0,-205,0)});
    J.Chest(V(-330,-20,300),0.,Attic);
    J.Walk({V(1200,0,0),V(460,0,0),V(200,30,0),V(-270,60,0),V(-262,252,0),V(-200,260,0),
            V(200,260,300),V(266,250,300),V(266,60,300),V(-182,-20,300)});
}
}

void TideHouse(FNightLandscape& Site,FVector Origin,double Yaw,int Edition,bool Second)
{
    FNightBuild Kit(Site,Origin,Yaw);
    const uint32 Seed=uint32(Edition);
    if(Second)TideHouseKit::Mooncap(Kit,Seed);
    else TideHouseKit::Breaker(Kit,Seed);
}
}
