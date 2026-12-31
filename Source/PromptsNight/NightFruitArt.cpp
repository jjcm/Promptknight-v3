#include "NightFruitArt.h"

// Eight harvest plants, one to a climate, and the fruit each of them bears.
//
//   0 Tea Terraces     Kettle Gourd
//   1 Snowcap Ridge    Rimeberry Fir
//   2 Blossom Wood     Twinheart Cherry
//   3 Maple Vale       Keywing Plum
//   4 Saffron Dunes    Flarepear
//   5 Goldwind Downs   Pinwheel Melon
//   6 Mirror Flats     Geode Pomegranate
//   7 Moonlit Marsh    Mooncradle
//
// Every skin is closed, or is open only where it goes into the soil or into the
// wood that bears it. A leaf is two sheets that share a rim, so it holds up from
// both sides whether or not its material does.

namespace NightFruitArt
{
namespace Orchard
{
// Named one by one: other files in a unity build alias V at global scope.
using Reef::V;
using Reef::C;
using Reef::FPaint;
using Reef::FReefMesh;

constexpr double Tau=UE_DOUBLE_TWO_PI;
// Successive leaves turn by this angle, so no two ever stack.
constexpr double Golden=2.39996323;
// Every stem goes this far into the soil.
constexpr double Rooting=18.;

static V Ray(double A,double Z=0.){return V(cos(A),sin(A),Z);}
static V Lift(double Z){return V(0.,0.,Z);}
static V Unit(V P,V Otherwise=V(0.,0.,1.)){return P.GetSafeNormal(1.e-8,Otherwise);}
// Variety by index. Nothing is rolled, so a plant is the same every time.
static double Sway(int K,double Reach=1.){return Reach*sin(2.7*K+.6);}
static double Ease(double T)
{
    const double U=FMath::Clamp(T,0.,1.);
    return U*U*(3.-2.*U);
}
// A line drawn by hand through evenly spaced marks and read between them.
static double Drawn(TArrayView<const double> Marks,double U)
{
    const int Last=Marks.Num()-1;
    const double K=FMath::Clamp(U,0.,1.)*Last;
    const int J=FMath::Min(int(K),Last-1);
    const double T=K-J,A=Marks[FMath::Max(J-1,0)],B=Marks[J],D=Marks[J+1],E=Marks[FMath::Min(J+2,Last)];
    return B+.5*T*(D-A+T*(2.*A-5.*B+4.*D-E+T*(3.*(B-D)+E-A)));
}

// PIGMENT

// Mixed as FPaint(Hex,Rough,Metal,Glow) mixes it, but held as a colour, so that
// one can run into the next across a skin.
static C Ink(uint32 Hex,float Glow=0.f){return Reef::Dye(Hex,.25f*Glow);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
// Four pigments, from the shaded heart of a thing to its sunlit edge.
struct FRamp
{
    C Deep,Body,Lit,Spark;
    C At(double T) const
    {
        if(T<.34)return Blend(Deep,Body,T/.34);
        if(T<.7)return Blend(Body,Lit,(T-.34)/.36);
        return Blend(Lit,Spark,(T-.7)/.3);
    }
};
static FRamp Ramp(uint32 Shade,uint32 Middle,uint32 Bright,uint32 Rim,float Glow=.05f)
{
    return {Ink(Shade,.3f*Glow),Ink(Middle,.6f*Glow),Ink(Bright,Glow),Ink(Rim,Glow)};
}
// What a fruit gives. Health is emerald running to lime and shield is azure
// running to ice. Core is the light inside, Mark and Rim draw its badge.
struct FFlavor
{
    bool Shield;
    FRamp Skin;
    C Core,Mark,Rim;
};
static FFlavor Flavor(int Part)
{
    if(Part==3)return {false,Ramp(0x410a84,0x8422dd,0xc35aff,0xf5ceff,.42f),Ink(0xfcdaff,.6f),Ink(0xf8ddff,.34f),Ink(0x4a0688)};
    if(Part==2)return {true,Ramp(0x0a3bb0,0x0c7af0,0x38b8ff,0xb4f4ff,.42f),Ink(0xd6fbff,.6f),Ink(0xf4fdff,.34f),Ink(0x0a2a86)};
    return {false,Ramp(0x04683a,0x10b045,0x6ee23a,0xdcff6a,.42f),Ink(0xf0ff9c,.6f),Ink(0xfff3b0,.34f),Ink(0x04482c)};
}

// FORM

// A place and a stance. X ^ Y = Z, so a skin that turns from X to Y as it climbs
// along Z looks outward. Upright and facing X it is the world itself.
struct FPose
{
    V At,X,Y,Z;
    FPose(V Where,V Up,V Fore=V(1.,0.,0.)):At(Where),Z(Unit(Up))
    {
        V Flat=Fore-Z*(Fore|Z);
        if(Flat.SizeSquared()<1.e-4)Flat=V(0.,1.,0.)-Z*Z.Y;
        X=Unit(Flat);
        Y=Z^X;
    }
    V Way(double A,double B,double D) const {return X*A+Y*B+Z*D;}
    V In(double A,double B,double D) const {return At+Way(A,B,D);}
    V Ring(double Angle,double R,double D) const {return At+Way(R*cos(Angle),R*sin(Angle),D);}
};
// Wood as it is drawn, in straight pieces from joint to joint. Whatever grows
// there asks this and not the curve behind it, so nothing hangs clear of the bark.
struct FLimb
{
    TArray<V,TInlineAllocator<32>> At;
    TArray<double,TInlineAllocator<32>> Girth;

    int Last() const {return At.Num()-1;}
    V Heading(int J) const {return Unit(At[FMath::Min(J+1,Last())]-At[FMath::Max(J-1,0)]);}
    V Spot(double T) const
    {
        const double K=FMath::Clamp(T,0.,1.)*Last();
        const int J=FMath::Min(int(K),Last()-1);
        return FMath::Lerp(At[J],At[J+1],K-J);
    }
    V Run(double T) const
    {
        const double K=FMath::Clamp(T,0.,1.)*Last();
        const int J=FMath::Min(int(K),Last()-1);
        return Unit(FMath::Lerp(Heading(J),Heading(J+1),K-J));
    }
};
struct FKnot
{
    V At;
    double R;
};
// Runs smoothly through every knot, with Cuts pieces from one to the next.
static FLimb Through(TArrayView<const FKnot> Knots,int Cuts)
{
    FLimb Limb;
    const int Last=Knots.Num()-1;
    for(int K=0;K<Last;++K)
    {
        const V B=Knots[K].At,D=Knots[K+1].At,A=K?Knots[K-1].At:B+B-D,E=K+1<Last?Knots[K+2].At:D+D-B;
        for(int J=0;J<Cuts;++J)
        {
            const double T=double(J)/Cuts;
            Limb.At.Add(B+(D-A+(A*2.-B*5.+D*4.-E+((B-D)*3.+E-A)*T)*T)*(.5*T));
            Limb.Girth.Add(FMath::Lerp(Knots[K].R,Knots[K+1].R,T));
        }
    }
    Limb.At.Add(Knots[Last].At);
    Limb.Girth.Add(Knots[Last].R);
    return Limb;
}
// A blade over a bent spine. Face is the way its upper side looks.
struct FLeaf
{
    V Root,Bend,Tip,Face;
    double Width=10.;
    // Where it is widest and how blunt its outline is. Lower is blunter.
    double Belly=.45,Round=.8;
    // How far its edges stand over the midrib, how thick it is there and how much
    // the edges ruffle, all in widths.
    double Fold=.14,Thick=.08,Wave=0.;
    // Cross rows, and columns to either side of the midrib.
    int Rows=2,Half=1;
};
struct FLeafInk
{
    C Heel,Rib,Blade,Edge,Under;
};
static FLeafInk Inks(const FRamp& Tone,double Value)
{
    return {Tone.At(Value-.28),Tone.At(Value+.12),Tone.At(Value),Tone.At(Value+.28),Tone.At(Value-.2)};
}
// Springs from Root along Along. Arch lifts its belly toward Face and Droop lets
// its tip fall away from it, both in lengths.
static FLeaf Sprig(V Root,V Along,V Face,double Width,double Arch=.14,double Droop=.1)
{
    const double Long=FMath::Max(Along.Size(),1.e-3);
    const V Up=Unit(Face-Along*((Face|Along)/(Long*Long)));
    FLeaf L;
    L.Root=Root;
    L.Bend=Root+Along*.5+Up*(Arch*Long);
    L.Tip=Root+Along-Up*(Droop*Long);
    L.Face=Up;
    L.Width=Width;
    return L;
}

// CLAY

struct FClay
{
    FReefMesh& Mesh;
    float Rough=.6f;

    explicit FClay(FReefMesh& In):Mesh(In){}

    int Put(V At,C Tint)
    {
        Mesh.Vertex(At,V(0.,0.,1.),FPaint(Tint,Rough));
        return Mesh.P.Num()-1;
    }
    // The one place that winds a triangle. It looks along (B-A) ^ (D-A), which in
    // Reef's clockwise order is A, D, B: the same as FReefMesh::Quad.
    void Face(int A,int B,int D){Mesh.Tri(A,D,B);}
    // Every corner of the skin laid since First takes the mean of its faces.
    void Smooth(int First,int Index)
    {
        for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=V(0.,0.,0.);
        for(int K=Index;K+2<Mesh.I.Num();K+=3)
        {
            const int A=Mesh.I[K],B=Mesh.I[K+1],D=Mesh.I[K+2];
            const V Front=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
            Mesh.N[A]+=Front;
            Mesh.N[B]+=Front;
            Mesh.N[D]+=Front;
        }
        for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=Unit(Mesh.N[K]);
    }
    // A skin through rings. Place and Tint are asked for row J, corner S. A Nose
    // or a Tail closes that end in a point. 2*Sides triangles a step, or Sides
    // where it closes.
    template<class TPlace,class TTint>
    void Shell(int Rows,int Sides,bool Nose,bool Tail,TPlace Place,TTint Tint)
    {
        const int First=Mesh.P.Num(),Index=Mesh.I.Num();
        int Prior=First;
        bool Shut=false;
        for(int J=0;J<Rows;++J)
        {
            const bool Point=J==0?Nose:(Tail && J==Rows-1);
            const int Row=Mesh.P.Num();
            for(int S=0;S<(Point?1:Sides);++S)Put(Place(J,S),Tint(J,S));
            for(int S=0;J>0 && S<Sides;++S)
            {
                const int Next=(S+1)%Sides;
                if(!Shut)Face(Prior+S,Prior+Next,Point?Row:Row+S);
                if(!Point)Face(Shut?Prior:Prior+Next,Row+Next,Row+S);
            }
            Prior=Row;
            Shut=Point;
        }
        Smooth(First,Index);
    }
    // A fruit from the skin that describes it. A turns about its axis, and U
    // climbs from the base to the crown, both of which are points.
    template<class TSkin,class TTint>
    void Body(int Rows,int Sides,TSkin Skin,TTint Tint)
    {
        Shell(Rows,Sides,true,true,
            [&](int J,int S)->V{return Skin(Tau*S/Sides,double(J)/(Rows-1));},
            [&](int J,int S)->C{return Tint(Tau*S/Sides,double(J)/(Rows-1));});
    }
    // A skin round a limb, open at the foot and rounded off at the end. Swell and
    // Tint are asked for a share of its length and a corner, and Twist is how far
    // the corners have wound by the end. Sides triangles, and 2*Sides a piece.
    template<class TSwell,class TTint>
    void Wrap(const FLimb& Limb,int Sides,double Twist,TSwell Swell,TTint Tint)
    {
        const int Joints=Limb.At.Num();
        TArray<V,TInlineAllocator<32>> Xs,Ys;
        V X=FPose(Limb.At[0],Limb.Heading(0)).X;
        for(int J=0;J<Joints;++J)
        {
            const V Way=Limb.Heading(J);
            X=Unit(X-Way*(X|Way),X);
            Xs.Add(X);
            Ys.Add(Way^X);
        }
        Shell(Joints+1,Sides,false,true,
            [&](int J,int S)->V
            {
                if(J==Joints)return Limb.At[J-1]+Limb.Heading(J-1)*(.7*Limb.Girth[J-1]*Swell(1.,0));
                const double T=double(J)/(Joints-1),A=Tau*S/Sides+Twist*T;
                return Limb.At[J]+(Xs[J]*cos(A)+Ys[J]*sin(A))*(Limb.Girth[J]*Swell(T,S));
            },
            [&](int J,int S)->C{return Tint(FMath::Min(1.,double(J)/(Joints-1)),S);});
    }
    // Bark, cane or stalk. Flute sinks every other corner and shades the groove.
    void Draw(const FLimb& Limb,int Sides,C Low,C High,double Flute=0.,double Twist=0.)
    {
        Wrap(Limb,Sides,Twist,
            [&](double T,int S)->double{return S%2?1.-Flute*(1.-.6*T):1.;},
            [&](double T,int S)->C{return Blend(Low,High,T)*float(S%2?1.-2.*Flute:1.);});
    }
    // A leaf, a petal or a scale. 8*Rows triangles, or 12*Rows with two columns
    // to a side.
    void Leaf(const FLeaf& L,const FLeafInk& Q)
    {
        const V Side=Unit(L.Face^(L.Tip-L.Root),V(1.,0.,0.));
        const double Power=log(.5)/log(L.Belly);
        for(int Sheet=0;Sheet<2;++Sheet)
        {
            const bool Under=Sheet==1;
            const int Half=Under?1:L.Half,Cols=2*Half+1,First=Mesh.P.Num(),Index=Mesh.I.Num();
            for(int J=0;J<=L.Rows+1;++J)
            {
                const double T=double(J)/(L.Rows+1);
                const V Spine=FMath::Lerp(FMath::Lerp(L.Root,L.Bend,T),FMath::Lerp(L.Bend,L.Tip,T),T);
                if(J==0 || J>L.Rows)
                {
                    Put(Spine,J==0?Q.Heel:Under?Blend(Q.Under,Q.Edge,.6):Q.Edge);
                    continue;
                }
                // The blade stays square to its spine, so one that bends hard twists
                // rather than narrows.
                const V Run=FMath::Lerp(L.Bend-L.Root,L.Tip-L.Bend,T),Up=Unit(Run^Side,L.Face),Broad=Unit(Up^Run,Side);
                const double Full=L.Width*pow(sin(.5*Tau*pow(T,Power)),L.Round);
                for(int S=0;S<Cols;++S)
                {
                    // Both sheets agree on the rim and part in the middle.
                    const double Across=double(S)/Half-1.;
                    const bool Rim=S==0 || S==Cols-1,Middle=S==Half;
                    const double Rise=Rim?L.Fold+L.Wave*Across*(J%2?1.:-1.):Under?-L.Thick:Middle?0.:.25*L.Fold+.6*L.Thick;
                    const C Top=Rim?Blend(Q.Blade,Q.Edge,.2+.8*T):Blend(Q.Heel,Middle?Q.Rib:Q.Blade,2.2*T);
                    Put(Spine+Broad*(.5*Full*Across)+Up*(Full*Rise),Under?Blend(Q.Under,Q.Edge,Rim?.2+.3*T:0.):Top);
                }
            }
            auto Slot=[&](int Row,int Col)
            {
                return Row==0?First:Row>L.Rows?First+1+L.Rows*Cols:First+1+(Row-1)*Cols+Col;
            };
            for(int J=0;J<=L.Rows;++J)for(int S=0;S+1<Cols;++S)
            {
                const int A=Slot(J,S),B=Slot(J,S+1),D=Slot(J+1,S),E=Slot(J+1,S+1);
                if(Under)
                {
                    if(J>0)Face(A,B,D);
                    if(J<L.Rows)Face(B,E,D);
                }
                else
                {
                    if(J>0)Face(A,D,B);
                    if(J<L.Rows)Face(B,D,E);
                }
            }
            Smooth(First,Index);
        }
    }
    // A bud, a grain or a bead of dew, round about the line from At to At+Along.
    // 2*Sides*Rings triangles.
    void Bean(V At,V Along,double R,int Sides,int Rings,C Low,C Mid,C High,double Belly=.5)
    {
        const FPose Pose(At,Along);
        const double Long=Along.Size(),Power=log(Belly)/log(.5);
        Shell(Rings+2,Sides,true,true,
            [&](int J,int S)->V
            {
                const double Fall=.5*Tau*J/(Rings+1);
                return Pose.Ring(Tau*(S+.5*J)/Sides,R*sin(Fall),Long*pow(.5-.5*cos(Fall),Power));
            },
            [&](int J,int)->C
            {
                const double T=double(J)/(Rings+1);
                return T<.5?Blend(Low,Mid,2.*T):Blend(Mid,High,2.*T-1.);
            });
    }
    // A cap that swells out of whatever it sits on, with its hem tucked in below.
    // (2*Rings-1)*Sides triangles.
    void Dome(V At,V Axis,double R,double Tall,int Sides,int Rings,C Hem,C Mid,C Crown)
    {
        const FPose Pose(At,Axis);
        Shell(Rings+1,Sides,false,true,
            [&](int J,int S)->V
            {
                const double Fall=1.75*(1.-double(J)/Rings);
                return Pose.Ring(Tau*(S+.5*J)/Sides,R*sin(Fall),Tall*cos(Fall));
            },
            [&](int J,int)->C
            {
                const double T=double(J)/Rings;
                return T<.5?Blend(Hem,Mid,2.*T):Blend(Mid,Crown,2.*T-1.);
            });
    }
    // An open flower cut from one piece, with a notch in the tip of every petal.
    // Root is the foot of its calyx and belongs in the wood. 10*Petals triangles,
    // and 5 for the stamens.
    void Bloom(V Root,V Axis,double R,int Petals,double Cup,C Eye,C Petal,C Edge,C Back,C Stamen,double Turn=0.)
    {
        // The seam a petal shares with the last one, a shoulder, the notch and the
        // other shoulder.
        static constexpr double Dial[]={0.,.26,.5,.74},Reach[]={.46,.96,.85,1.};
        // A deeper bowl needs a deeper calyx, or its back would come through.
        const double Calyx=(.1+.36*Cup)*R,Pitch=Tau/Petals;
        const FPose Pose(Root+Unit(Axis)*Calyx,Axis);
        auto Bowl=[&](double Turns,double Out){return Pose.Ring(Turn+Pitch*Turns,R*Out,R*Cup*Out*Out);};
        const int Points=4*Petals;
        for(int Sheet=0;Sheet<2;++Sheet)
        {
            const bool Under=Sheet==1;
            const int First=Mesh.P.Num(),Index=Mesh.I.Num(),Rim=First+(Under?1:1+Petals);
            Put(Under?Root:Pose.At,Under?Blend(Back,Eye,.5):Eye);
            for(int K=0;!Under && K<Petals;++K)Put(Bowl(K+.5,.34),Blend(Eye,Petal,.72));
            for(int K=0;K<Points;++K)
            {
                const C Tint=K%4==0?Blend(Petal,Eye,.3):K%4==2?Blend(Petal,Edge,.6):Edge;
                Put(Bowl(K/4+Dial[K%4],Reach[K%4]),Under?Blend(Back,Tint,.4):Tint);
            }
            for(int K=0;K<Points;++K)
            {
                const int Next=(K+1)%Points;
                if(Under)Face(First,Rim+Next,Rim+K);
                else Face(First+1+K/4,Rim+K,Rim+Next);
            }
            for(int K=0;!Under && K<Petals;++K)
            {
                const int Next=(K+1)%Petals;
                Face(First,First+1+K,First+1+Next);
                Face(First+1+K,Rim+4*Next,First+1+Next);
            }
            Smooth(First,Index);
        }
        Dome(Pose.At,Axis,.17*R,.26*R,5,1,Eye,Stamen,Stamen);
    }
    // The sign a fruit wears, raised on its skin. Health is a cross with round
    // arms and shield is a shield, so nobody has to tell them by colour. It follows
    // the skin, and its dark hem is sunk deeper than the flats between the skin's
    // corners, so no edge of it stands clear. 48 triangles or 24.
    template<class TSkin>
    void Badge(const FFlavor& F,TSkin Skin,double A,double U,double Size)
    {
        static constexpr double Cross[][2]={
            {.86,-.33},{1.05,0.},{.86,.33},{.3,.3},{.33,.86},{0.,1.05},{-.33,.86},{-.3,.3},
            {-.86,.33},{-1.05,0.},{-.86,-.33},{-.3,-.3},{-.33,-.86},{0.,-1.05},{.33,-.86},{.3,-.3}};
        static constexpr double Kite[][2]={{.84,-.1},{.88,.76},{0.,.98},{-.88,.76},{-.84,-.1},{-.5,-.72},{0.,-1.16},{.5,-.72}};
        const double (*Outline)[2]=Cross;
        int Points=int(UE_ARRAY_COUNT(Cross));
        if(F.Shield)
        {
            Outline=Kite;
            Points=int(UE_ARRAY_COUNT(Kite));
        }
        const double Step=1.e-3;
        const V Here=Skin(A,U),East=(Skin(A+Step,U)-Here)/Step,North=(Skin(A,U+Step)-Here)/Step,Out=Unit(East^North);
        const double Along=Size/FMath::Max(East.Size(),1.),Upward=Size/FMath::Max(North.Size(),1.);
        Shell(3,Points,false,true,
            [&](int J,int S)->V
            {
                const double Share=J==0?1.1:J==1?.8:0.;
                return Skin(A+Along*Share*Outline[S][0],U+Upward*Share*Outline[S][1])+Out*(Size*(J==0?-.2:J==1?.15:.2));
            },
            [&](int J,int)->C{return J==0?F.Rim:F.Mark;});
    }
};

// ---- 0 Tea Terraces. KETTLE GOURD.
//
// An old tea bush, clipped into green steps up one twisted trunk. A saucer of
// porcelain sepals lies on the top step and the gourd sits in it like a pot, with
// a lid, a spout and a loop of its own vine for a handle.

// Where plant and fruit meet. X is the way the spout points.
static FPose KettleSeat(){return FPose(V(6,-4,110),V(.07,-.05,1.),V(.86,-.5,0.));}

// Rings of leaf over a dark cushion, with the next picking standing in the
// middle. Seventeen leaves leave the middle open.
static void TeaStep(FClay& B,V At,double R,double Tall,int Key,int Leaves)
{
    const FRamp Leafage=Ramp(0x0f3a35,0x1f6b4a,0x4f9f52,0xc4de84),Flush=Ramp(0x6b2736,0xb34f40,0xe8975c,0xffdca4);
    static constexpr double Round[]={0.,.5,.68,.5,0.},Rise[]={-.45,-.32,.06,.62,.95};
    B.Rough=.84f;
    B.Shell(5,8,true,true,
        [&](int J,int S)->V{return At+Ray(Tau*(S+.5*J)/8.+Key)*(R*Round[J])+Lift(Tall*Rise[J]);},
        [&](int J,int)->C{return Leafage.At(.04+.07*J);});
    B.Rough=.42f;
    for(int K=0;K<Leaves;++K)
    {
        // Ten lie along the edge, seven climb and four stand up young.
        static constexpr double Foot[]={.5,.3,.08},Step[]={.08,.6,.84},Climb[]={-.1,.34,1.5},Long[]={.53,.47,.4},Broad[]={.37,.34,.26},Light[]={.36,.58,.6};
        const int Row=K<10?0:K<17?1:2;
        const double Turn=Row==0?Tau*K/10.:Row==1?Tau*(K-9.65)/7.:Tau*(K-16.8)/4.,A=Key+Turn+Sway(Key+K,.1);
        const V Root=At+Ray(A)*(R*Foot[Row])+Lift(Tall*Step[Row]);
        const V Along=Unit(Ray(A,Climb[Row]+Sway(K,.08)))*(R*Long[Row]*(1.+Sway(Key+2*K,.09)));
        B.Leaf(Sprig(Root,Along,Lift(1.)+Ray(A)*(Row==2?-.5:.2),R*Broad[Row],.12,Row==0?.16:.1),
            Inks(Row==2?Flush:Leafage,Light[Row]+Sway(Key+3*K,.09)));
    }
    if(Leaves>17)B.Bean(At+Lift(.8*Tall),Lift(.46*R),.07*R,4,1,Flush.Body,Flush.Lit,Flush.Spark,.6);
}

static void KettlePlant(FClay& B)
{
    const FPose Seat=KettleSeat();
    const C Bark=Ink(0x3f2a35),Rind=Ink(0x94695a),Stalk=Ink(0x5c8a4c);
    B.Rough=.86f;
    const FLimb Trunk=Through({{V(0,0,-Rooting),9.5},{V(-2,1,5),7.6},{V(-10,5,30),6.2},{V(-3,-3,58),5.2},{V(9,-7,84),4.4},{Seat.In(0,0,-2),3.6}},3);
    B.Draw(Trunk,8,Bark,Rind,.2,1.3);
    for(int K=0;K<3;++K)
    {
        const V Out=Ray(.7+K*2.1);
        B.Draw(Through({{Out*2.+Lift(9),4.6},{Out*13.+Lift(3.5),3.4},{Out*26.-Lift(8),1.6}},2),5,Bark,Rind);
    }
    struct FStep
    {
        V At;
        double R,Tall,From;
        V Elbow;
    };
    const FStep Steps[]={
        {V(50,22,36),37.,18.,.33,V(24,16,23)},{V(-48,34,58),35.,17.,.5,V(-29,20,46)},{V(-14,-50,82),32.,16.,.68,V(-4,-29,69)}};
    for(int J=0;J<3;++J)
    {
        const FStep& Here=Steps[J];
        B.Rough=.86f;
        B.Draw(Through({{Trunk.Spot(Here.From),3.5},{Here.Elbow,2.8},{Here.At-Lift(.2*Here.Tall),2.}},3),5,Bark,Rind);
        TeaStep(B,Here.At,Here.R,Here.Tall,31*J+1,21);
    }
    TeaStep(B,Trunk.Spot(.88),30.,11.,97,17);
    // Tea flowers, white round a brush of gold.
    static constexpr double Posies[][2]={{0,.25},{0,3.9},{1,2.6},{2,4.5}};
    B.Rough=.6f;
    for(int K=0;K<4;++K)
    {
        const FStep& Here=Steps[int(Posies[K][0])];
        const V Out=Ray(Posies[K][1]),Axis=Unit(Out*.55+Lift(1.)),Foot=Here.At+Out*(.4*Here.R)+Lift(.62*Here.Tall);
        B.Bean(Foot,Axis*8.,.9,3,1,Stalk,Stalk,Stalk);
        B.Bloom(Foot+Axis*5.5,Axis,9.4-.6*K,6,.34,Ink(0xe9a92c),Ink(0xfff3de,.04f),Ink(0xffffff,.05f),Ink(0xc9d79c),Ink(0xffcf4a,.2f),K);
    }
    // The saucer. Every other sepal stands a little higher, so they overlap clean.
    B.Rough=.34f;
    for(int K=0;K<6;++K)
    {
        const double A=Tau*K/6.+.3,High=K%2?1.6:0.;
        FLeaf Sepal;
        Sepal.Root=Seat.Ring(A,3.,-1.5);
        Sepal.Bend=Seat.Ring(A,17.,-3.4+High);
        Sepal.Tip=Seat.Ring(A,26.,7.4+High);
        Sepal.Face=Seat.Way(-.3*cos(A),-.3*sin(A),1.);
        Sepal.Width=23.;
        Sepal.Belly=.62;
        Sepal.Round=.62;
        Sepal.Fold=.1;
        Sepal.Rows=3;
        Sepal.Half=2;
        B.Leaf(Sepal,{Ink(0xb3475a),Ink(0xfff2d8,.05f),Ink(0xf4d5ae,.04f),Ink(0xfffaf0,.06f),Ink(0x8c4a48)});
    }
    // Once the pot has gone, the last of the tea is still in it.
    B.Dome(Seat.In(0,0,-1.6),Seat.Z,6.5,3.2,8,2,Ink(0x9c5a2a),Ink(0xe0a040),Ink(0xffd873,.1f));
    B.Rough=.16f;
    B.Dome(Seat.In(0,0,1),Seat.Z,3.2,3.6,6,2,Ink(0xc4641c,.1f),Ink(0xf59a2c,.3f),Ink(0xffe08a,.5f));
}

static void KettleFruit(FClay& B,const FFlavor& F)
{
    const FPose Seat=KettleSeat();
    static constexpr double Girth[]={0.,10.5,17.,20.,20.6,19.,15.,10.,0.},Rise[]={2.,2.7,6.4,12.6,19.2,25.4,29.6,31.4,31.8};
    // Eight soft lobes that run out toward both ends.
    auto Skin=[&](double A,double U)->V
    {
        const double Seam=(.5-.5*cos(8.*A))*sin(.5*Tau*FMath::Clamp(U,0.,1.));
        return Seat.Ring(A,Drawn(Girth,U)*(1.-.09*Seam),Drawn(Rise,U)-.7*Seam*U);
    };
    B.Rough=.22f;
    B.Body(9,32,Skin,[&](double A,double U)->C{return F.Skin.At(.08+.62*Ease(1.25*U)+.17*cos(8.*A));});
    // The lid overhangs, and the light catches its brim.
    static constexpr double Brim[]={9.4,12.9,12.2,8.4,3.,0.},Step[]={30.,31.4,33.6,36.4,37.8,38.},Light[]={0.,.98,.66,.46,.58,.7};
    B.Shell(6,16,false,true,
        [&](int J,int S)->V{return Seat.Ring(Tau*S/16.,Brim[J]*(S%2?.93:1.),Step[J]);},
        [&](int J,int S)->C{return F.Skin.At(Light[J]-(S%2?.08:0.));});
    B.Bean(Seat.In(0,0,36.6),Seat.Z*7.,3.3,7,2,Ink(0x9c4a2c),Ink(0xf0a03c,.08f),Ink(0xffeaa8,.16f));
    // A spout with a bead of nectar at the lip.
    const FLimb Spout=Through({{Seat.In(13,0,15),6.4},{Seat.In(24,0,17),5.},{Seat.In(31,0,24),3.7},{Seat.In(35.5,0,33),2.9},{Seat.In(40,0,37),3.2}},2);
    B.Draw(Spout,8,F.Skin.At(.34),F.Skin.At(.94));
    B.Rough=.12f;
    B.Bean(Seat.In(41.6,0,38.4),Seat.Z*-7.,2.2,6,2,F.Skin.Spark,F.Core,F.Core,.62);
    // And its own vine for a handle.
    const FLimb Vine=Through({{Seat.In(-12,0,29.5),1.9},{Seat.In(-24,0,36),1.8},{Seat.In(-33,0,29),1.7},{Seat.In(-31,0,16),1.6},{Seat.In(-16,0,10),1.5}},3);
    B.Rough=.7f;
    B.Draw(Vine,5,Ink(0x6e3a34),Ink(0xc98a58));
    B.Rough=.36f;
    B.Leaf(Sprig(Vine.Spot(.36),Seat.Way(-7,8,10),Seat.Way(-1,-1,1),9.),Inks(F.Skin,.62));
    B.Rough=.4f;
    for(const double Hand:{-1.,1.})for(int K=1;K<4;++K)B.Badge(F,Skin,Hand*K*Tau/8.,.5,K==2?5.2:3.8);
}

// ---- 1 Snowcap Ridge. RIMEBERRY FIR.
//
// A little fir under its first snow. Where a star would go it has one, gold, and
// on the star a berry of fat beads with a snowcap of its own. The berry slips off
// a white cone, as raspberries do.

static FPose RimeSeat(){return FPose(V(3,1,122),V(.05,.03,1.));}
static FRamp SnowRamp(){return Ramp(0x8fa6de,0xc4d7fa,0xf0f6ff,0xffffff,.03f);}

// A bough of needles: swept teeth to both sides of a ridge, silver at their tips.
// 12*Teeth-8 triangles.
static void Bough(FClay& B,const FLeaf& L,int Teeth,const FRamp& Tone,double Value)
{
    FReefMesh& Mesh=B.Mesh;
    const V Side=Unit(L.Face^(L.Tip-L.Root),V(1.,0.,0.));
    auto Spine=[&](double T)->V{return FMath::Lerp(FMath::Lerp(L.Root,L.Bend,T),FMath::Lerp(L.Bend,L.Tip,T),T);};
    auto Up=[&](double T)->V{return Unit(FMath::Lerp(L.Bend-L.Root,L.Tip-L.Bend,T)^Side,L.Face);};
    auto Reach=[&](double T)->double{return .5*L.Width*pow(sin(.5*Tau*(.1+.84*T)),.75);};
    for(int Sheet=0;Sheet<2;++Sheet)
    {
        const bool Under=Sheet==1;
        const int First=Mesh.P.Num(),Index=Mesh.I.Num();
        for(int K=0;K<=Teeth;++K)
        {
            const double T=double(K)/Teeth;
            const bool End=K==0 || K==Teeth;
            B.Put(Spine(T)-Up(T)*(Under && !End?L.Thick*L.Width:0.),Tone.At(Value-(Under?.3:.1)+.3*T));
        }
        for(int Hand=0;Hand<2;++Hand)
        {
            // Tooth 0, then a notch and a tooth for each step after it.
            const V Out=Side*(Hand?1.:-1.);
            const int Row=Mesh.P.Num();
            for(int K=0;K<Teeth;++K)
            {
                const double T=double(K)/Teeth,Barb=FMath::Min(1.,(K+1.4)/Teeth);
                if(K>0)B.Put(Spine(T)+Out*(.42*Reach(T))-Up(T)*(.2*Reach(T)),Tone.At(Value-.22+.3*T));
                B.Put(Spine(Barb)+Out*Reach(Barb)-Up(Barb)*(.42*Reach(Barb)),Tone.At(Value+(Under?.1:.36)+.12*T));
            }
            const bool Flip=(Hand==1)!=Under;
            auto Turn=[&](int P,int Q,int R){if(Flip)B.Face(P,R,Q);else B.Face(P,Q,R);};
            for(int K=0;K<Teeth;++K)
            {
                const int Here=First+K,Next=Here+1,Tooth=Row+2*K;
                const int Notch=K>0?Tooth-1:First,Beyond=K+1<Teeth?Tooth+1:First+Teeth;
                if(K>0)Turn(Here,Notch,Next);
                if(K+1<Teeth)Turn(Notch,Beyond,Next);
                Turn(Notch,Tooth,Beyond);
            }
        }
        B.Smooth(First,Index);
    }
}

static void RimePlant(FClay& B)
{
    const FPose Seat=RimeSeat();
    const FRamp Fir=Ramp(0x12343f,0x1f6266,0x66aaa0,0xeefaf6),Snow=SnowRamp();
    const FLeafInk Drift={Snow.Lit,Snow.Spark,Snow.Spark,Snow.Body,Snow.Deep};
    B.Rough=.88f;
    const FLimb Trunk=Through({{V(0,0,-Rooting),7.},{V(0,0,6),5.8},{V(2,-1,40),4.6},{V(-1,1,80),3.4},{Seat.In(0,0,-2),2.4}},2);
    B.Draw(Trunk,7,Ink(0x3a2a40),Ink(0x8a6470));
    // The drift it stands in.
    static constexpr double Bank[]={33.,29.,19.,0.},Heap[]={-9.,1.,6.5,8.5};
    B.Rough=.7f;
    B.Shell(4,11,false,true,
        [&](int J,int S)->V{return Ray(Tau*S/11.)*(Bank[J]*(1.+Sway(S,.13)))+Lift(Heap[J]);},
        [&](int J,int)->C{return Snow.At(.12+.3*J);});
    struct FTier
    {
        double From,Reach,Droop,Width;
        int Boughs,Teeth;
    };
    static constexpr FTier Tiers[]={{.435,75.,24.,44.,9,5},{.575,64.,20.,39.,8,5},{.705,51.,17.,34.,7,4},{.825,38.,12.,28.,6,4},{.925,24.,2.,19.,5,3}};
    for(int J=0;J<5;++J)for(int K=0;K<Tiers[J].Boughs;++K)
    {
        const FTier& Tier=Tiers[J];
        const int Key=17*J+K;
        const double A=.55*J+Tau*K/Tier.Boughs+Sway(Key,.12),Long=Tier.Reach*(1.+Sway(Key+5,.07));
        const V Out=Ray(A);
        FLeaf L;
        // Those that carry snow start a little higher and lie over their neighbours.
        L.Root=Trunk.Spot(Tier.From+Sway(Key+9,.008)+((J+K)%2?-.012:.012));
        L.Bend=L.Root+Out*(.52*Long)+Lift(.1*Long);
        L.Tip=L.Root+Out*Long-Lift(Tier.Droop);
        L.Face=Lift(1.)+Out*.2;
        L.Width=Tier.Width;
        L.Thick=.14;
        B.Rough=.8f;
        Bough(B,L,Tier.Teeth,Fir,.28+.05*J+Sway(Key+3,.06));
        auto On=[&](double T)->V{return FMath::Lerp(FMath::Lerp(L.Root,L.Bend,T),FMath::Lerp(L.Bend,L.Tip,T),T);};
        if(J<4 && (J+K)%2==0)
        {
            // Every other bough carries a load, which sags over both its sides.
            FLeaf Load;
            Load.Root=On(.28)+Lift(.6);
            Load.Tip=On(.88)+Lift(1.2);
            Load.Bend=On(.58)*2.-(On(.28)+On(.88))*.5+Lift(6.);
            Load.Face=L.Face;
            Load.Width=.62*Tier.Width;
            Load.Belly=.56;
            Load.Round=.45;
            Load.Fold=-.34;
            Load.Thick=.12;
            Load.Rows=J==0?3:2;
            Load.Half=2;
            B.Rough=.7f;
            B.Leaf(Load,Drift);
            B.Rough=.14f;
            if(J>0)B.Bean(L.Tip+Lift(.9),Lift(-9.-Sway(Key,3.)),1.3,4,1,Snow.Spark,Ink(0xd9f2ff,.1f),Ink(0xffffff,.2f),.14);
        }
        else if(J==2 || J==3)
        {
            // Fir cones stand up, and they are violet.
            B.Rough=.6f;
            B.Bean(On(.5)-Lift(1.),Lift(11.),3.,6,2,Ink(0x43264f),Ink(0x8d5a9e),Ink(0xe4c4ec),.45);
        }
    }
    B.Rough=.4f;
    for(int K=0;K<10;++K)
    {
        const bool Great=K%2==0;
        const double A=Tau*K/10.+.2;
        FLeaf Point;
        Point.Root=Seat.Ring(A,1.,-1.2);
        Point.Bend=Seat.Ring(A,Great?13.:8.,-1.5);
        Point.Tip=Seat.Ring(A,Great?25.:15.,Great?3.:.4);
        Point.Face=Seat.Z;
        Point.Width=Great?13.:7.5;
        Point.Belly=.36;
        Point.Round=1.;
        Point.Fold=-.1;
        Point.Rows=Great?2:1;
        B.Leaf(Point,{Ink(0xb5702a),Ink(0xffeab0,.1f),Ink(0xf0b548,.05f),Ink(0xfff6d6,.1f),Ink(0x96653c)});
    }
    B.Rough=.62f;
    B.Dome(Seat.In(0,0,-.5),Seat.Z,6.2,13.,7,3,Ink(0xe7a8b4),Ink(0xfff3e4,.04f),Ink(0xffffff,.08f));
}

static void RimeFruit(FClay& B,const FFlavor& F)
{
    const FPose Seat=RimeSeat();
    const FRamp Snow=SnowRamp();
    // A dark heart, so that the seams between the beads are deep.
    B.Rough=.5f;
    B.Bean(Seat.In(0,0,2),Seat.Z*31.,12.6,8,3,F.Skin.Deep,F.Skin.At(.16),F.Skin.At(.26),.42);
    struct FBeads
    {
        int Count;
        double Out,Up,Tilt,R;
    };
    static constexpr FBeads Rows[]={{10,11.6,7.2,-.3,5.1},{10,12.9,14.6,.06,5.3},{9,11.4,22.,.42,5.1},{7,8.2,28.4,.8,4.8}};
    for(int J=0;J<4;++J)for(int K=0;K<Rows[J].Count;++K)
    {
        const FBeads& Row=Rows[J];
        const double A=Tau*(K+.5*J)/Row.Count;
        const V Way=Seat.Way(cos(A)*cos(Row.Tilt),sin(A)*cos(Row.Tilt),sin(Row.Tilt));
        const FPose Bead(Seat.Ring(A,Row.Out,Row.Up),Way,Seat.Way(-sin(A),cos(A),0.));
        B.Rough=.16f;
        B.Dome(Bead.At,Bead.Z,Row.R,1.03*Row.R,6,3,F.Skin.Deep,F.Skin.At(.36+.07*J+Sway(K+7*J,.06)),F.Skin.At(.9+Sway(K+3*J,.1)));
        // Two beads in the second row and two in the third wear the badge.
        if((J==1 && K%5==1) || (J==2 && K%4==2))
        {
            B.Rough=.4f;
            B.Badge(F,[&](double East,double North)->V{return Bead.At+Unit(Bead.Way(East,North,1.))*(1.02*Row.R);},0.,0.,3.1);
        }
    }
    // The snowcap. Where it drips it also comes forward, over the top row of beads.
    static constexpr double Cap[]={0.,10.2,11.2,7.7,0.},Spill[]={0.,.7,.35,0.,0.},Step[]={32.,31.6,33.4,36.8,38.4},Fall[]={0.,.75,.4,0.,0.};
    static constexpr double Drip[]={0.,2.6,.4,4.2,1.,0.,3.4,.6,2.4,.4};
    B.Rough=.66f;
    B.Shell(5,10,true,true,
        [&](int J,int S)->V{return Seat.Ring(Tau*S/10.,Cap[J]*(1.+Sway(S,.04))+Spill[J]*Drip[S],Step[J]-Fall[J]*Drip[S]);},
        [&](int J,int)->C{return Snow.At(.06+.3*J);});
}

// ---- 2 Blossom Wood. TWINHEART CHERRY.
//
// A weeping cherry that leans one way and throws its crown the other. Two hearts
// hang side by side on long stalks in the clear air under the arch.

static FLimb CherryArch()
{
    return Through({{V(-20,4,-Rooting),8.8},{V(-21,3,8),6.9},{V(-29,-3,38),5.6},{V(-22,-5,72),4.8},{V(0,-1,106),4.},
        {V(26,3,127),3.3},{V(50,3,127),2.5},{V(69,0,112),1.7},{V(80,-3,90),.9}},2);
}
constexpr double CherryNode=.69;
// The spur both stalks spring from, just under the top of the arch.
static V CherrySpur(){return CherryArch().Spot(CherryNode)-Lift(4.);}

static void CherryPlant(FClay& B)
{
    const FLimb Arch=CherryArch();
    const C Bark=Ink(0x3c2236),Rind=Ink(0x8f5a6c),Twig=Ink(0xb06f80);
    const C Wine=Ink(0xc42a62,.03f),Rose=Ink(0xf57fa6,.05f),Blush=Ink(0xffb9cd,.06f),Pale=Ink(0xfff3f4,.07f),Husk=Ink(0xb2567a),Pollen=Ink(0xffe28e,.2f);
    const FRamp Bronze=Ramp(0x54283c,0x96484a,0xcb8c58,0xf0dc94);
    B.Rough=.8f;
    B.Draw(Arch,8,Bark,Rind,.15,1.1);
    const FLimb Wands[]={
        Through({{Arch.Spot(.5),2.7},{V(-18,14,121),2.2},{V(-40,30,113),1.7},{V(-55,40,90),1.2},{V(-58,43,64),.7}},2),
        Through({{Arch.Spot(.42),2.7},{V(-28,-22,103),2.2},{V(-42,-38,97),1.7},{V(-50,-47,75),1.2},{V(-51,-49,51),.7}},2),
        Through({{Arch.Spot(.57),2.5},{V(14,-20,128),2.},{V(20,-42,118),1.6},{V(26,-55,94),1.1},{V(27,-58,70),.7}},2),
        Through({{Arch.Spot(.6),2.5},{V(16,20,135),2.},{V(14,42,127),1.6},{V(16,57,105),1.1},{V(17,60,82),.7}},2),
        Through({{Arch.Spot(.5),2.2},{V(-6,-7,125),1.6},{V(-15,-11,141),.7}},2)};
    for(const FLimb& Wand:Wands)B.Draw(Wand,5,Rind,Twig);

    // One flower to a node, turned a little to either side of straight out. It
    // stands square to its twig, so the twig never cuts a petal.
    const V Heart(4,0,0);
    int Flowers=0;
    auto Flower=[&](const FLimb& Limb,double T,double Hand)
    {
        const int Key=Flowers++;
        const V Node=Limb.Spot(T),Run=Limb.Run(T),Way=Unit((Node-Heart)*V(1,1,0),V(1,0,0))+Lift(.35),Out=Unit(Way-Run*(Way|Run));
        const double Turn=Hand*(.85+Sway(Key,.2));
        const bool Rich=Key%3==1;
        B.Bloom(Node,Out*cos(Turn)+(Run^Out)*sin(Turn),10.4+Sway(Key+4,1.2),5,.3,Wine,Rich?Rose:Blush,Rich?Blush:Pale,Husk,Pollen,.7*Key);
    };
    for(int J=0;J<4;++J)
    {
        const FLimb& Wand=Wands[J];
        const int Nodes=J<2?6:5;
        B.Rough=.6f;
        for(int K=0;K<Nodes;++K)Flower(Wand,.24+.7*K/(Nodes-1.),K%2?1.:-1.);
        // The last of each wand is still in bud.
        const V Tip=Wand.Spot(1.),Run=Wand.Run(1.);
        for(int K=0;K<2;++K)B.Bean(Tip-Run*1.5,Unit(Run+Ray(2.1*J+3.1*K)*.55)*(9.-2.*K),2.7-.4*K,4,2,Husk,Wine,Blush,.6);
        B.Rough=.45f;
        for(int K=0;K<2;++K)
        {
            const double T=.17+.42*K;
            const V Grow=Wand.Run(T),Aside=Unit(Lift(1.)^Grow,V(1,0,0))*(K?1.:-1.);
            B.Leaf(Sprig(Wand.Spot(T),(Grow*.5+Aside*.8+Lift(.35))*16.,Lift(1.)+Aside*.3,7.,.12,.16),Inks(Bronze,.55+Sway(3*J+K,.12)));
        }
    }
    B.Rough=.6f;
    Flower(Wands[4],.55,1.);
    Flower(Wands[4],.98,0.);
    for(int K=0;K<4;++K)Flower(Arch,.8+.06*K,K%2?1.:-1.);
    // With the hearts gone the spur still has a flower over it and buds under it.
    Flower(Arch,CherryNode,0.);
    const V Spur=CherrySpur();
    B.Bean(Spur+Lift(5.),Lift(-7.6),2.6,5,2,Rind,Twig,Husk,.6);
    for(int K=0;K<2;++K)B.Bean(Spur+Lift(.5),Unit(Ray(1.4+3.1*K,-.7))*8.,2.3,4,2,Husk,Wine,Rose,.62);
    // Suckers round the foot, wine and bronze.
    B.Rough=.45f;
    for(int K=0;K<5;++K)
    {
        const double A=.5+Tau*K/5.;
        FLeaf Blade=Sprig(V(-20,4,-3)+Ray(A)*5.,Ray(A,.8+Sway(K,.2))*(23.+Sway(K+2,4.)),Lift(1.),12.,.16,.24);
        Blade.Rows=3;
        Blade.Wave=.06;
        B.Leaf(Blade,Inks(Bronze,.34+Sway(K+5,.12)));
    }
}

static void CherryFruit(FClay& B,const FFlavor& F)
{
    const V Spur=CherrySpur();
    // Everything is measured from the spur: the middle of the heart, the way its
    // face turns, and two places its stalk passes through.
    struct FHeart
    {
        V At;
        double Turn;
        V Knee,Neck;
    };
    const FHeart Hearts[]={{V(-11,-20,-55),-.5,V(-6,-12,-13),V(-10,-19,-28)},{V(9,16,-66),.6,V(6,10,-16),V(10,16,-36)}};
    static constexpr double Girth[]={0.,5.2,10.2,14.,16.1,16.8,15.8,13.1,8.9,4.1,0.};
    static constexpr double Rise[]={-17.4,-13.8,-9.,-3.6,2.,7.,11.4,14.2,15.,13.4,11.4};
    for(int J=0;J<2;++J)
    {
        const FHeart& Heart=Hearts[J];
        const FPose Pose(Spur+Heart.At,V(0,0,1),Ray(Heart.Turn));
        // Broad across Y, with a shoulder to each side of the cleft.
        auto Skin=[&](double A,double U)->V
        {
            const double R=Drawn(Girth,U),Wide=FMath::Square(sin(A)),Top=Ease((U-.42)/.4);
            return Pose.In(.86*R*cos(A),R*sin(A),Drawn(Rise,U)+Top*(5.4*Wide-2.6));
        };
        B.Rough=.13f;
        B.Body(11,20,Skin,[&](double A,double U)->C
        {
            const double Glint=Ease(cos(2.*(A-.85)))*Ease(1.-FMath::Abs(U-.68)/.26);
            return F.Skin.At(.1+.5*Ease(1.25*U)+.4*Glint);
        });
        B.Rough=.5f;
        B.Draw(Through({{Spur,1.5},{Spur+Heart.Knee,1.15},{Spur+Heart.Neck,1.1},{Pose.In(0,0,7.),1.3}},2),5,Ink(0x7c2f50),Ink(0xf0a0b4));
        B.Rough=.4f;
        B.Badge(F,Skin,0.,.47,5.8);
        B.Badge(F,Skin,.5*Tau,.47,5.8);
        B.Badge(F,Skin,.25*Tau,.45,4.);
        B.Badge(F,Skin,-.25*Tau,.45,4.);
        // A leaf to each stalk. Both keep below the arch.
        FLeaf Blade=Sprig(Spur,J?V(13,19,-2):V(-16,-16,-1),V(0,0,1),11.,.14,.16);
        Blade.Rows=3;
        Blade.Half=2;
        B.Leaf(Blade,Inks(F.Skin,.55));
    }
    // Their knot is stouter than the spur it closes over.
    B.Rough=.5f;
    B.Bean(Spur+Lift(3.),Lift(-7.4),3.5,5,2,Ink(0x7c2f50),Ink(0xa94c6c),Ink(0xf0a0b4));
}

// ---- 3 Maple Vale. KEYWING PLUM.
//
// A young maple in full autumn. Maples fly their seed on wings, and this one has
// put a plum on each: a pair of them, joined at the hip, rides above the crown
// like a bird that has just come down.

// Y runs from wing tip to wing tip.
static FPose KeySeat(){return FPose(V(2,0,118),V(.1,0,1.));}

// A membrane. Place gives its middle at row J and column S, and inside the rim its
// two faces part by Thick. 4*Rows*Cols triangles.
template<class TPlace,class TTint>
static void Membrane(FClay& B,int Rows,int Cols,double Thick,TPlace Place,TTint Tint)
{
    for(int Sheet=0;Sheet<2;++Sheet)
    {
        const int First=B.Mesh.P.Num(),Index=B.Mesh.I.Num();
        for(int J=0;J<=Rows;++J)for(int S=0;S<=Cols;++S)
        {
            const bool Rim=J==0 || J==Rows || S==0 || S==Cols;
            const V Run=Place(FMath::Min(J+1,Rows),S)-Place(FMath::Max(J-1,0),S);
            const V Across=Place(J,FMath::Min(S+1,Cols))-Place(J,FMath::Max(S-1,0));
            B.Put(Place(J,S)+Unit(Run^Across)*(Rim?0.:Sheet?-Thick:Thick),Tint(J,S));
        }
        for(int J=0;J<Rows;++J)for(int S=0;S<Cols;++S)
        {
            const int Here=First+J*(Cols+1)+S,Next=Here+Cols+1;
            if(Sheet)
            {
                B.Face(Here,Here+1,Next);
                B.Face(Here+1,Next+1,Next);
            }
            else
            {
                B.Face(Here,Next,Here+1);
                B.Face(Here+1,Next,Next+1);
            }
        }
        B.Smooth(First,Index);
    }
}

// A maple leaf, five lobes cut round one hub, on a stalk from Node to Heel. The
// light picks out the tips and leaves the notches dark. 50 triangles.
static void Maple(FClay& B,V Node,V Heel,V Along,V Face,const FRamp& Tone,double Value)
{
    // Down one side: how far along, how far out, how high, how light. The heel is
    // last, and the other side comes back up the same way.
    static constexpr double Cut[][4]={
        {1.,0.,0.,.4},{.7,.162,0.,.12},{.535,.15,0.,0.},{.37,.165,.04,-.18},{.495,.373,0.,.1},{.579,.689,0.,.38},{.31,.537,0.,.08},
        {.085,.34,.04,-.18},{-.016,.46,0.,.06},{-.217,.538,0.,.34},{-.207,.174,0.,-.04},{0.,0.,0.,-.12}};
    constexpr int Heart=int(UE_ARRAY_COUNT(Cut))-1,Points=2*Heart;
    const double Long=Along.Size();
    const V Side=Unit(Face^Along,V(1.,0.,0.)),Up=Unit(Along^Side);
    B.Bean(Node,Heel-Node+Along*.08,.75,3,1,Tone.Deep,Tone.Body,Tone.Body);
    for(int Sheet=0;Sheet<2;++Sheet)
    {
        const bool Under=Sheet==1;
        const int First=B.Mesh.P.Num(),Index=B.Mesh.I.Num();
        B.Put(Heel+Along*.2+Up*(Long*(Under?-.045:.03)),Tone.At(Value-(Under?.24:.06)));
        for(int K=0;K<Points;++K)
        {
            const double* Q=Cut[K<=Heart?K:Points-K];
            const double Hand=K<=Heart?1.:-1.;
            B.Put(Heel+Along*Q[0]+Side*(Long*Q[1]*Hand)+Up*(Long*(Q[2]-.2*(Q[0]*Q[0]+Q[1]*Q[1]))),Tone.At(Value+(Under?.4*Q[3]-.2:Q[3])));
        }
        for(int K=0;K<Points;++K)
        {
            const int Here=First+1+K,Next=First+1+(K+1)%Points;
            if(Under)B.Face(First,Next,Here);
            else B.Face(First,Here,Next);
        }
        B.Smooth(First,Index);
    }
}

static void KeyPlant(FClay& B)
{
    const FPose Seat=KeySeat();
    const C Bark=Ink(0x472235),Rind=Ink(0xa04c4a),Red=Ink(0xdd5a4c);
    const FRamp Tones[]={
        Ramp(0x6d1730,0xc4302a,0xf47a34,0xffd070),Ramp(0x8a3a1c,0xe08a2a,0xf9c04a,0xfff0a8),Ramp(0x4f1636,0x8f2440,0xd9503e,0xf9a566)};
    const FLimb Mast=Through({{V(0,0,-Rooting),5.6},{V(1,1,8),4.6},{V(5,-2,45),3.6},{V(-1,1,85),2.8},{Seat.In(0,0,-1),2.3}},2);
    B.Rough=.78f;
    B.Draw(Mast,6,Bark,Rind);
    // Heading, reach and rise of the five whips round it.
    static constexpr double Whips[][3]={{.35,49,107},{1.6,54,89},{2.8,44,112},{4.,55,85},{5.2,50,99}};
    for(int J=0;J<5;++J)
    {
        const double H=Whips[J][0],Reach=Whips[J][1],Rise=Whips[J][2];
        const FLimb Whip=Through({{Ray(H)*4.-Lift(Rooting),3.8},{Ray(H)*8.+Lift(10),3.1},{Ray(H+.12)*(.34*Reach)+Lift(.5*Rise),2.4},
            {Ray(H-.06)*(.64*Reach)+Lift(.82*Rise),1.7},{Ray(H)*Reach+Lift(.97*Rise),.8}},2);
        B.Rough=.78f;
        B.Draw(Whip,5,Bark,Rind);
        B.Rough=.5f;
        for(int K=0;K<6;++K)
        {
            // Two ranks up the whip, and one leaf straight on from the end. Each
            // tips toward whoever walks by.
            static constexpr double Stops[]={.46,.58,.7,.82,.92,1.};
            const int Key=6*J+K;
            const double A=H+(K==5?0.:K%2?.95:-.95)+Sway(Key,.2);
            const V Node=Whip.Spot(Stops[K]),Heel=Node+Ray(A,K==5?.05:.4)*(K==5?6.:8.);
            const int Turned=(2*J+K)%5==0?1:(J+K)%4==3?2:0;
            Maple(B,Node,Heel,Ray(A,-.42+Sway(Key+3,.14))*(24.5+Sway(Key+7,2.6)),Ray(A,1.8),Tones[Turned],.3+.22*Node.Z/110.+Sway(Key+2,.07));
        }
    }
    // A collar under the pair, and three late leaves low on the mast.
    for(int K=0;K<8;++K)
    {
        const bool Collar=K<5;
        const double A=K*Golden+.4;
        const V Node=Mast.Spot(Collar?.8+.025*K:.3+.07*(K-5)),Heel=Node+Ray(A,.3)*8.;
        Maple(B,Node,Heel,Ray(A,Collar?-.2:-.05)*(Collar?22.:19.),Ray(A,2.2),Tones[Collar?(K%2?1:0):2],.4+Sway(K+40,.08));
    }
    // What the pair sits on: a red wishbone with a gold bud at each end, between two
    // small leaves. It stays when they fly.
    for(const double Hand:{-1.,1.})
    {
        const V End=Seat.In(0,9.*Hand,8.);
        B.Rough=.6f;
        B.Draw(Through({{Seat.In(0,0,-2),2.2},{Seat.In(0,5.*Hand,1.5),1.7},{End,1.2}},2),4,Rind,Red);
        B.Bean(End-Seat.Z*.5,Seat.Way(0,1.6*Hand,5.5),2.1,4,1,Red,Tones[1].Lit,Tones[1].Spark,.45);
        B.Rough=.5f;
        const V Out=Seat.X*Hand;
        Maple(B,Seat.In(0,0,-1),Seat.In(5.*Hand,0,-.5),Out*15.-Lift(3),Seat.Z+Out*.3,Tones[0],.5);
    }
}

static void KeyFruit(FClay& B,const FFlavor& F)
{
    const FPose Seat=KeySeat();
    static constexpr double Girth[]={0.,5.4,9.6,12.1,12.9,12.6,10.9,7.3,0.},Rise[]={-13.4,-12.2,-8.7,-3.6,2.,7.,10.8,13.,13.6};
    for(const double Hand:{-1.,1.})
    {
        const FPose Plum(Seat.In(0,10.8*Hand,15.5),Seat.Way(0,.34*Hand,1.),Seat.X);
        auto Skin=[&](double A,double U)->V{return Plum.Ring(A,Drawn(Girth,U),Drawn(Rise,U));};
        B.Rough=.16f;
        B.Body(9,16,Skin,[&](double A,double U)->C
        {
            const double Glint=Ease(cos(2.*(A-.75)))*Ease(1.-FMath::Abs(U-.7)/.27);
            return F.Skin.At(.1+.48*Ease(1.2*U)+.4*Glint);
        });
        // The wing: a stiff leading edge, and a sail behind it with raised veins.
        auto Lead=[&](double T)->V
        {
            const V A=Seat.In(-1,13.*Hand,25.),D=Seat.In(-2,25.*Hand,51.),E=Seat.In(3,50.*Hand,58.);
            return FMath::Lerp(FMath::Lerp(A,D,T),FMath::Lerp(D,E,T),T);
        };
        auto Trail=[&](double T)->V
        {
            const V A=Seat.In(1,20.*Hand,18.),D=Seat.In(9,43.*Hand,15.),E=Seat.In(4,51.5*Hand,51.);
            return FMath::Lerp(FMath::Lerp(A,D,T),FMath::Lerp(D,E,T),T);
        };
        B.Rough=.3f;
        Membrane(B,7,3,.55,
            [&](int J,int S)->V
            {
                // Odd rows are veins. They run on past the hem and scallop it.
                const double T=J/7.,Across=S/3.*(J%2 && S==3?1.07:1.);
                return FMath::Lerp(Lead(T),Trail(T),Across)+Seat.X*((J%2?1.:-1.)*sin(.5*Tau*S/3.));
            },
            [&](int J,int S)->C{return F.Skin.At(.3+.17*S+(J%2?.2:-.08));});
        B.Draw(Through({{Lead(0.),2.5},{Lead(.33),2.1},{Lead(.67),1.6},{Lead(1.),.9}},2),5,F.Skin.At(.3),F.Skin.At(.95));
        B.Rough=.4f;
        B.Badge(F,Skin,0.,.5,4.9);
        B.Badge(F,Skin,.5*Tau,.5,4.9);
        B.Badge(F,Skin,.25*Tau*Hand,.42,3.7);
    }
    // The dry star of the flower, where the two are joined.
    B.Rough=.6f;
    for(int K=0;K<5;++K)
    {
        const double A=Tau*K/5.+.3;
        FLeaf Sepal=Sprig(Seat.In(0,0,20.5),Seat.Way(5.*cos(A),4.*sin(A),9.5),Seat.Z,3.6);
        Sepal.Rows=1;
        B.Leaf(Sepal,{Ink(0x7a2038),Ink(0xd9503e),Ink(0xd9503e),Ink(0xffc060),Ink(0x7a2038)});
    }
}

// ---- 4 Saffron Dunes. FLAREPEAR.
//
// A prickly pear gone mauve in the sun, sage at the foot and rose at the newest
// pads. Three pads hold up a fruit wrapped in scales like flame, and three more
// have opened a saffron flower with its crimson threads.

struct FPad
{
    // Up through the pad is Z, and X is the way its flat side looks.
    FPose Pose;
    double Tall,Wide,Deep;
    V Skin(double A,double U) const
    {
        static constexpr double Rise[]={0.,.07,.22,.42,.62,.81,.95,1.},Breadth[]={0.,.46,.78,.96,1.,.9,.6,0.},Depth[]={0.,.7,.95,1.,.95,.85,.6,0.};
        return Pose.In(.5*Deep*Drawn(Depth,U)*cos(A),.5*Wide*Drawn(Breadth,U)*sin(A),Tall*Drawn(Rise,U));
    }
    V Out(double A,double U) const
    {
        const V Here=Skin(A,U);
        return Unit((Skin(A+.01,U)-Here)^(Skin(A,U+.01)-Here));
    }
};
// Each pad is grafted on the rim of an earlier one, so none can come adrift.
static TArray<FPad> FlarePads()
{
    struct FGraft
    {
        // Which pad bears it, how far up the rim and on which side.
        int Parent;
        double U,Hand;
        V Up,Face;
        double Tall,Wide,Deep;
    };
    const FGraft Grafts[]={
        {-1,0.,0.,V(.04,-.03,1),V(.955,-.295,0),58.,46.,17.},{0,.72,1.,V(.25,.62,.72),V(.75,-.6,.2),46.,38.,11.5},
        {0,.68,-1.,V(.12,-.72,.68),V(.8,.3,.15),44.,37.,11.5},{0,1.,1.,V(-.1,.08,1),V(.45,.9,0),46.,39.,12.},
        {3,.74,-1.,V(.6,-.25,.76),V(.35,.9,0),36.,31.,10.},{3,1.,1.,V(-.25,.1,.96),V(.9,-.3,.2),38.,32.,10.},
        {1,1.,1.,V(.1,.35,.93),V(.5,.8,-.35),34.,30.,10.},{1,.6,1.,V(.72,.3,.62),V(-.3,.9,-.1),30.,27.,9.},
        {2,1.,1.,V(-.25,-.35,.9),V(.9,-.4,.1),36.,31.,10.},{2,.55,-1.,V(.75,-.45,.48),V(.2,.8,.5),30.,26.,9.},
        {3,.74,1.,V(-.7,.3,.64),V(.4,.9,0),34.,29.,9.5},{0,.4,-1.,V(-.75,-.4,.53),V(-.3,.9,.3),32.,28.,9.}};
    TArray<FPad> Pads;
    for(const FGraft& Graft:Grafts)
    {
        const V Way=Unit(Graft.Up),Foot=Graft.Parent<0?V(0,0,-10):Pads[Graft.Parent].Skin(.25*Tau*Graft.Hand,Graft.U)-Way*4.;
        Pads.Add({FPose(Foot,Way,Graft.Face),Graft.Tall,Graft.Wide,Graft.Deep});
    }
    return Pads;
}
// The three that bear fruit, the highest first. Fruit stands straighter than its pad.
static FPose FlareSeat(const TArray<FPad>& Pads,int K)
{
    static constexpr int Bearers[]={5,4,6};
    const FPad& Pad=Pads[Bearers[K]];
    return FPose(Pad.Skin(0.,1.)-Pad.Pose.Z*1.5,Pad.Pose.Z*.6+Lift(.5),Pad.Pose.X);
}

static void FlarePlant(FClay& B)
{
    const TArray<FPad> Pads=FlarePads();
    const FRamp Old=Ramp(0x39453f,0x6b7d60,0xa7ad7c,0xecd2a4),Young=Ramp(0x5b2c58,0xa65b84,0xdc98a0,0xffdcb6);
    const C Felt=Ink(0xf3e3bd),Thorn=Ink(0xe0a13a),Point=Ink(0xfff2c8);
    static constexpr double Youth[]={0.,.36,.3,.42,.8,.84,.92,1.,.9,.82,1.,.6};
    for(int J=0;J<Pads.Num();++J)
    {
        const FPad& Pad=Pads[J];
        B.Rough=.6f;
        B.Body(8,8,[&](double A,double U)->V{return Pad.Skin(A,U);},[&](double A,double U)->C
        {
            const double Value=.1+.44*U+.32*FMath::Square(FMath::Square(sin(A)));
            return Blend(Old.At(Value),Young.At(Value),Youth[J]);
        });
        // Tufts of felt in a quincunx on both sides, with a gold thorn in each.
        static constexpr double Tufts[][2]={{.55,.5},{-.5,.6},{.05,.78},{0.,.3}};
        for(int K=0;K<(J<4?8:6);++K)
        {
            const int Key=8*J+K;
            const double A=(K%2?.5*Tau:0.)+Tufts[K/2][0],U=Tufts[K/2][1]+Sway(Key,.03);
            const V Foot=Pad.Skin(A,U),Out=Pad.Out(A,U);
            B.Rough=.8f;
            // Set in a little, because a pad is flatter between its corners.
            B.Dome(Foot-Out*.7,Out,2.3,2.3,5,1,Felt,Felt,Felt);
            B.Rough=.45f;
            B.Bean(Foot-Out*.5,Unit(Out+Pad.Pose.Z*.4+Pad.Pose.Y*Sway(Key+3,.45))*(8.+Sway(Key+5,1.6)),.55,3,1,Felt,Thorn,Point,.2);
        }
    }
    // A saffron crocus would know these threads.
    static constexpr int Bearers[]={8,7,10};
    for(int J=0;J<3;++J)
    {
        const FPad& Pad=Pads[Bearers[J]];
        const V Foot=Pad.Skin(0.,1.)-Pad.Pose.Z,Axis=Unit(Pad.Pose.Z*.7+Lift(.4));
        const FPose Pose(Foot,Axis);
        const double R=13.5-1.2*J;
        B.Rough=.5f;
        B.Bloom(Foot,Axis,R,7,.55,Ink(0xd63f22,.05f),Ink(0xff9d1e,.1f),Ink(0xffdc62,.12f),Ink(0xc9602c),Ink(0xffe886,.2f),1.3*J);
        for(int K=0;K<3;++K)
        {
            const double A=Tau*K/3.+J;
            B.Bean(Pose.In(0,0,.3*R),Pose.Way(.62*cos(A),.62*sin(A),1.)*(.8*R),.8,3,1,Ink(0x8e1230),Ink(0xd81f3c,.1f),Ink(0xff5a48,.2f),.75);
        }
    }
    // The cup each fruit leaves behind: a gold star with a coral heart.
    for(int J=0;J<3;++J)
    {
        const FPose Seat=FlareSeat(Pads,J);
        B.Rough=.5f;
        for(int K=0;K<6;++K)
        {
            const double A=Tau*K/6.;
            FLeaf Sepal;
            Sepal.Root=Seat.Ring(A,1.5,.6);
            Sepal.Bend=Seat.Ring(A,10.5,-.8);
            Sepal.Tip=Seat.Ring(A,15.,5.6);
            Sepal.Face=Seat.Z;
            Sepal.Width=9.;
            Sepal.Belly=.55;
            Sepal.Rows=1;
            B.Leaf(Sepal,{Ink(0xe0604a),Ink(0xffd98a,.05f),Ink(0xf2ab3a,.04f),Ink(0xffeeb4,.06f),Ink(0x9a5a3a)});
        }
        B.Rough=.3f;
        B.Dome(Seat.In(0,0,.6),Seat.Z,3.4,2.2,6,1,Ink(0xb8324a),Ink(0xf2705e,.08f),Ink(0xffa488,.12f));
    }
}

static void FlareFruit(FClay& B,const FFlavor& F)
{
    const TArray<FPad> Pads=FlarePads();
    static constexpr double Girth[]={0.,8.8,13.6,15.2,13.6,8.8,0.},Rise[]={0.,2.2,8.8,17.,25.,30.6,32.},Sizes[]={1.1,1.04,1.};
    for(int J=0;J<3;++J)
    {
        const FPose Seat=FlareSeat(Pads,J);
        const double Size=Sizes[J];
        auto Skin=[&](double A,double U)->V{return Seat.Ring(A,Size*Drawn(Girth,U),Size*Drawn(Rise,U));};
        B.Rough=.2f;
        // Turned so that a corner of it, not a flat, lies under each badge.
        B.Body(7,12,[&](double A,double U)->V{return Skin(A+.125*Tau,U);},[&](double,double U)->C{return F.Skin.At(.06+.6*U);});
        // Three whorls of scales, each set in the gaps of the last. They run up the
        // skin, lift off it and burn out pale.
        for(int K=0;K<12;++K)
        {
            // Out and up at the root, the knee and the tip, then the width.
            static constexpr double Whorls[][7]={
                {12.2,7.4,18.4,9.2,21.8,20.,12.},{13.4,15.6,19.6,18.6,20.2,31.,11.},{10.,24.6,14.8,29.6,12.2,43.,8.4}};
            const int Whorl=K/4;
            const double* Q=Whorls[Whorl];
            const double A=.25*Tau*(K+.5*(Whorl%2));
            FLeaf Scale;
            Scale.Root=Seat.Ring(A,Size*Q[0],Size*Q[1]);
            Scale.Bend=Seat.Ring(A,Size*Q[2],Size*Q[3]);
            Scale.Tip=Seat.Ring(A+.12,Size*Q[4],Size*Q[5]);
            Scale.Face=Seat.Way(cos(A),sin(A),-.3);
            Scale.Width=Size*Q[6];
            Scale.Belly=.38;
            Scale.Round=.9;
            Scale.Fold=-.13;
            Scale.Thick=.12;
            Scale.Rows=Whorl<2?2:1;
            B.Rough=.26f;
            B.Leaf(Scale,{F.Skin.At(.2),F.Skin.At(.56),F.Skin.At(.5),F.Skin.Spark,F.Skin.At(.4)});
        }
        B.Rough=.4f;
        for(int K=0;K<4;++K)B.Badge(F,Skin,.25*Tau*(K+.5),.35,4.1*Size);
    }
}

// ---- 5 Goldwind Downs. PINWHEEL MELON.
//
// The wind here only blows one way, along X. Straw and barley stream with it, and
// one stout stem leans into it and holds up a pinwheel of gold sepals. The melon on
// top has grown up turning: its lobes wind round it to a twisted peak.

static FLimb GaleStem()
{
    return Through({{V(-12,0,-Rooting),5.8},{V(-14,0,6),4.9},{V(-23,1,38),4.2},{V(-18,1,74),3.7},{V(1,0,105),3.4}},3);
}
static FPose GaleSeat(){return FPose(GaleStem().Spot(1.),V(.38,.04,1.));}

// An ear of barley on a stalk that nods downwind. 168 triangles.
static void Barley(FClay& B,V Foot,double Tall,const FRamp& Straw)
{
    const FLimb Stalk=Through({{Foot-Lift(Rooting),1.4},{Foot+V(-5,.06*Foot.Y,.5*Tall),1.3},{Foot+V(.13*Tall,.2*Foot.Y,.94*Tall),1.1},
        {Foot+V(.13*Tall+34.,.3*Foot.Y,.92*Tall),.9}},2);
    B.Rough=.6f;
    B.Draw(Stalk,4,Straw.Deep,Straw.Lit);
    for(int K=0;K<10;++K)
    {
        // Two ranks of grain, each with the next one tucked under it. The upper
        // ones carry a long beard.
        const double T=.7+.3*K/9.;
        const V Node=Stalk.Spot(T),Run=Stalk.Run(T),Aside=Unit(Run^Lift(1.),V(0,1,0))*(K%2?1.:-1.),Way=Unit(Run+Aside*.55+Lift(.12));
        B.Bean(Node-Way,Way*(10.-.25*K),2.7-.08*K,4,1,Straw.Body,Straw.Lit,Straw.Spark,.42);
        if(K>3)B.Bean(Node+Way*6.,Unit(Run+Aside*.22+Lift(.03*K))*(27.-.8*K),.45,3,1,Straw.Lit,Straw.Spark,Straw.Spark,.12);
    }
}

static void GalePlant(FClay& B)
{
    const FPose Seat=GaleSeat();
    const FRamp Straw=Ramp(0x7a5120,0xc8912c,0xf3c94f,0xfff1b6),Sedge=Ramp(0x4b5528,0x87903c,0xccc862,0xf6efb4);
    B.Rough=.66f;
    B.Draw(GaleStem(),7,Ink(0x5c4a28),Ink(0xd8a848));
    // Blades. They rise straight and then the wind takes them. Those that would
    // stand in front of the melon are kept short.
    B.Rough=.56f;
    for(int K=0;K<26;++K)
    {
        const double A=K*Golden,R=5.+.5*K,Aside=sin(A);
        const double Tall=60.+40.*FMath::Abs(Aside)+Sway(K,8.),Reach=48.+13.*(K%3)+Sway(K+7,6.);
        const V Foot(R*cos(A)-8.,1.2*R*Aside,-12.);
        FLeaf Blade;
        Blade.Root=Foot;
        Blade.Bend=V(Foot.X-5.,1.5*Foot.Y,1.7*Tall);
        Blade.Tip=V(Foot.X+Reach,2.3*Foot.Y,(.32+.1*(K%4))*Tall);
        // Turned a little to one side or the other, so none is lost edge-on.
        Blade.Face=V(-.4,(K%2?.9:-.9)+.3*Aside,.6);
        Blade.Width=8.4+Sway(K+3,1.6);
        Blade.Belly=.42;
        Blade.Round=.7;
        Blade.Fold=.2;
        Blade.Rows=3;
        B.Leaf(Blade,Inks(K%4==1?Sedge:Straw,.46+Sway(K+11,.14)));
    }
    static constexpr double Ears[][3]={{-18,-30,112},{-4,-44,98},{-26,-16,82},{10,-34,80},{-20,28,117},{-2,42,95},{-28,14,74},{12,36,77}};
    for(const auto& Ear:Ears)Barley(B,V(Ear[0],Ear[1],0),Ear[2],Straw);
    // Poppies in the lee.
    static constexpr double Poppies[][3]={{26,-24,50},{34,14,42},{-30,-34,58}};
    for(int K=0;K<3;++K)
    {
        const V Foot(Poppies[K][0],Poppies[K][1],0);
        const double Tall=Poppies[K][2];
        const FLimb Stalk=Through({{Foot-Lift(Rooting),1.1},{Foot+V(-3,0,.6*Tall),1.},{Foot+V(7,0,Tall),.9}},2);
        B.Rough=.6f;
        B.Draw(Stalk,3,Sedge.Deep,Sedge.Lit);
        B.Bloom(Stalk.Spot(1.),V(.5,Sway(K,.3),1.),10.6-.9*K,5,.46,Ink(0x351430),Ink(0xe8402a,.06f),Ink(0xff7a48,.08f),Ink(0xb22c2a),Ink(0xf6d684,.1f),K);
    }
    // The pinwheel. Each sail starts under the last one and ends over the next.
    B.Rough=.42f;
    for(int K=0;K<8;++K)
    {
        const double A=Tau*K/8.;
        FLeaf Sail;
        Sail.Root=Seat.Ring(A,3.,.4);
        Sail.Bend=Seat.Ring(A+.36,16.5,-2.6);
        Sail.Tip=Seat.Ring(A+1.,27.,6.);
        Sail.Face=Seat.Way(.42*sin(A+.5),-.42*cos(A+.5),1.);
        Sail.Width=14.5;
        Sail.Belly=.6;
        Sail.Round=.62;
        Sail.Fold=.1;
        Sail.Rows=3;
        B.Leaf(Sail,K%2?FLeafInk{Ink(0xc2452c),Ink(0xfff4cc,.05f),Ink(0xfbe3a4,.04f),Ink(0xfffaea,.06f),Ink(0xa8743a)}:
            FLeafInk{Ink(0xc2452c),Ink(0xffe08a,.05f),Ink(0xf2b13a,.04f),Ink(0xffe9a8,.06f),Ink(0x96602c)});
    }
    B.Rough=.6f;
    B.Dome(Seat.In(0,0,.2),Seat.Z,6.4,3.6,9,2,Ink(0x6e2a26),Ink(0xb4502e),Ink(0xf0a848));
    for(int K=0;K<7;++K)B.Dome(Seat.Ring(Tau*K/7.+.2,3.9,2.4),Seat.Way(.4*cos(Tau*K/7.+.2),.4*sin(Tau*K/7.+.2),1.),1.1,2.2,5,1,Ink(0xc88a30),Ink(0xffd873),Ink(0xfff0b8,.1f));
}

static void GaleFruit(FClay& B,const FFlavor& F)
{
    const FPose Seat=GaleSeat();
    static constexpr double Girth[]={0.,9.,15.8,19.8,21.,20.,16.8,11.6,6.6,3.4,0.},Rise[]={1.6,2.7,6.4,12.,18.4,24.8,30.2,33.8,36.6,40.8,44.4};
    // How far a lobe has turned by the time it gets to U.
    auto Twist=[](double U)->double{return 1.3*U+1.9*U*U*U;};
    auto Skin=[&](double A,double U)->V
    {
        const double Seam=.5-.5*cos(8.*(A-Twist(U)));
        return Seat.Ring(A,Drawn(Girth,U)*(1.-.15*Seam),Drawn(Rise,U));
    };
    // The mesh turns with the lobes, so crest and seam stay sharp all the way up.
    // Every other lobe is pale.
    B.Rough=.22f;
    B.Body(11,32,[&](double A,double U)->V{return Skin(A+Twist(U),U);},[&](double A,double U)->C
    {
        return F.Skin.At(.24+.3*Ease(1.2*U)+.16*cos(8.*A)+.2*cos(4.*A));
    });
    B.Rough=.36f;
    for(int K=0;K<5;++K)
    {
        const double A=Tau*K/5.;
        FLeaf Fin;
        Fin.Root=Seat.Ring(A,5.,34.4);
        Fin.Bend=Seat.Ring(A+.5,13.5,37.);
        Fin.Tip=Seat.Ring(A+1.15,19.5,45.);
        Fin.Face=Seat.Way(.4*sin(A+.5),-.4*cos(A+.5),1.);
        Fin.Width=9.;
        Fin.Belly=.55;
        Fin.Round=.7;
        B.Leaf(Fin,{F.Skin.At(.3),F.Skin.At(.98),F.Skin.At(.72),F.Skin.Spark,F.Skin.At(.42)});
    }
    B.Rough=.6f;
    B.Draw(Through({{Seat.In(0,0,41.5),2.2},{Seat.In(2,0,48),1.8},{Seat.In(8.5,1,51.5),1.4},{Seat.In(13.5,1,48),1.},{Seat.In(11,0,44.5),.6}},2),5,Ink(0x8c6a2c),Ink(0xf6dc8c));
    // A badge on each of the dark lobes, upright although the lobe is not.
    B.Rough=.4f;
    for(int K=0;K<4;++K)B.Badge(F,Skin,.125*Tau*(2*K+1)+Twist(.43),.43,5.);
}

// ---- 6 Mirror Flats. GEODE POMEGRANATE.
//
// Nothing on the salt casts much colour, so this does: glasswort in fat beads, teal
// where it stands in brine and coral where the sun has dried it, among cubes of
// halite. Its pomegranate has split three ways and is full of cut stones.

static FLimb SaltStem()
{
    return Through({{V(0,0,-Rooting),7.4},{V(2,1,12),6.4},{V(-4,2,45),5.4},{V(2,-1,76),4.7},{V(0,0,104),4.7}},3);
}
static FPose SaltSeat(){return FPose(SaltStem().Spot(1.),V(.04,-.06,1.));}

// Every bead is three joints of its limb: a pinch and the two ends of a swelling.
static void Beaded(FClay& B,const FLimb& Limb,int Sides,const FRamp& Tone,double From,double To)
{
    const int Last=Limb.Last();
    B.Wrap(Limb,Sides,.5,
        [&](double T,int)->double
        {
            static constexpr double Swelling[]={.62,1.1,1.};
            return Swelling[int(T*Last+.5)%3];
        },
        [&](double T,int)->C{return Tone.At(FMath::Lerp(From,To,T))*float(int(T*Last+.5)%3?1.:.64);});
}
// A cube of salt with flat faces, the upper ones brighter. 12 triangles.
static void Halite(FClay& B,const FPose& Pose,double Half,const FRamp& Salt)
{
    const V Axes[]={Pose.X,Pose.Y,Pose.Z};
    for(int K=0;K<6;++K)
    {
        const V Out=Axes[K%3]*(K<3?1.:-1.),East=Axes[(K+1)%3],North=Out^East;
        const int First=B.Mesh.P.Num(),Index=B.Mesh.I.Num();
        for(int S=0;S<4;++S)
        {
            const V Corner=Out+East*(S==1 || S==2?1.:-1.)+North*(S>1?1.:-1.);
            B.Put(Pose.At+Corner*Half,Salt.At(.42+.2*Out.Z+.2*Corner.Z));
        }
        B.Face(First,First+1,First+2);
        B.Face(First,First+2,First+3);
        B.Smooth(First,Index);
    }
}
// A cut stone from At to At+Along, every facet flat. 2*Sides triangles.
static void Gem(FClay& B,V At,V Along,double R,int Sides,double Turn,C Low,C Mid,C High)
{
    const FPose Pose(At,Along);
    const double Belt=.56*Along.Size();
    for(int S=0;S<2*Sides;++S)
    {
        const int K=S/2;
        const V East=Pose.Ring(Turn+Tau*K/Sides,R,Belt),West=Pose.Ring(Turn+Tau*(K+1)/Sides,R,Belt);
        const C Tint=Mid*float(K%2?1.:.8);
        const int First=B.Mesh.P.Num(),Index=B.Mesh.I.Num();
        B.Put(S%2?West:East,Tint);
        B.Put(S%2?East:West,Tint);
        B.Put(S%2?At:At+Along,S%2?Low:High);
        B.Face(First,First+1,First+2);
        B.Smooth(First,Index);
    }
}

static void SaltPlant(FClay& B)
{
    const FPose Seat=SaltSeat();
    const FRamp Wort=Ramp(0x1b5a68,0xb03f6b,0xf0716c,0xffe6d4,.06f),Salt=Ramp(0xa995c6,0xe2cfe2,0xfff2ee,0xffffff,.05f),Rosy=Ramp(0xb0688c,0xf0a6a8,0xffd9d0,0xffffff,.08f);
    B.Rough=.4f;
    Beaded(B,SaltStem(),7,Wort,.02,.72);
    // Heading, reach and height of the arms.
    static constexpr double Arms[][3]={{.3,70,101},{1.35,58,113},{2.3,74,92},{3.5,62,109},{4.5,72,86},{5.45,59,98}};
    for(int J=0;J<6;++J)
    {
        const double H=Arms[J][0],Reach=Arms[J][1],Tall=Arms[J][2];
        const FLimb Arm=Through({{Ray(H)*6.-Lift(Rooting),5.8},{Ray(H)*(.26*Reach+4.)+Lift(.2*Tall),5.2},{Ray(H+.16)*(.76*Reach)+Lift(.52*Tall),4.4},{Ray(H)*Reach+Lift(Tall),3.5}},4);
        B.Rough=.4f;
        Beaded(B,Arm,6,Wort,.02,.98);
        for(int K=0;K<2;++K)
        {
            // Fingers spring from a pinch and turn up to the light.
            const double T=K?.75:.5,Long=(K?25.:34.)+Sway(2*J+K,2.5);
            const V Node=Arm.Spot(T),Out=Ray(H+(K?-1.1:1.05));
            Beaded(B,Through({{Node,3.2},{Node+Out*11.+Lift(.3*Long),3.1},{Node+Out*14.+Lift(Long),2.3}},3),5,Wort,.9*T,1.);
        }
        if(J%2)continue;
        B.Rough=.2f;
        Halite(B,FPose(Arm.Spot(.25)+Ray(H+1.2)*4.5,V(.3,Sway(J,.5),1.),Ray(J)),3.4,Rosy);
    }
    for(int K=0;K<4;++K)
    {
        // Seedlings, still mostly teal, where there is room between the arms.
        static constexpr double Gaps[]={.82,2.9,4.,6.};
        const V Out=Ray(Gaps[K]);
        B.Rough=.4f;
        Beaded(B,Through({{Out*19.-Lift(12),3.4},{Out*23.+Lift(9),3.3},{Out*27.+Lift(26.+Sway(K,5.)),2.3}},3),5,Wort,.0,.62);
    }
    // The salt, in cubes, as it grows. Each is sunk by a third.
    B.Rough=.2f;
    for(int K=0;K<14;++K)
    {
        const double Half=8.4-.38*K+Sway(K,1.);
        Halite(B,FPose(Ray(K*Golden+.5)*(11.+2.1*K)+Lift(.35*Half),V(Sway(K,.4),Sway(K+5,.4),1.),Ray(1.9*K)),Half,K%3==1?Rosy:Salt);
    }
    // A cup of clear petals. Emptied, it still holds a few crystals of its own.
    B.Rough=.24f;
    for(int K=0;K<6;++K)
    {
        const double A=Tau*K/6.+.4;
        FLeaf Petal;
        Petal.Root=Seat.Ring(A,2.,-1.);
        Petal.Bend=Seat.Ring(A,14.5,-2.4);
        Petal.Tip=Seat.Ring(A,23.,10.);
        Petal.Face=Seat.Z;
        Petal.Width=14.;
        Petal.Belly=.62;
        Petal.Round=.85;
        Petal.Thick=.13;
        B.Leaf(Petal,{Ink(0xd24a68),Ink(0xfff4ee,.08f),Ink(0xffc9c0,.05f),Ink(0xffffff,.12f),Ink(0xb85a78)});
    }
    B.Dome(Seat.In(0,0,-.6),Seat.Z,6.8,3.2,8,2,Ink(0xb8406a),Ink(0xf0807c,.05f),Ink(0xffc4b8,.1f));
    const FRamp Bright=Ramp(0xf0889a,0xffc4bc,0xfff0e8,0xffffff,.4f);
    for(int K=0;K<6;++K)
        Halite(B,FPose(K?Seat.Ring(1.26*K,4.4,2.5):Seat.In(0,0,3.6),Seat.Way(.5*cos(1.26*K),.5*sin(1.26*K),1.),Ray(2.2*K)),K?1.7+.2*(K%3):2.7,Bright);
}

static void SaltFruit(FClay& B,const FFlavor& F)
{
    const FPose Seat=SaltSeat();
    constexpr double Third=Tau/3.;
    static constexpr double Girth[]={0.,8.6,14.8,18.6,20.6,21.4,21.2,19.8,17.,12.6,8.,0.},Rise[]={1.4,2.2,5.,9.2,14.6,20.4,26.2,31.2,35.,37.6,38.8,38.6};
    auto Skin=[&](double A,double U)->V{return Seat.Ring(A,Drawn(Girth,U),Drawn(Rise,U));};
    // How far the rind has drawn back to each side of a split.
    auto Split=[](double U)->double{return U<.2 || U>.86?0.:.5*pow(FMath::Max(0.,sin(.5*Tau*(U-.2)/.66)),.7);};
    B.Rough=.26f;
    B.Shell(12,30,true,true,
        [&](int J,int S)->V
        {
            // Ten corners to a third, laid out from the middle of the split: the
            // bed, its edge, the wall, the lip and the rind. Then back again.
            const double U=J/11.,Open=Split(U),Wide=FMath::Max(Open,.12),Lip=Wide+.07;
            const double Turns[]={0.,.6*Wide,.98*Wide,Lip,.5*Lip+.25*Third,.5*Third};
            static constexpr double Cut[]={1.,.88,.34,-.07,0.,0.};
            const int K=S%10,Slot=K<6?K:10-K;
            const double A=Third*(S/10)+(K<6?Turns[Slot]:Third-Turns[Slot]);
            return Seat.Ring(A,Drawn(Girth,U)-6.4*Cut[Slot]*Ease(Open/.36),Drawn(Rise,U));
        },
        [&](int J,int S)->C
        {
            const double U=J/11.;
            const int K=S%10,Slot=K<6?K:10-K;
            const C Rind=F.Skin.At(.1+.52*Ease(1.2*U)+(Slot==5?0.:.07));
            return Slot>3?Rind:Blend(Rind,Slot<2?F.Skin.At(.12):Slot==2?F.Mark:F.Skin.Spark,Ease(Split(U)/.2));
        });
    // Nine stones to a split. They stand on the bed and just clear the rind.
    static constexpr double Seeds[][2]={{.31,0.},{.41,-.52},{.41,.52},{.52,-.66},{.52,0.},{.52,.66},{.63,-.52},{.63,.52},{.74,0.}};
    B.Rough=.1f;
    for(int K=0;K<27;++K)
    {
        const double U=Seeds[K%9][0],A=Third*(K/9)+Seeds[K%9][1]*Split(U);
        const V Top=Skin(A,U),Way=Unit(Top-Seat.In(0,0,20));
        Gem(B,Top-Way*7.2,Way*(8.+Sway(K,.5)),3.4,5,1.3*K,F.Skin.At(.3),F.Skin.At(.86),F.Core);
    }
    // The crown.
    B.Rough=.28f;
    for(int K=0;K<6;++K)
    {
        const double A=Tau*K/6.;
        FLeaf Point;
        Point.Root=Seat.Ring(A,6.2,36.6);
        Point.Bend=Seat.Ring(A,6.4,45.);
        Point.Tip=Seat.Ring(A,13.,50.);
        Point.Face=Seat.Way(cos(A),sin(A),0.);
        Point.Width=8.4;
        Point.Belly=.36;
        Point.Round=.9;
        Point.Fold=-.16;
        Point.Thick=.14;
        B.Leaf(Point,{F.Skin.At(.5),F.Skin.At(.62),F.Skin.At(.5),F.Skin.Spark,F.Skin.At(.8)});
    }
    B.Dome(Seat.In(0,0,38),Seat.Z,3.6,5.5,6,2,F.Skin.At(.5),F.Skin.Spark,F.Core);
    B.Rough=.4f;
    for(int K=0;K<3;++K)B.Badge(F,Skin,Third*(K+.5),.5,4.9);
}

// ---- 7 Moonlit Marsh. MOONCRADLE.
//
// A violet crook rises out of the lily pads and curls over at the top. Three moons
// hang from it, each a crescent with light in its horns, and every one is turned
// another way, so there is a new moon from any side.

static FLimb MoonCrook()
{
    return Through({{V(-10,0,-Rooting),6.4},{V(-12,1,8),5.1},{V(-22,3,50),4.2},{V(-20,2,96),3.6},{V(0,0,136),3.1},
        {V(26,-2,142),2.6},{V(44,-2,122),2.1},{V(42,-1,102),1.6},{V(32,0,96),1.2},{V(26,0,103),.8}},2);
}
// A peg on the crook. Its end is where a moon is tied.
static FLimb MoonPeg(int K)
{
    static constexpr double Nodes[]={.45,.54,.665};
    const V Reach[][2]={{V(-1,-14,3),V(3,-25,-5)},{V(-3,13,4),V(-1,26,-7)},{V(9,-1,-1),V(15,-1,-10)}};
    const V Node=MoonCrook().Spot(Nodes[K]);
    return Through({{Node,1.9},{Node+Reach[K][0],1.7},{Node+Reach[K][1],1.3}},2);
}

// A lily pad, slit to the heart, with its hem turned up. 112 triangles.
static void Lily(FClay& B,const FPose& Pose,double R)
{
    const FRamp Violet=Ramp(0x2b2766,0x5546ae,0x9a7fe0,0xe8d2ff);
    const C Under=Ink(0x5e2c70),Belly=Ink(0x9a4a98),Hem=Ink(0xffc9f0,.3f);
    B.Rough=.44f;
    B.Shell(6,14,true,true,
        [&](int J,int S)->V
        {
            // Out along the underside, round the hem and back in over the top.
            static constexpr double Out[]={0.,.84,1.,.93,.5,0.},Up[]={-.16,-.09,.1,.03,-.03,-.01},Slit[]={1.,.5,.5,.47,.6,1.};
            const double Wave=J==2 || J==3?Sway(S,.03):0.;
            return Pose.Ring(Tau*S/14.,R*Out[J]*(S==0?Slit[J]:1.+Wave),R*(Up[J]+Wave));
        },
        [&](int J,int S)->C
        {
            // Pale veins run to every other corner.
            const bool Vein=S%2==1;
            return J==0?Under:J==1?Belly:J==2?Hem:Violet.At(J==3?(Vein?.72:.54):J==4?(Vein?.5:.24):.84);
        });
}

static void MoonPlant(FClay& B)
{
    const FLimb Crook=MoonCrook();
    const FRamp Fen=Ramp(0x35265e,0x74489a,0xc289d0,0xffe2f6);
    const C Plum=Ink(0x3d2260),Lilac=Ink(0xb48ae0,.06f),Pearl=Ink(0xfff0d8,.6f),Peach=Ink(0xffd3a0,.45f);
    B.Rough=.6f;
    B.Draw(Crook,8,Plum,Lilac,.1,2.4);
    // A bead of dew at the very end of the curl.
    B.Rough=.14f;
    B.Bean(Crook.Spot(1.)-Lift(1.6),Lift(5.6),2.8,6,2,Peach,Pearl,Pearl);
    // Each peg keeps a little bell of sepals, with a light in it when the moon is gone.
    for(int J=0;J<3;++J)
    {
        const FLimb Peg=MoonPeg(J);
        const V End=Peg.Spot(1.);
        B.Rough=.6f;
        B.Draw(Peg,5,Ink(0x7450b4),Lilac);
        for(int K=0;K<5;++K)
        {
            const V Out=Ray(Tau*K/5.+J);
            FLeaf Sepal;
            Sepal.Root=End+Lift(.7);
            Sepal.Bend=End+Out*6.6+Lift(2.4);
            Sepal.Tip=End+Out*7.4-Lift(7.);
            Sepal.Face=Out+Lift(.8);
            Sepal.Width=6.2;
            Sepal.Belly=.56;
            Sepal.Fold=-.16;
            Sepal.Rows=1;
            B.Leaf(Sepal,{Lilac,Ink(0xf2d4ff,.06f),Ink(0xc79ae6),Ink(0xffe6fa,.12f),Ink(0x8a4f9e)});
        }
        B.Rough=.2f;
        B.Bean(End-Lift(.5),Lift(-5.),1.7,4,2,Lilac,Pearl,Pearl,.6);
    }
    // Where each pad lies, how wide it is, and which of them have flowered.
    static constexpr double Pads[][4]={{-50,24,62,27},{-38,-36,46,25},{28,44,40,26},{18,-48,30,23},{54,-22,24,20},{-62,-12,28,20}};
    for(int J=0;J<6;++J)
    {
        const V At(Pads[J][0],Pads[J][1],Pads[J][2]),Flat(At.X,At.Y,0);
        const double R=Pads[J][3];
        const FPose Pose(At,Lift(1.)+Flat*.0035+Ray(2.*J)*.08,Flat);
        B.Rough=.6f;
        B.Draw(Through({{Flat*.28-Lift(Rooting),2.4},{Flat*.56+Lift(.5*At.Z),1.9},{Pose.In(0,0,-.09*R),1.6}},2),5,Plum,Fen.Lit);
        Lily(B,Pose,R);
        if(J%2==0)continue;
        B.Rough=.5f;
        B.Bloom(Pose.In(0,0,-.08*R),Pose.Z,13.-.8*J,J==5?6:8,.5,Ink(0xf2b04a,.1f),Ink(0xffcdea,.08f),Ink(0xfff4fc,.12f),Ink(0xb468ac),Ink(0xffe9a0,.35f),J);
    }
    // Bulrushes in the gaps between the pads.
    static constexpr double Rushes[][4]={{-30,-6,112,-6},{-6,31,94,-9},{-23,15,86,-8},{-13,-22,68,-5}};
    for(int J=0;J<4;++J)
    {
        const V Foot(Rushes[J][0],Rushes[J][1],0);
        const double Tall=Rushes[J][2],Lean=Rushes[J][3];
        const FLimb Stalk=Through({{Foot-Lift(Rooting),1.6},{Foot+V(.2*Lean,0,.5*Tall),1.4},{Foot+V(Lean,.3*Lean,Tall-24.),1.2}},2);
        const V End=Stalk.Spot(1.),Run=Stalk.Run(1.);
        B.Rough=.8f;
        B.Draw(Stalk,4,Fen.Deep,Fen.Lit);
        B.Bean(End-Run*2.,Run*25.,3.9,7,3,Ink(0x3e2030),Ink(0x9c5348),Ink(0xe8b48c));
        B.Bean(End+Run*20.,Run*13.,1.,3,1,Ink(0xe8b48c),Ink(0xffe2b8),Ink(0xffe2b8),.2);
        B.Rough=.5f;
        for(int K=0;K<2;++K)
        {
            const double A=2.4*J+(K?3.4:.6),Long=.52*Tall;
            FLeaf Blade;
            Blade.Root=Foot-Lift(6.);
            Blade.Bend=Foot+Ray(A)*7.+Lift(1.25*Long);
            Blade.Tip=Foot+Ray(A)*(20.+4.*K)+Lift((K?.7:1.)*Long);
            Blade.Face=Ray(A,.6);
            Blade.Width=6.4;
            Blade.Belly=.4;
            Blade.Fold=.22;
            Blade.Rows=3;
            B.Leaf(Blade,Inks(Fen,.4+Sway(2*J+K,.12)));
        }
    }
    // Buttons that glow underneath, and fen grass round the foot of it all.
    static constexpr double Buttons[][4]={{8,-14,15,9},{20,2,11,7},{2,14,20,8},{-34,-16,12,7.5},{36,16,9,6}};
    for(int J=0;J<5;++J)
    {
        const V Foot(Buttons[J][0],Buttons[J][1],0);
        const double Tall=Buttons[J][2],R=Buttons[J][3];
        const FPose Cap(Foot+Lift(Tall),V(Sway(J,.18),Sway(J+4,.18),1.));
        B.Rough=.4f;
        B.Bean(Foot-Lift(8.),Lift(Tall+10.),.27*R,4,1,Ink(0x9c7cc4),Ink(0xf0dcf0),Peach,.4);
        B.Shell(4,9,true,true,
            [&](int Row,int S)->V
            {
                static constexpr double Out[]={0.,1.,.74,0.},Up[]={.06,-.06,.5,.8};
                return Cap.Ring(Tau*S/9.,R*Out[Row],R*Up[Row]);
            },
            [&](int Row,int)->C{return Row==0?Peach:Row==1?Ink(0xffecd8,.3f):Row==2?Ink(0xd070b8,.05f):Ink(0x7c3f9c);});
    }
    B.Rough=.55f;
    for(int K=0;K<8;++K)
    {
        const double A=K*Golden+.4;
        B.Leaf(Sprig(V(-8,0,-8)+Ray(A)*(9.+1.6*K),Ray(A,.8+Sway(K,.2))*(32.+Sway(K+4,6.)),Lift(1.),7.4,.14,.22),Inks(Fen,.36+Sway(K+9,.14)));
    }
}

static void MoonFruit(FClay& B,const FFlavor& F)
{
    // How far a moon hangs below its peg, the way it opens, how it leans, its size.
    struct FMoon
    {
        double Drop,Turn,Lean,R;
    };
    static constexpr FMoon Moons[]={{11.,-.2,.3,20.},{24.,3.5,-.15,18.6},{9.,1.9,.2,17.6}};
    for(int J=0;J<3;++J)
    {
        const FMoon& Moon=Moons[J];
        const V Tie=MoonPeg(J).Spot(1.),Top=Tie-Lift(Moon.Drop);
        const FPose Pose(Top-Lift(Moon.R-2.),V(0,0,1),Ray(Moon.Turn));
        // U runs from the low horn, round the back, to the high one, and A turns
        // about the flesh from its outer edge. The outer edge is a true circle.
        auto Skin=[&](double A,double U)->V
        {
            const double Dial=Moon.Lean+Tau*(.86-.72*U),R=.38*Moon.R*pow(FMath::Max(0.,sin(.5*Tau*FMath::Clamp(U,0.,1.))),.8);
            return Pose.At+(Pose.X*cos(Dial)+Pose.Z*sin(Dial))*(Moon.R-R+R*cos(A))-Pose.Y*(.84*R*sin(A));
        };
        B.Rough=.18f;
        B.Body(13,12,Skin,[&](double A,double U)->C
        {
            // Pale along the hollow, and alight in both horns.
            const double Horn=1.-sin(.5*Tau*FMath::Clamp(U,0.,1.)),Hollow=.5-.5*cos(A);
            return Blend(F.Skin.At(.2+.5*Hollow+.3*Horn),F.Core,Ease((Horn-.45)/.55));
        });
        B.Rough=.4f;
        B.Badge(F,Skin,.25*Tau,.5,4.7);
        B.Badge(F,Skin,-.25*Tau,.5,4.7);
        // Its stalk and four sepals, and a drop about to fall from the low horn.
        B.Rough=.55f;
        B.Draw(Through({{Tie+Lift(1.2),1.3},{FMath::Lerp(Tie,Top,.5)+Pose.X*1.4,1.15},{Top-Lift(1.6),1.7}},2),5,Ink(0xb48ae0,.06f),Ink(0x8a4f9e));
        for(int K=0;K<4;++K)
        {
            const double A=.25*Tau*(K+.5);
            FLeaf Sepal=Sprig(Top+Lift(2.4),Pose.Way(cos(A),.9*sin(A),-.34)*9.5,Pose.Z,5.6,.2,.12);
            Sepal.Rows=1;
            B.Leaf(Sepal,{Ink(0x8a4f9e),Ink(0xe4bcf4,.05f),Ink(0xb984d8),Ink(0xffe6fa,.1f),Ink(0x6e3c8a)});
        }
        B.Rough=.12f;
        B.Bean(Skin(0.,.015)+Lift(.8),Lift(-6.),1.5,4,2,F.Skin.Spark,F.Core,F.Core,.66);
    }
}

using FPlant=void(*)(FClay&);
using FFruit=void(*)(FClay&,const FFlavor&);
struct FSpecies
{
    FPlant Plant;
    FFruit Fruit;
};
// In ENightRegion order.
static constexpr FSpecies Species[]={
    {KettlePlant,KettleFruit},{RimePlant,RimeFruit},{CherryPlant,CherryFruit},{KeyPlant,KeyFruit},
    {FlarePlant,FlareFruit},{GalePlant,GaleFruit},{SaltPlant,SaltFruit},{MoonPlant,MoonFruit}};
}

void Build(Reef::FReefMesh& Mesh,int Region,int Part)
{
    if(Region<0 || Region>=int(UE_ARRAY_COUNT(Orchard::Species)) || Part<0 || Part>3)return;
    Orchard::FClay Clay(Mesh);
    if(Part==0)Orchard::Species[Region].Plant(Clay);
    else Orchard::Species[Region].Fruit(Clay,Orchard::Flavor(Part));
}
}
