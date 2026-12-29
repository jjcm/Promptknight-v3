#include "NightTrails.h"
#include "NightLandscape.h"
#include "NightAtlas.h"
#include "NightPaving.h"
#include "Misc/App.h"
#include "Templates/Function.h"

using namespace Reef;
namespace ShoalArt
{
namespace TrailArt
{
using V2=FVector2D;
using Part=ENightPart;
constexpr double Whole=UE_DOUBLE_TWO_PI;
const FPaint Umber(0x432a41,.76),Cream(0xffe4b3,.8),Brass(0xf7b04b,.34,.52,.13),Cordage(0xcfa06b,.92);
// The same dark as Umber, forged and rubbed bright by use. It is for hooks, bails and forks.
const FPaint Iron(0x432a41,.5,.34);

// One colour for each destination. The first eight match the lands on the
// painted map. Pearl Keep and Sun Citadel follow.
constexpr uint32 Dyes[]={0x35b46a,0x4f63cf,0xf58ab0,0xdb4328,0xf29130,0xf6d346,0x6fdfe4,0x8a5bd0,0xf5efe2,0xffbe3c};

// Local timber, stone and cloth. Trim and silk stand out from the ground.
// Leaf is empty where only bare ground looks natural.
struct FStyle
{
    uint32 Timber,Rock,Trim,Silk,Flame;
    const TCHAR* Leaf;
    FPaint Wood() const {return FPaint(Timber,.84f);}
    FPaint Stone() const {return FPaint(Rock,.88f);}
    FPaint Glaze() const {return FPaint(Trim,.42f,.06f);}
};
static const FStyle Styles[]={
    {0x94543f,0x8f8b7d,0xf0a63c,0xf8e7bd,0xff7a33,TEXT("Fern")},
    {0x6f4b50,0x7d86a5,0xe0503c,0xf2b24a,0xff8c3a,nullptr},
    {0xb89b57,0x87928d,0xd6403f,0xfff1de,0xff6a58,TEXT("Fern")},
    {0x703632,0x705b67,0xf2b03f,0xf6dcae,0xff5531,nullptr},
    {0xa66e42,0xcd9763,0x1c8d99,0xf8ecd2,0xffb04a,nullptr},
    {0x9c7149,0xa39b87,0x1b7f8e,0xfbf4e2,0xffa03a,TEXT("Willowherb")},
    {0x80707a,0xa7c2c7,0xee6c4c,0xfff6ea,0xffb269,nullptr},
    {0x604863,0x5a5372,0x4fd8bb,0xf6dcae,0xffb55c,TEXT("Butterbur")}};

static V Rise(double Height){return V(0,0,Height);}
static V Ground(V2 P,double Above=0){return ANightIsland::At(P.X,P.Y,Above);}
static FPaint Mix(uint32 A,uint32 B,double T,float Glow=0,float Rough=.7f)
{
    return FPaint(FMath::Lerp(Dye(A,Glow),Dye(B,Glow),float(FMath::Clamp(T,0.,1.))),Rough);
}

// A curve through every key. Keys should be about evenly spaced.
static TArray<V> Smooth(const TArray<V>& Keys,int Cuts)
{
    TArray<V> Path;
    const int Last=Keys.Num()-1;
    for(int I=0;I<Last;++I)
    {
        const V A=Keys[FMath::Max(0,I-1)],B=Keys[I],D=Keys[I+1],E=Keys[FMath::Min(Last,I+2)];
        for(int J=0;J<Cuts;++J)
        {
            const double T=double(J)/Cuts;
            Path.Add((B*2.+(D-A)*T+(A*2.-B*5.+D*4.-E)*(T*T)+(B*3.-A-D*3.+E)*(T*T*T))*.5);
        }
    }
    Path.Add(Keys[Last]);
    return Path;
}
// The breaking wave that finishes every post, stem and handle. It sets off
// along Way and winds in towards Over. It is Size deep along Way.
static void Curl(TArray<V>& Path,V From,V Way,V Over,double Size,double Turns=1.15,int Cuts=12)
{
    for(int J=0;J<Cuts;++J)
    {
        const double T=(J+.5)/Cuts,A=Turns*Whole*pow(T,1.5);
        From+=(Way*cos(A)+Over*sin(A))*(4.32*Size*(1.-.8*T)/Cuts);
        Path.Add(From);
    }
}
static void Crest(TArray<V>& Path,V Base,V Fore,V Up,double Size,int Cuts=12)
{
    Curl(Path,Base,Up,-Fore,Size*1.25,1.15,Cuts);
}
// Where a lamp hangs from the belly of that wave.
static V Eye(V Base,V Fore,V Up,double Size){return Base-Fore*(1.075*Size)+Up*(.525*Size);}

// The same paint in more or less light, or leaning towards another. The finish and the glow
// stay, because a footstep and the engraver read the finish too.
static FPaint Dim(FPaint Paint,double Light)
{
    const float Glow=Paint.Color.A;
    Paint.Color*=float(Light);
    Paint.Color.A=Glow;
    return Paint;
}
static FPaint Tinge(FPaint Paint,const FPaint& Toward,double T)
{
    const float Glow=Paint.Color.A;
    Paint.Color=FMath::Lerp(Paint.Color,Toward.Color,float(FMath::Clamp(T,0.,1.)));
    Paint.Color.A=Glow;
    return Paint;
}
// Lights all corners from First on, and the triangles from Start on, as one soft body. A corner
// leans with the faces around it and the broad ones count for most.
static void Soften(FReefMesh& Mesh,int First,int Start)
{
    for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=V::ZeroVector;
    for(int T=Start;T<Mesh.I.Num();T+=3)
    {
        const int A=Mesh.I[T],B=Mesh.I[T+1],D=Mesh.I[T+2];
        const V Face=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        for(int Corner:{A,B,D})Mesh.N[Corner]+=Face;
    }
    for(int K=First;K<Mesh.P.Num();++K)Mesh.N[K]=Mesh.N[K].GetSafeNormal(1.e-12,V::UpVector);
}
// How many sides a ring of this radius needs to look round from close by. The count is even, and
// every edge lies within 4 mm of the circle, up to a radius of 125 cm.
static int Facets(double R){return FMath::Clamp(2*FMath::RoundToInt32(2.1*FMath::Sqrt(R)),8,40);}

struct FBed{double Low,High;};
// One ring of a turned form: radius, height and paint. The same ring twice is a seam, where the
// colour and the light may break.
struct FRing{double R,Z;FPaint Paint;};
// A row of a limb, and how far along its path it lies, from 0 to 1.
struct FPace{V P;double T;};

// Where the rows of a limb belong. Nothing here is ever drawn with less detail far away, so they
// follow the bend: wide apart while a post runs straight, and close together in its wave.
// The curve passes through every point of the path. Lamps, ropes and bodies keep to those points,
// and T still counts them. With Keep all of them stay rows and only gain company.
static TArray<FPace> Pace(const TArray<V>& Path,bool Keep=false,double Sharp=.48)
{
    constexpr double Slip=1.2,Stride=150.;    // cm off the curve, and cm to a row
    const int Last=Path.Num()-1;
    // The way at a point leans towards the longer span beside it. A long one therefore stays
    // straight, and a corner is rounded off within the short one.
    TArray<V,TInlineAllocator<48>> Way;
    for(int I=0;I<=Last;++I)Way.Add((Path[FMath::Min(I+1,Last)]-Path[FMath::Max(I-1,0)]).GetSafeNormal());
    auto Bend=[&](int I){return acos(FMath::Clamp(Way[I]|Way[I+1],-1.,1.));};
    auto On=[&](int I,double U)->FPace
    {
        const V A=Path[I],B=Path[I+1];
        return {A+(B-A)*(U*U*(3.-2.*U))+(Way[I]*FMath::Square(1.-U)-Way[I+1]*(U*(1.-U)))*(V::Dist(A,B)*U),(I+U)/Last};
    };
    TArray<FPace> Rows;
    Rows.Add({Path[0],0.});
    if(Keep)
    {
        for(int I=0;I<Last;++I)
        {
            const int Cuts=FMath::Max(1,FMath::CeilToInt32(Bend(I)/Sharp-.1));
            for(int J=1;J<Cuts;++J)Rows.Add(On(I,double(J)/Cuts));
            Rows.Add({Path[I+1],(I+1.)/Last});
        }
        return Rows;
    }
    // Every span carries a load: how far it turns, how far a straight row would cut its corner and
    // how long it is. The rows share the sum evenly.
    TArray<double,TInlineAllocator<48>> Load;
    double Sum=0.;
    for(int I=0;I<Last;++I)
    {
        const double Long=V::Dist(Path[I],Path[I+1]);
        Load.Add(FMath::Max3(Bend(I)/Sharp,FMath::Sqrt(Long*Bend(I)/(8.*Slip)),Long/Stride));
        Sum+=Load[I];
    }
    const int Count=FMath::Max(1,FMath::CeilToInt32(Sum));
    double Done=0.;
    for(int J=1,I=0;J<Count;++J)
    {
        const double Goal=Sum*J/Count;
        while(I<Last-1 && Done+Load[I]<Goal)Done+=Load[I++];
        Rows.Add(On(I,FMath::Clamp((Goal-Done)/FMath::Max(Load[I],1.e-6),0.,1.)));
    }
    Rows.Add({Path[Last],1.});
    return Rows;
}

// One work in its own frame. The kit owns every panel. This adds the curved
// shapes it lacks and the lie of the land. X faces the path.
struct FWork:FNightBuild
{
    FNursery& Garden;
    const bool Draw;
    FWork(FNightLandscape& Level,FNursery& Plants,V2 P,V2 Toward)
        :FNightBuild(Level,Ground(P),atan2(Toward.Y,Toward.X)),Garden(Plants),Draw(FApp::CanEverRender()){}

    double Earth(double X,double Y) const
    {
        const V P=At(V(X,Y,0));
        return ANightIsland::Height(P.X,P.Y)-Origin.Z;
    }
    // The lowest and highest ground under a round footing.
    FBed Bed(double X,double Y,double R) const
    {
        FBed Lie{Earth(X,Y),Earth(X,Y)};
        for(int J=0;J<8;++J)
        {
            const double Z=Earth(X+R*cos(J*Whole/8.),Y+R*sin(J*Whole/8.));
            Lie.Low=FMath::Min(Lie.Low,Z);
            Lie.High=FMath::Max(Lie.High,Z);
        }
        return Lie;
    }

    void Lathe(int Id,V P,double Lo,double Hi,double R0,double R1,const Ink& Paint,int Sides,FQuat Q=FQuat::Identity)
    {
        Art(Id).Lathe(At(P),Lo,Hi,R0,R1,Paint,Sides,0,Whole,Turn(Q));
    }
    void Hoop(int Id,V P,double R,double Gauge,const Ink& Paint,int Steps,int Cross=4,
              FQuat Q=FQuat::Identity,double From=0,double To=Whole)
    {
        Art(Id).Hoop(At(P),R,Gauge,Paint,Steps,Cross,Turn(Q),From,To);
    }
    void Globe(int Id,V P,V Size,const Ink& Paint,int Steps,FQuat Q=FQuat::Identity)
    {
        Art(Id).Globe(At(P),Size,Paint,Steps,Turn(Q));
    }

    // ---- Skins. Forms and tones are given in the frame of the work. ---------------------------

    // One soft skin over a grid. Form gives a corner by row and column, and Tone its paint. It looks
    // along column x row: columns run anticlockwise round a body and rows climb it. A row drawn
    // together into a point takes a single corner. On a ribbon the roughness of the paint is its
    // slack, which the Breeze surface reads from there.
    template<class TForm,class TTone>
    void Mould(FReefMesh& Mesh,int Rows,int Cols,bool Closed,TForm Form,TTone Tone)
    {
        const int Around=Closed?Cols:Cols+1,Half=Around/2,First=Mesh.P.Num(),Start=Mesh.I.Num();
        TArray<FIntPoint,TInlineAllocator<32>> Lines;    // first corner of a row, and its stride
        for(int J=0;J<=Rows;++J)
        {
            const V Heart=Form(J,Half);
            const bool Drawn=Heart.Equals(Form(J,0),.001) && Heart.Equals(Form(J,Around-1),.001);
            Lines.Emplace(Mesh.P.Num(),Drawn?0:1);
            if(Drawn)Mesh.Vertex(At(Heart),V::ZeroVector,Tone(J,Half));
            else for(int K=0;K<Around;++K)Mesh.Vertex(At(Form(J,K)),V::ZeroVector,Tone(J,K));
        }
        auto Corner=[&](int J,int K){return Lines[J].X+Lines[J].Y*(K%Around);};
        auto Face=[&](int A,int B,int D){if(A!=B && B!=D && D!=A)Mesh.Tri(A,B,D);};
        for(int J=0;J<Rows;++J)for(int K=0;K<Cols;++K)
        {
            const int A=Corner(J,K),B=Corner(J,K+1),D=Corner(J+1,K+1),E=Corner(J+1,K);
            Face(A,D,B);
            Face(A,E,D);
        }
        Soften(Mesh,First,Start);
    }
    // A form turned about the axis of Q, with its rings listed from the foot up.
    void Spin(int Id,V Foot,int Steps,std::initializer_list<FRing> Rings,FQuat Q=FQuat::Identity)
    {
        const FRing* Cut=Rings.begin();
        const int Count=int(Rings.size());
        for(int Low=0;Low+1<Count;)
        {
            // Each run between two seams is a skin of its own.
            int High=Low+1;
            while(High+1<Count && (Cut[High].R!=Cut[High+1].R || Cut[High].Z!=Cut[High+1].Z))++High;
            Mould(Art(Id),High-Low,Steps,true,[&](int J,int K)
            {
                const FRing& Here=Cut[Low+J];
                const double A=K*Whole/Steps;
                return Foot+Q.RotateVector(V(cos(A)*Here.R,sin(A)*Here.R,Here.Z));
            },[&](int J,int){return Cut[Low+J].Paint;});
            Low=High+1;
        }
    }
    // A ball for a knob, a bead or a clapper, as one skin. Each pole is a single corner, so it is
    // rounder than a globe of the kit that has as many. Shade is how far it darkens underneath.
    void Ball(int Id,V P,double R,const Ink& Paint,int Sides=8,double Shade=.3)
    {
        const int Rows=Sides>9?6:4;
        Mould(Art(Id),Rows,Sides,true,[&](int J,int K)
        {
            const double A=K*Whole/Sides,Tilt=(double(J)/Rows-.5)*UE_DOUBLE_PI;
            return P+V(cos(Tilt)*cos(A),cos(Tilt)*sin(A),sin(Tilt))*R;
        },[&](int J,int){return Dim(Paint,1.+Shade*(double(J)/Rows-.65));});
    }
    // A pin or an axle whose ends are rounded over.
    void Dowel(int Id,V From,V To,double R,const Ink& Paint,int Sides=8)
    {
        const V Run=To-From;
        const double Long=Run.Size(),Round=.45*R;
        Spin(Id,From,Sides,{{0,0,Dim(Paint,.86)},{R,Round,Paint},{R,Long-Round,Paint},{0,Long,Dim(Paint,1.1)}},
            FQuat::FindBetweenNormals(V::UpVector,Run/Long));
    }
    // A brass cup that opens like a flower. It grows out of From and holds a ball of radius R on Heart.
    void Cup(int Id,V From,V Heart,double R)
    {
        Spin(Id,Heart,Facets(R),{{.3*R,-1.45*R,Dim(Brass,.6)},{.4*R,-1.16*R,Dim(Brass,.8)},{.78*R,-.84*R,Brass},{1.02*R,-.4*R,Dim(Brass,1.18)},{.88*R,-.46*R,Dim(Brass,.6)}},
            FQuat::FindBetweenNormals(V::UpVector,(Heart-From).GetSafeNormal()));
    }
    // A sheet over U and W from 0 to 1, whose colours run into each other. Slack is negative for a
    // stiff one. Sheet below gives every cell a colour of its own instead.
    void Skin(int Id,int NU,int NW,TFunctionRef<V(double,double)> Shape,TFunctionRef<double(double,double)> Slack,TFunctionRef<Ink(double,double)> Tone)
    {
        const bool Stiff=Slack(0,0)<0;
        Mould(Stiff?Art(Id):Ribbon(Id),NW,NU,false,[&](int J,int K){return Shape(double(K)/NU,double(J)/NW);},[&](int J,int K)
        {
            Ink Paint=Tone(double(K)/NU,double(J)/NW);
            if(!Stiff)Paint.Rough=float(Slack(double(K)/NU,double(J)/NW));
            return Paint;
        });
    }
    // A strip between two edges, flat across and soft along its length. It looks along the way from
    // A to B x the way onward. The engraver takes a round of pairs for a turned stone and wraps
    // it. An odd corner tells it that a bent board is not one.
    void Band(FReefMesh& Mesh,const TArray<V>& A,const TArray<V>& B,TFunctionRef<Ink(int)> Coat,bool Turned)
    {
        const int First=Mesh.P.Num(),Last=A.Num()-1;
        auto Look=[&](int I){return (B[I+1]-A[I])^(A[I+1]-B[I]);};
        auto Put=[&](int I,const V& P)
        {
            const V Out=(I<Last?Look(I):V::ZeroVector)+(I?Look(I-1):V::ZeroVector);
            Mesh.Vertex(At(P),Heading.RotateVector(Out.GetSafeNormal(1.e-12,V::UpVector)),Coat(I));
        };
        if(Turned)for(int I=0;I<=Last;++I)
        {
            Put(I,A[I]);
            Put(I,B[I]);
        }
        else
        {
            for(int I=0;I<=Last;++I)Put(I,A[I]);
            Put(Last,A[Last]);
            for(int I=0;I<=Last;++I)Put(I,B[I]);
        }
        const int Step=Turned?2:1,Over=Turned?1:Last+2;
        for(int I=0;I<Last;++I)
        {
            const int A0=First+I*Step,A1=A0+Step;
            Mesh.Tri(A0,A1+Over,A0+Over);
            Mesh.Tri(A0,A1,A1+Over);
        }
    }
    // The cut end of a beam, from the edges that its bands share. Far is the end they run to.
    void Butt(FReefMesh& Mesh,const TArray<V>* Edges,int Corners,int Row,bool Far,const Ink& Paint)
    {
        const V Heel=Edges[0][Row],Ahead=(Edges[1][Row]-Heel)^(Edges[2][Row]-Heel);
        const V Out=Heading.RotateVector(Ahead.GetSafeNormal()*(Far?1.:-1.));
        const int K=Mesh.P.Num();
        for(int J=0;J<Corners;++J)
        {
            Mesh.Vertex(At(Edges[J][Row]),Out,Paint);
            if(J>1)Mesh.Tri(K,K+(Far?J:J-1),K+(Far?J-1:J));
        }
    }
    // A standing stone with flat sides, and the edge of its top struck off by Cut. Corner gives its
    // plan anticlockwise, drawn in by so much. Its underside lies in the ground and is left out.
    void Ashlar(int Id,int Sides,double Low,double Top,const Ink& Paint,TFunctionRef<V(int,double)> Corner,double Cut=2.8)
    {
        FReefMesh& Mesh=Art(Id);
        const Ink Edge=Dim(Paint,1.16);
        auto Mark=[&](int J,double In,double Z){return At(Corner(J%Sides,In)+Rise(Z));};
        for(int J=0;J<Sides;++J)
        {
            Mesh.Quad(Mark(J,0,Low),Mark(J+1,0,Low),Mark(J+1,0,Top-Cut),Mark(J,0,Top-Cut),Paint);
            Mesh.Quad(Mark(J,0,Top-Cut),Mark(J+1,0,Top-Cut),Mark(J+1,Cut,Top),Mark(J,Cut,Top),Edge);
        }
        const int K=Mesh.P.Num();
        for(int J=0;J<Sides;++J)
        {
            Mesh.Vertex(Mark(J,Cut,Top),V::UpVector,Paint);
            if(J>1)Mesh.Tri(K,K+J,K+J-1);
        }
    }
    // A cord or a pin between two things that hide both of its ends.
    void Wire(int Id,V From,V To,double R,const Ink& Paint,int Sides=4)
    {
        const V Run=To-From;
        Lathe(Id,From,0,Run.Size(),R,R,Paint,Sides,FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()));
    }

    // A square foot from below the lowest ground under it to a level top.
    void Foot(int Id,double X,double Y,double HX,double HY,double Top,const Ink& Paint,double Yaw=0)
    {
        const double Low=Bed(X,Y,FMath::Max(HX,HY)).Low-16.;
        const FQuat Q(V::UpVector,Yaw);
        Ashlar(Id,4,Low,Top,Paint,[&](int J,double In)
        {
            return V(X,Y,0)+Q.RotateVector(V((J==0 || J==3?1.:-1.)*(HX-In),(J==0 || J==1?1.:-1.)*(HY-In),0));
        });
        Block(Id,V(X,Y,(Low+Top)*.5),V(HX,HY,(Top-Low)*.5),Q);
    }
    // Boxes that fill a prism of twice as many sides, first corner on X.
    void Prism(int Id,V P,double R,double HalfZ,int Boxes,FQuat Q=FQuat::Identity)
    {
        const double A=UE_DOUBLE_PI/(2.*Boxes);
        for(int J=0;J<Boxes;++J)Block(Id,P,V(R*cos(A),R*sin(A),HalfZ),Q*FQuat(V::UpVector,(2*J+1)*A));
    }
    // A six-sided stone that stands Above the highest ground under it.
    double Plinth(int Id,double X,double Y,double R,double Above,const Ink& Paint)
    {
        const FBed Lie=Bed(X,Y,R);
        const double Low=Lie.Low-16.,Top=Lie.High+Above;
        Ashlar(Id,6,Low,Top,Paint,[&](int J,double In){return V(X+(R-In)*cos(J*Whole/6.),Y+(R-In)*sin(J*Whole/6.),0);});
        Prism(Id,V(X,Y,(Low+Top)*.5),R,(Top-Low)*.5,3);
        return Top;
    }
    // A curved beam of square section in the YZ plane, with its four arrises struck off. Rim gives
    // its outer radius at each angle, so it can swell like a crescent. Both faces are flat and
    // the rims are round, so the engraver lays stone on one and wraps it about the other.
    void Arch(int Id,V Hub,double In,TFunctionRef<double(double)> Rim,double Deep,double From,double To,int Steps,const Ink& Paint)
    {
        constexpr double Cut=3.;
        FReefMesh& Mesh=Art(Id);
        TArray<V> Edges[8];
        for(int J=0;J<=Steps;++J)
        {
            const double A=FMath::Lerp(From,To,double(J)/Steps),R=Rim(A);
            const double Reach[]={R-Cut,R,R,R-Cut,In+Cut,In,In,In+Cut},Off[]={Deep,Deep-Cut,Cut-Deep,-Deep,-Deep,Cut-Deep,Deep-Cut,Deep};
            for(int K=0;K<8;++K)Edges[K].Add(Hub+V(Off[K],Reach[K]*cos(A),Reach[K]*sin(A)));
        }
        const Ink Arris=Dim(Paint,1.18);
        for(int K=0;K<8;++K)Band(Mesh,Edges[K],Edges[(K+1)%8],[&](int){return K%2?Paint:Arris;},true);
        Butt(Mesh,Edges,8,0,false,Paint);
        Butt(Mesh,Edges,8,Steps,true,Paint);
    }
    // The same beam as straight boxes. Each lies midway through its curve.
    void Span(int Id,V Hub,double In,TFunctionRef<double(double)> Rim,double Deep,double From,double To,int Boxes)
    {
        const double Half=(To-From)/(2.*Boxes);
        for(int J=0;J<Boxes;++J)
        {
            const double A=From+(2*J+1)*Half,Out=Rim(A),R=(In+Out)*.5,Mid=R*(1.+cos(Half))*.5;
            Block(Id,Hub+V(0,Mid*cos(A),Mid*sin(A)),V(Deep,(Out-In)*.5,R*sin(Half)),FQuat(V::ForwardVector,A));
        }
    }

    // One continuous tube, carried along its rows without a twist unless it gets some Wind, in
    // radians to a cm. Plane fixes the direction in which a flat section is thinnest. Girth and
    // Coat go by the way along it and the step around it. The light follows the surface as it is
    // built, so a joint, a flute or a swelling shows. An open tube has no end.
    void Tube(int Id,const TArray<FPace>& Path,TFunctionRef<double(double,int)> Girth,TFunctionRef<Ink(double,int)> Coat,
              int Sides,double Flat=1.,V Plane=FVector::ZeroVector,bool Open=false,double Wind=0)
    {
        FReefMesh& Mesh=Art(Id);
        const int K=Mesh.P.Num(),Start=Mesh.I.Num(),Last=Path.Num()-1,End=K+Last*Sides;
        V Side=Plane,Along=V::ZeroVector;
        double Way=0;
        for(int I=0;I<=Last;++I)
        {
            const V Here=Path[I].P;
            Along=(Path[FMath::Min(I+1,Last)].P-Path[FMath::Max(I-1,0)].P).GetSafeNormal();
            if(I==0 && Plane.IsNearlyZero())Side=Along^(FMath::Abs(Along.Z)<.9?V::UpVector:V::ForwardVector);
            Side=(Side-Along*(Side|Along)).GetSafeNormal();
            const V Over=Side^Along;
            if(I)Way+=V::Dist(Here,Path[I-1].P);
            for(int J=0;J<Sides;++J)
            {
                // The fold of every cell runs the way that a negative Wind turns.
                const double A=J*Whole/Sides+Wind*Way;
                Mesh.Vertex(At(Here+(Side*(cos(A)*Flat)+Over*sin(A))*Girth(Path[I].T,J)),V::ZeroVector,Coat(Path[I].T,J));
                if(!I)continue;
                const int A0=K+(I-1)*Sides+J,B0=K+(I-1)*Sides+(J+1)%Sides;
                Mesh.Tri(A0,B0+Sides,A0+Sides);
                Mesh.Tri(A0,B0,B0+Sides);
            }
        }
        if(!Open)
        {
            // The end is drawn in to a round tip.
            Mesh.Vertex(At(Path[Last].P+Along*(.6*Girth(1.,0))),V::ZeroVector,Coat(1.,0));
            for(int J=0;J<Sides;++J)Mesh.Tri(End+J,End+(J+1)%Sides,End+Sides);
        }
        Soften(Mesh,K,Start);
        // The foot is sawn flat.
        const int Cap=Mesh.P.Num();
        const V Facing=Heading.RotateVector((Path[0].P-Path[1].P).GetSafeNormal());
        for(int J=0;J<Sides;++J)
        {
            const V P=Mesh.P[K+J];
            Mesh.Vertex(P,Facing,Coat(0.,J));
            if(J>1)Mesh.Tri(Cap,Cap+J,Cap+J-1);
        }
    }
    // The same tube with a row at every point of the path, for a shape that counts them.
    void Loft(int Id,const TArray<V>& Path,TFunctionRef<double(double)> Girth,TFunctionRef<Ink(double,int)> Coat,
              int Sides,double Flat=1.,V Plane=FVector::ZeroVector)
    {
        TArray<FPace> Rows;
        for(int I=0;I<Path.Num();++I)Rows.Add({Path[I],double(I)/(Path.Num()-1)});
        Tube(Id,Rows,[&](double T,int){return Girth(T);},Coat,Sides,Flat,Plane);
    }
    void Limb(int Id,const TArray<V>& Path,double Thick,double Fine,const Ink& Paint,int Sides=6)
    {
        auto Girth=[=](double T){return FMath::Lerp(Thick,Fine,T);};
        auto Coat=[&](double,int){return Paint;};
        // Thin ones may turn in wider steps, and short ones need no more rows than they have.
        if(Path.Num()<4)Loft(Id,Path,Girth,Coat,Sides);
        else Tube(Id,Pace(Path,false,Thick<6?.62:.48),[&](double T,int){return Girth(T);},Coat,Sides);
    }
    // A carved limb. Soft flutes wind slowly around it, dark in the hollows, and it shades from one
    // colour into another. One that ends in the wave closes in a bud, which swells behind a narrow
    // neck and is drawn in to a round tip.
    void Bough(int Id,const TArray<V>& Path,double Thick,double Fine,uint32 From,uint32 To,int Sides=8)
    {
        const int Last=Path.Num()-1;
        const bool Rolled=Last>2 && ((Path[Last]-Path[Last-1]).GetSafeNormal()|(Path[Last-1]-Path[Last-2]).GetSafeNormal())<.86;
        // The bud takes up the last two spans of the path, and those are the shortest of the wave.
        auto Bud=[=](double T)
        {
            const double Back=(1.-T)*Last;
            return Rolled && Back<2.?sin(UE_DOUBLE_PI*(.22+.39*Back)):0.;
        };
        Tube(Id,Pace(Path),[&](double T,int J){return FMath::Lerp(Thick,Fine,T)*(J%2?.87:1.07)*(1.+.55*Bud(T));},
            [&](double T,int J){return Dim(Mix(From,To,T),(J%2?.66:1.08)*(1.+.16*Bud(T)));},Sides+Sides%2,1.,V::ZeroVector,false,-.005);
    }
    // A sawn timber, bent in the plane that faces Wide. Half gives its half width along Wide and its
    // half depth. A stout one has flat faces and crisp edges, planed off. Anything thinner is a
    // single skin with its edges eased, and a broad board is rounded over at both sides. There the
    // broad faces count for most of the light at a corner, so they still look flat. All of them are
    // soft along their length, so a taper, a waist or a flare is lit as it is cut. Every point of the
    // path stays a row, unless Keep is off and the rows only follow the bend.
    void Strap(int Id,const TArray<V>& Path,V Wide,TFunctionRef<V2(double)> Half,TFunctionRef<Ink(double)> Coat,bool Keep=true)
    {
        // Which way each edge lies from the middle, and along which axis it is planed.
        static constexpr double Planed[8][4]={{1,-1,0,1},{1,1,0,1},{1,1,1,0},{-1,1,1,0},{-1,1,0,1},{-1,-1,0,1},{-1,-1,1,0},{1,-1,1,0}};
        static constexpr double Rounded[6][4]={{1,-1,1,0},{1,0,0,0},{1,1,1,0},{-1,1,1,0},{-1,0,0,0},{-1,-1,1,0}};
        FReefMesh& Mesh=Art(Id);
        const TArray<FPace> Rows=Pace(Path,Keep,Keep?.45:.48);
        const int Last=Rows.Num()-1;
        const V2 Heel=Half(0.);
        const bool Stout=FMath::Min(Heel.X,Heel.Y)>=8.5,Board=!Stout && Heel.X>2.*Heel.Y;
        const int Corners=Board?6:8;
        TArray<V> Edges[8];
        for(int I=0;I<=Last;++I)
        {
            const V Along=(Rows[FMath::Min(I+1,Last)].P-Rows[FMath::Max(I-1,0)].P).GetSafeNormal(),Lift=(Along^Wide).GetSafeNormal();
            const V2 H=Half(Rows[I].T);
            const double Cut=Board?FMath::Min(3.4,.8*H.Y):FMath::Min(2.6,.24*FMath::Min(H.X,H.Y));
            for(int J=0;J<Corners;++J)
            {
                const double* Lie=Board?Rounded[J]:Planed[J];
                Edges[J].Add(Rows[I].P+Wide*(Lie[0]*(H.X-Lie[2]*Cut))+Lift*(Lie[1]*(H.Y-Lie[3]*Cut)));
            }
        }
        if(Stout)for(int J=0;J<Corners;++J)
            Band(Mesh,Edges[J],Edges[(J+1)%Corners],[&](int I){return Dim(Coat(Rows[I].T),J%2?1.2:1.);},false);
        else Mould(Mesh,Last,Corners,true,[&](int I,int J){return Edges[J][I];},[&](int I,int J){return Dim(Coat(Rows[I].T),Board && J%3==1?1.14:1.);});
        Butt(Mesh,Edges,Corners,0,false,Coat(0.));
        Butt(Mesh,Edges,Corners,Last,true,Coat(1.));
    }
    // Four boards around a squared timber. One pair runs through the other, and a peg outside each
    // joint keeps it shut.
    void Collar(int Id,V P,V Along,double HX,double HY,const Ink& Paint)
    {
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Along);
        const V Out=Q.GetAxisX(),Beside=Q.GetAxisY();
        auto Coat=[&](double){return Paint;};
        for(double End:{-1.,1.})
        {
            const V Front=P+Out*(End*(HX+4.)),Flank=P+Beside*(End*(HY+4.));
            Strap(Id,{Front-Beside*(HY+13.),Front+Beside*(HY+13.)},Along,[](double){return V2(7,4);},Coat);
            Strap(Id,{Flank-Out*(HX+15.),Flank+Out*(HX+15.)},Along,[](double){return V2(5.5,4);},Coat);
            for(double Side:{-1.,1.})
            {
                const V Peg=Flank+Out*(Side*(HX+11.4));
                Dowel(Id,Peg-Along*9.,Peg+Along*9.,2.4,Cream,5);
            }
        }
    }
    // A crystal with flat faces. Every other face catches more light.
    void Shard(int Id,V Root,V Tip,double R,const Ink& Deep,const Ink& Bright,int Sides=6)
    {
        FReefMesh& Mesh=Art(Id);
        const V Run=Tip-Root;
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal());
        auto Mark=[&](int J,double T,double K)
        {
            const double A=J*Whole/Sides;
            return At(Root+Run*T+Q.RotateVector(V(cos(A),sin(A),0)*(R*K)));
        };
        for(int J=0;J<Sides;++J)
        {
            const Ink& Paint=J%2?Bright:Deep;
            Mesh.Quad(Mark(J,0,.84),Mark(J+1,0,.84),Mark(J+1,.8,1),Mark(J,.8,1),Paint);
            Mesh.Quad(Mark(J,.8,1),Mark(J+1,.8,1),Mark(J+1,1,.05),Mark(J,1,.05),Paint);
        }
    }
    // Collision for one straight run of a limb. HX lies along X while the run
    // stays in the YZ plane.
    void Brace(int Id,V A,V B,double HX,double HY=0)
    {
        const V Run=B-A;
        Block(Id,(A+B)*.5,V(HX,HY>0?HY:HX,Run.Size()*.5),FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal()));
    }
    // Collision for a curved limb, as straight pieces between two of its points.
    void Sleeve(int Id,const TArray<V>& Path,int From,int To,int Pieces,double HX,double HY=0)
    {
        for(int J=0;J<Pieces;++J)
            Brace(Id,Path[From+(To-From)*J/Pieces],Path[From+(To-From)*(J+1)/Pieces],HX,HY);
    }
    // Rope wound around a joint. All of its turns are one soft skin with the strands painted on,
    // and both ends are tucked in.
    void Lash(int Id,V P,V Axis,double R,int Turns=3,double Gauge=4.2)
    {
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Axis.GetSafeNormal());
        const int Sides=R<11.?7:R<15.?8:10;
        Mould(Art(Id),2*Turns,Sides,true,[&](int J,int K)
        {
            const double A=K*Whole/Sides,Reach=J==0 || J==2*Turns?.9*R:J%2?R+Gauge:R+.2*Gauge;
            return P+Q.RotateVector(V(cos(A)*Reach,sin(A)*Reach,(J-Turns)*Gauge*.85));
        },[&](int J,int K){return Dim(Cordage,(J%2?1.08:.5)*((J/2+K)%2?1.:.84));});
    }
    // Rope wound around two uprights that stand side by side.
    void Belt(int Id,V A,double RA,V D,double RD,int Turns,double Gauge=4.)
    {
        const V Way=(D-A).GetSafeNormal2D(),Over(-Way.Y,Way.X,0);
        for(int K=0;K<Turns;++K)
        {
            TArray<V> Path;
            for(int J=0;J<=10;++J)
            {
                const bool Far=J%10>4;
                const double Angle=(J%5*.25+(Far?-.5:.5))*UE_DOUBLE_PI;
                Path.Add((Far?D:A)+(Way*cos(Angle)+Over*sin(Angle))*((Far?RD:RA)+Gauge*.5)+Rise(K*Gauge*1.9));
            }
            Limb(Id,MoveTemp(Path),Gauge,Gauge,Cordage,4);
        }
    }
    // A drop of glass. Its shoulder is a third of the way down and its foot gathers the light. Only a
    // large one is worth more than a ring.
    void Drop(int Id,V Top,double Length,double R,const Ink& Paint,int Sides=5)
    {
        const V Foot=Top-Rise(Length);
        const Ink Bright=Dim(Paint,1.25),Dark=Dim(Paint,.72);
        if(R<6.5)Spin(Id,Foot,Sides,{{0,0,Bright},{R,.66*Length,Paint},{0,Length,Dark}});
        else Spin(Id,Foot,Sides+2,{{0,0,Bright},{.56*R,.2*Length,Bright},{.98*R,.52*Length,Paint},{.8*R,.76*Length,Dim(Paint,.9)},{0,Length,Dark}});
    }
    // A sheet over U and W from 0 to 1. Shape gives points, Coat one colour to
    // each cell. Slack is negative for a stiff sheet that never moves. Puff leans
    // the light at the corners of a cell outwards, so that each looks padded.
    // Without it the light belongs to the sheet, and cells of one colour share their corners.
    void Sheet(int Id,int NU,int NW,TFunctionRef<V(double,double)> Shape,TFunctionRef<double(double,double)> Slack,TFunctionRef<Ink(int,int)> Coat,double Puff=0)
    {
        constexpr double E=.004;
        FReefMesh& Mesh=Slack(0,0)<0?Art(Id):Ribbon(Id);
        TArray<int> Seats;    // the last corner that was laid at each place
        Seats.Init(INDEX_NONE,(NU+1)*(NW+1));
        for(int J=0;J<NW;++J)for(int I=0;I<NU;++I)
        {
            int K[4];
            const Ink Paint=Coat(I,J);
            const V Middle=Puff>0?Shape((I+.5)/NU,(J+.5)/NW):V::ZeroVector;
            for(int C=0;C<4;++C)
            {
                const int Col=I+(C==1 || C==2),Row=J+(C>1);
                int& Seat=Seats[Col+Row*(NU+1)];
                if(Puff>0 || Seat==INDEX_NONE || Mesh.Colors[Seat]!=Paint.Color)
                {
                    const double U=double(Col)/NU,W=double(Row)/NW,Free=Slack(U,W);
                    const V Along=Shape(U+E,W)-Shape(U-E,W),Across=Shape(U,W+E)-Shape(U,W-E),Spot=Shape(U,W);
                    const V Lean=Puff>0?(Spot-Middle).GetSafeNormal()*Puff:V::ZeroVector;
                    Seat=Mesh.P.Num();
                    Mesh.Vertex(At(Spot),Heading.RotateVector(((Along^Across).GetSafeNormal()+Lean).GetSafeNormal()),Paint);
                    if(Free>=0)Mesh.UV.Last().X=Free;
                }
                K[C]=Seat;
            }
            Mesh.Tri(K[0],K[2],K[1]);
            Mesh.Tri(K[0],K[3],K[2]);
        }
    }
    // One petal, cupped towards Way x Side: a heel, a belly of three corners and a tip. The heel lies in
    // shade and the tip is pale. A long one has a second belly, which rounds it off. Slack is
    // negative for a stiff one.
    void Petal(int Id,V Root,V Way,V Side,double Length,double Wide,double Slack,const Ink& Paint)
    {
        static constexpr double Short[][2]={{.55,1}},Long[][2]={{.38,.86},{.74,.96}};
        FReefMesh& Mesh=Slack<0?Art(Id):Ribbon(Id);
        const int Bellies=Length<20.?1:2,K=Mesh.P.Num(),Start=Mesh.I.Num(),End=K+1+3*Bellies;
        const double (*Rows)[2]=Bellies>1?Long:Short;
        const V Fold=Way^Side;
        auto Put=[&](V P,double Light)
        {
            Ink Coat=Dim(Paint,Light);
            if(Slack>=0)Coat.Rough=float(Slack);
            Mesh.Vertex(At(P),V::ZeroVector,Coat);
        };
        Put(Root,.62);
        for(int J=0;J<Bellies;++J)
        {
            const V Rib=Root+Way*(Length*Rows[J][0]);
            const double Broad=Wide*Rows[J][1];
            for(double S:{-1.,0.,1.})Put(Rib+Side*(S*Broad)+Fold*(Broad*(.36*S*S-.06)),.9+.08*S+.1*J);
        }
        Put(Root+Way*Length,1.14);
        Mesh.Tri(K,K+2,K+1);
        Mesh.Tri(K,K+3,K+2);
        for(int J=1;J<Bellies;++J)for(int Half:{0,1})
        {
            const int Low=K+3*J-2+Half,High=Low+3;
            Mesh.Tri(Low,High+1,High);
            Mesh.Tri(Low,Low+1,High+1);
        }
        Mesh.Tri(End,End-3,End-2);
        Mesh.Tri(End,End-2,End-1);
        Soften(Mesh,K,Start);
    }
    // A broad leaf or sail, folded along its rib and drawn to a point at both ends. It leaves Root
    // along Way and bends towards Fall. One half is lighter, and the two shade into each other
    // over the rib. Slack is negative for a stiff one.
    void Leaf(int Id,V Root,V Way,V Side,V Fall,double Length,double Wide,double Slack,const Ink& Light,const Ink& Shade,int Cuts=4)
    {
        Skin(Id,2,Cuts+1,[&](double U,double W)
        {
            const double K=1.-2.*U,Broad=Wide*FMath::Max(0.,sin(UE_DOUBLE_PI*pow(W,.78)));
            return Root+Way*(Length*W)+Fall*(Length*.5*W*W)+Side*(K*Broad)+(Way^Side)*(Broad*(.34*K*K-.03));
        },
        [=](double,double W){return Slack<0?-1.:Slack*W;},
        [&](double U,double W){return Dim(Tinge(Shade,Light,1.-U),(U>.4 && U<.6?1.16:1.)*FMath::Lerp(.7,1.12,FMath::Min(1.,1.4*W)));});
    }
    // Work sewn or inlaid on both faces of a flat sheet. Every other corner can
    // be drawn in. Slack matches the cloth, or is negative on wood.
    void Patch(int Id,V P,V U,V W,int Corners,double Dent,double Slack,const Ink& Paint,double Off=1.6)
    {
        Sew(Id,[&](double A,double E){return P+U*A+W*E;},[=](double,double){return Slack;},0,0,1,1,Corners,Dent,Paint,Off);
    }
    // The same work on a curved sheet, which gives its own Shape and Slack. Only is the one face, 1 or
    // -1, that shows on something solid.
    void Sew(int Id,TFunctionRef<V(double,double)> Shape,TFunctionRef<double(double,double)> Slack,double U,double W,double RU,double RW,
             int Corners,double Dent,const Ink& Paint,double Off,double Only=0)
    {
        const bool Stiff=Slack(U,W)<0;
        FReefMesh& Mesh=Stiff?Art(Id):Ribbon(Id);
        const V Out=((Shape(U+RU,W)-Shape(U-RU,W))^(Shape(U,W+RW)-Shape(U,W-RW))).GetSafeNormal();
        const Ink Heart=Dim(Paint,1.12),Hem=Dim(Paint,.94);
        for(double Face:{-1.,1.})
        {
            if(Face*Only<0)continue;
            const int K=Mesh.P.Num();
            for(int J=0;J<=Corners;++J)
            {
                const double A=(J-1)*Whole/Corners,R=J?(J%2?1.:Dent):0.;
                const double PU=U+RU*R*cos(A),PW=W+RW*R*sin(A);
                Mesh.Vertex(At(Shape(PU,PW)+Out*(Face*Off)),Heading.RotateVector(Out*Face),J?Hem:Heart);
                if(!Stiff)Mesh.UV.Last().X=Slack(PU,PW);
                if(!J)continue;
                const int Next=K+J%Corners+1;
                Mesh.Tri(K,Face>0?Next:K+J,Face>0?K+J:Next);
            }
        }
    }
    // An open flower that faces along Way. Small ones do without a heart.
    void Bloom(int Id,V P,V Way,double R,int Count,double Slack,const Ink& Petals,const Ink& Heart)
    {
        const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,Way);
        for(int J=0;J<Count;++J)
        {
            const double A=J*Whole/Count;
            const V Out=Q.RotateVector(V(cos(A),sin(A),.24)),Side=Q.RotateVector(V(-sin(A),cos(A),0));
            Petal(Id,P,Out,Side,R,R*(2.3/Count),Slack,Petals);
        }
        if(R>14.)Spin(Id,P,6,{{.22*R,.04*R,Dim(Heart,.66)},{.17*R,.2*R,Heart},{0,.28*R,Dim(Heart,1.15)}},Q);
    }
    void Cord(int Id,V A,V B,double Sag,int Count,double Gauge=1.9,const Ink& Paint=Umber)
    {
        TArray<V> Path;
        for(int I=0;I<=Count;++I)Path.Add(Slung(A,B,Sag,double(I)/Count));
        Limb(Id,MoveTemp(Path),Gauge,Gauge,Paint,4);
    }
    static V Slung(V A,V B,double Sag,double T){return FMath::Lerp(A,B,T)-Rise(4.*Sag*T*(1.-T));}

    // A strip fastened along one edge that loosens towards its free end, where a broad one is cut to
    // a swallowtail. Such a one also hangs in a slow wave.
    void Hang(int Id,V Top,V Half,V Fall,int Cuts,double Slack,TFunctionRef<Ink(int)> Coat)
    {
        const int Cols=Half.Size()>4.?2:1;
        const V Out=(Half^Fall).GetSafeNormal()*(Cols>1?2.4:0.);
        Mould(Ribbon(Id),Cuts,Cols,false,[&](int J,int K)
        {
            const double T=double(J)/Cuts,S=2.*K/Cols-1.,Notch=J==Cuts && Cols>1 && K==1?.1:0.;
            return Top+Half*S+Fall*(T-Notch)+Out*(T*sin(5.4*T+.9*S));
        },[&](int J,int)
        {
            Ink Dyed=Coat(FMath::Min(J,Cuts-1));
            Dyed.Rough=float(Slack*FMath::Square(double(J)/Cuts));
            return Dyed;
        });
    }
    // A paper lantern. The paper is one lit skin that burns hottest around its middle, and a gilt hoop
    // holds it at each shoulder. The lower cap is open, so from below the flame shows through it.
    void Lamp(int Id,V Hook,double Drop,double R,uint32 Hue)
    {
        // Radius and height in shares of R, and how far the dye gives way to the flame.
        static constexpr double Paper[][3]={{.5,-1.14,0},{.9,-.82,.3},{.985,-.42,.6},{1,0,.66},{.985,.42,.5},{.9,.82,.24},{.5,1.14,0}};
        const V P=Hook-Rise(Drop+1.23*R);
        const int Steps=Facets(R);
        const Ink Frame(0x552837,.44f,.49f),Gilt(0xfbd67d,.26f,.58f,1.f);
        auto Lit=[&](double Heat){return Ink(FMath::Lerp(Dye(Hue,.62f),Dye(0xffc050,1.f),float(Heat)));};
        Wire(Id,Hook,P+Rise(1.2*R),1.8,Umber);
        Mould(Art(Id),6,Steps,true,[&](int J,int K)
        {
            const double A=K*Whole/Steps;
            return P+V(cos(A)*Paper[J][0],sin(A)*Paper[J][0],Paper[J][1])*R;
        },[&](int J,int){return Lit(Paper[J][2]);});
        for(double Side:{-1.,1.})
            Spin(Id,P+Rise(.84*Side*R),Steps,{{(Side<0?.8:.885)*R,-.052*R,Dim(Gilt,.7)},{.945*R,0,Gilt},{(Side<0?.885:.8)*R,.052*R,Dim(Gilt,.86)}});
        Spin(Id,P,Steps,{{.56*R,1.04*R,Dim(Frame,.7)},{.63*R,1.1*R,Frame},{.6*R,1.21*R,Dim(Frame,1.5)},{0,1.26*R,Dim(Frame,1.3)}});
        Spin(Id,P,Steps,{{.42*R,-1.1*R,Dim(Frame,1.5)},{.46*R,-1.24*R,Dim(Frame,1.2)},{.62*R,-1.2*R,Frame},{.6*R,-1.03*R,Dim(Frame,.8)}});
        Spin(Id,P,Steps,{{0,-1.12*R,Lit(.75)},{.44*R,-1.15*R,Lit(.45)}});
        // The tassel hangs from inside the cap.
        Spin(Id,P,6,{{0,-1.87*R,Dim(Gilt,1.1)},{.1*R,-1.78*R,Dim(Gilt,.9)},{.115*R,-1.34*R,Gilt},{.04*R,-1.1*R,Dim(Gilt,.6)}});
        Kindle(Id,At(P),R,Hue);
    }
    // Leaves at the foot of a work. They are never cover.
    void Tuft(const FStyle& Style,double X,double Y,double Scale)
    {
        if(Draw && Style.Leaf)Garden.Graft(Style.Leaf,At(V(X,Y,Earth(X,Y)-3.)),X+Y,Scale);
    }
};

// A place on a painted centreline. Arms are the paths that leave it, in
// order of angle. Out bisects the widest gap between them, which is the
// outside of a bend, the head of a junction or straight on from an end.
// Spread is the narrowest gap. It is widest in the middle of a junction.
struct FStop
{
    V2 At,Out;
    TArray<V2,TInlineAllocator<4>> Arms;
    static constexpr int RayCount=60;
    double Turn=0,View=0;
    int Region=0,Spread=2*RayCount;
    bool Last=false;
};

// What a work asks of its site. End, Bend and View are preferences.
struct FBrief
{
    double Radius,Level,End,Bend,View;
};

// The ways out of a stop, each with the colour of the place it reaches.
using FWays=TArray<TPair<V2,uint32>,TInlineAllocator<4>>;
// A guide stone on the verge of a paved arm. Along runs out of the junction and Away leaves the
// road. Rank counts the stones of one verge outwards, and Hue is where the arm leads.
struct FGuide
{
    V2 At,Along,Away;
    uint32 Hue;
    int Rank;
};

struct FSurvey
{
    static constexpr double Bin=2000.;
    static constexpr int Bins=192;
    const FNightLandscape& Island;
    TArray<int> First,Items;
    TArray<FStop> Stops;
    TArray<TPair<V2,int>> Works;
    explicit FSurvey(const FNightLandscape& Level):Island(Level)
    {
        Sort();
        Trace();
    }

    static int Slot(double A){return FMath::Clamp(int((A+NightReach::Half)/Bin),0,Bins-1);}

    // Two passes over the obstacles. The first counts each bin.
    void Sort()
    {
        First.Init(0,Bins*Bins+1);
        TArray<int> Next;
        for(int Pass:{0,1})
        {
            for(int I=0;I<Island.Obstacles.Num();++I)
            {
                const FNightBlock& B=Island.Obstacles[I];
                const double R=B.Extent.Size();
                const int X0=Slot(B.Center.X-R),X1=Slot(B.Center.X+R),Y0=Slot(B.Center.Y-R),Y1=Slot(B.Center.Y+R);
                for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
                {
                    if(Pass)Items[Next[X+Y*Bins]++]=I;
                    else ++First[X+Y*Bins+1];
                }
            }
            if(Pass)break;
            for(int I=0;I<Bins*Bins;++I)First[I+1]+=First[I];
            Items.SetNumUninitialized(First.Last());
            Next=First;
        }
    }
    // Free ground to the closest obstacle, up to a limit. Measuring along the
    // line of separation never overstates it. Altitude is ignored.
    double Gap(V2 P,double Limit) const
    {
        const int X0=Slot(P.X-Limit),X1=Slot(P.X+Limit),Y0=Slot(P.Y-Limit),Y1=Slot(P.Y+Limit);
        for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
            for(int K=First[X+Y*Bins];K<First[X+Y*Bins+1];++K)
            {
                const FNightBlock& B=Island.Obstacles[Items[K]];
                const V Apart(P-V2(B.Center),0.);
                const double Length=Apart.Size();
                if(Length-B.Extent.Size()>=Limit)continue;
                const V Facing=B.Rotation.UnrotateVector(Apart.GetSafeNormal()).GetAbs();
                Limit=FMath::Min(Limit,Length-(Facing|B.Extent));
            }
        return Limit;
    }

    // Points away from the closest path. It is shorter than one wherever two
    // paths are equally close.
    static V2 Grade(V2 P)
    {
        constexpr double E=NightReach::Pitch;
        return V2(NightReach::Trail(P+V2(E,0))-NightReach::Trail(P-V2(E,0)),
                  NightReach::Trail(P+V2(0,E))-NightReach::Trail(P-V2(0,E)))/(2.*E);
    }

    // The painted field is exact a few metres out but coarse on the line
    // itself. Step back to the line from the verge to find its middle.
    void Trace()
    {
        constexpr double Mesh=1000.,Cell=880.,Edge=NightReach::Half-4000.;
        constexpr int Side=int(2.*NightReach::Half/Cell)+2;
        TArray<int> Seats;
        Seats.Init(INDEX_NONE,Side*Side);
        for(double Y=-Edge;Y<=Edge;Y+=Mesh)for(double X=-Edge;X<=Edge;X+=Mesh)
        {
            const V2 P(X,Y);
            const double D=NightReach::Trail(P);
            if(D<780. || D>1700.)continue;
            const V2 Away=Grade(P);
            if(Away.SizeSquared()<.9)continue;
            FStop Stop;
            Stop.At=P-Away.GetSafeNormal()*D;
            const int CX=int((Stop.At.X+NightReach::Half)/Cell),CY=int((Stop.At.Y+NightReach::Half)/Cell);
            if(CX<2 || CY<2 || CX>Side-3 || CY>Side-3)continue;
            bool Taken=false;
            for(int J=CY-2;J<=CY+2;++J)for(int I=CX-2;I<=CX+2;++I)
            {
                const int Seat=Seats[I+J*Side];
                Taken=Taken || (Seat!=INDEX_NONE && V2::DistSquared(Stops[Seat].At,Stop.At)<FMath::Square(1240.));
            }
            if(Taken || !Read(Stop))continue;
            Seats[CX+CY*Side]=Stops.Add(MoveTemp(Stop));
        }
    }

    // A ring of samples crosses every path that leaves a stop once. The
    // halfway sample drops a separate path that only passes close by.
    static bool Read(FStop& Stop)
    {
        constexpr int N=FStop::RayCount;
        constexpr double Ring=2600.;
        const double Z=NightReach::Height(Stop.At.X,Stop.At.Y);
        if(Z<70. || NightReach::Trail(Stop.At)>320. || NightReach::Clearance(Stop.At)<500.)return false;
        bool On[N];
        int Quiet=INDEX_NONE;
        for(int J=0;J<N;++J)
        {
            const V2 D(cos(J*Whole/N),sin(J*Whole/N));
            On[J]=NightReach::Trail(Stop.At+D*Ring)<430. && NightReach::Trail(Stop.At+D*(Ring*.5))<560.;
            if(!On[J])Quiet=J;
        }
        if(Quiet==INDEX_NONE)return false;
        V2 Sum(0,0);
        for(int K=1;K<=N;++K)
        {
            const int J=(Quiet+K)%N;
            if(On[J])Sum+=V2(cos(J*Whole/N),sin(J*Whole/N));
            else if(!Sum.IsZero())
            {
                Stop.Arms.Add(Sum.GetSafeNormal());
                Sum=V2(0,0);
            }
        }
        if(Stop.Arms.IsEmpty() || Stop.Arms.Num()>4)return false;
        Face(Stop);
        Stop.Last=Stop.Arms.Num()==1 && NightReach::Trail(Stop.At-Stop.Arms[0]*950.)>800.;
        for(int J=0;J<8;++J)for(double Far:{5000.,12000.})
        {
            const V2 P=Stop.At+V2(cos(J*Whole/8.),sin(J*Whole/8.))*Far;
            Stop.View+=FMath::Clamp((Z-NightReach::Height(P.X,P.Y)-100.)/1600.,0.,1.)/16.;
        }
        Stop.Region=NightReach::Climate(Stop.At).Region();
        return true;
    }
    static void Face(FStop& Stop)
    {
        const int Count=Stop.Arms.Num();
        // Each arm is the midpoint of consecutive occupied rays.
        // Its heading is exact in half-ray units. Tiny differences in
        // atan2 on equal gaps used to pick a different junction on ARM
        // and x64, shifting every subsequent destructible panel ID.
        constexpr int Divisions=2*FStop::RayCount;
        constexpr double Unit=Whole/Divisions;
        int Widest=0;
        for(int I=0;I<Count;++I)
        {
            const V2 A=Stop.Arms[I],B=Stop.Arms[(I+1)%Count];
            int Wide=FMath::RoundToInt(atan2(A.X*B.Y-A.Y*B.X,A|B)/Unit);
            if(Wide<=0)Wide+=Divisions;
            Stop.Spread=FMath::Min(Stop.Spread,Wide);
            if(Wide<=Widest)continue;
            Widest=Wide;
            Stop.Out=A.GetRotated(FMath::RadiansToDegrees(Wide*Unit*.5));
        }
        Stop.Turn=Count==2?FMath::Min(1.,(Widest-FStop::RayCount)*Unit):0.;
    }

    // Follow one path to the first named place. A longer path takes the
    // colour of the land it leads into. It always keeps to the straightest
    // way through a junction.
    static int Lead(V2 P,V2 Dir)
    {
        constexpr double Stride=1500.;
        const auto& Places=ANightIsland::Places();
        for(int I=0;I<34;++I)
        {
            V2 Best(Dir);
            double Least=BIG_NUMBER;
            for(int J=-6;J<=6;++J)
            {
                const V2 D=Dir.GetRotated(J*11.);
                const double Off=NightReach::Trail(P+D*Stride)+FMath::Abs(J)*26.;
                if(Off>=Least)continue;
                Least=Off;
                Best=D;
            }
            if(Least>760.)break;
            P+=Best*Stride;
            Dir=Best;
            for(int K=0;K<FMath::Min(Places.Num(),int(UE_ARRAY_COUNT(Dyes)));++K)
                if(V2::DistSquared(P,Places[K].At)<FMath::Square(Places[K].Flatten+1900.))return K;
        }
        return NightReach::Climate(P).Region();
    }

    // Twelve metres beyond every reserved lot, a free lane, level ground and
    // room around the trees.
    bool Fits(V2 P,double Radius,double Level,double Room,double& Relief) const
    {
        if(NightReach::Clearance(P)<1260.+Radius || NightReach::Trail(P)<470.+Radius)return false;
        double Low=NightReach::Height(P.X,P.Y),High=Low;
        for(int J=0;J<8;++J)
        {
            const double Z=NightReach::Height(P.X+Radius*cos(J*Whole/8.),P.Y+Radius*sin(J*Whole/8.));
            Low=FMath::Min(Low,Z);
            High=FMath::Max(High,Z);
        }
        Relief=High-Low;
        if(Low<70. || Relief>Level || Gap(P,Radius+Room)<Radius+Room)return false;
        for(const V& Cache:Island.Caches)
            if(V2::DistSquared(P,V2(Cache))<FMath::Square(Radius+200.))return false;
        return true;
    }
    // The closest work whose kind lies between Low and High.
    double Closest(V2 P,int Low=0,int High=MAX_int32) const
    {
        double Best=BIG_NUMBER;
        for(const auto& Work:Works)
            if(Work.Value>=Low && Work.Value<=High)Best=FMath::Min(Best,V2::Distance(P,Work.Key));
        return Best;
    }

    // Where guide stones may stand about a junction of the paved roads: on both verges of every
    // paved arm, three to a verge and closer together towards the middle. The asphalt is surveyed
    // exactly, so each keeps one distance from its centreline round any bend, 156 cm off the tar
    // and clear of the worn shoulder. A stone that would come near another road or a doorstep
    // path, a lot, the gardens of a town, a cache, a work, a steep bank or anything solid is left
    // out, and the next one takes its rank. This reads the survey and adds nothing to it, so no
    // later choice can depend on a stone.
    void Guides(const FStop& Stop,const FWays& Ways,TArray<FGuide>& Stones) const
    {
        static constexpr double Off=456.,Limit=1500.,E=40.;
        auto Stray=[](V2 Q){return NightPaving::Stray(Q,Limit);};
        auto Leave=[&](V2 Q){return V2(Stray(Q+V2(E,0))-Stray(Q-V2(E,0)),Stray(Q+V2(0,E))-Stray(Q-V2(0,E))).GetSafeNormal();};
        if(Stray(Stop.At)>300.)return;
        for(int J=0;J<Stop.Arms.Num();++J)for(double Hand:{-1.,1.})
        {
            const V2 Arm=Stop.Arms[J];
            int Rank=0;
            for(double Far:{860.,1230.,1680.})
            {
                V2 P=Stop.At+Arm*Far;
                if(Stray(P)>360.)break;    // a dirt lane, or the asphalt has ended
                P+=V2(-Arm.Y,Arm.X)*(Hand*Off);
                for(int Pass=0;Pass<3;++Pass)P+=Leave(P)*(Off-Stray(P));
                const V2 Away=Leave(P),Along(-Away.Y,Away.X);
                const double Z=NightReach::Height(P.X,P.Y);
                if(Away.IsZero() || FMath::Abs(Stray(P)-Off)>6. || NightReach::Trail(P)<400. ||NightReach::Clearance(P)<700. || Z<70. ||
                   FMath::Abs(NightReach::Height(P.X+60.*Away.X,P.Y+60.*Away.Y)-Z)>24. || Gap(P,110.)<110. || Closest(P)<500. ||
                   Stones.ContainsByPredicate([&](const FGuide& Other){return V2::DistSquared(Other.At,P)<FMath::Square(280.);}) ||
                   Island.Caches.ContainsByPredicate([&](const V& Cache){return V2::DistSquared(V2(Cache),P)<FMath::Square(240.);}) ||
                   ANightIsland::Places().ContainsByPredicate([&](const FNightPlace& Town)
                       {return V2::DistSquared(Town.At,P)<FMath::Square(Town.Flatten+3500.);}))continue;
                Stones.Add({P,(Along|Arm)<0.?-Along:Along,Away,Ways[J].Value,Rank++});
            }
        }
    }

    // Weigh every verge in one land. Works spread out, reward the end of a
    // path or the outside of a bend, and never repeat within sight. Ease
    // accepts rougher ground.
    bool Choose(const FBrief& Brief,int Kind,int Region,double Ease,V2& Site) const
    {
        double Best=-BIG_NUMBER;
        for(const FStop& Stop:Stops)
        {
            if(Stop.Region!=Region || Stop.Arms.Num()>2 || (Stop.Arms.Num()==1 && !Stop.Last))continue;
            for(double Side:{1.,-1.})
            {
                if(Side<0 && Stop.Last)continue;
                for(double Extra:{30.,230.,520.})
                {
                    const V2 P=Stop.At+Stop.Out*(Side*(Brief.Radius+480.+Extra));
                    const double Near=Closest(P);
                    if(Near<14000. || Closest(P,Kind,Kind)<60000.)continue;
                    double Score=(Stop.Last?Brief.End:Side*Stop.Turn*Brief.Bend)+Stop.View*Brief.View
                        +FMath::Min(Near,42000.)/70000.-Extra*.0005;
                    double Relief=0;
                    if(Score<=Best || !Fits(P,Brief.Radius,Brief.Level*Ease,360.,Relief))continue;
                    Score-=.5*Relief/Brief.Level;
                    if(Score<=Best)continue;
                    Best=Score;
                    Site=P;
                }
            }
        }
        return Best>-BIG_NUMBER;
    }
};

// A solid seat. One board runs its whole length. It rolls up into an arm at
// one end and breaks like a wave at the other. A woven runner hangs over it.
static void Bench(FWork& B,const FStyle& S,double X,double Y,double Yaw,double Half=86.)
{
    const int Id=B.Panel(Part::Timber,110);
    const FBed Lie=B.Bed(X,Y,Half);
    const V Seat(X,Y,Lie.High+42.);
    const FQuat Q(V::UpVector,Yaw);
    const double Low=Lie.Low-16.,Deep=(Seat.Z-Low)*.5;
    B.Block(Id,Seat-Rise(Deep),V(Half,23,Deep),Q);
    if(!B.Draw)return;
    const V Along=Q.GetAxisX(),Across=Q.GetAxisY();
    const double End=Half-24.;
    // The stone under it has its upright corners planed off.
    B.Ashlar(Id,8,Low,Seat.Z-6.,S.Stone(),[&](int J,double In)
    {
        const bool Broad=J%4==1 || J%4==2;
        const double HX=Half-12.-In-(Broad?3.2:0.),HY=18.-In-(Broad?0.:3.2);
        return V(X,Y,0)+Along*(J<2 || J>5?HX:-HX)+Across*(J<4?HY:-HY);
    });
    TArray<V> Arm,Path;
    Curl(Arm,Seat-Along*End,-Along,V::UpVector,33.,1.15,10);
    for(int J=Arm.Num()-1;J>=0;--J)Path.Add(Arm[J]);
    for(double T:{-1.,-.3,.3,1.})Path.Add(Seat+Along*(End*T)-Rise(2.4*(1.-T*T)));
    Curl(Path,Path.Last(),Along,-V::UpVector,25.,1.1,10);
    B.Strap(Id,Path,Across,[](double T){return V2(14.+11.*FMath::Min(1.,3.4*FMath::Min(T,1.-T)),3.2);},
        [&](double T){return Mix(S.Timber,0xeec48c,sin(UE_DOUBLE_PI*T)*.72);},false);
    // Each roll closes around a turned pin.
    for(const V& Roll:{Path[0],Path.Last()})B.Dowel(Id,Roll-Across*16.,Roll+Across*16.,4.,S.Glaze(),10);
    const V Fold=Seat-Along*(Half*.24);
    TArray<V> Runner;
    for(const V2& P:{V2(28,-25),V2(28.4,-2),V2(25,2.4),V2(-25,2.4),V2(-28.4,-2),V2(-28,-25)})Runner.Add(Fold+Across*P.X+Rise(P.Y));
    B.Strap(Id,Runner,Along,[](double){return V2(18,1.3);},[&](double T){return Mix(S.Trim,S.Silk,FMath::Square(2.*T-1.)*.8);},false);
}
// A turned stone seat with a waist and a cushion.
static void Stool(FWork& B,const FStyle& S,double X,double Y,double R=38.)
{
    const int Id=B.Panel(Part::Masonry,150);
    const FBed Lie=B.Bed(X,Y,R);
    const double Low=Lie.Low-16.,Top=Lie.High+40.;
    B.Block(Id,V(X,Y,(Low+Top)*.5),V(R*.82,R*.82,(Top-Low)*.5),FQuat(V::UpVector,.4));
    if(!B.Draw)return;
    // The engraver wraps the stone, so each half of it stays a plain cone. A bead is turned where the
    // two meet, and a piped seam runs round the edge of the cushion.
    const V P(X,Y,Top);
    const FPaint Stone=S.Stone(),Piping(S.Silk,.7f),Seat=S.Glaze();
    const int Folds=R>50.?8:7,Steps=4*Folds;
    B.Lathe(Id,P,Low-Top,-27,R*.95,R*.74,Stone,Steps);
    B.Lathe(Id,P,-27,-9,R*.74,R*.94,Stone,Steps);
    B.Spin(Id,P-Rise(27.),Steps,{{R*.744,-.065*R,Dim(Stone,.72)},{R*.8,0,Dim(Stone,1.1)},{R*.76,.065*R,Dim(Stone,.86)}});
    B.Spin(Id,P,Steps,{{R*.93,-9.2,Dim(Piping,.5)},{R-1.2,-9.5,Dim(Piping,.74)},{R+.1,-7.9,Piping},{R-1.1,-6.2,Dim(Piping,1.06)}});
    // The cushion is tied down under a button, and its folds run out from there. Each ring has a share
    // of R, the cm beyond that, a height, the depth of the folds and its light.
    static constexpr double Soft[][5]={{1,-2.4,-6.9,0,.5},{1,-.7,-4.3,0,.86},{.97,0,-1.4,0,1},{.91,0,1.2,0,1.1},
        {.8,0,2.9,.1,1.12},{.55,0,4,.35,1.05},{.3,0,4.1,.8,.96},{.07,0,2,.3,.62}};
    constexpr int Rows=UE_ARRAY_COUNT(Soft)-1;
    auto Fold=[](int J,int K){return Soft[J][3]*cos(K*UE_DOUBLE_HALF_PI);};
    B.Mould(B.Art(Id),Rows,Steps,true,[&](int J,int K)
    {
        const double A=K*Whole/Steps,Out=Soft[J][0]*R+Soft[J][1];
        return P+V(Out*cos(A),Out*sin(A),Soft[J][2]-Fold(J,K));
    },[&](int J,int K){return Dim(Seat,Soft[J][4]*(1.-.14*Fold(J,K)));});
    B.Spin(Id,P,10,{{R*.1,1.1,Dim(Piping,.5)},{R*.105,2.6,Piping},{R*.07,3.9,Dim(Piping,1.1)},{0,4.4,Piping}});
}
// A bell of lit glass. It hangs overhead, so its rolled lip is what shows from the path. The largest is
// a metre across and gets the most sides.
static void GlassBell(FWork& B,int Id,V Hook,double R,uint32 Hue)
{
    const FPaint Glass(Dye(Hue,.13f),.18f,.04f),Lip(Dye(0xfff0c9,.2f),.25f);
    const V P=Hook-Rise(R*.4);
    // From the inner edge of the lip, around its roll and up the wall in one curve.
    B.Spin(Id,P,Facets(R),{{1.075*R,-1.43*R,Dim(Lip,.6)},{1.15*R,-1.515*R,Dim(Lip,.84)},{1.212*R,-1.47*R,Lip},{1.15*R,-1.395*R,Dim(Lip,.92)},
        {R,-1.3*R,Tinge(Glass,Lip,.6)},{.9*R,-1.08*R,Tinge(Glass,Lip,.25)},{.84*R,-.76*R,Glass},{.73*R,-.4*R,Dim(Glass,.93)},
        {.5*R,-.13*R,Dim(Glass,.8)},{.2*R,-.005*R,Dim(Glass,.62)}});
    // A brass crown closes the glass. The wire comes down into it and the clapper hangs from it.
    B.Spin(Id,P,Facets(.25*R),{{.235*R,-.035*R,Dim(Brass,.55)},{.25*R,.04*R,Brass},{.15*R,.1*R,Dim(Brass,1.12)},{.06*R+1.4,.2*R,Dim(Brass,.9)},{0,.22*R,Brass}});
    B.Wire(Id,Hook,P+Rise(R*.1),1.8,Umber);
    B.Wire(Id,P+Rise(R*.1),P-Rise(R*1.3),1.4,Umber);
    B.Ball(Id,P-Rise(1.42*R),.28*R,FPaint(Dye(0xffd68a,.45f)),12,0.);
}

// A bent timber pours from a copper kettle into a brimming stone basin. The
// pour runs across the view from the path.
static void Spring(FWork& B,const FStyle& S,int Edition)
{
    const double Hand=Edition%2?-1.:1.;
    const V Flow(.4,Hand*.9165,0),Beside(-Hand*.9165,.4,0),Well(30,Hand*50,0),Heel=Well-Flow*251.;
    const FQuat Facing(V::UpVector,atan2(Flow.Y,Flow.X));
    const double Z=B.Earth(Heel.X,Heel.Y);
    // Out runs along the pour from the middle of the basin.
    auto Mark=[&](double Out,double Up){return Well+Flow*Out+Rise(Z+Up);};
    const int Basin=B.Panel(Part::Masonry);
    const double Rim=B.Plinth(Basin,Well.X,Well.Y,122,50,S.Stone());
    const int Arm=B.Panel(Part::Timber,200),Kettle=B.Panel(Part::Prop,120);
    B.RestOn(Kettle,Arm);
    TArray<V> Bent=Smooth({Mark(-251,-14),Mark(-272,112),Mark(-264,238),Mark(-212,346),Mark(-122,410),Mark(-26,424)},4);
    const V Pot=Mark(-70,318);
    B.Foot(Arm,Heel.X,Heel.Y,32,32,B.Bed(Heel.X,Heel.Y,32).High+20.,S.Stone(),atan2(Flow.Y,Flow.X));
    B.Sleeve(Arm,Bent,0,20,5,12);
    B.Block(Kettle,Pot,V(48,48,41),Facing);
    Bench(B,S,-128,Hand*196,atan2(Hand*.735,.679),78);
    B.Tuft(S,Heel.X+38.,Heel.Y-Hand*34.,1.3);
    B.Tuft(S,154,Hand*118,1.15);
    if(!B.Draw)return;
    const FPaint Copper(0xd9703f,.3f,.55f),Lid=S.Glaze(),Pale(Dye(0xb4f6e8,.09f),.14f),Water(Dye(0x35c4b0,.05f),.08f,.1f);
    const FPaint Kerb=Mix(S.Rock,0xfff2dc,.4);
    const V Pool(Well.X,Well.Y,Rim),Lip=Pot+Flow*115.+Rise(36.);
    // The water climbs a little where it meets the stone, and lies darkest in the middle. Its edge has
    // the six corners of the kerb, and they fade out on the way in. Each row has the reach of a corner,
    // its height, its light and how much of the corners is left.
    static constexpr double Still[][4]={{104.4,2.2,1.2,1},{101.6,1.5,1.12,1},{96,1.2,1,1},{78,1.2,.97,.6},{42,1.2,.88,0},{0,1.2,.78,0}};
    B.Mould(B.Art(Basin),5,24,true,[&](int J,int K)
    {
        const double A=K*Whole/24.,Hex=cos(UE_DOUBLE_PI/6.)/cos(K%4*Whole/24.-UE_DOUBLE_PI/6.);
        const double Reach=Still[J][0]*FMath::Lerp(1.,Hex,Still[J][3]);
        return Pool+V(Reach*cos(A),Reach*sin(A),Still[J][1]);
    },[&](int J,int){return Dim(Water,Still[J][2]);});
    // The kerb is cut from six stones, like the wall under it, and mitred at the corners.
    static constexpr double Cut[][2]={{124,-7},{124,3.4},{120,6.4},{107,6.4},{103,2.6},{103,-4}};
    for(int J=0;J<6;++J)for(int K=0;K<5;++K)
    {
        auto Stone=[&](int Side,int Row)
        {
            const double A=Side*Whole/6.;
            return B.At(Pool+V(Cut[Row][0]*cos(A),Cut[Row][0]*sin(A),Cut[Row][1]));
        };
        B.Art(Basin).Quad(Stone(J,K),Stone(J+1,K),Stone(J+1,K+1),Stone(J,K+1),K%2?Dim(Kerb,1.14):Kerb);
    }
    const V Landing=Pool+Flow*75.;
    for(double R:{15.,31.})B.Spin(Basin,Landing+Rise(1.),Facets(1.6*R),{{R+2.4,0,Dim(Pale,.7)},{R,1.5,Pale},{R-2.4,0,Dim(Pale,.7)}});
    // The pour churns the pool white where it lands. That belongs to the kettle, and goes with it.
    B.Mould(B.Art(Kettle),3,14,true,[&](int J,int K)
    {
        static constexpr double Churn[][2]={{12,.4},{8.8,2.5},{4.6,3.5},{0,2.9}};
        const double A=K*Whole/14.,Lump=J==1 || J==2?((J+K)%2?1.14:.88):1.;
        return Landing+V(Churn[J][0]*Lump*cos(A),Churn[J][0]*Lump*sin(A),Churn[J][1]*Lump);
    },[&](int J,int K){return Dim(Pale,(J+K)%2?1.1:.86);});
    Curl(Bent,Bent.Last(),Flow,V::UpVector,54.);
    B.Bough(Arm,Bent,16,5,S.Timber,0xdba168);
    B.Lamp(Arm,Bent[13]-Rise(9.),22,15,S.Flame);
    B.Lash(Kettle,Bent[18],Flow,10.5);
    // A broad-bellied kettle, raised in one curve, sooty below and bright at the shoulder. Each ring
    // has a radius, a height and its light. The last one is tucked under the neck.
    static constexpr double Belly[][3]={{0,-44,.4},{30,-40.8,.49},{43.4,-30.4,.66},{51.4,-17.6,.85},{55.8,-4,1.},{55.7,6.8,1.08},
        {52.3,18,1.12},{46.2,28,1.05},{38.2,36.7,.56}};
    constexpr int Rings=UE_ARRAY_COUNT(Belly)-1,Round=28;
    B.Mould(B.Art(Kettle),Rings,Round,true,[&](int J,int K)
    {
        const double A=K*Whole/Round;
        return Pot+V(Belly[J][0]*cos(A),Belly[J][0]*sin(A),Belly[J][1]);
    },[&](int J,int){return Dim(Copper,Belly[J][2]);});
    // The neck is rolled outwards into a bead. A glazed lid rests on it, with a rounded edge of its own.
    // Both have the sides of the belly, so their corners stand in line with it.
    B.Spin(Kettle,Pot,Round,{{38.4,35.6,Dim(Copper,.46)},{40.9,36.9,Dim(Copper,1.1)},{40.7,38.9,Dim(Copper,.84)},
        {40.7,38.9,Dim(Lid,.5)},{42.5,40,Dim(Lid,.9)},{42.1,41.6,Dim(Lid,1.12)},{39.6,43.6,Dim(Lid,1.2)},{32.4,47,Dim(Lid,1.1)},{19.6,51.3,Lid},{6,54,Dim(Lid,.66)}});
    B.Spin(Kettle,Pot,12,{{5.4,53.2,Dim(Brass,.6)},{3.3,55,Dim(Brass,.8)},{5.7,56.6,Dim(Brass,.94)},{6.9,58.8,Brass},{5.6,61.4,Dim(Brass,1.16)},{0,62.8,Brass}});
    // The bail is forged in one piece, listed by its share of the half turn and its thickness. A round
    // plate rivets each end to the shoulder, and two beads keep the hook in the middle.
    static constexpr double Forged[][2]={{-.03,4},{.05,3.3},{.14,2.9},{.23,2.8},{.31,2.8},{.39,2.9},{.45,4.6},{.475,2.7},
        {.525,2.7},{.55,4.6},{.61,2.9},{.69,2.8},{.77,2.8},{.86,2.9},{.95,3.3},{1.03,4}};
    constexpr int Spans=UE_ARRAY_COUNT(Forged)-1;
    TArray<FPace> Bail;
    for(int J=0;J<=Spans;++J)
    {
        const double A=UE_DOUBLE_PI*Forged[J][0];
        Bail.Add({Pot+Flow*(54.*cos(A))+Rise(20.+52.*sin(A)),double(J)/Spans});
    }
    B.Tube(Kettle,Bail,[&](double T,int){return Forged[FMath::RoundToInt32(T*Spans)][1];},[&](double T,int){return Dim(Iron,.9+.4*sin(UE_DOUBLE_PI*T));},6);
    for(double Side:{-1.,1.})
        B.Spin(Kettle,Pot+Flow*(Side*51.2)+Rise(17.),12,{{9,-2.4,Dim(Copper,.6)},{8.4,1.8,Copper},{4.6,3.8,Dim(Copper,1.16)},{0,4.4,Copper}},
            FQuat::FindBetweenNormals(V::UpVector,(Flow*Side+Rise(.4)).GetSafeNormal()));
    // The hook comes down beside the bail and holds it from below.
    TArray<V> Hook{Bent[18]};
    for(const V2& P:{V2(0,19),V2(3,10),V2(5.2,2.6),V2(4.4,-3),V2(0,-5.2),V2(-4.4,-2.6),V2(-5.8,2.8)})Hook.Add(Pot+Beside*P.X+Rise(72.+P.Y));
    B.Limb(Kettle,Hook,2.3,1.6,Iron,5);
    // The spout is drawn out of the belly and rolls over into its lip, all in one skin. The root follows
    // the curve of the belly, just inside it. Every row after that gives the way out from the pot, the
    // height, the slope in radians, the radius and the light.
    auto Wall=[&](double Up)
    {
        int J=1;
        while(Belly[J][1]<Up)++J;
        return FMath::Lerp(Belly[J-1][0],Belly[J][0],(Up-Belly[J-1][1])/(Belly[J][1]-Belly[J-1][1]));
    };
    static constexpr double Swan[][5]={{53.8,-8.6,-.24,14.3,.8},{58.4,-8.2,-.04,12.6,.8},{64.6,-6.9,.28,11.9,.84},{71.2,-4,.55,11.1,.87},
        {76.6,.4,.83,10.3,.9},{80.6,6.4,1.06,9.7,.94},{84.8,15.4,1.04,9.1,.97},{90.2,22.8,.79,8.5,1.},{97.6,28.3,.53,7.8,1.02},
        {110.2,33.9,.42,6.9,.74},{113.3,35.2,.42,8.8,1.06},{115.5,36.2,.42,9,1.2},{116.7,36.8,.42,7.9,1.2},{116,36.4,.42,6.3,.5}};
    constexpr int Stages=UE_ARRAY_COUNT(Swan);
    B.Mould(B.Art(Kettle),Stages,12,true,[&](int J,int K)
    {
        const double A=K*Whole/12.;
        if(J==0)
        {
            const double Up=16.6*cos(A)-8.6,Off=16.6*sin(A);
            return Pot+Flow*(FMath::Sqrt(FMath::Square(Wall(Up))-Off*Off)-.6)-Beside*Off+Rise(Up);
        }
        const double* Row=Swan[J-1];
        return Pot+Flow*(Row[0]-Row[3]*cos(A)*sin(Row[2]))-Beside*(Row[3]*sin(A))+Rise(Row[1]+Row[3]*cos(A)*cos(Row[2]));
    },[&](int J,int){return Dim(Copper,J?Swan[J-1][4]:.84);});
    // It is brimful.
    B.Spin(Kettle,Lip,12,{{6.7,.95,Water},{0,1.35,Pale}},FQuat::FindBetweenNormals(V::UpVector,Flow*cos(.42)+Rise(sin(.42))));
    // Two crossed sheets of water fall in one arc.
    const FPaint Deep(Dye(0x7fe6d6,.08f),.14f);
    for(const V& Wide:{Beside,(Flow+V::UpVector)*.7})
        B.Skin(Kettle,1,7,[&](double U,double W){return Lip+Flow*(30.*W)-Rise((Lip.Z-Rim)*W*W)+Wide*((2.*U-1.)*(6.6-2.4*W));},
            [](double,double W){return .2*W;},[&](double,double W){return FMath::RoundToInt(7.*W)%3==1?Deep:Pale;});
}

// Two horned posts cradle a festival drum. The sun rises over waves on both
// skins, and one long rope laces them together.
static void Drums(FWork& B,const FStyle& S,int Edition)
{
    const double Hand=Edition%2?-1.:1.,Level=B.Bed(0,0,140).High;
    const V Hub(0,0,Level+196);
    int Posts[2];
    for(int K:{0,1})
    {
        const double Side=K?1.:-1.,Y=Side*121.;
        const int Id=Posts[K]=B.Panel(Part::Timber,180);
        B.Foot(Id,0,Y,58,19,Level+20,S.Stone());
        B.Block(Id,V(0,Y,Level+136),V(19,14,120));
        if(!B.Draw)continue;
        TArray<V> Horn{V(0,Y,Level+14),V(0,Y,Level+135),V(0,Y,Level+256)};
        Curl(Horn,Horn.Last(),V::UpVector,V(0,Side,0),92.,1.15,14);
        B.Strap(Id,Horn,V::ForwardVector,[](double T){return V2(FMath::Lerp(20.,7.,T),FMath::Lerp(15.,5.,T));},
            [&](double T){return Mix(S.Timber,0xdb9f66,T);});
        // The horn closes around a turned pin, and the axle ends in a cap outside the collar.
        B.Dowel(Id,Horn.Last()-V(10,0,0),Horn.Last()+V(10,0,0),6.4,S.Glaze(),9);
        B.Collar(Id,V(0,Y,Hub.Z),V::UpVector,18,13,S.Glaze());
        B.Spin(Id,V(0,Side*98,Hub.Z),16,{{9,0,Dim(Brass,.6)},{9,44,Dim(Brass,.8)},{12.4,44.6,Brass},{8.4,48.4,Dim(Brass,1.16)},{0,50,Brass}},
            FQuat::FindBetweenNormals(V::UpVector,V(0,Side,0)));
    }
    const int Barrel=B.Panel(Part::Prop,170),Step=B.Panel(Part::Masonry,150);
    for(int Id:Posts)B.RestOn(Barrel,Id);
    const FQuat Q(V::RightVector,UE_DOUBLE_HALF_PI);
    B.Prism(Barrel,Hub,102,76,4,Q);
    const double Tread=B.Bed(172,0,74).High+22.;
    B.Foot(Step,172,0,40,74,Tread,S.Stone());
    Bench(B,S,84,Hand*276,0);
    B.Tuft(S,-84,Hand*104,1.3);
    B.Tuft(S,-70,-Hand*152,1.15);
    if(!B.Draw)return;
    const FPaint Skin(Dye(0xffecc9,.03f),.72f),Red(0xb8323a,.42f);
    // Ten lacquered staves, bent in one sweep, with a shadow in every joint. Each is three corners wide.
    constexpr int Steps=30;
    static constexpr double Stave[][2]={{-76,88},{-50,97.4},{-18,102.4},{18,102.4},{50,97.4},{76,88}};
    B.Mould(B.Art(Barrel),5,Steps,true,[&](int J,int K)
    {
        const double A=K*Whole/Steps;
        return Hub+Q.RotateVector(V(Stave[J][1]*cos(A),Stave[J][1]*sin(A),Stave[J][0]));
    },[&](int J,int K){return Dim(Red,(K%3?1.08:.7)*(J==0 || J==5?.8:1.));});
    for(double End:{-1.,1.})
    {
        // The skin is drawn over the rim and pales where it is stretched.
        B.Spin(Barrel,Hub,Steps,{{86.4,72,Dim(Skin,.6)},{87.2,77.4,Dim(Skin,.92)},{84,80,Skin},{0,80,Dim(Skin,1.08)}},FQuat(V::RightVector,End*UE_DOUBLE_HALF_PI));
        B.Hoop(Barrel,Hub+V(End*71,0,0),90,6,S.Glaze(),Steps,4,Q);
        // Swells behind, then foam, then the near wave. A wave is five corners long, and one of them
        // stands on its crest. The two in front begin within a wave and need a corner more.
        static constexpr double Rows[][4]={{-2,76,0,80.8},{-25,72,.45,81.6},{-31,71,.45,82.4}};
        static constexpr double Swell[]={0,.3,.52,.7,.86};
        static constexpr uint32 Sea[]={0x2fb0a6,0xfff8e6,0x156a88};
        for(int J=0;J<3;++J)
        {
            const int Count=J?16:15;
            B.Skin(Barrel,Count,1,[&](double U,double W)
            {
                const int Nth=FMath::RoundToInt32(Count*U)+(J?1:0);
                const double Place=FMath::Clamp((Nth/5+Swell[Nth%5]-Rows[J][2])/3.,0.,1.),Y=(2.*Place-1.)*Rows[J][1],Wave=FMath::Frac(3.*Place+Rows[J][2]+1.);
                const double Top=Rows[J][0]+16.*(Wave<.7?pow(Wave/.7,1.6):(1.-Wave)/.3),Low=-FMath::Sqrt(FMath::Max(1.,6240.-Y*Y));
                return Hub+V(End*Rows[J][3],Y,FMath::Lerp(Top,FMath::Min(Top-1.,Low),W));
            },
            [](double,double){return -1.;},[&](double,double W){return Dim(FPaint(Sea[J],.6f),W>0.?.8:1.12);});
        }
    }
    B.Patch(Barrel,Hub+Rise(27.),V(0,31,0),V(0,0,31),18,1.,-1,FPaint(Dye(0xe8402f,.05f),.5f),80.6);
    for(int J=0;J<20;++J)
    {
        auto Ring=[&](double X,double A,double R){return Hub+V(X,R*cos(A),R*sin(A));};
        const double A=(J/2)*Whole/10.,Lag=J%2?.314:-.314;
        B.Limb(Barrel,{Ring(-68,A,93),Ring(0,A+Lag*.5,105),Ring(68,A+Lag,93)},2.3,2.3,Cordage,3);
        // Two runs of the rope meet at each hoop, under a brass stud.
        const double End=J%2?1.:-1.,Meet=J%2?A+Lag:A;
        B.Spin(Barrel,Ring(End*68,Meet,93),5,{{4.6,-1.6,Dim(Brass,.7)},{0,3.4,Dim(Brass,1.15)}},
            FQuat::FindBetweenNormals(V::UpVector,V(-End,cos(Meet),sin(Meet)).GetSafeNormal()));
    }
    for(double Side:{-1.,1.})
    {
        // Each stick is turned in one piece, and lies on its heel and its red head.
        const V Heel(188,Side*4,Tread+3.2),Run=V(156,Side*30,Tread+6.8)-Heel;
        const double Long=Run.Size();
        B.Spin(Step,Heel,7,{{0,-.8,Dim(Cream,.9)},{3.3,.8,Cream},{2.7,.4*Long,Dim(Cream,.94)},{3.1,.84*Long,Cream},
            {3.1,.84*Long,Dim(Red,.6)},{6.9,.93*Long,Red},{6.8,1.06*Long,Dim(Red,1.12)},{0,1.17*Long,Red}},FQuat::FindBetweenNormals(V::UpVector,Run/Long));
    }
}

// Tall stems bow over a stone seat and carry lit glass bells.
static void Bells(FWork& B,const FStyle& S,int Edition)
{
    static constexpr double Stems[][3]={{1.25,196,385},{2.02,222,505},{2.86,205,415},{3.72,226,545},{4.72,200,360}};
    static constexpr double Bend[][2]={{0,-.05},{-.07,.28},{-.09,.56},{0,.8},{.26,.97},{.62,1.},{.9,.92}};
    const double Hand=Edition%2?-1.:1.;
    for(const auto& Stem:Stems)
    {
        const V Out(cos(Stem[0]),Hand*sin(Stem[0]),0),Root=Out*Stem[1];
        const V Base=Root+Rise(B.Earth(Root.X,Root.Y));
        const double H=Stem[2];
        TArray<V> Keys;
        for(const auto& P:Bend)Keys.Add(Base-Out*(H*.34*P[0])+Rise(H*P[1]));
        const int Id=B.Panel(Part::Timber,90);
        B.Brace(Id,Keys[0],Keys[2],9);
        B.Brace(Id,Keys[2],Keys[3],8);
        B.Tuft(S,Root.X+Out.X*20,Root.Y+Out.Y*20,1.35);
        if(!B.Draw)continue;
        TArray<V> Path=Smooth(Keys,2);
        const V Way=(Path.Last()-Path[Path.Num()-2]).GetSafeNormal();
        Curl(Path,Path.Last(),Way,(Way^V::UpVector).GetSafeNormal()^Way,H*.09,1.1,7);
        GlassBell(B,Id,Keys[6]-Rise(3.),H*.075,S.Trim);
        GlassBell(B,Id,Keys[4]-Rise(5.),H*.056,S.Flame);
        B.Bough(Id,Path,11,3.2,S.Timber,0xe0ad74,6);
        B.Lash(Id,Keys[2],Keys[3]-Keys[1],9,2);
    }
    Stool(B,S,-34,0,60);
}

// Three crossed timbers hang a bronze bell above a cairn.
static void Tripod(FWork& B,const FStyle& S,int Edition)
{
    const double Hand=Edition%2?-1.:1.;
    const V Apex(0,0,B.Earth(0,0)+446.);
    int Legs[3];
    for(int K=0;K<3;++K)
    {
        const double A=(K+.5)*Whole/3.;
        const V Out(cos(A),sin(A),0),Base=Out*195.+Rise(B.Earth(Out.X*195.,Out.Y*195.));
        const V Along=(Apex-Base).GetSafeNormal(),Beside=(V::UpVector^Out)*11.;
        const V Low=Base-Along*22.+Beside,High=Apex+Along*46.+Beside;
        const int Id=Legs[K]=B.Panel(Part::Timber);
        B.Brace(Id,Low,High,11);
        if(!B.Draw)continue;
        TArray<V> Path{Low,FMath::Lerp(Low,High,.33),FMath::Lerp(Low,High,.67),High};
        Crest(Path,High,(V::UpVector-Along*Along.Z).GetSafeNormal(),Along,38.);
        B.Bough(Id,Path,14,5,S.Timber,0xd9a066,7);
        B.Lash(Id,High-Along*46.,Along,12.5,4);
    }
    const int Bell=B.Panel(Part::Prop,130),Cairn=B.Panel(Part::Masonry);
    for(int Id:Legs)B.RestOn(Bell,Id);
    const V Crown=Apex-Rise(42.);
    B.Block(Bell,Crown-Rise(41.),V(41,41,41));
    const double Shelf=B.Plinth(Cairn,0,0,86,24,S.Stone());
    B.Block(Cairn,V(0,0,Shelf+9),V(48,42,11),FQuat(V::UpVector,.35));
    B.Block(Cairn,V(0,0,Shelf+28),V(30,26,9),FQuat(V::UpVector,1.));
    Bench(B,S,-132,Hand*230,Hand*(Whole/3.+UE_DOUBLE_HALF_PI));
    B.Tuft(S,104,Hand*74,1.2);
    if(!B.Draw)return;
    // Two river stones top the cairn. Their undersides are out of sight and left out.
    for(int J:{0,1})
    {
        static constexpr double Worn[][2]={{.9,-.62},{1,-.06},{.9,.5},{.56,.87},{0,1}};
        const V Size=J?V(37,32,11):V(58,51,14);
        const FQuat Lie(V::UpVector,J?1.:.35);
        const FPaint Pebble=Mix(S.Rock,0xfff2dc,J?.3:.14);
        constexpr int Around=22;
        B.Mould(B.Art(Cairn),4,Around,true,[&](int Row,int K)
        {
            const double A=K*Whole/Around,Reach=Worn[Row][0]*(1.+.04*sin(3.*A+J));
            return V(0,0,Shelf+(J?27:7))+Lie.RotateVector(V(Reach*Size.X*cos(A),Reach*Size.Y*sin(A),Worn[Row][1]*Size.Z));
        },[&](int Row,int){return Dim(Pebble,.74+.1*Row);});
    }
    // The bell is one casting with a dark hollow. Its lip is turned in a thick roll, and above a crisp
    // line the wall sweeps up to a round crown. It weathers from bronze to jade.
    const FPaint Bronze(0xc98a45,.32f,.6f);
    auto Cast=[](double Down,double Light){return Dim(FPaint(FMath::Lerp(Dye(0xd0924a,0),Dye(0x47a08e,0),float(Down)),.34f,.5f),Light);};
    B.Wire(Bell,Apex-Rise(4.),Crown,3,Cordage,5);
    B.Hoop(Bell,Crown+Rise(5.),9,3.2,Bronze,12,5,FQuat(V::ForwardVector,UE_DOUBLE_HALF_PI));
    B.Spin(Bell,Crown,28,{{0,-9,Cast(.2,.16)},{27,-16,Cast(.3,.2)},{34,-50,Cast(.6,.28)},{51.4,-77.2,Cast(1,.5)},
        {54.6,-80.2,Cast(1,.86)},{57.6,-79.9,Cast(1,1.04)},{59,-77.6,Cast(1,1.2)},{57.4,-74.8,Cast(1,1.08)},
        {57.4,-74.8,Cast(1,.7)},{50.4,-69.4,Cast(.92,1.02)},{42.4,-60,Cast(.78,1)},{36.5,-47.6,Cast(.58,.96)},{32.8,-26,Cast(.3,1)},
        {30.2,-17.6,Cast(.17,1.08)},{25.6,-10,Cast(.07,1.1)},{18,-3.9,Cast(.02,1.02)},{0,2.8,Cast(0,.78)}});
    // Eight brass petals lie on the wall. Each row gives the height, the radius of the wall there, half
    // the width and how far the rib stands out. The edges are sunk into the bronze.
    static constexpr double Lotus[][4]={{-50,37.6,0,-.5},{-41,35.4,6.4,1.5},{-30.5,33.6,7,1.6},{-25.4,32.6,4.2,1.3},{-21.6,31.4,0,-.5}};
    for(int J=0;J<8;++J)
        B.Mould(B.Art(Bell),4,2,false,[&](int Row,int K)
        {
            const double Reach=Lotus[Row][1]+(K==1?Lotus[Row][3]:-.5),A=J*Whole/8.+(K-1)*Lotus[Row][2]/Reach;
            return Crown+V(Reach*cos(A),Reach*sin(A),Lotus[Row][0]);
        },[&](int Row,int K){return Dim(Brass,(.66+.13*Row)*(K==1?1.1:.88));});
    B.Wire(Bell,Crown-Rise(6.),Crown-Rise(92.),2.4,Umber,5);
    B.Ball(Bell,Crown-Rise(92.),11.,Bronze,14);
    B.Leaf(Bell,Crown-Rise(100.),-V::UpVector,V::RightVector,V::ZeroVector,66,13,.9,FPaint(Dye(S.Trim,.03f)),Mix(S.Trim,S.Silk,.35,.03f));
    const V Bowl(0,0,Shelf+37);
    const FPaint Coal(Dye(S.Flame,.5f)),Flame(Dye(0xffc45e,.7f));
    B.Spin(Cairn,Bowl,16,{{7.8,0,Dim(Bronze,.55)},{14.2,3.6,Dim(Bronze,.88)},{18,8.4,Bronze},{19.7,12.6,Dim(Bronze,1.14)},
        {18.6,13.9,Dim(Bronze,1.2)},{16.8,11.4,Dim(Bronze,.5)}});
    // A heap of embers fills it. Every other one stands up and glows brighter.
    B.Mould(B.Art(Cairn),2,16,true,[&](int Row,int K)
    {
        const double A=K*Whole/16.,Reach=Row==0?17.2:Row==1?10.:0.;
        return Bowl+V(Reach*cos(A),Reach*sin(A),Row==0?11.6:Row>1?13.:K%2?13.8:12.2);
    },[&](int Row,int K){return Row?Dim(Coal,K%2?1.2:.72):Tinge(Coal,Umber,.6);});
    B.Spin(Cairn,Bowl,8,{{0,5,Coal},{6.2,11,Tinge(Flame,Coal,.4)},{6.6,16,Flame},{4,23.4,Dim(Flame,1.1)},{0,31,Dim(Flame,1.2)}});
}

// A post that ends in the wave. The lamp hangs from the roll, away from Fore.
static void Crook(FWork& B,int Id,const FStyle& S,double X,double Y,V Fore,double Height,double Size)
{
    const V Base(X,Y,B.Earth(X,Y)),Top=Base+Rise(Height);
    B.Block(Id,Base+Rise(Height*.5),V(8,8,Height*.5+20.));
    if(!B.Draw)return;
    TArray<V> Path{Base-Rise(20.),Base+Rise(Height*.3),Base+Rise(Height*.65),Top};
    Crest(Path,Top,Fore,V::UpVector,Size);
    B.Bough(Id,Path,10,4,S.Timber,0xd49b64,6);
    B.Lamp(Id,Eye(Top,Fore,V::UpVector,Size),Size*.28,Size*.24,S.Flame);
}
// A flat stone that follows the ground. Its top is dressed, and a worn shoulder runs from there down
// into the earth. It has no body.
static void Slab(FWork& B,int Id,double X,double Y,double R,double Yaw,const FPaint& Paint)
{
    static constexpr double Worn[]={1,.92,.97,.86,.9,1,.93,.87,.98,.89};
    constexpr int Sides=UE_ARRAY_COUNT(Worn);
    FReefMesh& Mesh=B.Art(Id);
    auto Mark=[&](int J,double Grow,double Up)
    {
        const double A=Yaw+J*Whole/Sides,Reach=Grow*Worn[J]*R,PX=X+Reach*cos(A),PY=Y+Reach*sin(A);
        return V(PX,PY,B.Earth(PX,PY)+Up);
    };
    const int K=Mesh.P.Num();
    for(int J=0;J<Sides;++J)
    {
        const V P=B.At(Mark(J,1.,4.));
        Mesh.Vertex(P,ANightIsland::Normal(P.X,P.Y),Paint);
        if(J>1)Mesh.Tri(K,K+J,K+J-1);
    }
    B.Mould(Mesh,2,Sides,true,[&](int Row,int J){return Mark(J,Row==2?1.:Row?1.045:1.09,Row==2?4.:Row?1.6:-3.);},
        [&](int Row,int){return Dim(Paint,.72+.16*Row);});
}

// An oar from the end of its grip to the tip of its blade, as one skin. The blade is Broad to either
// side along Edge. It is flat, thin and rounded off. The loom is Gauge thick and swells at the grip.
static void Paddle(FWork& B,int Id,V Grip,V Tip,V Edge,double Blade,double Broad,double Gauge,const FPaint& Loom,const FPaint& Dyed)
{
    // Each row in lengths of the blade back from the tip, its half width in shares of Broad, its half
    // depth in gauges and its light. The first is the last of the loom.
    static constexpr double Cut[][4]={{1.07,0,.86,.9},{1,.3,.9,.7},{.79,.82,.7,.94},{.44,1,.54,1.02},{.16,.86,.42,1.08},{.03,.44,.34,1.14},{0,0,0,1.1}};
    const double Long=V::Dist(Grip,Tip);
    const V Way=(Tip-Grip)/Long,Side=Edge^Way;
    B.Mould(B.Art(Id),8,4,true,[&](int J,int K)
    {
        if(J==0)return Grip;
        const double* Row=Cut[FMath::Max(0,J-2)];
        const double Along=J==1?1.3:Long-Row[0]*Blade,Deep=(J==1?1.16:Row[2])*Gauge,Wide=J<3?Deep:Row[1]*Broad;
        return Grip+Way*Along+Side*(K<2?Deep:-Deep)+Edge*(K==1 || K==2?Wide:-Wide);
    },[&](int J,int){return J<3?Dim(Loom,J==1?1.:Cut[0][3]):Dim(Dyed,Cut[J-2][3]);});
}

// A brass glass on a stone pier looks out over three low walls. The skyline is
// set into each wall in glazed tile.
static void Lookout(FWork& B,const FStyle& S,int Edition)
{
    const double Hand=Edition%2?-1.:1.;
    const int Rose=B.Paving(),Pier=B.Panel(Part::Masonry),Glass=B.Panel(Part::Prop,110),Post=B.Panel(Part::Timber,90);
    const double Top=B.Plinth(Pier,-60,0,40,106,S.Stone());
    B.RestOn(Glass,Pier);
    const V Pivot(-60,0,Top+40),Aim(-cos(.16),0,sin(.16));
    B.Brace(Glass,Pivot-Aim*86.,Pivot+Aim*120.,14);
    Crook(B,Post,S,52,Hand*232,V(0,Hand,0),282,58);
    for(int K=-1;K<=1;++K)
    {
        const double A=UE_DOUBLE_PI+K*1.03;
        const V2 P(252.*cos(A),252.*sin(A));
        const double Cope=B.Bed(P.X,P.Y,72).High+80.;
        const int Wall=B.Panel(Part::Masonry);
        B.Foot(Wall,P.X,P.Y,16,72,Cope,S.Stone(),A);
        if(!B.Draw)continue;
        const FQuat Q(V::UpVector,A);
        const V Out=Q.GetAxisX(),Side=Q.GetAxisY(),Top0(P.X,P.Y,Cope);
        TArray<V> Coping;
        for(int J=-3;J<=3;++J)Coping.Add(Top0+Side*(26.*J)+Rise(1.-J*J*.5));
        B.Strap(Wall,Coping,Out,[](double){return V2(20,4.5);},[&](double){return Mix(S.Rock,0xfff2dc,.42);});
        // The far hills lie behind the near ones, and both stand proud of the wall. Their crest and
        // their ends are rolled back into it.
        for(double Face:{-1.,1.})for(int Row:{0,1})
        {
            constexpr int Cuts=14;
            const FPaint Tile=Row?S.Glaze():Mix(S.Trim,S.Silk,.6,0,.45f);
            B.Mould(B.Art(Wall),2,Cuts,false,[&](int J,int I)
            {
                const int Step=Face>0?I:Cuts-I;
                const double U=FMath::Clamp((Step-1.)/(Cuts-2.),0.,1.),Past=Step==0?-.9:Step==Cuts?.9:0.;
                const double Ridge=Row?16.*FMath::Abs(sin(7.1*U+K+.6))+9.*U:22.*FMath::Abs(sin(4.4*U+2.*K+1.9))+14.;
                const double Proud=J==2 || Past!=0.?15.6:17.1+1.3*Row;
                return Top0+Side*((U-.5)*128.+Past)+Out*(Face*Proud)-Rise(J==0?62.:J==1?57.9-Ridge:56.-Ridge);
            },[&](int J,int){return Dim(Tile,J==0?.76:J==1?1.:1.24);});
        }
    }
    if(!B.Draw)return;
    // Every arm of the compass is a stone ridge with a bright and a dark side.
    auto Lay=[&](double A,double R,double Up)
    {
        const double X=95.+R*cos(A),Y=R*sin(A);
        return V(X,Y,B.Earth(X,Y)+Up);
    };
    const FPaint Light=Mix(S.Silk,0xffffff,.3),Shade=Mix(S.Trim,0x2b2036,.25);
    FReefMesh& Floor=B.Art(Rose);
    for(int J=0;J<16;++J)
    {
        const int Arm=J/2;
        const double A=Arm*Whole/8.,R=Arm%2?92.:134.;
        const V Heart=B.At(Lay(A,6,13)),Edge=B.At(Lay(A+(J%2?.34:-.34),R*.36,3)),Point=B.At(Lay(A,R,4));
        const V Spots[]={Heart,J%2?Point:Edge,J%2?Edge:Point};
        const V Facing=((Spots[1]-Heart)^(Spots[2]-Heart)).GetSafeNormal();
        const int First=Floor.P.Num();
        for(const V& Spot:Spots)Floor.Vertex(Spot,Facing,J%2?Shade:Light);
        Floor.Tri(First,First+2,First+1);
    }
    // One worn edge runs around the whole star and down into the earth.
    B.Mould(Floor,1,24,true,[&](int Row,int K)
    {
        const double A=K/3*Whole/8.,R=K/3%2?92.:134.;
        if(K%3==1)return Lay(A,Row?R:R+2.,Row?4.:-5.);
        return Lay(A+(K%3?.34:-.34),R*.36+(Row?0.:1.6),Row?3.:-5.);
    },[&](int Row,int K){return Dim(Tinge(Light,Shade,.5*(K%3)),Row?.86:.6);});
    // A low kerb frames it, with a pale stone at each quarter.
    B.Mould(Floor,3,28,true,[&](int Row,int K)
    {
        static constexpr double Joint[]={-.14,.14,.175,.48,.785,1.09,1.395},Kerb[][2]={{158.4,-5},{154.4,4.6},{142.6,5.4},{139.4,-5}};
        return Lay(K/7*UE_DOUBLE_HALF_PI+Joint[K%7],Kerb[Row][0],Kerb[Row][1]);
    },[&](int Row,int K){return Dim(Mix(S.Rock,0xfff2dc,K%7<2?.55:.2),Row%3?1.04:.7);});
    // A brass boss closes the heart, square to the ground.
    const V Middle=B.At(V(95,0,0));
    B.Spin(Rose,Lay(0,0,0),16,{{15,-5,Dim(Brass,.6)},{13.8,9.6,Brass},{12.4,13,Dim(Brass,1.1)},{7.4,15.2,Dim(Brass,1.16)},{0,15.9,Dim(Brass,1.1)}},
        FQuat::FindBetweenNormals(V::UpVector,B.Heading.UnrotateVector(ANightIsland::Normal(Middle.X,Middle.Y))));
    B.Ashlar(Pier,6,Top-7,Top+1,S.Glaze(),[](int J,double In){return V(-60+(44-In)*cos(J*Whole/6.),(44-In)*sin(J*Whole/6.),0);});
    // A forged fork on a turned foot carries the glass. The axle runs through an eye in each arm.
    static constexpr double Fork[][3]={{-17.6,45.6,1.7},{-17.6,40,5.2},{-17.6,33,3.2},{-17,24,3},{-13.4,15.6,3},{-6.8,11,3.2},{0,9.8,3.6},
        {6.8,11,3.2},{13.4,15.6,3},{17,24,3},{17.6,33,3.2},{17.6,40,5.2},{17.6,45.6,1.7}};
    TArray<FPace> Arms;
    for(int J=0;J<13;++J)Arms.Add({V(-60,Fork[J][0],Top+Fork[J][1]),J/12.});
    B.Spin(Glass,V(-60,0,Top),16,{{12.6,.6,Dim(Brass,.6)},{12.8,2.8,Brass},{8,4.6,Dim(Brass,1.14)},{4.6,7,Dim(Brass,.76)},{6,10.4,Brass},{0,13.6,Dim(Brass,1.1)}});
    B.Tube(Glass,Arms,[](double T,int){return Fork[FMath::RoundToInt32(12.*T)][2];},[](double,int){return Iron;},6,1.,V::ForwardVector);
    B.Dowel(Glass,Pivot-V(0,25,0),Pivot+V(0,25,0),3.4,Brass);
    // One turned tube from the eyepiece to the bell of the glass, with a rolled band at each joint.
    const FPaint Lens(Dye(0x9fe9e2,.1f),.08f,.2f),Sleeve=S.Glaze();
    B.Spin(Glass,Pivot,20,
        {{0,-87.4,Dim(Umber,.5)},{9.6,-88.6,Dim(Umber,.8)},{13,-86.6,Dim(Umber,1.3)},{11.6,-79.6,Umber},{8.5,-80,Dim(Umber,.6)},
         {8.5,-80,Dim(Brass,.7)},{8.5,-25,Brass},{12.8,-22.6,Dim(Brass,1.2)},{12,-19,Dim(Brass,.76)},
         {12,-19,Dim(Sleeve,.8)},{12,43,Sleeve},
         {12,43,Dim(Brass,.7)},{16.8,46,Dim(Brass,1.2)},{15.5,50,Dim(Brass,.86)},{15.5,110,Brass},{20.6,122.4,Dim(Brass,1.2)},{17.6,122,Dim(Brass,.8)},{17.6,117.6,Dim(Brass,.5)},
         {17.6,117.6,Lens},{0,119.4,Dim(Lens,1.3)}},FQuat::FindBetweenNormals(V::UpVector,Aim));
}

// One silk fish. It is stiff at the mouth and loose at the tail. Bend curves
// the whole body to its left, in radians. Saddles of a second colour cross its
// back, and its belly is pale.
static void SilkFish(FWork& B,int Id,V Mouth,V Flow,double Bend,double Length,uint32 Hue,uint32 Saddle)
{
    static constexpr double Girth[]={.098,.128,.148,.157,.154,.139,.116,.089,.061,.036};
    constexpr int N=16,Last=UE_ARRAY_COUNT(Girth)-1;
    FReefMesh& Silk=B.Ribbon(Id);
    const V Left=V::UpVector^Flow;
    const C Bright=Dye(Hue,.03f),Band=Dye(Saddle,.03f),Pale=Dye(0xfff0cf,.03f),Gold=Dye(0xffc65a,.03f);
    // A point in lengths of the fish, from its mouth, to its right and up.
    auto Mark=[&](double T,double Right,double Up)
    {
        const double A=Bend*T;
        return Mouth+(Flow*sin(A)+Left*(1.-cos(A)))*(Length/Bend)+(Flow*sin(A)-Left*cos(A))*(Right*Length)+Rise(Up*Length);
    };
    // Its scales are light and dark in turn. The mouth is as round as the hoop it is sewn to, and the
    // body behind it is narrower than it is tall.
    B.Mould(Silk,Last,N,true,[&](int I,int J)
    {
        const double A=-J*Whole/N;
        return Mark(.78*I/Last,(I?.8:1.)*Girth[I]*cos(A),Girth[I]*sin(A));
    },[&](int I,int J)
    {
        const double Up=-sin(J*Whole/N);
        const C Dyed=FMath::Lerp(I%4==3?Band:Bright,Pale,float(FMath::Clamp(.4-1.3*Up,0.,1.)));
        return Dim(FPaint(Dyed,float(.04+.5148*I/Last)),(I+J)%2?1.07:.93);
    });
    // Fins are drawn from the body outward, so the free edge is loosest. Every other ray is lighter.
    // Shape runs along the body and then away from it.
    auto Fin=[&](int Cols,int Rows,double Root,double Tip,const C& Far,auto Shape)
    {
        B.Mould(Silk,Rows,Cols,false,[&](int J,int K){return Shape(double(K)/Cols,double(J)/Rows);},[&](int J,int K)
        {
            const double Out=double(J)/Rows;
            return Dim(FPaint(FMath::Lerp(Bright,Far,float(Out)),float(FMath::Lerp(Root,Tip,Out))),K%2?1.1:.92);
        });
    };
    for(double S:{-1.,1.})
    {
        // The tail opens in two lobes that fan out as they go.
        Fin(2,3,.54,1.,Gold,[&](double U,double W)
        {
            return Mark(.75+.03*U+W*(.35+.09*U)+.16*W*W*U*(1.-U),S*W*W*(.03+.02*U),S*FMath::Lerp(W*(.02+.1*W),.036+W*(.3-.086*W),U));
        });
        Fin(2,2,.2,.5,Gold,[&](double U,double W)
        {
            return Mark(.25+.13*U+.16*W+.2*W*U*(1.-U),S*(.116+W*(.172-.018*U)),-.03-.01*U-W*(.07+.01*U));
        });
        // The eye lies on the second ring and moves with it.
        for(int J:{0,1})
            B.Mould(Silk,1,7,true,[&](int Row,int K)
            {
                const double A=K*Whole/7.,R=Row?0.:J?.016:.03;
                return Mark(.12+R*cos(A),S*((J?.1085:.101)+(Row?J?.008:.012:0.)),.07+R*sin(A));
            },[&](int,int){return FPaint(J?Dye(0x2b2036,0):Pale,.12f);});
    }
    Fin(4,1,.16,.44,Gold,[&](double U,double W){return Mark(.2+.27*U+W*(.17-.04*U),0,.15-.015*U+W*(.11+.005*U+.05*U*(1.-U)));});
}

// Three silk fish circle one mast above a round pool. Each heads a different
// way, so at least one shows its side from anywhere.
static void Shoal(FWork& B,const FStyle& S,int Edition)
{
    static constexpr double Swim[][3]={{296,112,248},{388,100,214},{470,86,180}};
    const double Hand=Edition%2?-1.:1.;
    const int Pool=B.Panel(Part::Masonry),Mast=B.Panel(Part::Timber,200);
    B.RestOn(Mast,Pool);
    const FBed Lie=B.Bed(0,0,92);
    const double Low=Lie.Low-16.,Rim=Lie.High+30.;
    B.Prism(Pool,V(0,0,(Low+Rim)*.5),98,(Rim-Low)*.5,4);
    B.Block(Mast,V(0,0,Rim+248),V(11,11,248));
    Bench(B,S,128,-Hand*206,Hand*.556);
    B.Tuft(S,-104,Hand*62,1.3);
    B.Tuft(S,66,Hand*116,1.15);
    if(!B.Draw)return;
    // The wall is laid in stone under a rolled kerb.
    const FPaint Kerb=Mix(S.Rock,0xfff2dc,.4),Water(Dye(0x2fb9ae,.05f),.08f,.1f),Ripple(Dye(0xb4f6e8,.08f),.2f);
    constexpr int Round=40;
    B.Lathe(Pool,V::ZeroVector,Low,Rim-6,98,95.5,S.Stone(),Round);
    B.Spin(Pool,V(0,0,Rim),Round,{{95,-9,Dim(Kerb,.6)},{98.2,-7.4,Dim(Kerb,.78)},{99.2,-3.6,Dim(Kerb,.94)},{98,.6,Dim(Kerb,1.06)},{94.6,3.6,Dim(Kerb,1.13)},
        {89.6,5,Dim(Kerb,1.1)},{84,4.6,Kerb},{80.6,2.2,Dim(Kerb,.84)},{79,-2.2,Dim(Kerb,.6)}});
    // The water climbs a little where it meets the kerb.
    B.Spin(Pool,V(0,0,Rim-1),Round,{{81,1.1,Dim(Water,1.2)},{77.4,.4,Dim(Water,1.1)},{71,0,Water},{0,0,Dim(Water,.78)}});
    for(double R:{30.,52.})B.Spin(Pool,V(0,0,Rim-1),Facets(1.2*R),{{R+2.4,0,Dim(Ripple,.7)},{R,1.6,Ripple},{R-2.4,0,Dim(Ripple,.7)}});
    // A worn stone grips the foot of the mast, and closes around it.
    B.Lathe(Pool,V(0,0,Rim-2),0,11,24,15.75,S.Stone(),20);
    B.Spin(Pool,V(0,0,Rim-2),20,{{15.75,11,S.Stone()},{14.6,12.6,Dim(S.Stone(),1.12)},{12.6,13.2,Dim(S.Stone(),1.06)},{10.2,12.6,Dim(S.Stone(),.6)}});
    TArray<V> Path{V(0,0,Rim),V(0,0,Rim+160),V(0,0,Rim+320),V(0,0,Rim+478)};
    const V Lean=B.Heading.UnrotateVector(V(.8,.6,0));
    Curl(Path,Path.Last(),V::UpVector,Lean,64.,.9);
    const V Pearl=V(0,0,Rim+533.7)+Lean*46.;
    B.Cup(Mast,Path.Last(),Pearl,11.);
    B.Ball(Mast,Pearl,11.,FPaint(Dye(0xffbb5c,.42f),.2f),10,0.);
    B.Bough(Mast,Path,13,5,S.Timber,0xe0ad74,8);
    const uint32 Hue[][2]={{S.Trim,S.Silk},{S.Flame,0xfff0cf},{S.Silk,S.Trim}};
    for(int J=0;J<3;++J)
    {
        const double High=Lie.High+Swim[J][0],Reach=Swim[J][1],Length=Swim[J][2],A=Hand*(J*Whole/3.-.9);
        const V Out(cos(A),sin(A),0),Flow=V(-sin(A),cos(A),0)*Hand,Mouth=Out*Reach+Rise(High);
        const double Gape=Length*.1;
        SilkFish(B,Mast,Mouth,Flow,Hand*1.15,Length,Hue[J][0],Hue[J][1]);
        B.Hoop(Mast,Mouth,Gape,2.2,Brass,16,4,FQuat::FindBetweenNormals(V::UpVector,Flow));
        B.Bough(Mast,Smooth({Rise(High-52.),Out*(Reach*.3)+Rise(High-26.),Out*(Reach*.66)+Rise(High+Gape+12.),Mouth+Rise(Gape)},3),6.5,2.6,S.Timber,0xe0ad74,6);
        B.Spin(Mast,Rise(High-52.),12,{{12.4,-8.6,Dim(Brass,.6)},{15.6,-6.4,Brass},{15.6,6.4,Dim(Brass,1.16)},{12.4,8.6,Dim(Brass,.8)}});
    }
}

// One phase of the moon on both faces of a stone, as a low dome of glazed tile whose rim is sunk into
// it. Lit runs from -1 to 1. The moon is new at both ends and full in the middle. Its corners lie
// on meridians, and the edge of the shadow is one of them.
static void Phase(FWork& B,int Id,V P,double R,double Lit,double Off,const FPaint& Dark,const FPaint& Bright)
{
    constexpr int Rows=8;
    const double Edge=2.*FMath::Abs(Lit)-1.,Limb=Lit<0?1.:-1.,High=.6+.17*R;
    const bool Cut=FMath::Abs(Edge)<.9;
    const double Line[]={1.,Cut?FMath::Lerp(Edge,1.,.66):.8,Cut?Edge+.04:.3,Cut?Edge-.04:-.3,Cut?FMath::Lerp(Edge,-1.,.66):-.8,-1.};
    for(double Face:{-1.,1.})
    {
        // The meridians start from the lit limb on one face and end there on the other.
        auto Nth=[&](int K){return Face*Limb<0?K:5-K;};
        B.Mould(B.Art(Id),Rows,5,false,[&](int J,int K)
        {
            const double A=(double(J)/Rows-.5)*UE_DOUBLE_PI,Wide=Line[Nth(K)];
            return P+V(Face*(Off+High*cos(A)*FMath::Sqrt(1.-Wide*Wide)),Limb*Wide*R*cos(A),R*sin(A));
        },[&](int J,int K)
        {
            // It darkens towards the limb, so that it looks round at night by its own light.
            const int Meridian=Nth(K);
            return Dim(Line[Meridian]>1.01*Edge?Bright:Dark,J%Rows==0 || Meridian%5==0?.66:1.05);
        });
    }
}

// A stone crescent to walk through. The moon passes through its phases from
// foot to foot, and a vine climbs the thin side. The crown stands while either
// leg does.
static void Ring(FWork& B,const FStyle& S,int Edition)
{
    constexpr double In=165,Deep=23,Low=-1.06,High=.72;
    const double Hand=Edition%2?-1.:1.;
    const V Hub(0,0,B.Earth(0,0)+130.);
    auto Rim=[=](double A){return 201.+16.*cos((Hand>0?A:UE_DOUBLE_PI-A)-2.2);};
    int Legs[2];
    for(int K:{0,1})
    {
        const double From=K?UE_DOUBLE_PI-High:Low,To=K?UE_DOUBLE_PI-Low:High,Y=K?-166.:166.;
        const double Top=B.Bed(0,Y,44).High+30.;
        const int Id=Legs[K]=B.Panel(Part::Masonry);
        B.Span(Id,Hub,In,Rim,Deep,From,To,2);
        B.Foot(Id,0,Y,44,34,Top,S.Stone());
        if(!B.Draw)continue;
        B.Arch(Id,Hub,In,Rim,Deep,From,To,14,S.Stone());
        B.Ashlar(Id,4,Top-6.,Top+2.,Mix(S.Rock,0xfff2dc,.3),[&](int J,double Cut)
        {
            return V((J==0 || J==3?1.:-1.)*(47-Cut),Y+(J==0 || J==1?1.:-1.)*(37-Cut),0);
        });
    }
    const int Crown=B.Panel(Part::Masonry),Path=B.Paving();
    for(int Id:Legs)B.RestOn(Crown,Id);
    B.Span(Crown,Hub,In,Rim,Deep,High,UE_DOUBLE_PI-High,3);
    Stool(B,S,136,Hand*224,42);
    Stool(B,S,-168,-Hand*188,36);
    B.Tuft(S,52,Hand*212,1.25);
    B.Tuft(S,-56,-Hand*214,1.1);
    if(!B.Draw)return;
    B.Arch(Crown,Hub,In,Rim,Deep,High,UE_DOUBLE_PI-High,14,S.Stone());
    const FPaint Dusk(0x2c2a52,.4f),Pearl(Dye(0xfff0c4,.3f),.3f);
    for(int J=0;J<9;++J)
    {
        const double A=FMath::Lerp(-.24,UE_DOUBLE_PI+.24,J/8.),R=(In+Rim(A))*.5;
        Phase(B,J<3?Legs[0]:J>5?Legs[1]:Crown,Hub+V(0,R*cos(A),R*sin(A)),(Rim(A)-In)*.34,J/4.-1.,Deep-.3,Dusk,Pearl);
    }
    // The full moon itself rests on top, in a brass cup at the end of a wave.
    const V Peak=Hub+V(0,Hand*20.,Rim(UE_DOUBLE_HALF_PI)-5.),Moon=Peak+V(0,-Hand*44.6,54);
    TArray<V> Wave{Peak-Rise(8.)};
    Curl(Wave,Peak,V::UpVector,V(0,-Hand,0),62.,.9);
    B.Bough(Crown,Wave,14,4.5,S.Rock,S.Trim,8);
    B.Cup(Crown,Wave.Last(),Moon,12.5);
    B.Ball(Crown,Moon,12.5,FPaint(Dye(0xffe9bd,.38f)),12,0.);
    // The vine and its flowers belong to the leg they climb.
    const int Stem=Legs[Hand>0?0:1];
    TArray<V> Vine;
    for(int J=0;J<=20;++J)
    {
        const double A=FMath::Lerp(-.72,.7,J/20.),Lag=.82*J,Bent=Hand>0?A:UE_DOUBLE_PI-A;
        const double R=(In+Rim(Bent))*.5+((Rim(Bent)-In)*.5+4.)*1.25*cos(Lag);
        Vine.Add(Hub+V(31.*sin(Lag),R*cos(Bent),R*sin(Bent)));
        if(J%3==1)B.Leaf(Stem,Vine.Last(),V(sin(Lag),Hand*.5*cos(Lag),.5).GetSafeNormal(),V(0,Hand*.6,-.8),V(0,0,-.6),25,6,-1,FPaint(0x5fbf74,.6f),FPaint(0x2f8a63,.6f),3);
        else if(J%3==2)B.Bloom(Stem,Vine.Last(),V(sin(Lag),Hand*cos(Lag),.3).GetSafeNormal(),J%2?14.5:12.,5,-1,Mix(S.Silk,S.Trim,J%2*.8,.05f),Brass);
    }
    B.Limb(Stem,MoveTemp(Vine),3.4,2,FPaint(0x4f7a4d,.8f),5);
    static constexpr double Steps[][3]={{-228,-22,38},{-130,18,42},{-34,-8,46},{66,14,42},{162,-20,46},{258,10,38}};
    for(const auto& Stone:Steps)Slab(B,Path,Stone[0],Stone[1]*Hand,Stone[2],Stone[0],S.Stone());
}

// A paper parasol shades a tea table and two benches.
static void Parasol(FWork& B,const FStyle& S,int Edition)
{
    const double Hand=Edition%2?-1.:1.,Z=B.Bed(0,0,150).High;
    const int Pole=B.Panel(Part::Timber,180),Canopy=B.Panel(Part::Roof,120),Table=B.Panel(Part::Prop);
    B.Foot(Pole,0,0,30,30,Z+24,S.Stone(),.3);
    B.Block(Pole,V(0,0,Z+190),V(9,9,215));
    B.RestOn(Canopy,Pole);
    B.Prism(Canopy,V(0,0,Z+354),228,13,3);
    B.Block(Canopy,V(0,0,Z+384),V(100,100,18));
    const double Board=B.Plinth(Table,-86,0,33,38,S.Wood());
    Bench(B,S,-176,0,UE_DOUBLE_HALF_PI,78);
    Bench(B,S,36,-Hand*172,0,78);
    B.Tuft(S,124,Hand*150,1.2);
    if(!B.Draw)return;
    B.Bough(Pole,{V(0,0,Z+10),V(0,0,Z+210),V(0,0,Z+418)},10,7.5,S.Timber,0xd8a068);
    B.Spin(Pole,V(0,0,Z+296),16,{{9,-7,Dim(Brass,.6)},{13,-6,Dim(Brass,.86)},{14.4,-3,Brass},{14.4,3,Dim(Brass,1.1)},{13,6,Dim(Brass,1.16)},{9,7,Dim(Brass,.8)}});
    // Paper dips between twelve ribs, so its hem is scalloped. Each land
    // paints its own flower on every other panel.
    const int Land=int(&S-Styles);
    auto Firm=[](double,double){return -1.;};
    for(int J=0;J<12;++J)
    {
        auto Gore=[&](double U,double W)
        {
            const double A=(J+U)*Whole/12.,Dip=sin(UE_DOUBLE_PI*U),R=16.+224.*W-10.*Dip*W*W;
            return V(R*cos(A),R*sin(A),Z+424.-34.*W-48.*W*W-7.*Dip*W);
        };
        B.Sheet(Canopy,4,5,Gore,Firm,[&](int,int K)
        {
            return K==4?FPaint(Dye(S.Silk,.03f),.8f):K==3?Mix(S.Trim,0x2b2036,.3,.02f,.8f):Mix(S.Trim,S.Silk,(K?.06:.5)+J%2*.1,.03f,.8f);
        });
        B.Limb(Canopy,{Gore(0,.02)-Rise(4.),Gore(0,.35)-Rise(4.),Gore(0,.7)-Rise(4.),Gore(0,1)-Rise(3.)},2.4,1.6,S.Wood(),3);
        B.Drop(Canopy,Gore(0,1),17,4,Brass);
        if(J%2)continue;
        B.Sew(Canopy,Gore,Firm,.5,.53,.36,.115,Land==4?16:10,Land==4?.62:Land==2?.55:.4,FPaint(Dye(S.Silk,.05f),.8f),2.4);
        B.Sew(Canopy,Gore,Firm,.5,.53,.13,.041,8,1.,FPaint(Dye(S.Flame,.08f),.8f),3.2);
    }
    for(int J=0;J<6;++J)
    {
        const V D(cos(J*Whole/6.),sin(J*Whole/6.),0);
        B.Wire(Canopy,D*12.+Rise(Z+298),D*152.+Rise(Z+376),3,S.Wood());
    }
    // A turned cap closes the paper around the pole. The brass wave grows out of it and ends in a bud.
    TArray<V> Finial{V(0,0,Z+416)};
    Crest(Finial,V(0,0,Z+424),V(0,Hand,0),V::UpVector,32.);
    B.Tube(Canopy,Pace(Finial,false,.56),[](double T,int){return FMath::Lerp(9.,4.,T)+2.2*FMath::Max(0.,1.-FMath::Square((12.*(1.-T)-.7)/1.3));},
        [](double T,int){return Dim(Brass,.86+.3*T);},7);
    B.Spin(Canopy,V(0,0,Z),18,{{19,420.6,Dim(Brass,.6)},{18.4,425,Brass},{11.6,428.4,Dim(Brass,1.16)},{8.3,434,Dim(Brass,.8)}});
    B.Lamp(Canopy,V(76,Hand*131.6,Z+372),24,15,S.Flame);
    const V Tray(-86,0,Board);
    const FPaint Tea=S.Glaze();
    B.Ashlar(Table,6,Board-3.5,Board+1.5,Cream,[](int J,double In){return V(-86+(35-In)*cos(J*Whole/6.),(35-In)*sin(J*Whole/6.),0);},1.2);
    // A round pot with an open spout and a wrapped bail, and two full bowls that open like flowers.
    B.Spin(Table,Tray,16,{{6.4,1.5,Dim(Tea,.6)},{10.4,3.6,Dim(Tea,.84)},{12.4,8,Tea},{12,12.4,Dim(Tea,1.1)},{9.6,16.2,Dim(Tea,1.1)},{6.4,18.4,Dim(Tea,.84)},
        {6.4,18.4,Dim(Tea,.6)},{6.8,19.2,Dim(Tea,1.06)},{3.6,20.4,Dim(Tea,1.14)},{0,20.8,Tea}});
    B.Ball(Table,Tray+Rise(21.4),3.2,Brass,8);
    static constexpr double Neck[][3]={{8,7.6,4.4},{14.6,9,2.8},{18,14,2},{21.4,18.4,2.5}};
    TArray<FPace> Spout,Bail;
    for(int J=0;J<4;++J)Spout.Add({Tray+V(Neck[J][0],0,Neck[J][1]),J/3.});
    for(int J=0;J<=8;++J)
    {
        const double A=UE_DOUBLE_PI*(-.06+.14*J);
        Bail.Add({Tray+V(10.4*cos(A),0,15.5+17.5*sin(A)),J/8.});
    }
    B.Tube(Table,Spout,[](double T,int){return Neck[FMath::RoundToInt32(3.*T)][2];},[&](double,int){return Tea;},6,1.,V::ZeroVector,true);
    B.Tube(Table,Bail,[](double T,int){return 1.1+.7*FMath::Max(0.,sin(UE_DOUBLE_PI*(2.*T-.5)));},[](double T,int){return Dim(Cordage,T>.3 && T<.7?1.:.6);},5);
    const FPaint Brew(0xc9a44a,.16f);
    for(double Side:{-1.,1.})
        B.Spin(Table,Tray+V(-4,Side*22,0),12,{{2.8,1.5,Dim(Cream,.7)},{4.8,4,Cream},{5.8,8,Dim(Cream,1.06)},{5.3,6.2,Dim(Brew,.7)},{0,6.2,Brew}});
}

// A bent timber and a sound box share seven strings. Either one can cut them.
static void Harp(FWork& B,const FStyle& S,int Edition)
{
    static constexpr double Bow[][2]={{-176,-14},{-198,96},{-200,212},{-172,330},{-104,420},{-8,460},{92,444},{160,392}};
    const double Hand=Edition%2?-1.:1.,Z=B.Earth(0,-Hand*176);
    const int Frame=B.Panel(Part::Timber,200),Body=B.Panel(Part::Timber),Strings=B.Tether(Frame,Body);
    auto Mark=[&](int J){return V(0,Hand*Bow[J][0],Z+Bow[J][1]);};
    B.Foot(Frame,0,-Hand*180,40,36,B.Bed(0,-Hand*180,40).High+24.,S.Stone());
    B.Brace(Frame,Mark(0),Mark(2),13);
    B.Brace(Frame,Mark(2),Mark(4),12);
    B.Brace(Frame,Mark(4),Mark(5),11);
    B.Brace(Frame,Mark(5),Mark(7),10);
    const FBed Lie=B.Bed(0,Hand*26,126);
    const double Deck=Lie.High+46.,Deep=(Deck-Lie.Low+16.)*.5;
    B.Block(Body,V(0,Hand*26,Deck-Deep),V(23,126,Deep));
    Stool(B,S,122,Hand*18,36);
    B.Tuft(S,52,-Hand*214,1.2);
    B.Tuft(S,-62,Hand*78,1.2);
    if(!B.Draw)return;
    TArray<V> Keys;
    for(int J=0;J<8;++J)Keys.Add(Mark(J));
    TArray<V> Path=Smooth(Keys,3);
    const V Along(0,Hand*.794,-.607),Fore(0,-Hand*.607,-.794);
    Crest(Path,Mark(7),Fore,Along,48.);
    B.Bough(Frame,Path,17,5.5,S.Timber,0xdda86c);
    for(int J:{8,13})B.Lash(Frame,Path[J],Path[J+1]-Path[J-1],J==8?14.5:12.);
    const V Tip=Eye(Mark(7),Fore,Along,48.);
    for(int J=0;J<3;++J)
        B.Hang(Frame,Tip+V(0,Hand*(J*13-16),-J*5),V(0,6.5,0),V(0,0,J==1?-128:-98),4,1.,
            [&](int Cut){return Mix(J==1?S.Trim:J?S.Flame:S.Silk,S.Silk,Cut*.2,.03f);});
    // The sound box is hollowed like a boat. Its lid turns up at both ends.
    TArray<V> Keel,Lid;
    for(int J=-5;J<=5;++J)
    {
        Keel.Add(V(0,Hand*26+J*25.6,Deck-Deep-1.));
        Lid.Add(V(0,Hand*26+J*26.8,Deck-1.+15.*pow(FMath::Abs(J)/5.,5.)));
    }
    auto Beamy=[](double T){return 12.+14.*sin(UE_DOUBLE_PI*T);};
    B.Strap(Body,Keel,V::ForwardVector,[&](double T){return V2(Beamy(T),Deep-2.);},[&](double T){return Mix(S.Timber,0xc98f5a,sin(UE_DOUBLE_PI*T)*.5);});
    B.Strap(Body,Lid,V::ForwardVector,[&](double T){return V2(Beamy(T)+2.6,2.6);},[&](double T){return Mix(S.Timber,0xf2d3a0,.35+.65*sin(UE_DOUBLE_PI*T));});
    for(double Side:{-1.,1.})
    {
        auto Flank=[&](double Y,double Up){return V(Side*Beamy(.5+Y/256.),Hand*26+Y,Deck-24+Up);};
        // A rolled brass ring stands out around each sound hole and throws it into shade.
        static constexpr double Rolled[][2]={{3.6,-.6},{1.9,2.3},{-.6,.7},{0,.7}};
        for(int J=-1;J<=1;++J)
        {
            const double R=J?10.:15.;
            const int Steps=J?12:16;
            B.Mould(B.Art(Body),3,Steps,true,[&](int Row,int K)
            {
                const double A=Side*K*Whole/Steps,Reach=Row<3?R+Rolled[Row][0]:0.;
                return Flank(J*72+Reach*cos(A),Reach*sin(A))+V(Side*Rolled[Row][1],0,0);
            },[](int Row,int){return Row<2?Dim(Brass,Row?1.12:.6):Dim(Umber,Row>2?.7:.5);});
        }
    }
    // The strings cross a low bridge and wind onto turned pins in the bow.
    TArray<V> Bridge;
    for(int J=-2;J<=2;++J)Bridge.Add(V(0,Hand*26+J*52.,Deck+2.6));
    B.Loft(Body,Bridge,[](double T){return 1.6+2.*sin(UE_DOUBLE_PI*T);},[](double,int){return Cream;},6);
    for(int J=0;J<7;++J)
    {
        const double Y=-82.+J*36.;
        int K=3;
        while(K<6 && Bow[K+1][0]<Y)++K;
        const double High=Z+FMath::Lerp(Bow[K][1],Bow[K+1][1],(Y-Bow[K][0])/(Bow[K+1][0]-Bow[K][0])),Bark=FMath::Lerp(13.,9.5,J/6.);
        const FPaint& Gut=J%2?Brass:Cream;
        B.Wire(Strings,V(0,Hand*Y,Deck),V(0,Hand*Y,High-5),1.5,Gut);
        B.Spin(Frame,V(0,Hand*Y,High+2.),6,{{2.6,Bark-4.,Dim(Gut,.6)},{2,Bark+3.5,Gut},{3.7,Bark+6.,Dim(Gut,1.1)},{0,Bark+8.6,Gut}},
            FQuat::FindBetweenNormals(V::UpVector,V::ForwardVector));
        B.Ball(Strings,V(0,Hand*Y,FMath::Lerp(Deck,High,.3+.07*J)),5.5,FPaint(Dye(Dyes[J],.08f),.15f),8,.2);
    }
}

// The Marigold came ashore in two halves. Drifted ground and low decks fill
// the hull, so each half is as solid as it looks. Every deck is the level top
// of one box. U runs from the stern to the bow.
struct FHalf
{
    double From,To,Shift,Lean;
    int Cuts;
};
static double Beam(double U){return U>0?92.*pow(FMath::Max(0.,1.-pow(U,2.2)),.75):92.*(1.-.34*U*U);}
static double Sheer(double U){return 86.+(U>0?74.*pow(U,2.2):24.*U*U);}
static double Hull(FWork& B,const FStyle& S,int Id,const FHalf& Half,double Hand,const FPaint& Drift)
{
    const double Y=Hand*((Half.From+Half.To)*150.+Half.Shift),Reach=(Half.To-Half.From)*150.;
    const FBed Lie=B.Bed(Half.Lean,Y,Reach);
    const double Keel=Lie.Low-18.;
    auto Mark=[&](double U,double Side,double T)
    {
        const double Flare=T<.45?FMath::Lerp(.8,.96,T/.45):FMath::Lerp(.96,1.,(T-.45)/.55);
        return V(Half.Lean+Side*Beam(U)*Flare,Hand*(U*300.+Half.Shift),FMath::Lerp(Keel,Lie.High+Sheer(U),T));
    };
    auto Cut=[&](int J){return FMath::Lerp(Half.From,Half.To,double(J)/Half.Cuts);};
    auto Deck=[&](int J){return Lie.High+(Sheer(Cut(J))+Sheer(Cut(J+1)))*.5-13.;};
    // An upright board across the hull that faces along Y. It meets both
    // strakes, so it bends where they do.
    auto Board=[&](double U,double Low,double High,double Facing,const FPaint& Paint)
    {
        const double Full=Lie.High+Sheer(U)-Keel,T0=(Low-Keel)/Full,T2=(High-Keel)/Full,T1=FMath::Clamp(.45,T0,T2);
        for(int J:{0,1})
        {
            const double P=J?T1:T0,Q=J?T2:T1;
            if(Q-P<.001)continue;
            B.Art(Id).Quad(B.At(Mark(U,Facing,P)),B.At(Mark(U,-Facing,P)),B.At(Mark(U,-Facing,Q)),B.At(Mark(U,Facing,Q)),Paint);
        }
    };
    // The sides are drawn at twice as many stations as there are boxes. They turn in hardest just
    // before the stem, so the bow gets two more on its last stretch.
    const int Pairs=2*Half.Cuts;
    auto Station=[&](double J){return FMath::Lerp(Half.From,Half.To,J/Pairs);};
    TArray<double,TInlineAllocator<16>> Stand;
    for(int J=0;J<=Pairs;++J)
    {
        if(J==Pairs && Beam(Half.To)<.1)for(double Short:{.5,.17})Stand.Add(Station(J-Short));
        Stand.Add(Station(J));
    }
    for(int J=0;J<Half.Cuts;++J)
    {
        const double U=Cut(J),W=Cut(J+1),Top=Deck(J);
        B.Block(Id,V(Half.Lean,Hand*((U+W)*150.+Half.Shift),(Top+Keel)*.5),
            V((Beam(U)+Beam(W))*.48,(W-U)*150.,(Top-Keel)*.5));
        if(!B.Draw)continue;
        // Each deck is level, in two pieces whose edges follow the sides. The first edge is the wide one.
        const FPaint Floor=U>.4?S.Wood():Drift;
        for(int Half0:{0,1})
        {
            const double U0=FMath::Lerp(U,W,.5*Half0),U1=FMath::Lerp(U,W,.5+.5*Half0),Y0=Mark(U0,1,1).Y,Y1=Mark(U1,1,1).Y;
            if(Beam(U1)<.1)
            {
                // The foremost piece runs out in the stem, where both of its edges share one corner.
                constexpr int Rows=3;
                B.Mould(B.Art(Id),Rows,1,false,[&](int R,int K)
                {
                    const double Here=Stand[Stand.Num()-1-Rows+R];
                    return V(Half.Lean+(K?Hand:-Hand)*Beam(Here),Mark(Here,1,1).Y,Top);
                },[&](int,int){return Floor;});
                continue;
            }
            B.Art(Id).Quad(B.At(V(Half.Lean-Hand*Beam(U0),Y0,Top)),B.At(V(Half.Lean+Hand*Beam(U0),Y0,Top)),
                B.At(V(Half.Lean+Hand*Beam(U1),Y1,Top)),B.At(V(Half.Lean-Hand*Beam(U1),Y1,Top)),Floor);
        }
        if(!J)continue;
        const double Before=Deck(J-1);
        Board(U,FMath::Min(Before,Top),FMath::Max(Before,Top),Top>Before?-Hand:Hand,S.Wood());
    }
    if(!B.Draw)return Lie.High;
    // Clinker built: a broad garboard in the colour of the land and three pale strakes. The lower edge
    // of each laps over the one below, which lies in its shadow.
    static constexpr double Strake[][2]={{0,0},{.45,0},{.45,1},{.635,0},{.635,1},{.82,0},{.82,1},{1,0}};
    const FPaint Garboard(S.Trim,.72f);
    const int Fine=Stand.Num()-1;
    for(double Side:{-1.,1.})
    {
        TArray<V> Rail;
        for(double U:Stand)Rail.Add(Mark(U,Side,1));
        B.Mould(B.Art(Id),7,Fine,false,[&](int J,int K)
        {
            return Mark(Stand[Side*Hand>0?K:Fine-K],Side,Strake[J][0])+V(Side*Strake[J][1],0,0);
        },[&](int J,int){return J<2?Dim(Garboard,J?.7:1.):Dim(Cream,J%2?.74:1.04);});
        B.Limb(Id,Rail,6.5,6.5,S.Wood(),8);
    }
    // Bulkheads close the stern and both sides of the break. The one at the stern stands above its
    // deck, so a capping board, let into both rails, gives its upper edge some thickness.
    if(Half.From<0)
    {
        Board(Half.From,Keel,Mark(Half.From,1,1).Z,-Hand,S.Glaze());
        B.Strap(Id,{Mark(Half.From,-1,1)+V(-7.5,0,1),Mark(Half.From,1,1)+V(7.5,0,1)},V::RightVector,
            [](double){return V2(6.4,2.4);},[&](double){return S.Wood();});
    }
    const bool Aft=Half.From<0;
    const double Break=Aft?Half.To:Half.From;
    Board(Break,Keel,Deck(Aft?Half.Cuts-1:0),Aft?Hand:-Hand,Umber);
    for(double Side:{-1.,1.})
    {
        // The rib that stands in the break was sawn and not turned, so it is square with worn edges.
        B.Strap(Id,{Mark(Break,Side,.12),Mark(Break,Side,.6),Mark(Break,Side,1)+V(-Side*3,0,15+Side*9)},V::RightVector,
            [](double T){return V2(FMath::Lerp(5.6,3.6,T),FMath::Lerp(7.2,4.2,T));},[&](double){return S.Wood();});
        // Painted marigolds run along the upper strake.
        auto Skin=[&](double U,double T){return Mark(U,Side,T);};
        auto Firm=[](double,double){return -1.;};
        for(double Part0:{.17,.44,.7})
        {
            const double U=FMath::Lerp(Half.From,Half.To,Part0),Tall=Lie.High+Sheer(U)-Keel;
            B.Sew(Id,Skin,Firm,U,.74,.062,18.6/Tall,20,.8,FPaint(0xee7430,.6f),1.9,Hand*Side);
            B.Sew(Id,Skin,Firm,U,.74,.026,7.8/Tall,9,1.,FPaint(0xffcb52,.6f),2.7,Hand*Side);
        }
    }
    return Lie.High;
}
static void Wreck(FWork& B,const FStyle& S,int Edition)
{
    const double Hand=Edition%2?-1.:1.;
    const FPaint Drift(NightReach::Climate(V2(B.Origin)).Paint.CopyWithNewOpacity(0),.95f);
    const int Stern=B.Panel(Part::Timber,240),Prow=B.Panel(Part::Timber,240),Mast=B.Panel(Part::Timber,140);
    Hull(B,S,Stern,{-1.,-.06,-42.,14.,3},Hand,Drift);
    const double Level=Hull(B,S,Prow,{.1,1.,40.,-12.,5},Hand,Drift);
    B.RestOn(Mast,Prow);
    const V Step(-12,Hand*148,Level+74),Head(-58,Hand*148,Level+520);
    B.Brace(Mast,Step,Head,9);
    B.Tuft(S,122,-Hand*92,1.2);
    B.Tuft(S,-122,Hand*30,1.3);
    if(!B.Draw)return;
    TArray<V> Path{Step,FMath::Lerp(Step,Head,.33),FMath::Lerp(Step,Head,.67),Head};
    Crest(Path,Head,V(-1,0,0),V::UpVector,46.);
    B.Bough(Mast,Path,11,4.5,S.Timber,0xdba56a);
    B.Lamp(Mast,Eye(Head,V(-1,0,0),V::UpVector,46.),13,13,S.Flame);
    // The yard is lashed behind the raked mast, so the sail fills clear of it.
    // Its outer corner is torn away. A great marigold is sewn on both faces.
    const V Low(-64,Hand*26,Level+418),High(-70,Hand*270,Level+496),Cross=FMath::Lerp(Low,High,.5);
    B.Bough(Mast,{Low-(High-Low)*.05,Cross,High+(High-Low)*.05},5.5,4,S.Timber,0xdba56a,6);
    B.Belt(Mast,FMath::Lerp(Step,Head,(Cross.Z-Step.Z)/(Head.Z-Step.Z)),7.5,Cross,5,3,3.2);
    static constexpr double Torn[]={214,232,226,222,228,234,176,120,96},Rag[]={10,-16,18,-20,14,-14,16,-12,8};
    auto Sail=[&](double U,double W)
    {
        const double A=8.*FMath::Clamp(U,0.,1.);
        const int K=FMath::Min(7,int(A));
        const double Fall=W*FMath::Lerp(Torn[K],Torn[K+1],A-K)+(W>.9?Rag[FMath::RoundToInt(A)]:0.);
        return FMath::Lerp(Low,High,U)-V(38.*sin(2.7*W),0,5.+Fall);
    };
    auto Loose=[](double,double W){return .7*FMath::Square(FMath::Max(0.,W));};
    B.Sheet(Mast,8,6,Sail,Loose,[&](int I,int J)
    {
        const bool Mended=(I==6 && J==2) || (I==1 && J==4);
        return Mended?Mix(S.Trim,S.Silk,.25,.02f):Mix(0xfff2d6,0xf6a953,J/5.*(I%2?.8:1.),.02f);
    });
    static constexpr double Rings[][3]={{1,20,.8},{.68,16,.78},{.3,9,1}};
    static constexpr uint32 Petals[]={0xe8602a,0xffb93c,0xa53230};
    for(int J=0;J<3;++J)
        B.Sew(Mast,Sail,Loose,.29,.43,.19*Rings[J][0],.215*Rings[J][0],int(Rings[J][1]),Rings[J][2],FPaint(Dye(Petals[J],.03f)),2.6+1.2*J);
    // The stem post and one oar left against the stern. The post rises out of the ground, and covers
    // the seam where both sides of the bow meet on its way up into the wave.
    const V Stem(-12,Hand*340,Level+152);
    TArray<V> Nose{V(Stem.X,Stem.Y,B.Earth(Stem.X,Stem.Y)-20.),Stem-Rise(96.),Stem-Rise(48.),Stem};
    Crest(Nose,Stem,V(0,-Hand,0),V::UpVector,54.);
    B.Cord(Mast,Head,Stem+Rise(8.),34,9,2.2,Cordage);
    B.Bough(Prow,Nose,12.5,5,S.Timber,S.Trim);
    const V Tip(128,-Hand*150,B.Earth(128,-Hand*150)-6),Grip(86,-Hand*262,Level+128),Lie=(Tip-Grip).GetSafeNormal();
    Paddle(B,Stern,Grip,Tip,(V::ForwardVector-Lie*Lie.X).GetSafeNormal(),58,10.5,3.6,S.Wood(),Cream);
}

// A great shell lies in the trough of a timber wave, which follows the shell's
// own spiral. Its lit mouth turns to the path.
static void Listening(FWork& B,const FStyle& S,int Edition)
{
    constexpr double Growth=.152,Last=105.,Close=-1.05,Turn=2.3*Whole,Lip=.475*Last,Trough=-1.62,Fit=1.52;
    constexpr int Steps=48,Sides=24;
    const double Hand=Edition%2?-1.:1.,Level=B.Bed(0,0,130).High;
    const V Hub(0,0,Level+205),Pole=Hub-V(0,Hand*29.*cos(Close),29.*sin(Close));
    // The middle of the shell's tube, or a curve Over times as far out.
    auto Whorl=[&](double A,double Over)
    {
        const double Back=Close-A,R=Last*exp(-Growth*Back)*Over;
        return Pole+V(36.*FMath::Square(FMath::Max(0.,1.-Back/1.3)),Hand*R*cos(A),R*sin(A));
    };
    const int Cradle=B.Panel(Part::Timber,200),Shell=B.Panel(Part::Masonry,230);
    B.RestOn(Shell,Cradle);
    // The spiral leans away from its mouth. The last box fills the mouth.
    B.Prism(Shell,Hub-V(0,Hand*32.,0),108,42,4,FQuat(V::RightVector,UE_DOUBLE_HALF_PI));
    B.Block(Shell,Hub+V(18,Hand*22.,-70),V(48,44,44));
    for(int K:{0,1})
    {
        const V Seat=Whorl(K?-1.12:-2.05,Fit);
        const int Post=B.Panel(Part::Timber,180);
        B.RestOn(Cradle,Post);
        B.Foot(Post,Seat.X,Seat.Y,40,27,Level+18,S.Stone());
        B.Block(Post,V(Seat.X,Seat.Y,(Level+Seat.Z)*.5),V(21,13,(Seat.Z-Level)*.5));
        TArray<V> Rail;
        for(int J=0;J<=8;++J)Rail.Add(Whorl(FMath::Lerp(Trough,K?-1.:-3.,J/8.),Fit));
        B.Sleeve(Cradle,Rail,0,8,K?1:3,20,8);
        if(!B.Draw)continue;
        TArray<V> Stem;
        for(int J=0;J<=5;++J)Stem.Add(V(Seat.X,Seat.Y,FMath::Lerp(Level+12.,Seat.Z,J/5.)));
        B.Strap(Post,Stem,V::ForwardVector,
            [](double T){const double Flare=FMath::Square(2.*T-1.);return V2(14.+7.*Flare,9.+4.*Flare);},
            [&](double T){return Mix(S.Timber,0xd8a068,.7*T,0,.8f);});
        // Each half of the wave rolls away from the shell at its end.
        const V Run=(Rail.Last()-Rail[7]).GetSafeNormal(),Out=(Rail.Last()-Pole)*V(0,1,1);
        Curl(Rail,Rail.Last(),Run,(Out-Run*(Out|Run)).GetSafeNormal(),K?22.:46.);
        B.Strap(Cradle,Rail,V::ForwardVector,
            [](double T){return V2(FMath::Lerp(20.,6.,T*T),FMath::Lerp(8.,3.2,T));},
            [&](double T){return Mix(S.Timber,0xe0ac70,.35+.65*T,0,.8f);},false);
    }
    Stool(B,S,58,Hand*206,40);
    Bench(B,S,-10,-Hand*252,0,74);
    B.Tuft(S,-76,-Hand*44,1.2);
    B.Tuft(S,104,-Hand*132,1.3);
    if(!B.Draw)return;
    // A bronze strap with planed edges closes the joint under the shell. Two rivets hold each face.
    B.Strap(Cradle,{Whorl(Trough-.055,Fit),Whorl(Trough+.055,Fit)},V::ForwardVector,[](double){return V2(21.8,9.8);},[](double){return Brass;});
    for(double Face:{-1.,1.})for(double Off:{-.028,.028})
        B.Spin(Cradle,Whorl(Trough+Off,Fit)+V(Face*21.6,0,0),6,{{2.8,0,Dim(Brass,.7)},{0,2.2,Dim(Brass,1.2)}},FQuat::FindBetweenNormals(V::UpVector,V(Face,0,0)));
    GlassBell(B,Cradle,Whorl(-3.,Fit)+V(0,-Hand*39.5,17),13,S.Trim);
    // The coil takes finer steps as it opens, and T counts them. Four make a rib of its growth.
    auto Along=[](double T){return T+.16*T*(1.-T);};
    static constexpr double Rib[]={-.4,.6,1,.2};
    TArray<FPace> Coil;
    for(int J=0;J<=Steps;++J)Coil.Add({Whorl(Close-Turn*(1.-Along(double(J)/Steps)),1.),double(J)/Steps});
    const C Pearl=Dye(0xffead2,.015f),Flame=Dye(S.Trim,.03f);
    B.Tube(Shell,Coil,[&](double T,int)
    {
        const double Flare=FMath::Square(FMath::Max(0.,25.*T-24.));
        return Lip*exp(-Growth*Turn*(1.-Along(T)))*(1.+.034*Rib[FMath::RoundToInt32(T*Steps)%4]+.09*Flare);
    },[&](double T,int J)
    {
        // Flames lick back over the outer side in chevrons and fade towards the axis.
        const double Outside=FMath::Clamp(.45-Hand*sin(J*Whole/Sides),0.,1.);
        const bool Lick=(FMath::RoundToInt32(T*Steps)+FMath::Abs(J-Sides/2)/3)%4<2;
        return FPaint(FMath::Lerp(Pearl,Flame,float(Lick?Outside:.1*Outside)),.24f,.06f);
    },Sides,.9,V::ForwardVector,true);
    // The lip is rolled outwards and the throat behind it glows. Both keep the section of the tube.
    const V Mouth=Coil.Last().P,Facing=(Mouth-Coil[Steps-1].P).GetSafeNormal();
    const V Across=(V::ForwardVector-Facing*Facing.X).GetSafeNormal(),Over=Facing^Across;
    auto Funnel=[&](std::initializer_list<FRing> Rings)
    {
        const FRing* Row=Rings.begin();
        B.Mould(B.Art(Shell),int(Rings.size())-1,Sides,true,[&](int J,int K)
        {
            const double A=K*Whole/Sides;
            return Mouth+Facing*Row[J].Z+(Across*(.9*cos(A))+Over*sin(A))*(Lip*Row[J].R);
        },[&](int J,int){return Row[J].Paint;});
    };
    const FPaint Rolled(Pearl,.24f),Glow(Dye(0xff9a68,.24f),.4f);
    Funnel({{1.055,-3,Dim(Rolled,.76)},{1.11,-1,Dim(Rolled,.88)},{1.128,1.4,Rolled},{1.115,3.4,Dim(Rolled,1.04)},{1.07,5,Dim(Rolled,1.06)},
        {1,5.6,Dim(Rolled,1.04)},{.935,4.4,Dim(Rolled,.96)},{.88,1.5,Dim(Rolled,.82)}});
    Funnel({{.88,1.5,Dim(Glow,.8)},{.66,-18,Glow},{.4,-58,Dim(Glow,1.2)},{0,-60,FPaint(Dye(0xffd08a,.5f),.4f)}});
}

// The sign of each land. It stands on P and is a little under 2R tall.
static void Emblem(FWork& B,int Id,int Region,V P,double R)
{
    const FStyle& S=Styles[Region];
    const V Heart=P+Rise(R);
    const FPaint Lit(Dye(S.Flame,.3f),.4f);
    const int Steps=Facets(R);
    // It may stand on a staff and be seen from below, so a turned one is closed around the staff.
    auto Floor=[&](double Out,double Low,const FPaint& Paint)
    {
        B.Spin(Id,P,Steps,{{.18*R,Low+.01*R,Dim(Paint,.4)},{Out,Low,Dim(Paint,.56)}});
    };
    switch(Region)
    {
    case 0: // Three tea bowls.
        Floor(.4*R,0,S.Glaze());
        for(int J=0;J<3;++J)
        {
            const double K=R*(1.-.17*J);
            const FPaint Bowl=J==1?Cream:S.Glaze();
            B.Spin(Id,P+Rise(J*.58*R),Steps,{{.4*K,0,Dim(Bowl,.56)},{.72*K,.14*R,Dim(Bowl,.86)},{.92*K,.34*R,Bowl},{K,.6*R,Dim(Bowl,1.14)},{.94*K,.62*R,Dim(Bowl,.72)}});
        }
        B.Spin(Id,P+Rise(1.72*R),Steps,{{.655*R,0,Lit},{0,0,Dim(Lit,1.2)}});
        break;
    case 1: // An ember on banked snow. Each bank rolls over its own foot, which is let into the one below.
        Floor(.77*R,-.07*R,Cream);
        for(int J=0;J<3;++J)
        {
            const double K=R*(1.-.22*J);
            const FPaint Bank=J==1?S.Glaze():Cream;
            B.Spin(Id,P+Rise((.44*J-.02)*R),Steps,{{.77*K,-.05*R,Dim(Bank,.5)},{.97*K,.02*R,Dim(Bank,.72)},{1.02*K,.12*R,Dim(Bank,.94)},
                {.98*K,.24*R,Bank},{.8*K,.36*R,Dim(Bank,1.06)},{.44*K,.44*R,Dim(Bank,1.04)}});
        }
        B.Ball(Id,P+Rise(1.5*R),.32*R,Lit,12,0.);
        break;
    case 2: // Five petals, soft as cushions, with a notch at the tip. A turned stem holds the flower up.
        B.Spin(Id,P,10,{{.18*R,0,Dim(S.Wood(),.5)},{.26*R,.02*R,Dim(S.Wood(),.8)},{.1*R,.14*R,S.Wood()},{.08*R,.28*R,Dim(S.Wood(),.9)},
            {.15*R,.42*R,Dim(S.Wood(),1.1)},{0,.5*R,S.Wood()}});
        for(int J=0;J<5;++J)
        {
            const double Lean=UE_DOUBLE_HALF_PI+J*Whole/5.;
            const V D(0,cos(Lean),sin(Lean)),E(0,-sin(Lean),cos(Lean));
            const FPaint Petal=J%2?Cream:FPaint(Dye(0xff9fbd,.02f));
            B.Mould(B.Art(Id),2,16,true,[&](int Row,int K)
            {
                const double A=(K<9?K:K-16)*Whole/16.,Notch=.21*FMath::Max(0.,1.-FMath::Abs(A)/.6);
                if(Row!=1)return Heart+D*(.5*R)+V((Row-1)*.14*R,0,0);
                return Heart+D*(R*(.53+.46*cos(A)-Notch))+E*(R*(.37+.08*cos(A))*sin(A));
            },[&](int Row,int){return Dim(Petal,Row==1?1.1:.84);});
        }
        B.Ball(Id,Heart,.26*R,Lit,12,0.);
        break;
    case 3: // A maple leaf. Its points are bright and its hollows dark.
    {
        static constexpr double Edge[][2]={{0,1},{.16,.6},{.41,.8},{.33,.35},{.7,.58},{.74,.37},{1,.3},{.7,.02},{.78,-.17},{.38,-.3},{.4,-.47},{.05,-.4}};
        constexpr int Half=UE_ARRAY_COUNT(Edge),Corners=2*Half-1;
        const V Middle=P+Rise(.88*R);
        const FPaint Point(Dye(S.Flame,.04f),.5f),Hollow=Tinge(Point,S.Glaze(),.75);
        B.Mould(B.Art(Id),2,Corners,true,[&](int Row,int K)
        {
            if(Row!=1)return Middle+V((Row-1)*.13*R,0,0);
            const double* Mark=Edge[K<Half?Half-1-K:K-Half+1];
            return Middle+V(0,(K<Half?1.:-1.)*Mark[0],Mark[1])*(.94*R);
        },[&](int Row,int K){return Row==1 && (K<Half?Half-1-K:K-Half+1)%2==0?Dim(Point,1.1):Dim(Hollow,Row==1?.8:1.);});
        B.Wire(Id,P-Rise(2.),P+Rise(.62*R),.1*R,S.Wood(),8);
        break;
    }
    case 4: // A glazed water jar.
        Floor(.34*R,0,S.Glaze());
        B.Spin(Id,P,Steps,{{.34*R,0,Dim(S.Glaze(),.56)},{.6*R,.13*R,Dim(S.Glaze(),.82)},{.78*R,.36*R,S.Glaze()},
            {.78*R,.36*R,Dim(Cream,.8)},{.835*R,.6*R,Cream},{.79*R,.86*R,Dim(Cream,.97)},{.69*R,1.08*R,Dim(Cream,.9)},
            {.69*R,1.08*R,Dim(S.Glaze(),.8)},{.49*R,1.34*R,Dim(S.Glaze(),1.12)},{.31*R,1.48*R,Dim(S.Glaze(),.92)},{.28*R,1.58*R,Dim(S.Glaze(),.8)},
            {.36*R,1.69*R,S.Glaze()},{.46*R,1.75*R,Dim(S.Glaze(),1.16)}});
        break;
    case 5: // A whirligig, with a scoop in every vane.
        for(int J=0;J<6;++J)
        {
            const double A=J*Whole/6.;
            const V D(0,cos(A),sin(A)),E(0,cos(A+.62),sin(A+.62)),Hub=Heart+V(7,0,0);
            const FPaint Vane=J%2?Cream:S.Glaze();
            B.Skin(Id,2,1,[&](double U,double W)
            {
                return FMath::Lerp(Hub+D*(R*W),Hub+E*(R*(.2+.62*W))-V(4.+3.*W,0,0),U)+V(.5*R*U*(1.-U)*(.3+W),0,0);
            },[](double,double){return -1.;},[&](double U,double W){return Dim(Vane,(.74+.4*W)*(U>.9?.8:1.));});
        }
        B.Wire(Id,P-Rise(2.),Heart,.1*R,S.Wood(),8);
        B.Ball(Id,Heart+V(5,0,0),.17*R,Lit,10,0.);
        break;
    case 6: // Salt crystals, cut as sharp as they grow.
        for(int J=0;J<4;++J)
        {
            const double A=J*2.4,L=R*(1.9-.34*J);
            const V Way=V(.2*J*cos(A),.2*J*sin(A),1).GetSafeNormal();
            const FPaint Salt(J==2?Dye(S.Trim,.04f):Dye(0xc4f4f2,.09f),.16f,.05f);
            B.Shard(Id,P-Way*4.,P+Way*L,.27*R,Dim(Salt,.78),Dim(Salt,1.15),5);
        }
        break;
    default: // A lit marsh cap.
    {
        const FPaint Cap=S.Glaze(),Gill(Dye(S.Trim,.32f),.4f);
        Floor(.3*R,0,Cream);
        B.Spin(Id,P,Steps,{{.3*R,0,Dim(Cream,.7)},{.2*R,.42*R,Cream},{.21*R,.94*R,Dim(Cream,.8)}});
        B.Spin(Id,P,Steps,{{.18*R,.92*R,Dim(Gill,.7)},{.92*R,.9*R,Gill},
            {.92*R,.9*R,Dim(Cap,.7)},{1.01*R,.95*R,Dim(Cap,1.02)},{1.02*R,1.05*R,Dim(Cap,1.12)},{.91*R,1.27*R,Dim(Cap,1.06)},
            {.65*R,1.48*R,Cap},{.32*R,1.6*R,Dim(Cap,.92)},{0,1.64*R,Dim(Cap,.86)}});
    }
    }
}

// An oar points along one path. Its blade has the colour of the place it reaches.
static void Oar(FWork& B,int Id,V Pivot,V2 Way,uint32 Hue)
{
    const V D(Way,0);
    Paddle(B,Id,Pivot-D*20.6,Pivot+D*86.4,V::UpVector,43,11,2.7,Cream,FPaint(Dye(Hue,.05f),.45f));
}

// A cat's eye: a brass bezel let into a face, and a dome of glass that looks along Fore. It glows
// faintly from within, so it answers the dusk without casting any light of its own.
static void Stud(FWork& B,int Id,V P,V Fore,double R,uint32 Hue)
{
    const FPaint Glass(Dye(Hue,.3f),.16f,.05f);
    B.Spin(Id,P,8,{{1.3*R,-.12*R,Dim(Brass,.6)},{1.38*R,.3*R,Brass},{R,.44*R,Dim(Brass,1.2)},
        {R,.44*R,Dim(Glass,.72)},{.64*R,.8*R,Glass},{0,.94*R,Dim(Glass,1.3)}},FQuat::FindBetweenNormals(V::UpVector,Fore));
}
// An enamelled shield that looks along Fore. It is just under 2R wide and a little taller, with two
// ears and a point. A brass rim stands round the glaze, which lies a hair lower and swells towards
// the middle. The back is closed, so it may hang clear of a round post.
static void Shield(FWork& B,int Id,V P,V Fore,double R,const FPaint& Field)
{
    // Half of the outline, from the foot up to the middle of the chief: across and up in shares of R.
    static constexpr double Edge[][2]={{0,-1.22},{.36,-.96},{.66,-.56},{.84,-.06},{.9,.5},{.94,.98},{.5,.9},{0,1.04}};
    // The back, both arrises of the rim, its inner lip, the hem of the glaze and the crown: how far
    // each stands out of the plane, and how much of the outline it keeps.
    static constexpr double Cut[][2]={{-.06,0},{-.06,1},{.1,1},{.17,.84},{.155,.79},{.2,0}};
    constexpr int Half=UE_ARRAY_COUNT(Edge),Corners=2*Half-2;
    const V Wide=V::UpVector^Fore;
    B.Mould(B.Art(Id),5,Corners,true,[&](int Row,int K)
    {
        const double* Mark=Edge[K<Half?K:Corners-K];
        return P+Fore*(Cut[Row][0]*R)+(Wide*((K<Half?1.:-1.)*Mark[0])+Rise(Mark[1]))*(Cut[Row][1]*R);
    },[&](int Row,int){return Row<4?Dim(Brass,Row<2?.66:Row<3?1.:1.18):Dim(Field,Row<5?.9:1.14);});
}
// The arms of a land at a junction: its own glaze on a shield, set with one eye for every way
// out in the colour of the place that way reaches. They stand two and one, or two and two, in
// the order of the oars above.
static void Blazon(FWork& B,int Id,const FStyle& S,V P,V Fore,double R,const FWays& Ways)
{
    Shield(B,Id,P,Fore,R,S.Glaze());
    const V Wide=V::UpVector^Fore;
    for(int J=0;J<Ways.Num();++J)
    {
        const double Across=J<2?.4:Ways.Num()>3?.27:0.;
        Stud(B,Id,P+Fore*(.165*R)+Wide*((J%2?-Across:Across)*R)+Rise((J<2?.42:-.24)*R),Fore,.13*R,Ways[J].Value);
    }
}
// One guide stone of cut stone on a worn flag, with a collar of the local glaze. Its broad faces
// look up and down the road. Whoever drives up to the junction meets a pair of warm eyes, and
// whoever leaves it follows a single one in the colour of the place ahead. The first stone of a
// verge is the stoutest. It wears that colour as a shield towards the road, and a cut glass burns
// on its lime cap. The others step down as they leave the junction. None of them has a body.
static void GuideStone(FWork& B,int Id,const FStyle& S,const FGuide& G)
{
    static constexpr double Tall[]={50,40,32},Broad[]={13,10.5,9};
    const int Rank=FMath::Min(G.Rank,2);
    const V Spot=B.Heading.UnrotateVector(V(G.At-V2(B.Origin),0)),Along=B.Heading.UnrotateVector(V(G.Along,0));
    const V Away=B.Heading.UnrotateVector(V(G.Away,0)),Side(-Along.Y,Along.X,0);
    const double W=Broad[Rank],D=(Rank?.72:.85)*W;
    const FBed Lie=B.Bed(Spot.X,Spot.Y,W);
    const V Head=Spot+Rise(Lie.High+Tall[Rank]);
    // A course of the stone, drawn in from its plan. The next one up starts inside the one below.
    auto Course=[&](double Low,double High,double In,const FPaint& Paint)
    {
        B.Ashlar(Id,4,Low,High,Paint,[&](int J,double Drawn)
        {
            return Spot+Along*((J==0 || J==3?1.:-1.)*(D-In-Drawn))+Side*((J==0 || J==1?1.:-1.)*(W-In-Drawn));
        },2.4);
    };
    Slab(B,Id,Spot.X,Spot.Y,2.1*W,atan2(Along.Y,Along.X),Dim(S.Stone(),.84));
    Course(Lie.Low-16.,Head.Z,0.,S.Stone());
    B.Box(Id,Head-Rise(9.),V(D+1.,W+1.,2.),S.Glaze(),FQuat(V::UpVector,atan2(Along.Y,Along.X)));
    for(double Hand:{-1.,1.})Stud(B,Id,Head+Along*D+Side*(Hand*.44*W)-Rise(19.),Along,.2*W,S.Flame);
    Stud(B,Id,Head-Along*D-Rise(19.),-Along,.26*W,G.Hue);
    if(Rank)return;
    const FPaint Lit(Dye(S.Flame,.36f),.3f);
    Course(Head.Z-2.,Head.Z+6.,3.2,Cream);
    B.Shard(Id,Head+Rise(4.5),Head+Rise(20.),4.6,Dim(Lit,.8),Dim(Lit,1.2));
    Shield(B,Id,Head-Away*(W+.4)-Rise(25.),-Away,.9*D,FPaint(Dye(G.Hue,.04f),.42f,.06f));
}

// One waymarker. It is a lamp crook, a lit stone or a tall staff.
static void Marker(FWork& B,int Region,int Form,const TArray<TPair<V2,uint32>,TInlineAllocator<4>>& Ways)
{
    const FStyle& S=Styles[Region];
    const double Level=B.Bed(0,0,24).High;
    const int Id=B.Panel(Form==1?Part::Masonry:Part::Timber,Form==1?170:120);
    double Arms=0;
    B.Foot(Id,0,0,22,22,Level+15,S.Stone(),Form==1?0.:.4);
    if(Form==0)
    {
        Crook(B,Id,S,0,0,V(-1,0,0),316,60);
        Arms=Level+262;
    }
    else if(Form==1)
    {
        B.Block(Id,V(0,0,Level+118),V(14,14,112));
        Arms=Level+206;
        if(B.Draw)
        {
            // A hewn stone with a waist. Its lit eye shows on both faces.
            const V Lit(0,0,Level+126);
            B.Strap(Id,{V(0,0,Level+8),V(0,0,Level+66),V(0,0,Level+126),V(0,0,Level+182),V(0,0,Level+230)},V::ForwardVector,
                [](double T){const double Half=12.+4.*FMath::Square(1.8*T-1.);return V2(Half,Half);},
                [&](double T){return Mix(S.Rock,0xf4e7d2,.1+.4*T,0,.88f);});
            for(double Face:{-1.,1.})
                B.Mould(B.Art(Id),4,20,true,[&](int Row,int K)
                {
                    // A rolled rim of glaze, sunk into the stone, around a low dome of light.
                    static constexpr double Dish[][3]={{9.7,24.6,11.2},{8.6,23,14},{6.6,20.4,12.9},{4.3,13.4,14.1},{0,0,14.7}};
                    const double A=Face*K*Whole/20.;
                    return Lit+V(Face*Dish[Row][2],Dish[Row][0]*cos(A),Dish[Row][1]*sin(A));
                },[&](int Row,int){return Row>1?FPaint(Dye(S.Flame,.42f),.4f):Dim(S.Glaze(),Row?1.14:.6);});
            B.Spin(Id,V(0,0,Level+230),20,{{13,-3.5,Dim(Cream,.6)},{19,-3,Dim(Cream,.78)},{20.4,-1,Dim(Cream,.94)},{20.2,1.4,Cream},{18,3.4,Dim(Cream,1.06)},{0,3.6,Cream}});
            Emblem(B,Id,Region,V(0,0,Level+233),24);
        }
    }
    else
    {
        B.Block(Id,V(0,0,Level+150),V(8,8,158));
        Arms=Level+254;
        if(B.Draw)
        {
            B.Bough(Id,{V(0,0,Level),V(0,0,Level+104),V(0,0,Level+208),V(0,0,Level+308)},9.5,6.5,S.Timber,0xd8a068);
            for(double Z:{100.,288.})B.Lash(Id,V(0,0,Level+Z),V::UpVector,9.2-Z*.01);
            Emblem(B,Id,Region,V(0,0,Level+306),30);
        }
    }
    if(!B.Draw)return;
    for(int J=0;J<Ways.Num();++J)
    {
        const V D=B.Heading.UnrotateVector(V(Ways[J].Key,0));
        Oar(B,Id,V(0,0,Arms-J*29),V2(D),Ways[J].Value);
    }
    // At a junction it wears the arms of its land below the lowest oar. A post carries them towards
    // the junction, and the stone on both flanks, under its waist and clear of its lit eyes.
    if(Ways.Num()>2)
    {
        if(Form==1)for(double Hand:{-1.,1.})Blazon(B,Id,S,V(0,Hand*12.8,Level+92),V(0,Hand,0),10.,Ways);
        else Blazon(B,Id,S,V(Form?7.8:9.,0,Level+(Form?134:128)),V::ForwardVector,17.,Ways);
    }
    B.Tuft(S,-30,18,1.05);
}

// Two neighbouring lands build each border gate between them. Each bank is a
// craft of its own. The work in the middle hangs from both and falls with
// either. All six share rope, wedges, the rolling wave and one warm light.
// X runs along the path.
constexpr double Verge=620.;

// One bank, drawn from its post towards the path, so a drawing suits either
// side. T runs from the foot to the crown, which is level across the path.
// Below head height nothing solid reaches more than 45 cm past the post.
struct FBank
{
    FWork& B;
    const FStyle& S;
    const double Side,Level,Crown;
    const V In;
    FBank(FWork& Work,int Land,double Hand,double Top)
        :B(Work),S(Styles[Land]),Side(Hand),Level(Work.Bed(0,Hand*Verge,40).High),Crown(Top),In(0,-Hand,0){}

    V P(double Inner,double Z,double X=0) const {return V(X,Side*(Verge-Inner),Z);}
    V Way(double Inner,double Up,double X=0) const {return V(X,-Side*Inner,Up).GetSafeNormal();}
    double High(double T) const {return FMath::Lerp(Level+30.,Crown+560.,T);}
    // A point just below the ground.
    V Root(double Inner,double X=0) const
    {
        const V Spot=P(Inner,0,X);
        return Spot+Rise(B.Earth(Spot.X,Spot.Y)-18.);
    }
    TArray<V> Trace(std::initializer_list<V2> Keys,int Cuts=4) const
    {
        TArray<V> Points;
        for(const V2& Key:Keys)Points.Add(P(Key.X,High(Key.Y)));
        return Smooth(Points,Cuts);
    }
    // Finish a limb with the wave. Turn is 1 to wind from the path upwards,
    // or -1 to wind the other way.
    void Roll(TArray<V>& Path,double Turn,double Size,double Turns=1.15,int Cuts=14) const
    {
        const V Run=(Path.Last()-Path[Path.Num()-2]).GetSafeNormal();
        Curl(Path,Path.Last(),Run,(V::UpVector*(Run|In)-In*Run.Z)*Turn,Size,Turns,Cuts);
    }
    // A low stone that grips a post with four wedges.
    void Socket(int Id,double Half,double Above,double Grip) const
    {
        const double Top=Level+Above,Low=B.Bed(0,Side*Verge,Half).Low-16.;
        B.Block(Id,P(0,(Low+Top)*.5),V(Half,Half,(Top-Low)*.5));
        if(!B.Draw)return;
        B.Ashlar(Id,4,Low,Top,S.Stone(),[&](int J,double Drawn)
        {
            const double Out=Half*1.01-Drawn;
            return P(0,0)+V(J==0 || J==3?Out:-Out,J==0 || J==1?Out:-Out,0);
        },7.);
        for(int J=0;J<4;++J)
        {
            const FQuat Q(V::UpVector,J*UE_DOUBLE_HALF_PI);
            B.Box(Id,P(0,Top+4.)+Q.RotateVector(V(Grip,0,0)),V(3.5,6,11),Cream,Q*FQuat(V::RightVector,.16));
        }
    }
};

// One turned jar that stands on P. Its glaze runs down over the bare clay in seven tongues, which
// are the hem of the glaze itself.
static void Vessel(FWork& B,int Id,V P,double R,double Height,const FPaint& Clay,const FPaint& Glaze)
{
    constexpr int Steps=28;
    static constexpr double Turned[][3]={{0,0,1.14},{.42,1.025,1},{.6,.97,1.1},{.77,.8,1},{.89,.52,.8},{.93,.51,.8},{1,.65,1.16},{.96,.55,.7}};
    B.Spin(Id,P,Steps,{{.55*R,0,Dim(Clay,.62)},{.8*R,.075*Height,Dim(Clay,.84)},{.93*R,.17*Height,Clay},{R,.4*Height,Dim(Clay,.86)}},FQuat(V::UpVector,R));
    B.Mould(B.Art(Id),7,Steps,true,[&](int J,int K)
    {
        // Both skins turn by the same angle, so their facets lie over each other. The hem keeps to the
        // straight flank of the clay, just clear of it. A tongue takes four steps and is round at its end.
        const double A=K*Whole/Steps+R,End=K/4%2?.26:.18,Hem=K%4==0?.36:K%2?FMath::Lerp(End,.36,.3):End;
        const double Z=J?Turned[J][0]:Hem,Out=J?Turned[J][1]:.012+FMath::Lerp(.93,1.,(Hem-.17)/.23);
        return P+V(Out*R*cos(A),Out*R*sin(A),Z*Height);
    },[&](int J,int){return Dim(Glaze,Turned[J][2]);});
    B.Lathe(Id,P,.95*Height,.95*Height,.57*R,0,Umber,Steps);
}

// Marsh and salt. A carved fiddlehead and a driftwood wave hold a net of glass
// dew. Its colour runs from orchid through jade into ice.
static void DewNet(FBank& Marsh,FBank& Salt)
{
    struct FSpar{V Root,Tip;double R;};
    static constexpr double Sag[]={12,66,116};
    FWork& B=Marsh.B;
    const int Foot=B.Panel(Part::Masonry),Fern=B.Panel(Part::Timber,200),Crystal=B.Panel(Part::Masonry,300),Arm=B.Panel(Part::Timber,200);
    const int Net=B.Tether(Fern,Arm);
    B.RestOn(Fern,Foot);
    B.RestOn(Arm,Crystal);
    Marsh.Socket(Foot,38,30,25);
    TArray<V> Stem=Marsh.Trace({{0,-.1},{-24,.16},{-36,.38},{-20,.6},{34,.79},{112,.92}});
    TArray<V> Drift=Salt.Trace({{-34,-.14},{-42,.14},{-34,.36},{0,.57},{76,.75},{170,.86}});
    B.Sleeve(Fern,Stem,0,12,3,16);
    B.Sleeve(Fern,Stem,12,20,2,12);
    B.Sleeve(Arm,Drift,0,20,5,13);
    const FSpar Spars[]={
        {Salt.Root(-10,-46),Salt.P(10,Salt.High(.705),-38),33},
        {Salt.Root(-52,-40),Salt.P(-82,Salt.Level+196,-60),21},
        {Salt.Root(20,-72),Salt.P(29,Salt.Level+124,-92),16},
        {Salt.Root(-6,38),Salt.P(-14,Salt.Level+142,56),17}};
    for(const FSpar& Spar:Spars)B.Brace(Crystal,Spar.Root,FMath::Lerp(Spar.Root,Spar.Tip,.88),Spar.R*.82);
    B.Tuft(Marsh.S,-46,Marsh.Side*(Verge+44),1.4);
    if(!B.Draw)return;

    Marsh.Roll(Stem,-1,165,1.6,18);
    const V H0=Stem[27]-Rise(8.);
    B.Bough(Fern,Stem,21,5,0x5a3f66,0x46b3a4);
    B.Ball(Fern,Stem.Last(),13.,FPaint(Dye(Marsh.S.Trim,.18f),.16f),12,.2);
    B.Lash(Fern,Stem[3],Stem[4]-Stem[2],20);
    TArray<V> Sprout=Marsh.Trace({{-10,-.06},{-32,.08},{-58,.19},{-70,.3}},3);
    Marsh.Roll(Sprout,1,56,1.4,12);
    B.Bough(Fern,Sprout,10,3,0x5a3f66,0x5cc9a4,6);

    const FPaint Deep(Dye(0x5fb2d0,.03f),.16f,.05f),Bright(Dye(0xdffbf6,.09f),.16f,.05f);
    for(const FSpar& Spar:Spars)B.Shard(Crystal,Spar.Root,Spar.Tip,Spar.R,Deep,Bright);
    Salt.Roll(Drift,1,112);
    const V H1=Drift[22]-Rise(8.);
    B.Bough(Arm,Drift,18,6,0x7d6c78,0xead2bf);
    for(int J:{8,12})
    {
        const FSpar& Main=Spars[0];
        const V Hold=FMath::Lerp(Main.Root,Main.Tip,(Drift[J].Z-Main.Root.Z)/(Main.Tip.Z-Main.Root.Z));
        B.Belt(Arm,Drift[J],16,Hold,J==8?32:27,2);
    }
    for(int J:{0,1})
        B.Hang(Arm,Drift[12]+Salt.In*(17.+15.*J)-Rise(6.*J),V(0,8,0),V(J*10-5,0,-96+30*J),4,.9,
            [&](int Cut){return Mix(Salt.S.Trim,0xffdcc4,Cut/3.,.03f);});

    auto Knot=[&](int Row,double U){return FWork::Slung(H0,H1,Sag[Row],U);};
    auto Dew=[](double U){return U<.5?Mix(0xf58be0,0x4fd8bb,2.*U,.12f,.14f):Mix(0x4fd8bb,0xd6fbf8,2.*U-1.,.12f,.14f);};
    B.Lash(Net,Stem[27],Stem[28]-Stem[26],10,2);
    B.Lash(Net,Drift[22],Drift[23]-Drift[21],10.5,2);
    for(double Low:Sag)B.Cord(Net,H0,H1,Low,14,2.4,Cordage);
    for(int J=0;J<8;++J)
    {
        const double U=(J+.5)/8.,Big=sin(UE_DOUBLE_PI*U);
        B.Drop(Net,Knot(2,U),24.+26.*Big,7.+6.*Big,Dew(U));
        if(!J)continue;
        for(double Half:{-.5,.5})for(int Row:{0,2})B.Wire(Net,Knot(1,J/8.),Knot(Row,(J+Half)/8.),1.6,Cordage,3);
        if(J!=4)B.Drop(Net,Knot(1,J/8.),17,5.5,Dew(J/8.));
    }
    const V Heart=Knot(1,.5);
    B.Spin(Net,Heart,9,{{11.6,-13.4,Dim(Brass,.6)},{11,-10.8,Brass},{5.4,-4.4,Dim(Brass,1.16)},{2,0,Dim(Brass,.8)}});
    B.Drop(Net,Heart-Rise(10.),60,18,FPaint(Dye(0xffb04a,.5f),.25f),7);
}

// Dunes and tea country. A well sweep, weighed down by its jar, and a tea tree
// on clipped terraces stretch one awning over the path. Suns are sewn on one
// end, and two leaves and a bud on the other.
static void TeaAwning(FBank& Dune,FBank& Tea)
{
    static constexpr double Tier[][2]={{56,60},{43,112},{30,160}};
    static constexpr double Sprig[][3]={{9,2.5,58},{12,1.05,66},{14,2.0,72},{16,.75,54},{18,1.7,70},{20,1.1,60},{10,-.75,44}};
    FWork& B=Dune.B;
    const int Frame=B.Panel(Part::Timber,220),Sweep=B.Panel(Part::Timber),Jar=B.Panel(Part::Prop,110),Hill=B.Panel(Part::Masonry),Tree=B.Panel(Part::Timber,200);
    const int Awning=B.Tether(Sweep,Tree);
    B.RestOn(Sweep,Frame);
    B.RestOn(Jar,Sweep);
    B.RestOn(Tree,Hill);
    const V Legs[][2]={{Dune.Root(34,34),Dune.P(-34,Dune.High(.86),6)},{Dune.Root(-92,-34),Dune.P(-4,Dune.High(.87),-6)}};
    for(const auto& Leg:Legs)B.Brace(Frame,Leg[0],Leg[1],10);
    TArray<V> Boom=Dune.Trace({{-150,.61},{-86,.68},{-20,.765},{48,.86},{112,.955}});
    B.Sleeve(Sweep,Boom,0,16,4,9);
    const V Pot=Boom[0]-Rise(64.);
    B.Block(Jar,Pot,V(27,27,34));

    const V Hub=Tea.P(-16,Tea.Level);
    const double Low=B.Bed(Hub.X,Hub.Y,56).Low-16.-Tea.Level;
    TArray<V> Twig=Tea.Trace({{-16,.1},{-31,.3},{-30,.5},{6,.68},{76,.82},{160,.905}});
    B.Prism(Hill,Hub+Rise((Low+72.)*.5),56,(72.-Low)*.5,3);
    for(int J:{1,2})B.Block(Hill,Hub+Rise((Tier[J-1][1]+Tier[J][1]+12.)*.5),V(Tier[J][0]*.86,Tier[J][0]*.86,(Tier[J][1]-Tier[J-1][1]+12.)*.5));
    B.Sleeve(Tree,Twig,0,8,2,12);
    B.Sleeve(Tree,Twig,8,20,3,9);
    B.Tuft(Tea.S,52,Tea.Side*(Verge+62),1.2);
    if(!B.Draw)return;

    for(const auto& Leg:Legs)B.Bough(Frame,{Leg[0],(Leg[0]+Leg[1])*.5,Leg[1]},12,8,0x8a5637,0xc98d57,6);
    B.Belt(Frame,FMath::Lerp(Legs[0][0],Legs[0][1],.8),10.5,FMath::Lerp(Legs[1][0],Legs[1][1],.8),10.5,3);
    Dune.Roll(Boom,1,58);
    B.Bough(Sweep,Boom,12,5,0x8a5637,0xe0ab6c);
    B.Lash(Sweep,Boom[8],Boom[9]-Boom[7],11);

    // The jar is a pierced lamp and the counterweight.
    Vessel(B,Jar,Pot-Rise(35.),33,70,FPaint(0xc4703e,.6f),FPaint(Dye(Dune.S.Trim,.02f),.2f,.06f));
    for(int J=0;J<8;++J)
    {
        const double A=J*Whole/8.;
        const V Out(cos(A),sin(A),0),Beside(-sin(A),cos(A),0);
        B.Petal(Jar,Pot+Out*34.5-Rise(13.),V::UpVector,Beside,22,6.5,-1,FPaint(Dye(0xffb84f,.55f),.4f));
        if(J%2)B.Wire(Jar,Pot+Out*17.+Rise(27.),Boom[0]-Rise(8.),1.4,Cordage,3);
    }

    // Each terrace is six cut stones round a bed of earth, with a clipped hedge of tea on it.
    const FPaint Moss(0x2f9a58,.8f),Lime(0x55bd68,.8f);
    for(int J=0;J<3;++J)
    {
        const double R=Tier[J][0],Top=Tier[J][1],Next=J<2?Tier[J+1][0]:12.,Reach=(R+Next)*.5,Girth=FMath::Max(9.,(R-Next)*.62);
        const FPaint Leafy=J%2?Lime:Moss;
        B.Ashlar(Hill,6,Tea.Level+(J?Tier[J-1][1]:Low),Tea.Level+Top,Tea.S.Stone(),[&](int Side,double In)
        {
            const double A=Side*Whole/6.;
            return V(Hub.X+(R-In)*cos(A),Hub.Y+(R-In)*sin(A),0);
        });
        B.Lathe(Hill,Hub,Top+.7,Top+.7,R*.86,0,FPaint(0x5a4038,.95f),6);
        // Its section starts and ends underneath, where nobody sees the seam.
        B.Mould(B.Art(Hill),5,14,true,[&](int Row,int K)
        {
            const double A=K*Whole/14.,Turn=(Row/5.-.25)*Whole,Puff=Girth*(1.+.13*sin(5.*A+2.1*(Row%5)+J));
            return Hub+V((Reach+Puff*cos(Turn))*cos(A),(Reach+Puff*cos(Turn))*sin(A),Top+6.+.9*Puff*sin(Turn));
        },[&](int Row,int K){return Dim(Leafy,.84-.4*cos(Row/5.*Whole)+(K+Row)%2*.1);});
    }
    Tea.Roll(Twig,1,68);
    B.Bough(Tree,Twig,15,5,0x6d4a3c,0xb98a55);
    for(const auto& G:Sprig)
    {
        const V Out=Tea.Way(cos(G[1]),sin(G[1]),.22),Beside=(Out^V::ForwardVector).GetSafeNormal();
        B.Leaf(Tree,Twig[int(G[0])],Out,(Beside*.84+V(.54,0,0)).GetSafeNormal(),V(0,0,-.5),G[2],G[2]*.21,-1,
            FPaint(0x4fc977,.3f,.04f),FPaint(0x1f8b59,.3f,.04f));
    }
    B.Bloom(Tree,Twig.Last(),V::ForwardVector,24,5,-1,Cream,FPaint(0xf6b93b,.5f));

    const V H0=Boom[15]-Rise(46.),H1=Twig[19]-Rise(38.);
    for(int K:{0,1})
    {
        const V Hook=K?Twig[19]:Boom[15],Bar=K?H1:H0;
        B.Wire(Awning,Bar-V(92,0,0),Bar+V(92,0,0),4.4,Tea.S.Wood(),8);
        for(double End:{-1.,1.})
        {
            B.Wire(Awning,Hook+V(End*7,0,-3),Bar+V(End*80,0,0),1.7,Cordage,3);
            B.Ball(Awning,Bar+V(End*94,0,0),7.,Brass);
        }
    }
    auto Edge=[&](double U,double K)
    {
        const double Mid=sin(UE_DOUBLE_PI*U);
        return FWork::Slung(H0,H1,46,U)+V(K*(84.-24.*Mid),0,-15.*K*K*Mid);
    };
    auto Loose=[](double U){return .28*FMath::Max(0.,sin(UE_DOUBLE_PI*U));};
    auto Dyed=[&](double U){return Mix(Dune.S.Trim,0x37b063,U,.02f);};
    const FPaint Gold(Dye(0xf5bb45,.02f)),Pale(Dye(0xfff0cd,.03f));
    auto Top=[&](double U,double W){return Edge(U,2.*W-1.);};
    auto Billow=[&](double U,double){return Loose(U);};
    B.Sheet(Awning,14,4,Top,Billow,[&](int I,int J){return J%3?Dyed((I+.5)/14.):Gold;});
    for(int J=0;J<4;++J)
    {
        const double U=.2+.2*J,R=33.-4.*J;
        B.Sew(Awning,Top,Billow,U,.5,R/(H1-H0).Size(),R/(168.-48.*sin(UE_DOUBLE_PI*U)),16,.6+.1*J,Pale,2.4);
    }
    for(double Face:{-1.,1.})
    {
        B.Sheet(Awning,28,2,[&](double U,double W)
        {
            return Edge(U,Face)+V(Face*(1.+5.*W),0,-W*(26.+46.*FMath::Abs(sin(7.*UE_DOUBLE_PI*U))));
        },
        [&](double U,double W){return Loose(U)+.24*W;},[&](int I,int J){return J?Gold:Dyed((I+.5)/28.);});
        for(int J=0;J<7;++J)
        {
            const double U=(J+.5)/7.,Free=Loose(U)+.1;
            const V P=Edge(U,Face)+V(Face*3.2,0,-28);
            if(J<3)
            {
                B.Patch(Awning,P,V(0,18,0),V(0,0,18),16,.62,Free,Pale,3.4);
                continue;
            }
            for(double A:{-.85,0.,.85})
            {
                const V Out(0,sin(A),cos(A));
                B.Patch(Awning,P-Rise(11.)+Out*14.,Out*15.,V(0,cos(A),-sin(A))*5.8,6,1.,Free,Pale,3.4);
            }
        }
    }
}

// Salt and downs. The wind leaves a whirligig mast as two silk streams and
// breaks on the far bank as a wave of glass.
static void WindRiver(FBank& Salt,FBank& Down)
{
    FWork& B=Salt.B;
    const int Wave=B.Panel(Part::Glass,240),Foot=B.Panel(Part::Masonry),Mast=B.Panel(Part::Timber,200);
    const int Line=B.Tether(Wave,Mast);
    B.RestOn(Mast,Foot);
    TArray<V> Swell=Salt.Trace({{-34,-.14},{-58,.1},{-64,.33},{-34,.56},{34,.75},{122,.87}});
    TArray<V> Pole=Down.Trace({{0,-.1},{-16,.14},{-26,.38},{-22,.62},{-2,.85},{30,1.04}});
    B.Sleeve(Wave,Swell,0,8,2,37,24);
    B.Sleeve(Wave,Swell,8,16,2,31,18);
    B.Sleeve(Wave,Swell,16,20,1,26,14);
    Down.Socket(Foot,38,30,22);
    B.Sleeve(Mast,Pole,0,20,5,12);
    B.Tuft(Down.S,-40,Down.Side*(Verge+50),1.25);
    if(!B.Draw)return;

    Salt.Roll(Swell,-1,130,.95,12);
    auto Half=[](double T){return V2(FMath::Lerp(41.,14.,T),FMath::Lerp(27.,5.,T));};
    TArray<V> Foam;
    for(int J=0;J<Swell.Num();++J)
    {
        const V Run=(Swell[FMath::Min(J+1,Swell.Num()-1)]-Swell[FMath::Max(J-1,0)]).GetSafeNormal();
        Foam.Add(Swell[J]+(V::UpVector*(Run|Salt.In)-Salt.In*Run.Z)*(Half(J/(Swell.Num()-1.)).Y+1.5));
    }
    B.Strap(Wave,Swell,V::ForwardVector,Half,[](double T){return Mix(0x1d7c9c,0xb9f3ee,T,.05f,.12f);});
    B.Strap(Wave,Foam,V::ForwardVector,[&](double T){return V2(Half(T).X+3.5,3.);},[](double){return FPaint(Dye(0xf6fffb,.06f),.5f);});
    for(int J:{4,12,25})
    {
        const V2 Size=Half(J/32.);
        B.Collar(Wave,Swell[J],(Swell[J+1]-Swell[J-1]).GetSafeNormal(),Size.X+3.5,Size.Y+4.,J==25?Brass:Salt.S.Wood());
    }

    Down.Roll(Pole,1,72);
    B.Bough(Mast,Pole,17,5,0x85573b,0xdaa662);
    const V Hub=Down.P(-22,Down.High(.71));
    B.Wire(Mast,Hub-V(50,0,0),Hub+V(50,0,0),6,Brass,8);
    auto Wheel=[&](double Off,double R,int Count,double Sign)
    {
        const V Axle=Hub+V(Off,0,0);
        const uint32 Hue[]={Down.S.Trim,0xf4b73c,0xfff1d6};
        for(int J=0;J<Count;++J)
        {
            const double Start=J*Whole/Count;
            // The sail pales towards its tip and lies in shade along the spar.
            B.Skin(Mast,2,3,[&](double U,double W)
            {
                const double Out=FMath::Lerp(14.,R,W),Lean=2.*U-1.;
                const double A=Sign*(Start+.72*W+Lean*.34*(.3+.7*sin(UE_DOUBLE_PI*(.15+.75*W))));
                return Axle+V(Lean*9.,Out*cos(A),Out*sin(A));
            },
            [](double,double W){return .32*W;},[&](double U,double W){return Dim(Mix(Hue[J%3],0xfff6e2,.6*W*W,.02f),U>.1 && U<.9?.86:1.04);});
            const double A=Sign*(Start+.3);
            B.Wire(Mast,Axle,Axle+V(0,cos(A),sin(A))*(R*.84),2.6,Down.S.Wood(),3);
        }
        B.Ball(Mast,Axle,13.,Brass,10);
    };
    Wheel(-42,126,7,1);
    Wheel(42,96,5,-1);

    const V H0=Swell[25],H1=Pole[20];
    B.Cord(Line,H0,H1,74,16,2.4,Cordage);
    B.Lash(Line,H1,Pole[21]-Pole[19],10.5,2);
    for(int K:{0,1})
        B.Skin(Line,1,32,[&](double U,double W)
        {
            const double Wide=sin(UE_DOUBLE_PI*W),A=Whole*1.5*W+K*UE_DOUBLE_PI;
            return FWork::Slung(H0,H1,74,W)+V(cos(A),0,sin(A))*(6.+48.*Wide)+V(-sin(A),0,cos(A))*((2.*U-1.)*(9.+12.*Wide));
        },
        [](double,double W){return .45*FMath::Max(0.,sin(UE_DOUBLE_PI*W));},
        [&](double U,double W){return Dim(K?Mix(0xc6f3e6,0x138a96,W,.03f):Mix(0xffdca8,0xf0593f,W,.03f),U>.5?.86:1.08);});
    // Net floats hang where the streams pass to either side.
    for(int J:{1,2})
    {
        const double R=J==2?22.:16.;
        const V Top=FWork::Slung(H0,H1,74,J/3.),P=Top-Rise(10.+R);
        B.Wire(Line,Top,P+Rise(R),1.6,Cordage);
        B.Ball(Line,P,R,J==2?FPaint(Dye(0xffa53a,.42f),.16f):FPaint(Dye(0x67dcc9,.14f),.14f),12,.2);
        B.Hoop(Line,P,R+.8,1.7,Cordage,10,3);
        B.Hoop(Line,P,R+.8,1.7,Cordage,10,3,FQuat(V::RightVector,UE_DOUBLE_HALF_PI));
    }
}

// Snow and marsh. An upended mail sled wears its winter quilt, and two marsh
// tendrils climb around each other. The moth between them is pieced from the
// cloth of both lands. The ember in the sled's prow has drawn it here.
static void QuiltedMoth(FBank& Snow,FBank& Marsh)
{
    // The front and rear edge of each wing as start, pull and end.
    static constexpr double Rib[][6]={{10,28,120,118,236,86},{10,-4,110,4,206,6},{10,0,90,6,162,-28},{8,-34,40,-100,98,-122}};
    static constexpr double Reeds[][4]={{-28,1.02,-22,17},{-2,1.13,5,22},{14,.98,27,14}};
    static constexpr uint32 Quilt[]={0xf2b24a,0xd8433a,0xfff0d2,0x46599e,0xd8433a,0xf2b24a,0x46599e};
    static constexpr uint32 Fore[]={0xf2808c,0xfff0d2,0xf2b24a},Hind[]={0x58d8bd,0xfff0d2,0xa98be8},Spot[]={0x2f3a7c,0xf7c04a,0xaaffe6};
    FWork& B=Snow.B;
    const int Sled=B.Panel(Part::Timber,240),Foot=B.Panel(Part::Masonry),Vine=B.Panel(Part::Timber,200);
    const int Moth=B.Tether(Sled,Vine);
    B.RestOn(Vine,Foot);
    // The sled stands at an angle, so it shows a face to both directions.
    const V Across=(V::ForwardVector+Snow.In).GetSafeNormal(),Prow=(Snow.In-V::ForwardVector).GetSafeNormal(),Mid=Snow.P(-22,0);
    const FQuat Facing(V::UpVector,atan2(Across.Y,Across.X));
    const double Low=B.Bed(Mid.X,Mid.Y,50).Low-16.,Deck=Snow.Level+330.,Neck=Snow.High(.86);
    B.Block(Sled,Mid+Rise((Low+Deck)*.5),V(49,10,(Deck-Low)*.5),Facing);
    for(double End:{-1.,1.})B.Block(Sled,Mid+Across*(End*44.)+Rise((Deck+Neck)*.5),V(6,9,(Neck-Deck)*.5),Facing);
    Marsh.Socket(Foot,38,28,33);
    static constexpr double Stalk[][3]={{-8,-.08,25},{-8,.32,18},{-8,.7,9},{24,.84,9},{96,.94,9}};
    for(int J=0;J<4;++J)
        B.Brace(Vine,Marsh.P(Stalk[J][0],Marsh.High(Stalk[J][1])),Marsh.P(Stalk[J+1][0],Marsh.High(Stalk[J+1][1])),Stalk[J][2]);
    B.Tuft(Marsh.S,-50,Marsh.Side*(Verge+42),1.4);
    if(!B.Draw)return;

    TArray<V> Rails[2],Twins[2];
    for(int K:{0,1})
    {
        const V Base=Mid+Across*(K?44.:-44.);
        Rails[K]={Base+Rise(Low),Base+Rise((Low+Deck)*.5),Base+Rise(Deck),Base+Rise(Neck)};
        Curl(Rails[K],Rails[K].Last(),V::UpVector,Prow,100.);
        B.Strap(Sled,Rails[K],Across,[](double T){return V2(FMath::Lerp(6.,4.,T),FMath::Lerp(10.,5.,T));},
            [&](double T){return Mix(Snow.S.Timber,0xcf9566,T);});
    }
    for(int J:{3,6,9,13})B.Wire(Sled,Rails[0][J],Rails[1][J],3.6,Snow.S.Wood(),6);
    B.Box(Sled,Mid+Rise((Low+Deck)*.5),V(40,4,(Deck-Low)*.5),Snow.S.Wood(),Facing);
    for(double Face:{-1.,1.})
    {
        B.Sheet(Sled,6,9,[&](double U,double W)
        {
            return Mid+Across*((2.*U-1.)*42.)+Prow*(Face*(5.+6.*sin(UE_DOUBLE_PI*U)*sin(UE_DOUBLE_PI*W)))+Rise(FMath::Lerp(Deck+4.,Snow.Level+54.,W));
        },
        [](double,double){return -1.;},[](int I,int J){return FPaint(Quilt[(FMath::Abs(2*I-5)+FMath::Abs(2*J-8))/2],.86f);},.34);
        B.Lash(Sled,Mid+Across*(Face*30.)+Rise(Deck+11.),Across,11.5,2);
        for(double End:{-1.,1.})B.Drop(Sled,Mid+Across*(End*34.)+Prow*(Face*7.)+Rise(Snow.Level+55.),20,5,Brass);
    }
    B.Dowel(Sled,Mid-Across*52.+Rise(Deck+11.),Mid+Across*52.+Rise(Deck+11.),11.5,FPaint(0xd8433a,.86f),12);
    const V Rung=(Rails[0][6]+Rails[1][6])*.5,Ember=Rung-Rise(36.);
    B.Wire(Sled,Rung,Ember+Rise(12.),1.8,Umber);
    B.Globe(Sled,Ember,V(11.5),FPaint(Dye(0xff9a3d,.55f),.4f),8);
    for(int J:{-1,0,1})B.Hoop(Sled,Ember+Rise(9.*J),J?9.:14.,1.7,Umber,8,3);
    for(int J=0;J<4;++J)
    {
        const V Out(cos(J*UE_DOUBLE_HALF_PI),sin(J*UE_DOUBLE_HALF_PI),0);
        B.Limb(Sled,{Ember+Out*9.+Rise(12.),Ember+Out*14.,Ember+Out*8.-Rise(12.)},1.6,1.6,Umber,3);
    }

    for(int K:{0,1})
    {
        TArray<V> Keys;
        for(int J=0;J<8;++J)
        {
            const double A=(J*.5+K)*UE_DOUBLE_PI,R=FMath::Lerp(18.,9.,J/7.);
            Keys.Add(Marsh.P(-8.+R*cos(A),Marsh.High(-.1+.8*J/7.),R*sin(A)));
        }
        Keys.Add(Marsh.P(K?-42.:24.,Marsh.High(.84),K?5.:-5.));
        Keys.Add(Marsh.P(K?-88.:96.,Marsh.High(K?.92:.94)));
        Twins[K]=Smooth(Keys,2);
        Marsh.Roll(Twins[K],K?1.:-1.,K?70.:108.,1.3);
        B.Bough(Vine,Twins[K],13,4,K?0x434d80u:0x5a3f66u,K?0xb894eeu:0x46b3a4u,6);
    }
    for(const auto& Reed:Reeds)
    {
        const double R=Reed[3];
        const V Cap=Marsh.P(Reed[0],Marsh.High(Reed[1]),Reed[2]);
        B.Limb(Vine,{Marsh.P(-8,Marsh.High(.66),Reed[2]*.3),Marsh.P(Reed[0]*.7-4.,Marsh.High(Reed[1]*.6+.33),Reed[2]*.8),Cap},4,2.6,FPaint(0x6f8f6a),5);
        // A round cap over lit gills.
        const FPaint Brim(Dye(0x7a5bc4,.06f),.3f),Dome(Dye(0x8d6fe0,.08f),.3f),Gill(Dye(0xa9ffe4,.34f),.5f);
        B.Spin(Vine,Cap,Facets(R),{{.14*R,-.18*R,Dim(Gill,.7)},{.95*R,-.34*R,Gill},
            {.95*R,-.34*R,Dim(Brim,.7)},{1.04*R,-.18*R,Dim(Brim,1.14)},{.86*R,.36*R,Brim},{.48*R,.84*R,Dome},{0,1.08*R,Dim(Dome,.86)}});
    }

    const V Core(0,0,Snow.Crown+470.),H0=(Rails[0][9]+Rails[1][9])*.5,H1=Twins[0][23];
    auto Bow=[](const double* G,double T)
    {
        const double A=(1.-T)*(1.-T),M=2.*T*(1.-T),E=T*T;
        return V2(G[0]*A+G[2]*M+G[4]*E,G[1]*A+G[3]*M+G[5]*E);
    };
    auto Wing=[&](int Pair,double Hand,double U,double W)
    {
        const V2 P=FMath::Lerp(Bow(Rib[Pair*2],U),Bow(Rib[Pair*2+1],U),W);
        return Core+V((Pair?-26.:34.)*U*U,Hand*P.X*(1.+.09*U*FMath::Abs(sin(Whole*W))),P.Y);
    };
    for(double Hand:{-1.,1.})
    {
        for(int Pair:{0,1})
        {
            // Four rows of patches, each in two steps, so that the scallops at the wing tip are round.
            const int Cells=Pair?5:7;
            B.Sheet(Moth,Cells,8,[&](double U,double W){return Wing(Pair,Hand,U,W);},[](double U,double W){return .42*U*(.25+.75*W);},[&](int I,int J)
            {
                const int Row=J/2;
                const bool Rim=I==Cells-1 || Row==(Pair?3:0);
                const uint32 Hue=Rim?(Pair?0x5a3f8cu:0x3c4a94u):(Pair?Hind:Fore)[(I+2*Row)%3];
                return Dim(FPaint(Dye(Hue,.035f),.8f),J%2?.94:1.06);
            },.2);
        }
        const V Eyespot=Wing(0,Hand,.64,.5),Out=(Wing(0,Hand,.7,.5)-Wing(0,Hand,.58,.5)).GetSafeNormal();
        const V Down=(Wing(0,Hand,.64,.62)-Wing(0,Hand,.64,.38)).GetSafeNormal();
        for(int J=0;J<3;++J)
            B.Patch(Moth,Eyespot,Out*(21.-7.*J),Down*(21.-7.*J),10,1.,.168,FPaint(Dye(Spot[J],J==2?.4f:.04f)),2.2+1.1*J);
        TArray<V> Lead,Feeler{Core+V(0,Hand*4.,32)};
        for(int J=0;J<=7;++J)Lead.Add(Wing(0,Hand,J/7.,0));
        Curl(Feeler,Feeler[0],V(0,Hand*.6,.8),V(0,Hand*.8,-.6),50.,1.05,9);
        B.Limb(Moth,MoveTemp(Lead),3.4,1.8,Umber,4);
        B.Limb(Moth,MoveTemp(Feeler),2.8,1.6,Brass,4);
        B.Cord(Moth,Hand==Snow.Side?H0:H1,Wing(0,Hand,.5,0),16,8,2.3,Cordage);
    }
    TArray<V> Trunk;
    for(int J=0;J<=8;++J)Trunk.Add(Core+Rise(36.-12.5*J));
    B.Loft(Moth,MoveTemp(Trunk),[](double T){return 3.+12.*sin(UE_DOUBLE_PI*(.12+.88*T));},
        [](double T,int){return FMath::RoundToInt(T*8.)%2?FPaint(0x5a3f66,.9f):FPaint(0xf6d79a,.9f);},8);
}

// Dunes and downs. A stack of glazed jars and a cinched wheat sheaf each grip
// a bow. The harvest sun that hangs between them is plaited from straw.
static void StrawSun(FBank& Dune,FBank& Down)
{
    static constexpr double Stack[][3]={{42,104,36},{34,86,29},{27,68,23}};
    static constexpr double Loose[][4]={{-64,24,20,50},{-86,-16,15,36}};
    FWork& B=Dune.B;
    const int Jars=B.Panel(Part::Masonry),Bow=B.Panel(Part::Timber,180),Sheaf=B.Panel(Part::Prop,220),Yoke=B.Panel(Part::Timber,180);
    const int Sun=B.Tether(Bow,Yoke);
    B.RestOn(Bow,Jars);
    B.RestOn(Yoke,Sheaf);
    const FPaint Clay(0xc4703e,.6f),Teal(Dye(Dune.S.Trim,.02f),.2f,.06f),Slip(0xfbe6bd,.3f);
    const V Kiln=Dune.P(-10,0),Field=Down.P(-8,0);
    const double Low=B.Bed(Kiln.X,Kiln.Y,40).Low-16.;
    double Top=Dune.Level+6.;
    for(int J=0;J<3;++J)
    {
        const double From=J?Top:Low,To=Top+Stack[J][1];
        B.Block(Jars,Kiln+Rise((From+To)*.5),V(Stack[J][2],Stack[J][2],(To-From)*.5));
        if(B.Draw)Vessel(B,Jars,Kiln+Rise(Top),Stack[J][0],Stack[J][1],J==1?Teal:Clay,J==1?Slip:Teal);
        Top=To;
    }
    for(const auto& Pot:Loose)
    {
        const V P=Dune.Root(Pot[0],Pot[1])+Rise(12.);
        B.Block(Jars,P+Rise(Pot[3]*.5),V(Pot[2]*.84,Pot[2]*.84,Pot[3]*.5));
        if(B.Draw)Vessel(B,Jars,P,Pot[2],Pot[3],Clay,Pot[2]>18.?Slip:Teal);
    }
    TArray<V> Reach=Dune.Trace({{-10,.3},{-32,.47},{-36,.64},{-8,.8},{54,.92},{130,.985}});
    TArray<V> Bent=Down.Trace({{-8,.2},{-26,.4},{-34,.6},{-8,.8},{56,.93},{136,1.}});
    B.Sleeve(Bow,Reach,0,20,4,10);
    B.Sleeve(Yoke,Bent,0,20,4,10);
    const double Floor=B.Bed(Field.X,Field.Y,40).Low-16.,Waist=Down.Level+165.,Head=Down.Level+286.;
    B.Block(Sheaf,Field+Rise((Floor+Waist)*.5),V(29,29,(Waist-Floor)*.5));
    B.Block(Sheaf,Field+Rise((Waist+Head)*.5),V(32,32,(Head-Waist)*.5));
    B.Tuft(Down.S,-54,Down.Side*(Verge+46),1.2);
    if(!B.Draw)return;

    const FPaint Footing=Dune.S.Stone();
    B.Lathe(Jars,Kiln,Low,Dune.Level+6.4,38,38,Footing,14);
    B.Spin(Jars,Kiln+Rise(Dune.Level),14,{{38,6.4,Dim(Footing,1.1)},{35.4,9,Dim(Footing,1.1)},
        {35.4,9,Footing},{0,9,Footing}});
    Dune.Roll(Reach,-1,78);
    Down.Roll(Bent,1,76);
    B.Bough(Bow,Reach,13,5,0x8a5637,0xe0ab6c);
    B.Bough(Yoke,Bent,13,5,0x85573b,0xe8c48a);
    B.Lash(Bow,Reach[5],Reach[6]-Reach[4],12);

    // The sheaf is ribbed with its own stalks, and every ear of it is a plump one.
    TArray<FPace> Stalks;
    for(int J=0;J<=7;++J)Stalks.Add({Field+Rise(FMath::Lerp(Floor,Head,J/7.)),J/7.});
    const double Cinch=(Waist-Floor)/(Head-Floor);
    B.Tube(Sheaf,Stalks,[=](double T,int J){return (24.+(T<Cinch?40.:150.)*FMath::Square(T-Cinch))*(J%2?.93:1.05);},
        [](double T,int J){return Mix(J%2?0xb87a2b:0xe6b04c,J%2?0xe0a53e:0xfbe09a,T,0,.9f);},14,1.,V::ZeroVector,true);
    B.Lathe(Sheaf,Field,Head-3.,Head+24.,47,8,FPaint(0xe6b04c,.9f),14);
    const FPaint Husk(0xe3a238,.8f),Grain(0xffdc84,.8f);
    for(int J=0;J<14;++J)
    {
        const double A=J*Whole/14.;
        const V Out(cos(A),sin(A),0),Heel=Field+Out*34.+Rise(Head-12.),Ear=Field+Out*(56.+J%2*8.)+Rise(Head+36.+J%3*12.)-Heel;
        const double Long=Ear.Size();
        B.Spin(Sheaf,Heel,5,{{2.6,0,Dim(Husk,.66)},{6.8,.38*Long,Husk},{5.2,.7*Long,Grain},{0,Long,Dim(Grain,1.1)}},FQuat::FindBetweenNormals(V::UpVector,Ear/Long));
    }
    // Poppies are tucked into a silk sash.
    const FPaint Poppy(Dye(0xe8432f,.03f),.6f);
    B.Spin(Sheaf,Field+Rise(Waist),14,{{26,-13,Dim(Poppy,.66)},{29,-1,Poppy},{26.4,13,Dim(Poppy,.84)}});
    for(double Face:{-1.,1.})
    {
        const V Knot=Field+V(Face*29.,0,Waist);
        for(int J:{-1,0,1})B.Bloom(Sheaf,Knot+V(Face*(J?-2:4),J*15,J?3:12),V(Face*.95,0,.3).GetSafeNormal(),15,5,-1,Poppy,FPaint(0x3a2438));
        for(int J:{-1,1})
            B.Hang(Sheaf,Knot+V(0,J*8,-10),V(0,7,0),V(Face*8,J*6,-88-J*14),4,.9,[](int Cut){return Mix(0xe8432f,0xffc46b,Cut/3.,.03f);});
    }

    const V Core(0,0,Dune.Crown+466.);
    for(int K:{0,1})
    {
        TArray<V> Plait;
        for(int J=0;J<=40;++J)
        {
            const double A=J*Whole/40.,Twist=5.*A+K*UE_DOUBLE_PI,R=88.+7.*cos(Twist);
            Plait.Add(Core+V(7.*sin(Twist),R*cos(A),R*sin(A)));
        }
        B.Limb(Sun,MoveTemp(Plait),7,7,FPaint(K?0xd6952f:0xf6cf74,.86f),5);
    }
    for(int J=0;J<12;++J)
    {
        const double A=J*Whole/12.;
        auto Mark=[&](double R,double Lag){return Core+V(0,R*cos(A+Lag),R*sin(A+Lag));};
        const V Out(0,cos(A+.36),sin(A+.36)),Round(0,-sin(A+.36),cos(A+.36));
        B.Limb(Sun,{Mark(22,0),Mark(42,.05),Mark(62,.17),Mark(83,.36)},4.4,3.4,FPaint(J%2?0xf0b648:0xffe3a0,.86f),3);
        B.Leaf(Sun,Mark(93,.36),Out,Round,Round*.7,J%2?28.:43.,J%2?8.:11.,-1,FPaint(0xffcf5e,.8f),FPaint(0xe98a2e,.8f),3);
    }
    B.Globe(Sun,Core,V(14,27,27),FPaint(Dye(0xffab3f,.42f),.4f),16);
    B.Hoop(Sun,Core,28,3.4,FPaint(0xc4703e,.6f),14,4,FQuat(V::RightVector,UE_DOUBLE_HALF_PI));
    for(const FBank* Bank:{&Dune,&Down})
    {
        const V Hook=(Bank==&Dune?Reach:Bent)[22],Tie=Core+V(0,Bank->Side*69.,54);
        B.Cord(Sun,Hook,Tie,14,8,2.4,Cordage);
        B.Hang(Sun,Core+V(0,Bank->Side*84.,-34),V(0,7,0),V(0,Bank->Side*10.,-92),4,1.,[](int Cut){return Mix(0xe8432f,0xffc46b,Cut/3.,.03f);});
    }
}

// Blossom and snow. Bent bamboo weeps petals, and a hewn beam under a small
// snow roof weeps ice. Both drops shorten towards the lane, so they frame an
// open arch. Flowers and snow crystals take turns on the rope between them.
static void Thaw(FBank& Spring,FBank& Snow)
{
    FWork& B=Spring.B;
    const int Bowl=B.Panel(Part::Masonry),Cane=B.Panel(Part::Timber,200),Foot=B.Panel(Part::Masonry),Post=B.Panel(Part::Timber,200),Beam=B.Panel(Part::Timber,180);
    const int Rope=B.Tether(Cane,Beam);
    B.RestOn(Cane,Bowl);
    B.RestOn(Post,Foot);
    B.RestOn(Beam,Post);
    Spring.Socket(Bowl,41,24,32);
    TArray<V> Culms[]={
        Spring.Trace({{-6,-.1},{-20,.2},{-16,.48},{20,.74},{92,.94},{196,1.02},{306,.97}}),
        Spring.Trace({{4,-.1},{-4,.24},{12,.54},{56,.82},{130,1.02},{214,1.1}}),
        Spring.Trace({{-16,-.1},{-26,.3},{-22,.7},{0,1.08},{36,1.34}}),
        Spring.Trace({{-24,-.1},{-44,.34},{-82,.72},{-130,.98},{-178,1.02}})};
    static constexpr double Aside[]={9,-13,16,-5};
    for(int K=0;K<4;++K)for(V& P:Culms[K])P.X+=Aside[K];
    B.Brace(Cane,Spring.P(-9,Spring.High(-.05)),Spring.P(-14,Spring.High(.46)),22);
    B.Sleeve(Cane,Culms[0],8,20,3,9);
    B.Sleeve(Cane,Culms[1],8,16,2,8);

    const double Joint=Snow.High(.745);
    TArray<V> Reach=Snow.Trace({{-58,.7},{0,.745},{72,.8},{146,.885},{216,.985}});
    const V Knee[]={Snow.P(8,Snow.High(.47)),Snow.P(36,Snow.High(.6)),Snow.P(72,Snow.High(.71)),Snow.P(116,Snow.High(.835))},House=Snow.P(-2,Joint+13.);
    Snow.Socket(Foot,38,30,20);
    B.Block(Post,Snow.P(0,(Snow.Level+Joint)*.5),V(15,15,(Joint-Snow.Level)*.5));
    B.Sleeve(Beam,Reach,0,16,4,9,11);
    B.Brace(Beam,Knee[0],Knee[3],6);
    B.Block(Beam,House+Rise(28.),V(26,26,28));
    B.Tuft(Spring.S,-48,Spring.Side*(Verge+46),1.2);
    if(!B.Draw)return;

    static constexpr double Girth[][2]={{10,3.4},{8,2.6},{9,3},{7,2.6}};
    for(int K=0;K<4;++K)
    {
        // Every other point is a joint of the cane, a thin raised ring. The cane is straight from
        // one joint to the next, light at its foot and dark at its head.
        const int Last=Culms[K].Num()-1;
        TArray<FPace> Rows;
        Rows.Add({Culms[K][0],0.});
        for(int J=1;J<Last;J+=2)for(int Side:{-1,0,1})
            Rows.Add({FMath::Lerp(Culms[K][J],Culms[K][J+Side],.1),(J+.1*Side)/Last});
        Rows.Add({Culms[K][Last],1.});
        // How far a row lies from the joint beside it, or 1 at both ends of the cane.
        auto Off=[Last](double T)
        {
            const int Nearest=FMath::RoundToInt32(T*Last);
            return Nearest%2?T*Last-Nearest:1.;
        };
        B.Tube(Cane,Rows,[&](double T,int){return FMath::Lerp(Girth[K][0],Girth[K][1],T)*(FMath::Abs(Off(T))<.05?1.2:.98);},[&](double T,int)
        {
            const double Far=Off(T);
            return FMath::Abs(Far)<.05?FPaint(0xe9d481,.5f):Dim(Mix(0x6d9c43,0xa9c653,T),Far<0.?.74:1.12);
        },6);
        for(int J=Last-10;J<=Last;J+=3)
        {
            const V Out=Spring.Way(K==3?-.7:.7,J%2?.62:-.5,J%4?.5:-.5);
            B.Leaf(Cane,Culms[K][J],Out,(Out^V::ForwardVector).GetSafeNormal(),V(0,0,-.7),46,7.5,-1,FPaint(0x8fd05a,.6f),FPaint(0x4f9a45,.6f),3);
        }
    }
    B.Lash(Cane,Spring.P(-15,Spring.High(.24)),V::UpVector,26,4,4.6);
    for(int J=0;J<7;++J)
    {
        const V Hook=Culms[0][15+J+J/4];
        const double Fall=178.-19.*J;
        B.Hang(Cane,Hook,V(0,1.6,0),V(0,0,-Fall),4,.8,[](int){return FPaint(0x8a5a48,.8f);});
        for(int K=1;K<=4;++K)
        {
            const double T=(K+.2*(J%2))/4.3;
            B.Bloom(Cane,Hook-Rise(Fall*T),V(J%2?.8:-.8,.3,-.5).GetSafeNormal(),K%2?13.5:10.,5,.8*T*T,
                Mix(0xff7fae,0xfff3f4,(J+K)%3*.42,.04f),Brass);
        }
    }

    // The beam is squared by axe and pegged. Its snow follows the curve.
    B.Strap(Post,{Snow.P(0,Snow.Level),Snow.P(0,(Snow.Level+Joint)*.5),Snow.P(0,Joint)},V::ForwardVector,
        [](double T){return V2(1,1)*FMath::Lerp(16.,13.5,T);},[&](double T){return Mix(Snow.S.Timber,0x9a6f5c,T);});
    TArray<V> Drift;
    for(int J=1;J<=15;++J)Drift.Add(Reach[J]+Rise(14.5-.35*J));
    Snow.Roll(Reach,1,70);
    B.Strap(Beam,Reach,V::ForwardVector,[](double T){return V2(FMath::Lerp(10.,5.,T),FMath::Lerp(12.,4.,T));},
        [&](double T){return Mix(Snow.S.Timber,0xd09a6c,T);});
    const FPaint White(Dye(0xf4fbff,.04f),.9f),Ice(Dye(0xbdf2ff,.12f),.12f,.05f);
    B.Loft(Beam,Drift,[](double T){return 5.+8.*sin(UE_DOUBLE_PI*(.1+.8*T));},[&](double,int){return White;},7,.62,V::UpVector);
    B.Strap(Beam,Smooth({Knee[0],Knee[1],Knee[2],Knee[3]},3),V::ForwardVector,[](double){return V2(6,6.5);},[&](double T){return Mix(Snow.S.Timber,0xb98362,T);});
    for(const V& Peg:{Snow.P(0,Joint-16.),Snow.P(-9,Joint+1.),Snow.P(9,Joint+4.),Knee[0]+Rise(9.),Knee[3]-Rise(8.)})
        B.Dowel(Beam,Peg-V(19,0,0),Peg+V(19,0,0),3.2,Cream,6);
    for(int J=0;J<8;++J)
    {
        // They hang from both edges, clear of the brace.
        const V Hook=Reach[6+J+J/3]+V(J%2?11:-11,0,-6);
        const double Fall=112.-10.*J,R=6.4-.35*J;
        B.Spin(Beam,Hook,6,{{0,-Fall,Dim(Ice,1.3)},{R*.72,-.14*Fall,Ice},{R*1.2,4,Dim(Ice,.7)}});
    }
    // A snowed-in lantern house keeps the only flame.
    B.Box(Beam,House+Rise(3.),V(25,25,3),Snow.S.Wood());
    for(int J=0;J<4;++J)B.Box(Beam,House+V(J%2?20:-20,J/2?20:-20,22),V(2.6,2.6,17),Snow.S.Glaze());
    B.Globe(Beam,House+Rise(22.),V(12.5,12.5,15),FPaint(Dye(0xffa648,.55f),.4f),8);
    // The snow lies thick on its eaves and bulges over them.
    const FPaint Eaves=Snow.S.Glaze();
    B.Spin(Beam,House,24,{{26,41,Dim(Eaves,.5)},{45,36.6,Dim(Eaves,.7)},{47,38.8,Dim(Eaves,1.16)},{42,43.6,Eaves}});
    B.Spin(Beam,House,24,{{41,41.6,Dim(White,.66)},{51,44.4,Dim(White,.84)},{52,48.6,Dim(White,.96)},{48.6,54.6,White},{36,67,White},{16,78,White},{0,82,White}});

    const V H0=Culms[0].Last(),H1=Reach[18];
    B.Cord(Rope,H0,H1,50,16,2.6,Cordage);
    B.Lash(Rope,H0,Culms[0].Last()-Culms[0][22],4.5,2,3.4);
    for(int J=1;J<10;++J)
    {
        const double U=J/10.,R=J%2?23.:26.;
        const V Hook=FWork::Slung(H0,H1,50,U),P=Hook-Rise(24.+R+44.*FMath::Square(2.*U-1.));
        B.Wire(Rope,Hook,P+Rise(J%2?0.:R),1.3,Cordage,3);
        if(J%2)
        {
            B.Bloom(Rope,P,V::ForwardVector,R,5,-1,Mix(0xff7fae,0xffe3ea,U,.05f),FPaint(0xf6c04a,.5f));
            continue;
        }
        // Ice keeps its facets. Every needle has a ridge, with a bright and a dark side.
        FReefMesh& Mesh=B.Art(Rope);
        for(int K=0;K<12;++K)for(double Side:{-1.,1.})
        {
            const double A=UE_DOUBLE_HALF_PI+K*Whole/12.,Long=K%2?.52*R:R,Wide=K%2?.13*R:.17*R;
            const V Out(0,cos(A),sin(A)),Flank=P+Out*(.52*Long)+V(0,-sin(A),cos(A))*(Side*Wide),Ridge=P+V(.07*R,0,0),Tip=P+Out*Long;
            const V Spots[]={Ridge,Side<0?Flank:Tip,Side<0?Tip:Flank};
            const V Facing=B.Heading.RotateVector(((Spots[1]-Ridge)^(Spots[2]-Ridge)).GetSafeNormal());
            const int First=Mesh.P.Num();
            for(const V& Spot:Spots)Mesh.Vertex(B.At(Spot),Facing,Dim(Ice,Side<0?.8:1.2));
            Mesh.Tri(First,First+2,First+1);
        }
    }
}

struct FGate
{
    int A,B;
    void (*Raise)(FBank&,FBank&);
};
// Every pair of lands that shares a gate has its own design. The wind suits
// any other pair.
static const FGate Gates[]={{7,6,DewNet},{4,0,TeaAwning},{6,5,WindRiver},{1,7,QuiltedMoth},{4,5,StrawSun},{2,1,Thaw}};
static void Threshold(FWork& B,int Behind,int Ahead)
{
    const double Crown=FMath::Max3(0.,B.Bed(0,-Verge,40).High,B.Bed(0,Verge,40).High);
    FBank Left(B,Behind,-1.,Crown),Right(B,Ahead,1.,Crown);
    for(const FGate& Gate:Gates)
    {
        if(Gate.A==Behind && Gate.B==Ahead)return Gate.Raise(Left,Right);
        if(Gate.A==Ahead && Gate.B==Behind)return Gate.Raise(Right,Left);
    }
    WindRiver(Left,Right);
}

struct FDesign
{
    const TCHAR* Name;
    void (*Build)(FWork&,const FStyle&,int);
    FBrief Brief;
};
// Radius, relief, then the pull of a path's end, a bend and a view.
static const FDesign Designs[]={
    {TEXT("Kettle Spring"),Spring,{315,62,.5,.5,.1}},
    {TEXT("Festival Drum"),Drums,{345,58,.5,.4,.1}},
    {TEXT("Night Bells"),Bells,{270,80,.4,.5,.1}},
    {TEXT("Bell Cairn"),Tripod,{310,84,.5,.5,.35}},
    {TEXT("Brass Lookout"),Lookout,{300,84,.6,.3,1.2}},
    {TEXT("Silk Shoal"),Shoal,{305,84,.4,.5,.3}},
    {TEXT("Moon Ring"),Ring,{310,56,.7,.3,.1}},
    {TEXT("Paper Parasol"),Parasol,{270,54,.4,.5,.3}},
    {TEXT("Wind Harp"),Harp,{260,64,.4,.5,.35}},
    {TEXT("Marigold"),Wreck,{375,84,.6,.3,.1}},
    {TEXT("Listening Shell"),Listening,{300,60,.6,.5,.1}}};
enum EWork{WSpring,WDrums,WBells,WTripod,WLookout,WShoal,WRing,WParasol,WHarp,WWreck,WShell,WGate,WSign};
static_assert(UE_ARRAY_COUNT(Designs)==WGate);
constexpr int SignForms=3,LastSign=WSign+SignForms-1;

// Every land has three works. The most demanding sites are chosen first.
static constexpr int Programme[][2]={
    {WLookout,1},{WLookout,5},{WWreck,4},{WWreck,6},{WShell,6},{WShell,7},{WRing,7},{WRing,2},
    {WHarp,3},{WHarp,5},{WShoal,2},{WShoal,5},{WDrums,3},{WDrums,0},{WTripod,1},{WTripod,6},
    {WSpring,0},{WSpring,1},{WParasol,4},{WParasol,2},{WParasol,3},{WBells,0},{WBells,4},{WBells,7}};

// Other is the edition of a work, or the land ahead at a gate.
struct FPlan
{
    V2 At,Toward;
    int Kind=INDEX_NONE,Region=0,Other=0;
    TArray<TPair<V2,uint32>,TInlineAllocator<4>> Ways;
    TArray<FGuide> Guides;    // only about a sign at a junction of the paved roads
};

// Gates stand where a straight path crosses from one land into the next.
// Each pair of lands has one at most.
static void PlanGates(FSurvey& Survey,TArray<FPlan>& Plans)
{
    for(int Count=0;Count<6;++Count)
    {
        double Best=.34;
        FPlan Gate;
        for(const FStop& Stop:Survey.Stops)
        {
            if(Stop.Arms.Num()!=2 || Stop.Turn>.3 || Survey.Closest(Stop.At)<26000.)continue;
            const V2 Along=(Stop.Arms[0]-Stop.Arms[1]).GetSafeNormal(),Right=V2(-Along.Y,Along.X)*Verge;
            const int Behind=NightReach::Climate(Stop.At-Along*3200.).Region(),Ahead=NightReach::Climate(Stop.At+Along*3200.).Region();
            if(Behind==Ahead)continue;
            const NightReach::FClimate Here=NightReach::Climate(Stop.At);
            const double Off=FMath::Abs(Here.Weight[Behind]-Here.Weight[Ahead])+.3*Stop.Turn;
            if(Off>=Best || Plans.ContainsByPredicate([&](const FPlan& Other)
                {return (Other.Region==Behind && Other.Other==Ahead) || (Other.Region==Ahead && Other.Other==Behind);}))continue;
            const V2 L=Stop.At-Right,R=Stop.At+Right;
            double Relief=0;
            if(FMath::Abs(NightReach::Height(L.X,L.Y)-NightReach::Height(R.X,R.Y))>150. ||
               !Survey.Fits(L,45,26,150,Relief) || !Survey.Fits(R,45,26,150,Relief))continue;
            Best=Off;
            Gate.At=Stop.At;
            Gate.Toward=Along;
            Gate.Kind=WGate;
            Gate.Region=Behind;
            Gate.Other=Ahead;
        }
        if(Gate.Kind!=WGate)break;
        Survey.Works.Emplace(Gate.At,WGate);
        Plans.Add(MoveTemp(Gate));
    }
}

static void PlanWorks(FSurvey& Survey,TArray<FPlan>& Plans)
{
    int Editions[WGate]{};
    for(const auto& Slot:Programme)
    {
        const int Kind=Slot[0],Land=Slot[1];
        FPlan Plan;
        if(!Survey.Choose(Designs[Kind].Brief,Kind,Land,1.,Plan.At) && !Survey.Choose(Designs[Kind].Brief,Kind,Land,1.5,Plan.At))
        {
            UE_LOG(LogTemp,Display,TEXT("Trails. No site for the %s in %s."),Designs[Kind].Name,NightReach::Region(Land));
            continue;
        }
        Plan.Toward=-FSurvey::Grade(Plan.At);
        Plan.Kind=Kind;
        Plan.Region=Land;
        Plan.Other=Editions[Kind]++;
        Survey.Works.Emplace(Plan.At,Kind);
        Plans.Add(MoveTemp(Plan));
    }
}

// Signs stand at the middle of each junction first, then on bends, then
// along the longest stretches that are still empty.
static void PlanSigns(FSurvey& Survey,TArray<FPlan>& Plans)
{
    constexpr int Enough=46,Most=62;
    int Count=0;
    auto Post=[&](const FStop& Stop)
    {
        for(double Side:{1.,-1.})for(double Out:{545.,660.,790.})
        {
            const V2 P=Stop.At+Stop.Out*(Side*Out);
            double Relief=0,Far=-1;
            if((Side<0 && Stop.Arms.Num()!=2) || !Survey.Fits(P,38,22,130,Relief))continue;
            FPlan Plan;
            Plan.At=P;
            Plan.Toward=Stop.At-P;
            Plan.Region=Stop.Region;
            // Take the form that is farthest away, so neighbours differ.
            for(int Kind=WSign;Kind<=LastSign;++Kind)
            {
                const double Away=Survey.Closest(P,Kind,Kind);
                if(Away<=Far)continue;
                Far=Away;
                Plan.Kind=Kind;
            }
            for(const V2& Arm:Stop.Arms)Plan.Ways.Emplace(Arm,Dyes[FSurvey::Lead(Stop.At,Arm)]);
            Survey.Works.Emplace(P,Plan.Kind);
            if(Stop.Arms.Num()>2)Survey.Guides(Stop,Plan.Ways,Plan.Guides);
            Plans.Add(MoveTemp(Plan));
            ++Count;
            return;
        }
    };
    // Wide spacing comes first, so a full tally never favours one coast.
    auto Free=[&](const FStop& Stop,double Spacing)
    {
        return Survey.Closest(Stop.At,0,WGate)>=3800. && Survey.Closest(Stop.At,WSign)>=Spacing;
    };
    for(double Spacing:{24000.,12000.,5200.})for(const FStop& Stop:Survey.Stops)
    {
        if(Count>=40 || Stop.Arms.Num()<3 || !Free(Stop,Spacing))continue;
        const bool Beaten=Survey.Stops.ContainsByPredicate([&](const FStop& Rival)
        {
            return Rival.Arms.Num()>2 && Rival.Spread>Stop.Spread && V2::DistSquared(Rival.At,Stop.At)<FMath::Square(4200.);
        });
        if(!Beaten)Post(Stop);
    }
    for(double Spacing:{24000.,18000.,14000.,11000.,9000.})
    {
        if(Count>=Enough)break;
        for(double Bend:{.3,-1.})for(const FStop& Stop:Survey.Stops)
            if(Count<Most && Stop.Turn>=Bend && Free(Stop,Spacing))Post(Stop);
    }
}

static void Lay(FNightLandscape& Level,FNursery& Plants)
{
    const double Start=FPlatformTime::Seconds();
    auto& Panels=Level.Architecture.Panels;
    const int FirstPanel=Panels.Num(),FirstBox=Level.Obstacles.Num();
    // Finish the whole plan before building. Works add to Obstacles.
    TArray<FPlan> Plans;
    {
        FSurvey Survey(Level);
        PlanGates(Survey,Plans);
        PlanWorks(Survey,Plans);
        PlanSigns(Survey,Plans);
    }
    int Tally[4]{};
    for(const FPlan& Plan:Plans)
    {
        FWork Work(Level,Plants,Plan.At,Plan.Toward);
        if(Plan.Kind>=WSign)
        {
            Marker(Work,Plan.Region,Plan.Kind-WSign,Plan.Ways);
            ++Tally[2];
            if(Plan.Guides.IsEmpty())continue;
            // The guide stones of a junction are paving. They have no body, so nothing can strike
            // them and they outlast the sign. Every machine counts the panel, and only one with a
            // screen cuts the stone. The camera drives in along the first verge.
            const int Stones=Work.Paving();
            if(Work.Draw)for(const FGuide& Guide:Plan.Guides)GuideStone(Work,Stones,Styles[Plan.Region],Guide);
            Tally[3]+=Plan.Guides.Num();
            const FGuide& Near=Plan.Guides[0];
            V Seat(Near.At+Near.Along*1500.-Near.Away*330.,0.);
            Seat.Z=ANightIsland::Height(Seat.X,Seat.Y)+150.;
            const FRotator Aim=(Ground(Plan.At+Plan.Toward,60.)-Seat).Rotation();
            UE_LOG(LogTemp,Display,TEXT("Trails. Paved junction in %s, %d guide stones. Camera %.0f, %.0f, %.0f yaw %.0f pitch %.0f."),
                NightReach::Region(Plan.Region),Plan.Guides.Num(),Seat.X,Seat.Y,Seat.Z,Aim.Yaw,Aim.Pitch);
            continue;
        }
        const bool Gate=Plan.Kind==WGate;
        if(Gate)Threshold(Work,Plan.Region,Plan.Other);
        else Designs[Plan.Kind].Build(Work,Styles[Plan.Region],Plan.Other);
        ++Tally[Gate?0:1];
        // Review cameras look across the path at a work, and both ways along it
        // at a gate.
        for(double Way:{-1.,1.})
        {
            const bool Back=Way>0;
            if(Back && !Gate)break;
            V Spot=Work.At(Gate?V(1150.*Way,-130.*Way,0):V(Designs[Plan.Kind].Brief.Radius+640.,280,0));
            Spot.Z=ANightIsland::Height(Spot.X,Spot.Y)+230.;
            const FRotator Look=(Work.Origin+Rise(Gate?260.:180.)-Spot).Rotation();
            UE_LOG(LogTemp,Display,TEXT("Trails. %s in %s. Camera %.0f, %.0f, %.0f yaw %.0f pitch %.0f."),
                Back?TEXT("Border gate return"):Gate?TEXT("Border gate"):Designs[Plan.Kind].Name,
                NightReach::Region(Back?Plan.Other:Plan.Region),Spot.X,Spot.Y,Spot.Z,Look.Yaw,Look.Pitch);
        }
    }
    int Tris=0,Silks=0;
    for(int I=FirstPanel;I<Panels.Num();++I)
    {
        Tris+=Panels[I].Paint->I.Num()/3;
        if(!Panels[I].Cloth)continue;
        Tris+=Panels[I].Cloth->I.Num()/3;
        ++Silks;
    }
    UE_LOG(LogTemp,Display,TEXT("Trails. %d gates, %d works, %d signs, %d guide stones. %d panels, %d boxes, %d triangles, %d silks in %.1f ms."),
        Tally[0],Tally[1],Tally[2],Tally[3],Panels.Num()-FirstPanel,Level.Obstacles.Num()-FirstBox,Tris,Silks,1000.*(FPlatformTime::Seconds()-Start));
}
}

// Craft and Port batch permanent scenery. Everything here can break, so each
// work paints its own panels instead.
void LayTrails(FNightLandscape& Island,FReefMesh&,FNursery& Garden,FPort&)
{
    TrailArt::Lay(Island,Garden);
}
}
