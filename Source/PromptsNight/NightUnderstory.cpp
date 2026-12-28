#include "NightUnderstory.h"

namespace ShoalArt
{
namespace Understory
{
// Named one by one: other files in a unity build alias V at global scope.
using Reef::V;
using Reef::C;
using Reef::Dye;
using Reef::FPaint;
using Reef::FReefMesh;

constexpr double Tau=UE_DOUBLE_TWO_PI;
constexpr double Golden=2.399963229728653;
// M_Wind lowers distant foliage by UV0.X centimetres. The surplus still
// hides an instance planted at 1.8 times its modelled size.
constexpr double Burial=1.8;

static C Tone(uint32 Hex,float Glow=0.f){return Dye(Hex,Glow);}
static C Mix(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
static V Ray(double A){return V(cos(A),sin(A),0);}
static V Lift(double Z){return V(0,0,Z);}
static V Across(V Axis)
{
    return (Axis^(FMath::Abs(Axis.Z)<.9?V::UpVector:V::ForwardVector)).GetSafeNormal();
}
// Stems stay planted and swing from their upper half.
static double Bend(double T){return pow(FMath::Clamp(T,0.,1.),1.8);}

// A quadratic arc: the root it grows from, a shoulder it springs towards and
// its tip. Side is level and square to its run, and Cuts is how many straight
// pieces draw it.
struct FArc
{
    V Root,Shoulder,Tip,Side;
    int Cuts=2;
    V At(double T) const {return FMath::Lerp(FMath::Lerp(Root,Shoulder,T),FMath::Lerp(Shoulder,Tip,T),T);}
    V Along(double T) const {return FMath::Lerp(Shoulder-Root,Tip-Shoulder,T).GetSafeNormal();}
    V Face(double T) const {return Along(T)^Side;}
    // Its heading over the ground, which a curled arc changes as it goes.
    double Bearing(double T) const {const V D=Along(T);return atan2(D.Y,D.X);}
    // A point on the pieces as drawn, so leaves and grains sit on their stalk.
    V On(double T) const
    {
        const int K=FMath::Clamp(int(T*Cuts),0,Cuts-1);
        return FMath::Lerp(At(double(K)/Cuts),At((K+1.)/Cuts),T*Cuts-K);
    }
};
// Rise is the height of the shoulder and the tip hangs Drop below it. Curl
// carries the tip sideways by that share of its reach, so the arc bends when
// seen from above too. The buried root lies on the line from the shoulder down
// through the foot, so a leaning blade leaves the ground where it was planted.
static FArc Arch(V Foot,double Heading,double Reach,double Rise,double Drop,double Root=15.,double Spring=.38,int Cuts=2,
                 double Curl=0.)
{
    const V D=Ray(Heading),Climb=D*(Reach*Spring)+Lift(Rise);
    return {Foot-Climb*(Root/Rise),Foot+Climb,Foot+(D+Ray(Heading+Tau*.25)*Curl)*Reach+Lift(Rise-Drop),
        Ray(Heading+Tau*.25+atan(Curl)),Cuts};
}
// A stalk that keeps climbing to its head.
static FArc Upright(V Foot,double Heading,double Reach,double Height,int Cuts=2,double Curl=0.)
{
    return Arch(Foot,Heading,Reach,.6*Height,-.4*Height,15.,.22,Cuts,Curl);
}

struct FBand{double Up,Girth; C Tint; double Sway;};
// A leaf is widest at its Belly. Shoulders counts the corners down each edge and
// Joints the bends in its rib. A long arch needs as many of one as of the other.
struct FFoil{double Width,Belly,Fold; C Low,High,Rim; int Shoulders=2,Joints=2;};
// A blade's colours: the foot that melts into the soil, the body, the lit end
// and the bleached tip that about one blade in seven wears.
struct FHue
{
    C Foot,Body,Tip,Kiss;
    C At(double T) const {return T<.5?Mix(Foot,Body,2.*T):Mix(Body,Tip,2.*T-1.);}
};
// Spill is how far a skirt blade reaches and Droop how far it falls, both per
// unit of height. Bent is the share of blades that arch in three pieces.
struct FSward{FHue Hue; double Tall,Width,Spill,Droop,Flex; double Bent=.25;};

// The wind blows along +X. Nothing here is built round a centre: growth streams
// to one side, bends as it goes and stands at uneven gaps. A patch then looks
// different at every yaw, from the air as well as from the path.
struct FBed
{
    FReefMesh& Mesh;
    FRandomStream Rng;
    // Every other patch lays out its loose pieces in mirror image.
    double Flip;
    FBed(FReefMesh& In,int Seed):Mesh(In),Rng(Seed),Flip(Seed%2?1.:-1.){}
    double Vary(double A,double B){return FMath::Lerp(A,B,double(Rng.FRand()));}

    int Put(V At,V Normal,C Tint,double Sway)
    {
        Mesh.Vertex(At,Normal.GetSafeNormal(),FPaint(Tint,0.f,float(Sway)));
        return Mesh.P.Num()-1;
    }
    // Reef triangles run clockwise seen from outside. The authored normals
    // decide which side that is, so winding and shading always agree. Where the
    // light rolls far over a leaf, Way names the side for the whole of it.
    void Sew(int A,int B,int D,V Way)
    {
        const V Facing=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if((Facing|Way)<0.)Swap(B,D);
        Mesh.Tri(A,B,D);
    }
    void Sew(int A,int B,int D){Sew(A,B,D,Mesh.N[A]+Mesh.N[B]+Mesh.N[D]);}
    // The patch sinks as one piece, so no flower shears off its stem.
    void Settle(int First)
    {
        double Crest=0.;
        for(int K=First;K<Mesh.P.Num();++K)Crest=FMath::Max(Crest,Mesh.P[K].Z);
        for(int K=First;K<Mesh.UV.Num();++K)Mesh.UV[K].X=Burial*Crest+6.;
    }
    // Where loose piece K falls in a patch about Reach in radius. Pieces gather
    // in four ragged bands of unlike size, strung out downwind.
    V Flock(int K,double Reach)
    {
        static constexpr double Band[][3]={{-.42,-.2,.32},{.3,.36,.26},{.5,-.46,.2},{-.5,.6,.15}};
        static constexpr int Order[]={0,1,0,2,0,1,0,3,1,0,2};
        const auto& B=Band[Order[K%11]];
        const double A=Golden*K+Vary(-.6,.6),R=B[2]*sqrt(Vary(.15,1.));
        return V(B[0]+1.5*R*cos(A),Flip*(B[1]+.8*R*sin(A)),0)*Reach;
    }

    // GRASS

    // A blade of grass, 2*Arc.Cuts-1 triangles, slimmest over its outer half.
    // Its edges are lit and tinted as though it were creased, and the light
    // follows it over its arch, so it never reads as a straight strip. Roll
    // twists it along its length, so no two neighbours catch the light alike.
    void Blade(const FArc& Arc,double Width,const FHue& Hue,double Near,double Far,double Roll=0.)
    {
        const V Out=Arc.Side^V::UpVector,Normal=V::UpVector+Out*.3+Arc.Side*(.3*Roll),Crease=Arc.Side*.4;
        const auto Skin=[&](double T){return Normal+Out*.1+Arc.Face(T)*.35;};
        int L=0,R=0;
        for(int K=0;K<Arc.Cuts;++K)
        {
            const double T=double(K)/Arc.Cuts,Sway=FMath::Lerp(Near,Far,Bend(T));
            const V P=Arc.At(T);
            const V Half=(Arc.Side*cos(Roll*T)+Arc.Face(T)*sin(Roll*T))*(.5*Width*(1.-T)*(1.+1.2*T));
            const C Tint=Hue.At(T);
            const int A=Put(P-Half,Skin(T)-Crease,Tint,Sway);
            const int B=Put(P+Half,Skin(T)+Crease,Tint*.88f,Sway);
            if(K){Sew(L,R,A,Normal);Sew(R,B,A,Normal);}
            L=A;R=B;
        }
        Sew(L,R,Put(Arc.Tip,Skin(1.),Hue.Tip,Far),Normal);
    }
    // A layered clump leaning with the wind. Its crown is a crooked streak and
    // each blade keeps its own heading, so from above it is a ruffled plume and
    // never a sunburst. Spears stand mid-streak, longer blades trail from the
    // ends, spikes thicken the foot and a few rebels bend back. Bent blades cost
    // 5 triangles, the others 3 and spikes 1.
    void Tuft(const FSward& Grass,V Foot,int Blades,int Spikes,double Spread,double Size=1.,V Drift=V(.15,0,0))
    {
        const double Lean=atan2(Drift.Y,Drift.X)+Vary(-.4,.4),Skew=Lean+Vary(.9,2.2),Bow=Vary(-.9,.9),Swirl=Vary(-.3,.3);
        const double Tall=Grass.Tall*Size,Wide=Grass.Width*FMath::Lerp(1.,Size,.5);
        for(int K=0;K<Blades+Spikes;++K)
        {
            const bool Spike=K>=Blades,Rebel=K%5==3;
            const double U=Spike?Vary(.1,1.):(K+.5)/Blades,S=(K%2?U:-U)+Vary(-.2,.2);
            const V Place=Foot+(Ray(Skew)*(1.3*S)+Ray(Lean)*(Bow*S*S+Vary(-.45,.45)))*Spread;
            const double A=Lean+.5*S+Vary(-.9,.9)+(Rebel?(S<0.?-2.:2.):0.);
            const double H=Tall*(Spike?.52:FMath::Lerp(1.,.6,U))*Vary(.8,1.16);
            const V Way=Ray(A)*(Grass.Spill*FMath::Lerp(.2,1.,U)*Vary(.6,1.35)*(Rebel?.6:1.))+Drift;
            const double Drop=Spike?0.:H*Grass.Droop*U*Vary(.7,1.2);
            const double Width=Wide*(Spike?1.3:1.)*Vary(.8,1.2);
            const double Root=Vary(13.,17.),Roll=Vary(-1.,1.),Curl=Swirl+Vary(-.25,.25);
            FHue Hue=Grass.Hue;
            Hue.Body=Mix(Hue.Body,Hue.Foot,Vary(0.,.4));
            const double Sun=Vary(0.,1.);
            Hue.Tip=Sun>.86?Hue.Kiss:Mix(Hue.Tip,Hue.Body,Spike?.7:.6*Sun);
            Blade(Arch(Place,atan2(Way.Y,Way.X),Way.Size2D()*H,H,Drop,Root,.38,Spike?1:U>1.-Grass.Bent?3:2,Curl),
                Width,Hue,0.,Grass.Flex*H/Grass.Tall,Roll);
        }
    }
    // A thin open lawn, 5*Sprays triangles: one arched blade and two spikes at
    // each crown, the crowns gathered in loose flocks.
    void Lawn(const FSward& Grass,int Sprays,double Reach,V Drift=V(.22,0,0))
    {
        for(int K=0;K<Sprays;++K)
        {
            const V Foot=Flock(K,Reach);
            const double Size=Vary(.7,1.25);
            Tuft(Grass,Foot,1,2,4.,Size,Drift);
        }
    }
    // A seed head, 3+Grains triangles for an arc of two cuts. Grains lie left
    // and right along the end of a thread-thin stalk and the last one tips it.
    void Spray(const FArc& Arc,double From,int Grains,double Long,double Fat,double Splay,const FHue& Hue,C Low,C High,
               double Near,double Far)
    {
        Blade(Arc,1.3,Hue,Near,Far,1.2);
        for(int J=0;J<Grains;++J)
        {
            const double U=J/(Grains-1.),T=FMath::Lerp(From,1.,U);
            const double Sway=FMath::Lerp(Near,Far,Bend(T)),Roll=1.9*J;
            const V Base=Arc.On(T),Top=Arc.Face(T);
            const V Way=(Arc.Along(T)+(Arc.Side*(J%2?1.:-1.)+Top*.3)*(Splay*(1.-.8*U))).GetSafeNormal();
            const V Half=(Way^(Top*cos(Roll)+Arc.Side*sin(Roll))).GetSafeNormal()*(.5*Fat);
            Fleck(Base,Base+Way*(Long*Vary(.8,1.15)),Half,Low,High,Sway,Sway+.08);
        }
    }

    // LEAVES AND PETALS

    // One triangle: a grain, an awn or a thread.
    void Fleck(V Base,V Tip,V Half,C Low,C High,double Near,double Far)
    {
        V Normal=((Tip-Base)^Half).GetSafeNormal();
        if(Normal.Z<0.)Normal=-Normal;
        Normal+=V::UpVector*.5;
        const int A=Put(Base-Half,Normal,Low,Near);
        const int B=Put(Base+Half,Normal,Low,Near);
        Sew(A,B,Put(Tip,Normal,High,Far));
    }
    // A petal or a leaflet, 2 triangles, arched from foot to tip. Cup lifts its
    // belly and points to the side that is seen. Both halves share their corners
    // and the light rolls off every edge, so no fold runs down the middle. One
    // edge swells a little sooner than the other, or it would be a diamond. With
    // a Brow the tip keeps that share of its width, for one triangle more.
    void Kite(V Base,V Tip,V Half,V Cup,C Low,C High,double Near,double Far,double Brow=0.)
    {
        const bool Blunt=Brow>0.;
        const V Belly=FMath::Lerp(Base,Tip,Blunt?.46:.42)+Cup,Skew=Half+(Tip-Base)*.06;
        const V Fore=(Tip-Base).GetSafeNormal()*.45,Lean=Half.GetSafeNormal()*.42;
        V Normal=((Tip-Base)^Half).GetSafeNormal();
        if((Normal|Cup)<0.)Normal=-Normal;
        Normal+=Cup.GetSafeNormal()*.35;
        const C Tint=Mix(Low,High,.6);
        const double Sway=FMath::Lerp(Near,Far,.4);
        const int K=Put(Base,Normal-Fore,Low,Near);
        Put(Belly-Skew,Normal-Lean,Tint,Sway);
        Put(Belly+Skew,Normal+Lean,Tint*.9f,Sway);
        Put(Tip-Half*Brow,Normal+Fore-Lean*Brow,High,Far);
        if(Blunt)Put(Tip+Half*Brow,Normal+Fore+Lean*Brow,High,Far);
        for(int J=0;J<(Blunt?3:2);++J)Sew(K+J,K+J+1,K+J+2,Normal);
    }
    // A broad leaf from the foot of a plant, 3 triangles. Its corners climb the
    // two edges by turns, so its outline is round and its arch bends at every one
    // of them. Half points to the edge that has only one.
    void Spoon(V Base,V Tip,V Half,V Cup,C Low,C High,double Near,double Far)
    {
        // How far along each corner stands, and how far out.
        static constexpr double Spot[][2]={{0,0},{.38,-.88},{.57,1},{.82,-.7},{1,0}};
        const V Fore=(Tip-Base).GetSafeNormal(),Lean=Half.GetSafeNormal()*.42;
        V Normal=(Fore^Half).GetSafeNormal();
        if((Normal|Cup)<0.)Normal=-Normal;
        Normal+=Cup.GetSafeNormal()*.35;
        const int First=Mesh.P.Num();
        for(const auto& S:Spot)
            Put(FMath::Lerp(Base,Tip,S[0])+Half*S[1]+Cup*(4.*S[0]*(1.-S[0])),Normal+Fore*(.9*S[0]-.45)+Lean*S[1],
                Mix(Low,High,1.4*S[0])*(S[1]>0.?.9f:1.f),FMath::Lerp(Near,Far,S[0]));
        for(int K=0;K<3;++K)Sew(First+K,First+K+1,First+K+2,Normal);
    }
    // Loose petals round an axis, 2*Count triangles or 3*Count with a Brow, no
    // two quite alike. Twist slips one edge of each under the next, or sets them
    // like sails.
    void Petals(V Heart,V Axis,int Count,double Inner,double Outer,double Half,double Rise,C Low,C High,
                double Sway,double Phase=0.,double Twist=.2,double Brow=0.)
    {
        const V U=Across(Axis),W=Axis^U;
        for(int J=0;J<Count;++J)
        {
            const double A=Phase+Tau*(J+Vary(-.17,.17))/Count,Size=Vary(.82,1.1);
            const V Out=U*cos(A)+W*sin(A),Edge=W*cos(A)-U*sin(A)+Axis*Twist;
            Kite(Heart+Out*Inner,Heart+Out*(Outer*Size)+Axis*(Rise*Size),Edge*(Half*Size),Axis*(.22*Half),Low,High,Sway,Sway*1.12,Brow);
        }
    }
    // A flower grown in one piece, so no sky shows between its petals and none
    // of them cross. A bowl opens from the heart to a brim Waist wide and Depth
    // above it, and a lobe runs on from each side to Outer and Rise. One Cut
    // leaves the lobes pointed, two make them blunt and three round their
    // shoulders. Count*(1+Cut) triangles. The brim has a corner half a step
    // either side of Phase.
    void Corolla(V Heart,V Axis,int Count,double Waist,double Depth,double Outer,double Rise,int Cut,C Low,C Mid,C High,
                 double Sway,double Phase=0.)
    {
        // The corners of a lobe: how far round towards its notch, and how far out.
        static constexpr double Lobe[3][3][2]={{{0,1}},{{-.56,.96},{.56,.96}},{{-.52,.6},{0,1},{.52,.6}}};
        const V U=Across(Axis),W=Axis^U;
        const auto Ring=[&](double Turned){return U*cos(Turned)+W*sin(Turned);};
        // The slopes of the bowl and of the lobes give all their normals.
        const double Bowl=Depth/Waist,Flare=(Rise-Depth)/(Outer-Waist),Open=.5*Tau/Count;
        const int Core=Put(Heart,Axis,Low,Sway),Brim=Core+1;
        for(int J=0;J<Count;++J)
        {
            const V Out=Ring(Phase+Open*(2*J-1));
            Put(Heart+Out*Waist+Axis*Depth,Axis-Out*(.5*(Bowl+Flare)),Mid,Sway);
        }
        for(int J=0;J<Count;++J)
        {
            const double A=Phase+Tau*(J+Vary(-.17,.17))/Count,Size=Vary(.82,1.1);
            int Edge[5]={Brim+J,0,0,0,0};
            for(int K=0;K<Cut;++K)
            {
                const double* Spot=Lobe[Cut-1][K];
                const V Out=Ring(A+Open*Spot[0]);
                Edge[K+1]=Put(Heart+Out*FMath::Lerp(Waist,Outer*Size,Spot[1])+Axis*(Depth+(Rise-Depth)*Size*Spot[1]),
                    Axis-Out*(1.5*Flare-.5*Bowl)+(Axis^Out)*(.4*Spot[0]),Mix(Mid,High,Spot[1]),Sway*1.1);
            }
            Edge[Cut+1]=Brim+(J+1)%Count;
            Sew(Core,Edge[0],Edge[Cut+1]);
            const int Corners=Cut+2,Apex=1+Cut/2;
            for(int K=0;K<Corners;++K)
            {
                const int Next=(K+1)%Corners;
                if(K!=Apex && Next!=Apex)Sew(Edge[Apex],Edge[K],Edge[Next]);
            }
        }
    }
    // Basal leaves, 2*Count triangles or 3*Count for round ones, thrown to the
    // lee of a short line of feet. The middle ones run longest.
    void Skirt(V Foot,double Lean,int Count,double Long,double Broad,double Rise,C Low,C High,bool Round=false)
    {
        for(int J=0;J<Count;++J)
        {
            const double S=2.*(J+.5)/Count-1.,A=Lean+1.1*S+Vary(-.35,.35),Size=(1.-.4*S*S)*Vary(.75,1.15);
            const V Base=Foot+Ray(Lean+Tau*.25)*(.45*Long*S)+Ray(Lean)*(Long*Vary(-.22,.12))-Lift(2.);
            const V Tip=Base+Ray(A)*(Long*Size)+Lift(2.+Rise*Size),Half=Ray(A+Tau*.25)*(.5*Broad*Size),Cup=Lift(.1*Long*Size);
            const C Lit=Mix(High,Low,Vary(0.,.35));
            if(Round)Spoon(Base,Tip,J%2?Half:-Half,Cup,Low,Lit,0.,.12);
            else Kite(Base,Tip,Half,Cup,Low,Lit,0.,.12);
        }
    }
    // Leaflets or florets that spiral up a stalk, 2*Count triangles. Rise folds
    // them along the stalk, Sag lets them hang and the wind streams them.
    void Whorl(const FArc& Arc,double From,double To,int Count,double Long,double Broad,double Rise,double Sag,
               C Low,C High,double Flex,double Taper=.6)
    {
        const double Start=Vary(0.,Tau);
        for(int J=0;J<Count;++J)
        {
            const double U=(J+.5)/Count,T=FMath::Lerp(From,To,U),A=Start+Golden*J,Sway=Flex*Bend(T);
            const double Size=FMath::Lerp(1.,Taper,U)*Vary(.8,1.16);
            const V Axis=Arc.Along(T),Side=Across(Axis),Out=Side*cos(A)+(Axis^Side)*sin(A);
            const V Way=(Out+Axis*Rise+V(.35,0,-Sag)).GetSafeNormal(),Half=(Axis^Out)*(.5*Broad*Size);
            V Cup=(Half^Way)*.42;
            if((Cup|(Axis+V::UpVector))<0.)Cup=-Cup;
            const V Base=Arc.On(T);
            Kite(Base,Base+Way*(Long*Size),Half,Cup,Mix(Low,High,.3*U),Mix(Low,High,.5+.5*U),Sway,Sway+.015*Long);
        }
    }
    // Plump leaves that sit up along a low runner, 2*Count triangles. They take
    // uneven turns left and right, shrink towards its growing tip and wear Kiss
    // there.
    void Creep(const FArc& Arc,int Count,double Long,double Broad,C Low,C High,C Kiss,double Flex)
    {
        for(int J=0;J<Count;++J)
        {
            const double U=(J+.5)/Count,T=FMath::Lerp(.1,1.,U),Sway=Flex*Bend(T),Hand=J%2?1.:-1.;
            const double A=Arc.Bearing(T)+Hand*FMath::Lerp(1.15,.3,U)+Vary(-.4,.4),Size=FMath::Lerp(1.,.62,U)*Vary(.75,1.2);
            const V Base=Arc.On(T);
            Kite(Base,Base+(Ray(A)*.82+Lift(.55))*(Long*Size),Ray(A+Tau*.25)*(.5*Broad*Size),Lift(.2*Broad),
                Mix(Low,High,.4*U),Mix(High,Kiss,U*U),Sway,Sway+.08);
        }
    }
    // A folded leaf, 2*(Shoulders+Joints) triangles. The crease along its rib is
    // crisp in the middle and melts into the foot and the tip, and each half
    // swells, so the light rolls over it. Its two edges are never quite level.
    void Leaf(const FArc& Arc,const FFoil& Foil,double Near,double Far)
    {
        const auto Set=[&](double T,double Aside,double Lean,C Tint)
        {
            const V Top=Arc.Face(T);
            return Put(Arc.At(T)+Arc.Side*Aside+Top*(Foil.Fold*FMath::Abs(Aside)),Top+Arc.Side*Lean+V::UpVector*.3,Tint,
                FMath::Lerp(Near,Far,Bend(T)));
        };
        // A lone joint stands between two shoulders, or level with the only one.
        const double Lone=Foil.Joints<Foil.Shoulders?.25:0.;
        const int Foot=Set(0.,0.,0.,Foil.Low),Point=Set(1.,0.,0.,Mix(Foil.High,Foil.Rim,.5));
        for(double Hand:{-1.,1.})
        {
            const float Shade=Hand>0.?.92f:1.f;
            int Rib=Foot,Edge=Foot;
            for(int K=0;K<Foil.Shoulders;++K)
            {
                const double Joint=FMath::Lerp(Foil.Belly,1.,.54*K+Lone),T=FMath::Lerp(Foil.Belly,1.,.54*K)+.03*Hand;
                const double Half=.5*Foil.Width*pow((1.-T)/(1.-Foil.Belly),.62);
                const int Last=Edge;
                Edge=Set(T,Hand*Half,.3*Hand,Mix(Foil.Low,Foil.Rim,.3+1.7*T)*Shade);
                if(K)Sew(Rib,Last,Edge);
                if(K>=Foil.Joints)continue;
                const int Next=Set(Joint,0.,-1.3*Hand*Foil.Fold,Mix(Foil.Low,Foil.High,Joint)*Shade);
                Sew(Rib,Edge,Next);
                Rib=Next;
            }
            Sew(Rib,Edge,Point);
        }
    }
    // A fleshy leaf, 2*(Shoulders+1) triangles and 2*Shoulders more with a Keel,
    // which is its depth as a share of its width. One skin runs from a shallow
    // channel over both round edges to the keel, so a leaf that turns its back
    // has a body and not only an outline. The foot stays open. It is down in the
    // soil or behind the rest of the rosette.
    void Flesh(const FArc& Arc,const FFoil& Foil,double Keel,double Near,double Far)
    {
        const auto Set=[&](double T,double Aside,double Rise,V Normal,C Tint)
        {
            return Put(Arc.At(T)+Arc.Side*Aside+Arc.Face(T)*Rise,Normal+V::UpVector*.3,Tint,FMath::Lerp(Near,Far,Bend(T)));
        };
        const double Groove=FMath::Lerp(Foil.Belly,1.,.25),Deep=FMath::Lerp(Foil.Belly,1.,.1);
        const V Top=Arc.Face(Groove);
        const int Foot=Set(0.,0.,0.,Arc.Face(0.),Foil.Low),Rib=Set(Groove,0.,0.,Top,Mix(Foil.Low,Foil.High,Groove));
        const int Point=Set(1.,0.,0.,Arc.Face(1.)+Arc.Along(1.)*.8,Mix(Foil.High,Foil.Rim,.5));
        const int Back=Keel>0.?Set(Deep,0.,-Keel*Foil.Width,-Arc.Face(Deep),Foil.Low*.8f):Foot;
        for(double Hand:{-1.,1.})
        {
            int Edge=Foot;
            for(int K=0;K<=Foil.Shoulders;++K)
            {
                const int Last=Edge;
                Edge=Point;
                if(K<Foil.Shoulders)
                {
                    const double T=FMath::Lerp(Foil.Belly,1.,.54*K)+.03*Hand,Half=.5*Foil.Width*pow((1.-T)/(1.-Foil.Belly),.62);
                    Edge=Set(T,Hand*Half,Foil.Fold*Half,Arc.Face(T)*.5+Arc.Side*(.9*Hand),
                        Mix(Foil.Low,Foil.Rim,.3+1.7*T)*(Hand>0.?.92f:1.f));
                }
                Sew(Rib,Last,Edge,Top);
                if(K && Keel>0.)Sew(Back,Last,Edge,Arc.Side*(.4*Hand)-Top);
            }
        }
    }
    // A feathered frond, 2*Teeth triangles. Each side opens with a bare stalk
    // that ends at Bare, unless that is zero, and closes with a small spear. The
    // teeth between sweep forward from the rib, their points half a step apart on
    // the two sides and never of one length. A larger Swell sets the widest of
    // them nearer the foot. Near is the sway of whatever the frond grows from.
    // The wind lays it over to the lee, further towards the tip. Both sides are
    // sewn to the same corners of the rib, so no slit opens down the middle where
    // it arches or sways. Light runs unbroken along it and rolls off over a low
    // vault, and each tooth shades the root of the next, so they read as one
    // feather and not as a row of plates.
    void Frond(const FArc& Arc,double Width,int Teeth,C Low,C High,C Rim,double Flex,double Bare=.24,double Swell=.16,
               double Near=0.)
    {
        const int Stalk=Bare>0.?1:0;
        const double Fuller=Vary(-.2,.2),Step=(1.-Bare)/(Teeth-Stalk),Lay=1.2*Fuller-.4*Arc.Side.X;
        const auto Set=[&](double T,double Aside,double Lean,C Tint)
        {
            const V Side=Arc.Side*cos(Lay*T)+Arc.Face(T)*sin(Lay*T),Top=Arc.Along(T)^Side;
            const double Out=FMath::Abs(Aside);
            return Put(Arc.At(T)+Side*Aside-Top*(Out*(.2+.2*Out/Width)),Top+Side*Lean+V::UpVector*.45,Tint,Near+Flex*Bend(T));
        };
        // Tooth K stands between rungs K and K+1 of the rib. A rung has a lit
        // corner for the teeth that start there and a shaded one for the last.
        const auto Rung=[&](int K){return K<=0?0.:K>=Teeth?1.:Bare+Step*(K-Stalk+.25);};
        const int Rib=Mesh.P.Num();
        for(int K=0;K<Teeth;++K)
        {
            Set(Rung(K),0.,0.,Mix(Low,High,Rung(K)));
            Set(Rung(K+1),0.,0.,Mix(Low,High,Rung(K+1))*.82f);
        }
        for(double Hand:{-1.,1.})for(int K=0;K<Teeth;++K)
        {
            const bool Bald=K<Stalk,Spear=K+1==Teeth;
            const double Place=K-Stalk+(Hand>0.?.5:0.),T=Bald?0.:Bare+Step*Place,Next=FMath::Min(1.,Bare+Step*(Place+1.));
            const double Barb=Bald?Rung(1)+.15*Step:Next+(Spear?.5*(T-Next):.45*Step),Q=FMath::Max(0.,T-Bare)/(1.-Bare);
            const double Full=.5*pow(sin(.5*Tau*(Swell+(.96-Swell)*Q)),.8)*(1.+Hand*Fuller)*Vary(.64,1.16);
            const double Half=Width*(Bald?.045:Spear?.1:Full);
            const int Tooth=Set(Barb,Hand*Half,.62*Hand,Mix(Low,Rim,.4+T));
            Sew(Rib+2*K,Tooth,Rib+2*K+1);
        }
    }
    // A creeping conifer bough. Its leader is a frond, and short sprigs leave it
    // by turns at uneven steps, all swept forward and shorter towards the
    // growing tip. It costs 2*(3+Reach/13)+8*(Reach/18) triangles, with both
    // quotients rounded down.
    void Bough(const FArc& Arc,double Reach,C Low,C High,C Rim,double Flex)
    {
        const int Teeth=3+int(Reach/13.),Sprigs=int(Reach/18.);
        const double First=Vary(-1.,1.)<0.?-1.:1.;
        Frond(Arc,6.+.11*Reach,Teeth,Low,High,Rim,Flex);
        for(int J=0;J<Sprigs;++J)
        {
            const double U=(J+Vary(.15,.85))/Sprigs,T=FMath::Lerp(.32,.86,U),Hand=J%2?-First:First;
            const double Long=(8.+.3*Reach)*FMath::Lerp(1.15,.6,U)*Vary(.78,1.15),A=Arc.Bearing(T)+Hand*Vary(.6,1.05);
            Frond(Arch(Arc.At(T),A,Long,.3*Long,.22*Long,0.,.45,2,-.15*Hand),1.+.42*Long,4,Mix(Low,High,.5*T),High,Rim,.12,
                0.,.3,Flex*Bend(T));
        }
    }
    // A fern head still rolled up, 15 triangles. The band is set slantwise, so
    // its coil reads from the front as well as the side, and the light goes
    // round with it.
    void Crozier(V Foot,double Heading,double High,double Coil,C Low,C Bright,double Flex)
    {
        const V D=Ray(Heading),Side=Ray(Heading+Tau*.25),Heart=Foot+D*Coil+Lift(High),Way=V::UpVector+D*.4;
        int L=0,R=0;
        for(int K=0;K<=8;++K)
        {
            // Two steps climb the stalk, then six wind the coil.
            const double T=K/8.,Wound=FMath::Max(0.,(K-2)/6.),A=1.3*Tau*Wound;
            const V Out=Lift(sin(A))-D*cos(A),Normal=Way+Out*.55;
            const V P=K<2?Foot+Lift(K?.5*High:-14.):Heart+Out*(Coil*(1.-.72*Wound));
            const V Half=(Out+Side)*(.75*(1.-.55*T));
            const C Tint=Mix(Low,Bright,T);
            if(K==8){Sew(L,R,Put(P,Normal,Tint,Flex),Way);break;}
            const int A0=Put(P-Half,Normal,Tint,Flex*Bend(T));
            const int B0=Put(P+Half,Normal,Tint*.88f,Flex*Bend(T));
            if(K){Sew(L,R,A0,Way);Sew(R,B0,A0,Way);}
            L=A0;R=B0;
        }
    }
    // A kidney-shaped marsh leaf on a thin stalk, 1+Cuts triangles. A broad leaf
    // has 9 cuts and a small one 6, so all of them look equally round. It is
    // deepest away from its notch and pales to that side only, so a group reads
    // as leaves turned to the light and not as a scatter of discs.
    void Pad(V Foot,V Heart,double R,double Open,C Low,C High,C Rim,double Sway)
    {
        const V Axis=(V::UpVector+Ray(Open)*Vary(-.3,.2)).GetSafeNormal();
        const V U=(V::ForwardVector-Axis*Axis.X).GetSafeNormal(),W=Axis^U;
        Fleck(Foot-Lift(14.),Heart,Ray(Open+Tau*.25)*.9,Low,High,0.,Sway);
        // Eight throws push the rim in and out and up and down. It runs through
        // them in one soft wave, whatever its number of corners.
        double Bulge[8],Rise[8];
        for(int J=0;J<8;++J)
        {
            Bulge[J]=Vary(.9,1.08);
            Rise[J]=Vary(.04,.2);
        }
        const auto Wave=[](const double (&Row)[8],double Spot)
        {
            const int K=FMath::Min(int(Spot),6);
            return FMath::Lerp(Row[K],Row[K+1],FMath::SmoothStep(0.,1.,Spot-K));
        };
        const int Cuts=int(2.5*sqrt(R)+.5),Core=Put(Heart,Axis,Mix(Low,High,.55),Sway);
        for(int J=0;J<=Cuts;++J)
        {
            // The corners gather where the leaf is deepest.
            const double T=double(J)/Cuts,A=.35+(Tau-.7)*T+.15*sin(Tau*T),Away=.5-.5*cos(A);
            const double G=R*(.62+.48*Away)*Wave(Bulge,7.*T);
            const V Out=U*cos(Open+A)+W*sin(Open+A);
            const int Here=Put(Heart+Out*G+Axis*(R*Wave(Rise,7.*T)),Axis-Out*.35,Mix(High,Rim,.08+.6*Away),Sway*1.15);
            if(J)Sew(Core,Here-1,Here);
        }
    }

    // STALKS, TURNED BODIES AND MINERALS

    // A round stalk, 2*Sides*Arc.Cuts triangles, or Sides fewer when Thin is
    // zero and it closes to a hair under its flower.
    void Stem(const FArc& Arc,double Thick,double Thin,C Low,C High,double Flex,int Sides=3)
    {
        int Last=0;
        for(int K=0;K<=Arc.Cuts;++K)
        {
            const double T=double(K)/Arc.Cuts,Girth=FMath::Lerp(Thick,Thin,T);
            const bool Closed=Girth<=0.;
            const V P=Arc.At(T),Top=Arc.Face(T);
            const int Row=Mesh.P.Num();
            for(int J=0;J<(Closed?1:Sides);++J)
            {
                const double A=Tau*J/Sides+.5;
                const V Out=Arc.Side*cos(A)+Top*sin(A);
                Put(P+Out*Girth,Closed?Arc.Along(1.):Out+V::UpVector*.25,Mix(Low,High,T),Flex*Bend(T));
            }
            for(int J=0;K && J<Sides;++J)
            {
                const int Next=(J+1)%Sides;
                Sew(Last+J,Last+Next,Closed?Row:Row+J);
                if(!Closed)Sew(Last+Next,Row+Next,Row+J);
            }
            Last=Row;
        }
    }
    // A smooth turned body. Bands run along the axis with the outside on
    // their right, and a band without girth closes to a point.
    void Turn(V Base,V Axis,std::initializer_list<FBand> Bands,int Sides,double Phase=0.)
    {
        const V U=Across(Axis),W=Axis^U;
        const FBand* Band=Bands.begin();
        const int Count=int(Bands.size());
        int Last=0;
        for(int K=0;K<Count;++K)
        {
            const FBand& Here=Band[K];
            const FBand& Under=Band[FMath::Max(K-1,0)];
            const FBand& Over=Band[FMath::Min(K+1,Count-1)];
            const bool Closed=Here.Girth<=0.,Pointed=Under.Girth<=0.;
            const int Row=Mesh.P.Num();
            for(int J=0;J<(Closed?1:Sides);++J)
            {
                const double A=Phase+Tau*J/Sides;
                const V Out=U*cos(A)+W*sin(A);
                const V Normal=Closed?Axis*(K?1.:-1.):Out*(Over.Up-Under.Up)-Axis*(Over.Girth-Under.Girth);
                Put(Base+Axis*Here.Up+Out*Here.Girth,Normal,Here.Tint,Here.Sway);
            }
            for(int J=0;K && J<Sides;++J)
            {
                const int Next=(J+1)%Sides;
                if(!Pointed)Sew(Last+J,Last+Next,Closed?Row:Row+J);
                if(!Closed)Sew(Pointed?Last:Last+Next,Row+Next,Row+J);
            }
            Last=Row;
        }
    }
    // A mushroom cap, 3*Sides triangles and Sides more when it has gills. It is
    // ribbed like a paper parasol: every other corner of the brim dips and
    // flares, so Sides is even. No cap is quite round.
    void Cap(V Heart,V Axis,double R,int Sides,bool Gilled,C Crown,C Body,C Rim,C Gill,double Sway)
    {
        const V U=Across(Axis),W=Axis^U;
        const double Oval=Vary(0.,Tau);
        const int Top=Put(Heart+Axis*(.4*R),Axis,Crown,Sway);
        const int Core=Gilled?Put(Heart,-Axis,Gill,Sway):Top;
        const int First=Mesh.P.Num(),Row=Gilled?3:2;
        for(int J=0;J<Sides;++J)
        {
            const bool Rib=J%2==0;
            const double A=Tau*(J+Vary(-.16,.16))/Sides,G=R*(1.+.12*cos(2.*A+Oval))*Vary(.88,1.08)*(Rib?1.:.9);
            const V Out=U*cos(A)+W*sin(A),Brim=Heart+Out*G-Axis*(R*(Rib?.3:.16));
            Put(Brim,Out+Axis*.4,Rib?Rim:Mix(Body,Rim,.4),Sway*1.06);
            Put(Heart+Out*(.62*G)+Axis*(.2*R),Out*.5+Axis,Body,Sway);
            if(Gilled)Put(Brim,-Axis-Out*.3,Rim,Sway*1.06);
        }
        for(int J=0;J<Sides;++J)
        {
            const int A=First+Row*J,B=First+Row*((J+1)%Sides);
            Sew(A,B,A+1);
            Sew(B,B+1,A+1);
            Sew(A+1,B+1,Top);
            if(Gilled)Sew(Core,A+2,B+2);
        }
    }
    // A salt needle, 9 triangles: three flat faces whose shoulders break at
    // different heights under a slanting point. Its normals tip up a little, or
    // the faces would go dark when seen from the air.
    void Shard(V Foot,V Axis,double Long,double Girth,double Phase,C Low,C Mid,C High)
    {
        const V U=Across(Axis),W=Axis^U;
        auto Out=[&](double J){const double A=Phase+Tau*J/3.;return U*cos(A)+W*sin(A);};
        const V Peak=Foot+Axis*Long+Out(0.)*(.55*Girth);
        const double Deep=-15./FMath::Max(.5,Axis.Z);
        for(int J=0;J<3;++J)
        {
            const int Next=(J+1)%3;
            const V Normal=Out(J+.5)+V::UpVector*.45;
            const float Glint=1.f-.09f*J;
            const int Q=Put(Foot+Axis*Deep+Out(J)*(.8*Girth),Normal,Low*Glint,0.);
            Put(Foot+Axis*Deep+Out(Next)*(.8*Girth),Normal,Low*Glint,0.);
            Put(Foot+Axis*(Long*(.58+.1*Next))+Out(Next)*Girth,Normal,Mid*Glint,0.);
            Put(Foot+Axis*(Long*(.58+.1*J))+Out(J)*Girth,Normal,Mid*Glint,0.);
            Sew(Q,Q+1,Q+2);
            Sew(Q,Q+2,Q+3);
            Sew(Q+3,Q+2,Put(Peak,Normal+Axis*.4,High*Glint,0.));
        }
    }
    // A water-worn pebble, 15 triangles. No two of its radii match and its
    // crown sits off centre.
    void Pebble(V At,double R,double H,double Yaw,C Low,C High)
    {
        const V U=Ray(Yaw),W=Ray(Yaw+Tau*.25);
        const int Crown=Put(At+U*(.2*R)+Lift(H),V::UpVector+U*.12,High,0.);
        for(int J=0;J<5;++J)
        {
            const double A=Tau*J/5.+Vary(-.26,.26),G=R*Vary(.8,1.12),Rim=H*Vary(.4,.72);
            const V Out=U*(1.3*cos(A))+W*(.84*sin(A));
            Put(At+Out*G-Lift(12.),Out,Low,0.);
            Put(At+Out*(.88*G)+Lift(Rim),Out*.8+V::UpVector,Mix(Low,High,.6),0.);
        }
        for(int J=0;J<5;++J)
        {
            const int A=Crown+1+2*J,B=Crown+1+2*((J+1)%5);
            Sew(A,B,A+1);
            Sew(B,B+1,A+1);
            Sew(Crown,A+1,B+1);
        }
    }
};

// Variants 0 and 1 carpet a region, 2 and 3 are accents and 4 is thin filler.
// Tables below give X, Y, heading, reach and height unless they say otherwise.
// They are spaced by eye as drifts: a crowded head, a gap, then stragglers.

// Tea meadows: layered grass, leafy shoots, husk lanterns and bellflowers.
static void Lantern(FBed& Bed,int Variant)
{
    const C Moss=Tone(0x26583a),Deep=Tone(0x2c6842),Jade=Tone(0x52963e),Spring=Tone(0xaacd5a),Cream=Tone(0xe9eeaa);
    const FSward Meadow{{Moss,Jade,Spring,Cream},28.,2.9,.82,.5,.85};
    switch(Variant)
    {
    case 0:
    {
        // A full clump, a second half in its lee and a small one that got away,
        // with seed heads just over them.
        const double Seed[][5]={{-37,3,.5,16,38},{-25,-10,-.4,13,34},{5,19,.9,15,31},{48,-17,.1,11,25}};
        Bed.Tuft(Meadow,V(-31,-3,0),13,13,12.,1.1,V(.16,.05,0));
        Bed.Tuft(Meadow,V(4,23,0),10,9,10.,.88,V(.11,.12,0));
        Bed.Tuft(Meadow,V(47,-20,0),7,7,8.,.68,V(.2,-.06,0));
        for(const auto& S:Seed)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.1*S[4]),.6,6,5.,1.6,.8,Meadow.Hue,Tone(0xcdbb6c),Cream,0.,1.1);
        Bed.Skirt(V(9,-17,0),-.4,5,13.,5.8,4.,Mix(Deep,Jade,.4),Jade);
        break;
    }
    case 1:
    {
        // Young tea, all of it nodding one way. Every shoot ends in two pale
        // leaves and a bud.
        const C Bark=Tone(0x5c5438);
        const double Shoot[][5]={{-24,3,.5,13,29},{-9,15,.9,11,23},{6,-12,-.4,12,26},{-47,-17,.7,9,19},{46,4,.1,10,20}};
        for(const auto& S:Shoot)
        {
            const double Flex=.2+.012*S[4];
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            const V D=Ray(S[2]);
            Bed.Blade(Arc,1.7,{Bark,Bark,Jade,Jade},0.,Flex,1.3);
            Bed.Whorl(Arc,.36,.94,7,9.5,4.6,.5,.1,Deep,Mix(Jade,Spring,.35),Flex,.72);
            for(double Hand:{-1.,1.})
                Bed.Kite(Arc.Tip,Arc.Tip+Arc.Side*(4.6*Hand)+Lift(6.2),D*1.5,(Lift(.6)-Arc.Side*Hand)*.5,Jade,Spring,Flex,Flex+.12);
            Bed.Kite(Arc.Tip,Arc.Tip+Lift(6.5),Arc.Side*.8,D*.3,Spring,Cream,Flex,Flex+.12);
        }
        Bed.Tuft(Meadow,V(-18,43,0),8,8,9.,.74,V(.13,.1,0));
        Bed.Tuft(Meadow,V(23,-45,0),6,6,7.,.6,V(.18,-.04,0));
        break;
    }
    case 2:
    {
        // Ground cherries. A few small husks hang like lanterns under the leaves.
        const C Husk=Tone(0xf2a044,.04f),Flame=Tone(0xe66c35,.04f),Ember=Tone(0xb4443a);
        const FFoil Broad{8.8,.3,.24,Deep,Jade,Spring,2,1},Young{7.4,.36,.24,Deep,Jade,Spring,1,1};
        // X, Y, heading, reach, rise, drop and curl.
        const double Shoot[][7]={{-8,7,2.1,44,45,15,-.25},{8,-4,.3,47,54,18,-.1},{1,-15,5.4,34,34,11,.25}};
        for(int K=0;K<3;++K)
        {
            const auto& B=Shoot[K];
            const double Flex=B[4]/46.;
            const FArc Arc=Arch(V(B[0],B[1],0),B[2],B[3],B[4],B[5],16.,.34,K<2?3:2,B[6]);
            Bed.Stem(Arc,1.3,0.,Deep,Jade,Flex);
            for(int J=0;J<(K<2?4:3);++J)
            {
                const double T=.38+.18*J,Sway=Flex*Bend(T),Hand=J%2?1.:-1.;
                Bed.Leaf(Arch(Arc.On(T),Arc.Bearing(T)+1.1*Hand,16.-1.5*J,5.5,8.,0.,.45),J<3?Broad:Young,Sway,Sway+.22);
            }
            for(int J=K<2?0:1;J<2;++J)
            {
                const double T=J?1.:.72,Sway=Flex*Bend(T),R=J?4.2:4.9,Long=2.4*R;
                const V Node=Arc.On(T),Hook=Node+Arc.Side*(J?0.:3.)-Lift(J?1.5:5.);
                Bed.Fleck(Node,Hook,Ray(B[2])*.4,Jade,Spring,Sway,Sway);
                Bed.Turn(Hook,-V::UpVector,{{0.,0.,Jade,Sway},{.22*Long,.82*R,Husk,Sway},
                    {.55*Long,R,Flame,Sway*1.04},{Long,0.,Ember,Sway*1.1}},5,K+J);
            }
        }
        Bed.Tuft(Meadow,V(-3,-1,0),6,7,15.,.7);
        break;
    }
    case 3:
    {
        // Bellflowers: a pair and a single open, two more still puffed shut.
        // The last figure is the length of a petal, none for a bud.
        const C Violet=Tone(0x5a54c2),Sky=Tone(0xb6b4f7),Pollen=Tone(0xfff2c4);
        const double Stalk[][6]={{-34,-9,.4,12,46,8.8},{-19,8,.7,11,37,7.4},{14,-12,-.3,12,32,8.},{-47,14,1.1,10,28,0},{47,9,.2,10,24,0}};
        for(int K=0;K<5;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=S[4]/46.,Long=S[5];
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            const V Axis=(Arc.Along(1.)+Lift(.3)).GetSafeNormal();
            Bed.Stem(Arc,1.,0.,Moss,Jade,Flex);
            Bed.Whorl(Arc,.34,.86,5,10.,2.8,.75,0.,Moss,Jade,Flex);
            if(Long>0.)
            {
                Bed.Corolla(Arc.Tip,Axis,5,.54*Long,.22*Long,Long,.32*Long,3,Violet,Mix(Violet,Sky,.4),Sky,Flex,K);
                Bed.Turn(Arc.Tip,Axis,{{.3,1.3,Pollen,Flex},{3.,0.,Pollen,Flex}},3);
            }
            else
                Bed.Turn(Arc.Tip,Axis,{{-.5,0.,Jade,Flex},{3.6,2.9,Mix(Violet,Sky,.6),Flex},{7.4,0.,Violet,Flex*1.04}},5);
        }
        Bed.Tuft(Meadow,V(-13,-1,0),8,9,17.,.74,V(.16,.03,0));
        break;
    }
    default:
    {
        // A thin lawn with a little clover in it. X, Y and leaf length.
        const double Clover[][3]={{-38,12,6.2},{-27,20,4.7},{36,-25,5.4}};
        Bed.Lawn({Meadow.Hue,20.,2.5,1.,.4,.55},11,104.);
        for(int K=0;K<3;++K)
        {
            const auto& S=Clover[K];
            Bed.Petals(V(S[0],S[1],1.8),(V::UpVector+Ray(2.*K)*.2).GetSafeNormal(),3,.2,S[2],.5*S[2],1.,Deep,Spring,.05,K);
        }
    }
    }
}

// Snowcap: blue fescue, creeping juniper, winter heather and spring gentians.
static void Beacon(FBed& Bed,int Variant)
{
    const C Slate=Tone(0x3d5672),Ice=Tone(0x81a0b5),Snow=Tone(0xe3eef4),Pine=Tone(0x2f6263),Sage=Tone(0x6d9a98);
    const FSward Fescue{{Slate,Ice,Snow,Tone(0xf5fafd)},25.,2.1,.95,.3,.6};
    switch(Variant)
    {
    case 0:
    {
        // Close heads of needle grass that the wind has parted, none the size of
        // its neighbour.
        const double Seed[][5]={{-34,12,.7,13,34},{-24,2,-.2,11,30},{6,-14,-.5,11,26}};
        Bed.Tuft(Fescue,V(-29,7,0),13,20,8.,1.12,V(.16,.05,0));
        Bed.Tuft(Fescue,V(3,-11,0),10,14,7.,.84,V(.18,-.07,0));
        Bed.Tuft(Fescue,V(54,6,0),6,9,5.,.62,V(.14,.03,0));
        for(const auto& S:Seed)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.06*S[4]),.66,5,4.4,1.3,.5,Fescue.Hue,Ice,Snow,0.,.8);
        break;
    }
    case 1:
    {
        // Creeping juniper. Boughs of every length grope downwind from several
        // roots, and a few tips have struck on their own ahead of them. X, Y,
        // heading, reach, rise and curl.
        const double Limb[][6]={{-44,-10,.5,70,19,-.4},{-29,7,1.1,52,17,-.5},{-13,-20,-.65,45,16,.45},{30,20,.5,30,12,-.3},
            {44,-14,-.15,22,10,.3},{-40,-36,.05,18,9,-.35}};
        for(const auto& S:Limb)
            Bed.Bough(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.6*S[4],.65*S[4],.42,2,S[5]),S[3],Pine,Sage,Snow,.1+.0035*S[3]);
        Bed.Tuft(Fescue,V(-45,22,0),6,9,6.,.62);
        break;
    }
    case 2:
    {
        // Heather: wiry sprigs hung with small bells, thinning to one side.
        // X, Y and height.
        const C Twig=Tone(0x4b4a5e),Plum=Tone(0x8d4f9e),Rose=Tone(0xdba0da);
        const double Sprig[][3]={{-48,-9,31},{-40,5,37},{-30,-18,28},{-25,-2,35},{-9,12,27},{-4,-13,32},{20,-3,28},{33,-20,22},{52,8,19}};
        for(int K=0;K<9;++K)
        {
            const auto& S=Sprig[K];
            const double H=S[2]*Bed.Vary(.9,1.12),Flex=.2+.013*H,A=.15+Bed.Vary(-.8,.8),Curl=Bed.Vary(-.4,.4);
            const FArc Arc=Upright(V(S[0],S[1],0),A,.42*H,H,2,Curl);
            Bed.Blade(Arc,1.3,{Twig,Twig,Plum,Plum},0.,Flex,1.3);
            Bed.Whorl(Arc,.42,1.,8,3.8,2.7,.1,.45,Plum,K%3==1?Snow:Rose,Flex);
        }
        Bed.Tuft(Fescue,V(-16,-3,0),4,9,22.,.6);
        break;
    }
    case 3:
    {
        // Gentians: short trumpets with a pale light down each throat. Throat and
        // lobes are one piece, and the trumpet meets them corner to corner at the
        // lip. The last figure scales the flower.
        const C Blue=Tone(0x2c43bd),Azure=Tone(0x7f9df6),Throat=Tone(0xfdf0b8,.03f),Leafy=Mix(Pine,Sage,.35);
        const double Cup[][6]={{-29,-8,.5,8,21,1.05},{-12,3,-.4,6,14,.85},{-33,13,.9,6,12,.72},{14,-10,.2,7,17,.95},{49,9,-.1,6,12,.8}};
        for(int K=0;K<5;++K)
        {
            const auto& G=Cup[K];
            const double Size=G[5],Long=11.*Size,Flex=.3+.012*G[4],Far=Flex*1.1;
            const FArc Arc=Upright(V(G[0],G[1],0),G[2],G[3],G[4],1);
            const V Axis=(Arc.Along(1.)+Lift(.4)).GetSafeNormal();
            Bed.Stem(Arc,1.,.9,Pine,Pine,Flex);
            Bed.Turn(Arc.Tip,Axis,{{0.,.9,Pine,Flex},{Long,3.3*Size,Blue,Far}},5,K+.1*Tau);
            Bed.Corolla(Arc.Tip+Axis*(.4*Long),Axis,5,3.3*Size,.6*Long,8.2*Size,.6*Long+1.4,3,Throat,Mix(Blue,Azure,.35),Azure,Far,K);
        }
        Bed.Skirt(V(-25,0,0),.2,8,17.,5.,5.,Leafy,Sage);
        Bed.Skirt(V(12,-9,0),-.3,5,13.,4.4,4.,Leafy,Sage);
        Bed.Skirt(V(47,9,0),.4,5,13.,4.4,4.,Leafy,Sage);
        break;
    }
    default:
    {
        // Hair grass in loose flocks, and juniper tips that the wind broke off.
        // X, Y, heading and length.
        const double Snap[][4]={{-35,14,.6,21},{-19,25,-.2,15},{43,-22,.3,18}};
        Bed.Lawn({Fescue.Hue,17.,1.9,1.05,.3,.45},9,103.);
        for(const auto& S:Snap)
            Bed.Frond(Arch(V(S[0],S[1],0),S[2],S[3],.4*S[3],.3*S[3],2.,.42,2,-.35),.42*S[3],4,Pine,Sage,Snow,.1,0.);
    }
    }
}

// Blossom wood: pouring forest grass, dwarf bamboo, koi iris and peonies.
static void Koi(FBed& Bed,int Variant)
{
    const C Fern=Tone(0x1d5237),Moss=Tone(0x479244),Lime=Tone(0xa4cf60),Pale=Tone(0xe4f0ab);
    const C Petal=Tone(0xf493b8),Blush=Tone(0xffdfe8);
    const FSward Hakone{{Fern,Moss,Lime,Pale},25.,3.4,.5,.75,.8,.6};
    // Fallen petals press one end into the ground.
    auto Fallen=[&](V Spot)
    {
        const double A=Bed.Vary(0.,Tau),Long=Bed.Vary(4.6,6.6);
        Bed.Kite(Spot-Lift(1.2),Spot+Ray(A)*Long+Lift(2.),Ray(A+Tau*.25)*(.38*Long),Lift(.9),Petal,Blush,0.,.1);
    };
    switch(Variant)
    {
    case 0:
    {
        // Forest grass pours over itself like water beside a young fern.
        const V Crown(-23,-39,0);
        const C Frill=Mix(Fern,Moss,.4);
        Bed.Tuft(Hakone,V(-37,10,0),12,8,10.,1.1,V(.5,.2,0));
        Bed.Tuft(Hakone,V(18,-25,0),9,6,9.,.92,V(.36,-.42,0));
        Bed.Tuft(Hakone,V(21,40,0),7,5,7.,.76,V(.1,.54,0));
        Bed.Frond(Arch(Crown,5.35,33.,20.,9.,13.,.42,2,.35),13.,7,Frill,Moss,Lime,.6);
        Bed.Frond(Arch(Crown-V(5,3,0),4.2,23.,16.,7.,11.,.42,2,.4),10.,5,Frill,Moss,Lime,.55);
        Bed.Crozier(Crown+V(3,5,0),.9,16.,3.4,Fern,Lime,.4);
        for(int K=0;K<4;++K)Fallen(Bed.Flock(K,68.));
        break;
    }
    case 1:
    {
        // Dwarf bamboo in two straggling files. Pale edged leaves climb each
        // cane by turns and stream to its lee. X, Y and height.
        const FFoil Sasa{4.4,.36,.22,Tone(0x2a6a45),Moss,Pale,1,1};
        const double Cane[][3]={{-50,-18,27},{-36,-4,33},{-20,-17,23},{-12,9,30},{13,2,26},{24,24,20},{48,13,23}};
        for(const auto& S:Cane)
        {
            const double H=S[2]*Bed.Vary(.9,1.12),Flex=H/44.,Lean=.1+Bed.Vary(-.7,.7),Curl=Bed.Vary(-.5,.5);
            const FArc Arc=Upright(V(S[0],S[1],0),Lean,.4*H,H,2,Curl);
            Bed.Blade(Arc,1.5,{Fern,Moss,Lime,Lime},0.,Flex,1.3);
            for(int J=0;J<4;++J)
            {
                const bool Top=J==3;
                const double T=Top?1.:.5+.17*J,Sway=Flex*Bend(T),Hand=J%2?1.:-1.;
                const double A=Arc.Bearing(T)+Hand*(Top?Bed.Vary(0.,.3):Bed.Vary(.3,1.05)),Long=Bed.Vary(13.,21.);
                Bed.Leaf(Arch(Arc.On(T),A,Long,Top?8.:5.5,Top?6.:8.,0.,.42,2,-.3*Hand),Sasa,Sway,Sway+.3);
            }
        }
        Bed.Tuft({Hakone.Hue,20.,2.8,.7,.5,.6},V(-20,-5,0),7,7,17.);
        for(int K=0;K<4;++K)Fallen(Bed.Flock(K,80.));
        break;
    }
    case 2:
    {
        // Koi iris. Its white falls dip into vermilion and part like a tail. Both
        // halves of a fall hang on one spine, and the light pours over its knee.
        const C Milk=Tone(0xfff3e4),Gold=Tone(0xf2b845),Coral=Tone(0xfa8f66),Dip=Tone(0xe2543a);
        auto Fall=[&](V Heart,double A,double Long,double Sway)
        {
            const V D=Ray(A),Side=Ray(A+Tau*.25);
            const V Knee=Heart+D*(.52*Long)+Lift(.17*Long),End=Heart+D*(.9*Long)-Lift(.36*Long);
            const int Base=Bed.Put(Heart,V::UpVector+D*.1,Gold,Sway);
            const int Rib=Bed.Put(Knee,V::UpVector+D*.45,Milk,Sway*1.05);
            const int Notch=Bed.Put(FMath::Lerp(Knee,End,.6),V::UpVector*.6+D,Coral,Sway*1.1);
            for(double Hand:{-1.,1.})
            {
                const int Edge=Bed.Put(Knee+Side*(Hand*.33*Long)-Lift(.05*Long),V::UpVector+D*.4+Side*(Hand*.55),Blush,Sway*1.05);
                const int Fin=Bed.Put(End+Side*(Hand*.3*Long),V::UpVector*.5+D+Side*(Hand*.4),Dip,Sway*1.15);
                Bed.Sew(Base,Rib,Edge);
                Bed.Sew(Rib,Notch,Edge);
                Bed.Sew(Edge,Notch,Fin);
            }
        };
        // X, Y, heading, reach, height and petal length.
        const double Stalk[][6]={{-26,-5,.35,8,52,12.5},{-7,10,-.2,8,42,11.},{23,-7,.5,7,34,9.8}};
        for(int K=0;K<3;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=S[4]/46.;
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            Bed.Stem(Arc,1.2,0.,Fern,Moss,Flex);
            for(int J=0;J<3;++J)
            {
                const double A=K+Tau*(J+Bed.Vary(-.1,.1))/3.,B=A+Tau/6.,Long=S[5]*Bed.Vary(.84,1.1);
                Fall(Arc.Tip,A,Long,Flex);
                Bed.Kite(Arc.Tip,Arc.Tip+Ray(B)*(.3*Long)+Lift(.85*Long),Ray(B+Tau*.25)*(.25*Long),
                    Ray(B)*-1.1,Petal,Milk,Flex,Flex*1.1);
            }
        }
        const FFoil Sword{3.8,.26,.3,Fern,Moss,Lime};
        for(int K=0;K<11;++K)
        {
            // Iris leaves stand in flat fans, so each foot is a streak across the
            // wind and never a ring.
            const auto& S=Stalk[K%3];
            const double H=S[4]*Bed.Vary(.5,.9),Open=(K%2?1.:-1.)*Bed.Vary(.06,.4);
            const V Way=Ray(S[2]+1.35)*Open+Ray(S[2])*Bed.Vary(.06,.2);
            Bed.Leaf(Arch(V(S[0],S[1],0)+Way*14.,atan2(Way.Y,Way.X),Way.Size2D()*H,H,H*Bed.Vary(-.05,.28),15.,.3),Sword,0.,H/64.);
        }
        Bed.Tuft(Hakone,V(39,12,0),6,6,8.,.76,V(.4,.15,0));
        Fallen(V(8,-20,0));
        Fallen(V(17,-29,0));
        Fallen(V(44,-11,0));
        break;
    }
    case 3:
    {
        // Peonies: loose double blooms that nod on leafy stems. The last figure
        // is the length of a petal, none for a bud.
        const C Rose=Tone(0xe0628f),Gold=Tone(0xf4c04e);
        const double Stalk[][6]={{-30,-8,.5,12,34,9.8},{-21,10,.9,11,27,8.2},{4,-9,-.3,11,23,9.},{25,7,.2,9,19,7.4},{47,-6,-.1,9,20,0}};
        for(int K=0;K<5;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=.2+.014*S[4],R=S[5];
            const bool Bud=R<=0.;
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            const V Axis=(Arc.Along(1.)+Ray(S[2])*.25+Lift(.2)).GetSafeNormal();
            Bed.Stem(Arc,1.1,0.,Fern,Moss,Flex);
            Bed.Whorl(Arc,.32,.84,Bud?3:5,12.,5.2,.35,.1,Fern,Moss,Flex,.75);
            if(Bud)
            {
                Bed.Turn(Arc.Tip,Axis,{{-.5,0.,Moss,Flex},{3.2,2.7,Rose,Flex},{6.4,0.,Petal,Flex}},5);
                continue;
            }
            Bed.Petals(Arc.Tip,Axis,6,.5,R,.45*R,.16*R,Rose,Petal,Flex,K,.2,.55);
            Bed.Petals(Arc.Tip+Axis*.7,Axis,5,.4,.74*R,.4*R,.52*R,Petal,Blush,Flex,K+.5);
            Bed.Turn(Arc.Tip+Axis*.9,Axis,{{0.,1.8,Gold,Flex},{2.4,0.,Gold,Flex}},4,K);
        }
        Fallen(V(18,-23,0));
        Fallen(V(29,-29,0));
        break;
    }
    default:
        // Moss grass, thin enough to see the blossom that fell in it.
        Bed.Lawn({Hakone.Hue,18.,2.6,.95,.5,.5},11,104.);
        for(int K=0;K<6;++K)Fallen(Bed.Flock(K,96.));
    }
}

// Maple vale: sedge under fallen leaves, bracken, spider lilies, chrysanthemums.
static void NightMarket(FBed& Bed,int Variant)
{
    const C Umber=Tone(0x5b2d22),Copper=Tone(0xad6130),Honey=Tone(0xe6a850),Straw=Tone(0xf8e0a6);
    const C Wine=Tone(0x8a2f38),Scarlet=Tone(0xc5403a),Flame=Tone(0xea7442),Olive=Tone(0x6f7538);
    const FSward Sedge{{Umber,Copper,Honey,Straw},26.,2.7,1.,.65,.75,.4};
    // A maple leaf, 11 triangles, come to rest on one edge. It is cut in one
    // piece: every lobe stands proud, the folds between them sink into shade and
    // the middle one has shoulders. The lobes are uneven and it keeps its stalk,
    // so it reads as a leaf and not as a star.
    auto Maple=[&](V Heart,double Heading,double Size,C Low,C High)
    {
        const V Normal=(V::UpVector+Ray(1.7*Heading)*.42).GetSafeNormal();
        const V U=(Ray(Heading)^Normal).GetSafeNormal(),W=Normal^U;
        // The outline from ear to ear: angle, lobe, share of its length and how
        // far that corner stands up into the light.
        static constexpr double Lobe[]={1.15,.95,.78,.5,.38},Vein[]={0,.8,-.72,1.65,-1.8};
        static constexpr double Rim[][4]={{-1.8,4,1,1},{-1.24,4,.72,0},{-.72,2,1,1},{-.42,2,.56,0},{-.2,0,.66,.6},{0,0,1,1},{.22,0,.7,.65},
            {.45,0,.4,0},{.8,1,1,1},{1.24,1,.36,0},{1.65,3,1,1}};
        double Long[5];
        for(int J=0;J<5;++J)Long[J]=Size*Lobe[J]*Bed.Vary(.9,1.1);
        const int Core=Bed.Put(Heart,Normal,Low,.02);
        for(const auto& E:Rim)
        {
            // The light rolls off a shoulder to its own side of the vein, so the
            // lobe is round and not a flat spike.
            const V Out=W*cos(E[0])+U*sin(E[0]),Aside=U*cos(E[0])-W*sin(E[0]);
            const double Lit=E[3],G=Long[int(E[1])]*E[2],Roll=2.6*Lit*(E[0]-Vein[int(E[1])]);
            const int Here=Bed.Put(Heart+Out*G+Normal*(.2*Lit*G),Normal+Out*FMath::Lerp(-.25,.4,Lit)+Aside*Roll,
                Mix(Low,High,.25+.75*Lit),.02+.12*Lit);
            if(Here>Core+1)Bed.Sew(Core,Here-1,Here);
        }
        Bed.Fleck(Heart,Heart-W*(.85*Size)+U*(.25*Size),U*.5,Low,Low,.02,.02);
    };
    switch(Variant)
    {
    case 0:
        // Wind-broken sedge has caught a few leaves.
        Bed.Tuft(Sedge,V(-30,5,0),12,9,11.,1.08,V(.16,.06,0));
        Bed.Tuft(Sedge,V(7,-15,0),9,7,9.,.86,V(.2,-.04,0));
        Bed.Tuft(Sedge,V(41,23,0),6,6,7.,.66,V(.14,.08,0));
        Bed.Spray(Arch(V(-34,9,0),.6,17.,36.,4.),.58,6,5.2,1.7,.8,Sedge.Hue,Honey,Straw,0.,1.);
        Maple(V(-4,14,2.4),.4,9.5,Scarlet,Flame);
        Maple(V(10,25,2.4),2.9,7.5,Copper,Honey);
        Maple(V(-52,-21,2.4),1.9,8.5,Wine,Scarlet);
        Maple(V(48,-17,2.4),5.1,9.,Scarlet,Honey);
        break;
    case 1:
    {
        // Bracken on the turn. Fronds rise one by one from a creeping root and
        // nod downwind, some copper, some gold and a few still green. X, Y,
        // heading, reach, rise, width and curl.
        const C Stalk=Mix(Umber,Copper,.45);
        const C Turned[][2]={{Copper,Mix(Copper,Honey,.6)},{Mix(Copper,Honey,.55),Straw},{Mix(Olive,Copper,.35),Honey}};
        const double Plume[][7]={{-38,-6,.25,58,35,28,-.15},{-20,-25,-.35,50,31,25,.3},{9,8,.45,47,33,23,-.25},{-27,13,1.,44,37,22,-.4},
            {27,-10,-.5,34,22,18,.35},{-47,24,1.6,25,19,14,-.35},{41,31,.15,21,15,12,.3},{-45,-27,-1.,18,13,11,.5}};
        for(int K=0;K<8;++K)
        {
            const auto& S=Plume[K];
            const FArc Arc=Arch(V(S[0],S[1],0),S[2],S[3],S[4],.55*S[4],14.,.36,2,S[6]);
            Bed.Frond(Arc,S[5],2+int(S[3]/6.4),Stalk,Turned[K%3][0],Turned[K%3][1],.016*S[3],.36,.5);
        }
        Bed.Tuft(Sedge,V(-37,-18,0),8,8,11.,.75,V(.18,-.05,0));
        Maple(V(13,-46,2.4),.8,9.,Scarlet,Flame);
        Maple(V(25,46,2.4),4.1,8.,Wine,Scarlet);
        break;
    }
    case 2:
    {
        // Spider lilies. Petals curl back, and their threads sweep up and stream
        // to the lee like sparks.
        const double Stalk[][5]={{-28,3,.5,9,48},{-14,-12,-.3,8,41},{19,3,.3,8,34},{43,-16,.1,7,29}};
        for(int K=0;K<4;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=S[4]/46.,R=K?8.:9.2;
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            Bed.Stem(Arc,1.05,0.,Umber,Olive,Flex);
            for(int J=0;J<6;++J)
            {
                const double A=K+Tau*(J+Bed.Vary(-.2,.2))/6.,Long=R*Bed.Vary(.8,1.16);
                Bed.Blade(Arch(Arc.Tip,A,Long,.62*R,R,0.,.68),2.9,{Wine,Scarlet,Flame,Flame},Flex,Flex*1.1);
            }
            for(int J=0;J<5;++J)
            {
                const double A=S[2]+.62*(J-2.)+Bed.Vary(-.25,.25),Long=R*Bed.Vary(1.2,1.7);
                Bed.Blade(Arch(Arc.Tip,A,Long,.2*R,-.72*R,0.,.55),.9,{Scarlet,Flame,Straw,Straw},Flex,Flex*1.15);
            }
        }
        Bed.Tuft({{Tone(0x35452b),Olive,Honey,Straw},22.,2.4,1.,.6,.6},V(-13,-3,0),9,6,19.);
        break;
    }
    case 3:
    {
        // Chrysanthemums: small double heads over broad leaves, three of them
        // jostling and two gone ahead. The last figure is the length of a petal.
        const C Amber=Tone(0xe8962f),Cream=Tone(0xffe6a0);
        const double Stalk[][6]={{-37,-4,.3,9,31,8.2},{-25,-16,-.4,8,23,6.6},{-23,7,.6,9,26,7.2},{18,9,.2,8,21,6.9},{46,-8,-.1,7,17,5.8}};
        for(int K=0;K<5;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=.2+.013*S[4],R=S[5];
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            const V Axis=(Arc.Along(1.)+Lift(.35)).GetSafeNormal();
            Bed.Stem(Arc,1.1,0.,Umber,Olive,Flex);
            Bed.Whorl(Arc,.34,.8,4,10.5,5.2,.4,.1,Tone(0x3f4a2c),Olive,Flex,.75);
            Bed.Petals(Arc.Tip,Axis,8,.6,R,.26*R,-.02*R,Copper,Honey,Flex,K);
            Bed.Petals(Arc.Tip+Axis*.6,Axis,5,.4,.66*R,.28*R,.42*R,Amber,Cream,Flex,K+.3);
        }
        break;
    }
    default:
        // Thin sedge, and the season's litter lying where the grass caught it.
        Bed.Lawn({Sedge.Hue,18.,2.4,1.1,.5,.5},10,103.);
        for(int K=0;K<8;++K)
        {
            const V Spot=Bed.Flock(K,98.);
            const double A=Bed.Vary(0.,Tau),Long=Bed.Vary(4.8,7.6);
            Bed.Kite(Spot-Lift(1.2),Spot+Ray(A)*Long+Lift(1.9),Ray(A+Tau*.25)*(.39*Long),Lift(.9),
                K%3?Copper:Wine,K%3==1?Honey:Flame,0.,.1);
        }
    }
}

// Saffron dunes: long dune grass, trailing stonecrop, torch aloe and sun cups.
static void Sunwash(FBed& Bed,int Variant)
{
    const C Clay=Tone(0x8b5029),Sand=Tone(0xc99247),Wheat=Tone(0xefcf8a),Bone=Tone(0xfff3d2);
    const C Sage=Tone(0x577f66),Mint=Tone(0xa4c79d),Coral=Tone(0xe27a5e);
    const FSward Dune{{Clay,Sand,Wheat,Bone},34.,2.3,1.1,.75,.95,.5};
    switch(Variant)
    {
    case 0:
    {
        // Long arcs whose tips hang low enough to draw in the sand.
        const double Seed[][5]={{-39,-1,.4,18,40},{-28,-12,-.4,15,34},{-4,12,.8,16,35},{39,-18,-.1,13,27}};
        Bed.Tuft(Dune,V(-34,-5,0),11,7,9.,1.06,V(.22,.03,0));
        Bed.Tuft(Dune,V(-6,11,0),8,5,7.,.86,V(.18,.13,0));
        Bed.Tuft(Dune,V(37,-17,0),6,4,6.,.66,V(.24,-.06,0));
        Bed.Tuft(Dune,V(54,3,0),4,3,4.,.5,V(.2,.05,0));
        for(const auto& S:Seed)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.12*S[4]),.56,7,5.,1.4,.6,Dune.Hue,Sand,Bone,0.,1.2);
        break;
    }
    case 1:
    {
        // Stonecrop. Plump runners trail downwind and blush at their growing
        // tips, with one open rose, two wands of silver sage and coral scapes.
        // X, Y, heading, reach and curl.
        const double Runner[][5]={{-47,-8,.45,56,-.4},{-37,6,1.2,35,-.5},{-26,-20,-.5,41,.4},{23,17,.3,26,-.3}};
        const double Wand[][5]={{-15,15,.5,11,24},{52,0,-.1,9,19}};
        const V Heart(36,-16,-2);
        for(const auto& S:Runner)
        {
            const FArc Arc=Arch(V(S[0],S[1],0),S[2],S[3],7.5,4.5,4.,.4,2,S[4]);
            Bed.Blade(Arc,1.6,{Clay,Sage,Sage,Coral},0.,.2);
            Bed.Creep(Arc,3+int(S[3]/8.),8.,4.4,Sage,Mint,Coral,.2);
        }
        for(int K=0;K<9;++K)
        {
            // The rose winds open in a spiral, widest to the lee. Its outer leaves
            // are as broad as a hand, so they get rounder shoulders.
            const double U=sqrt((K+.5)/9.),A=.5+Golden*K+Bed.Vary(-.25,.25),Long=U*(13.+3.5*cos(A))*Bed.Vary(.88,1.1);
            const V Tip=Heart+Ray(A)*Long+Lift(2.+Long*FMath::Lerp(1.2,.45,U)),Half=Ray(A+Tau*.25)*(.3*Long),Cup=Lift(.1*Long);
            const C Lit=K%3==1?Mint:Coral;
            if(K>3)Bed.Spoon(Heart,Tip,K%2?Half:-Half,Cup,Sage,Lit,0.,.08);
            else Bed.Kite(Heart,Tip,Half,Cup,Sage,Lit,0.,.08);
        }
        for(const auto& S:Wand)
        {
            const double Flex=.2+.014*S[4];
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            Bed.Blade(Arc,1.5,{Clay,Sage,Mint,Mint},0.,Flex,1.3);
            Bed.Whorl(Arc,.34,1.,8,6.8,2.5,.7,.05,Tone(0x5d7c68),Tone(0xc3d5b8),Flex);
        }
        for(int K=0;K<2;++K)
            Bed.Spray(Arch(V(36,-16,0),-.5+1.1*K,12.,27.-6.*K,5.),.55,6,3.4,1.8,.9,{Sage,Coral,Coral,Coral},Coral,Bone,0.,.8);
        Bed.Tuft(Dune,V(-49,20,0),6,5,7.,.62);
        break;
    }
    case 2:
    {
        // Torch aloe. Its leaves wind out in a spiral, long to the lee and short
        // to windward, under two wands of hanging bells. The inner ones stand up
        // and show their backs, so they are keeled. The outer ones lie down.
        const FFoil Aloe{5.2,.3,.2,Sage,Mint,Coral},Pup{3.8,.36,.2,Sage,Mint,Coral,1};
        const V Crown(-13,3,0),Young(39,-19,0);
        for(int K=0;K<10;++K)
        {
            const double U=(K+.5)/10.,A=.7+Golden*K+Bed.Vary(-.3,.3),Size=Bed.Vary(.82,1.12)*(1.+.3*cos(A)),Curl=Bed.Vary(-.4,.15);
            Bed.Flesh(Arch(Crown+Ray(A)*(2.+4.*U),A,Size*FMath::Lerp(12.,31.,U),Size*FMath::Lerp(27.,16.,U),FMath::Lerp(-3.,3.,U),
                14.,.44,2,Curl),Aloe,K<7?.4:0.,0.,.12);
        }
        const double Torch[][5]={{-11,2,.5,11,54},{-17,6,1.,9,41}};
        for(const auto& S:Torch)
        {
            const double Flex=S[4]/54.;
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            Bed.Stem(Arc,1.3,0.,Sage,Coral,Flex);
            Bed.Whorl(Arc,.62,1.,11,6.4,2.1,.1,1.1,Tone(0xd1483a),Tone(0xffc766),Flex,.45);
        }
        for(int K=0;K<6;++K)
        {
            const double A=.4+Golden*K+Bed.Vary(-.3,.3),Size=Bed.Vary(.8,1.15)*(1.+.25*cos(A)),Rise=Size*(K%2?12.:8.);
            Bed.Flesh(Arch(Young+Ray(A)*2.5,A,14.*Size,Rise,1.5,.9*Rise,.44),Pup,0.,0.,.08);
        }
        Bed.Tuft(Dune,V(-41,-24,0),7,5,9.,.62,V(.2,-.04,0));
        break;
    }
    case 3:
    {
        // Sun cups in the cobalt of the town's own tiles, each beside its own
        // feathered leaf. The last figure is the length of a petal, none for a
        // bud.
        const C Cobalt=Tone(0x2f52b8),Sky=Tone(0x8fb0f4),Pollen=Tone(0xffe9b0);
        const double Stalk[][6]={{-31,-4,.3,12,38,7.4},{-18,-14,-.4,11,31,6.2},{10,9,.6,10,27,6.8},{38,-4,-.1,10,23,5.8},{-43,15,.9,9,24,0}};
        for(int K=0;K<5;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=S[4]/42.,R=S[5];
            const double A=S[2]+(K%2?1.:-1.)*Bed.Vary(.2,1.1),Reach=Bed.Vary(18.,27.),Curl=Bed.Vary(-.4,.4);
            const V Foot(S[0],S[1],0);
            const FArc Arc=Upright(Foot,S[2],S[3],S[4]);
            const V Axis=(Arc.Along(1.)+Lift(.35)).GetSafeNormal();
            Bed.Stem(Arc,1.,0.,Clay,Sage,Flex);
            Bed.Frond(Arch(Foot+Ray(A)*4.,A,Reach,.6*Reach,.27*Reach,.42*Reach,.42,2,Curl),9.,5,Sage,Mint,Mint,.35);
            if(R<=0.)
            {
                Bed.Turn(Arc.Tip,Axis,{{-.5,0.,Sage,Flex},{2.8,2.3,Cobalt,Flex},{6.,0.,Sky,Flex}},5);
                continue;
            }
            Bed.Corolla(Arc.Tip,Axis,5,.5*R,.22*R,R,.5*R,2,Cobalt,Mix(Cobalt,Sky,.3),Sky,Flex,K);
            Bed.Petals(Arc.Tip+Axis*.5,Axis,4,.4,.72*R,.4*R,.72*R,Cobalt,Sky,Flex,K+.6);
            Bed.Turn(Arc.Tip+Axis*.6,Axis,{{0.,1.2,Pollen,Flex},{3.4,0.,Pollen,Flex}},3);
        }
        Bed.Tuft(Dune,V(23,-27,0),5,3,8.,.6,V(.2,-.04,0));
        break;
    }
    default:
        // Two washed pebbles that came to rest together, in thin dune grass.
        Bed.Pebble(V(-31,13,0),8.,4.4,.7,Tone(0x9a5a38),Tone(0xdba873));
        Bed.Pebble(V(-17,7,0),5.,3.,2.4,Tone(0xa8683f),Tone(0xeac694));
        Bed.Lawn({Dune.Hue,19.,2.1,1.2,.6,.55},8,101.);
    }
}

// Goldwind downs: combed gold, wild oats, barley and windmill anemones. It all
// leans along +X, so a hillside planted near zero yaw combs one way.
static void Windward(FBed& Bed,int Variant)
{
    const C Olive=Tone(0x6b6a2a),Reed=Tone(0x8d9642),Gold=Tone(0xba9c3a),Pale=Tone(0xf0d87c),Bone=Tone(0xfff6cc);
    const FSward Swell{{Olive,Gold,Pale,Bone},36.,2.8,.42,.4,1.15,.35};
    const V Breeze(.6,.05,0);
    switch(Variant)
    {
    case 0:
    {
        const double Seed[][5]={{-46,-11,.1,25,46},{-37,-19,-.2,22,41},{7,32,.25,24,43},{29,-44,-.1,19,34}};
        Bed.Tuft(Swell,V(-45,-12,0),12,11,13.,1.04,Breeze);
        Bed.Tuft(Swell,V(8,28,0),10,9,12.,.92,Breeze);
        Bed.Tuft(Swell,V(26,-46,0),7,6,9.,.7,Breeze);
        for(const auto& S:Seed)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.14*S[4]),.58,7,5.4,1.6,.7,Swell.Hue,Gold,Bone,0.,1.4);
        break;
    }
    case 1:
    {
        // Wild oats: loose hanging grains that shiver over a short turf.
        const double Stalk[][5]={{-38,8,.3,19,40},{-17,-28,-.4,17,34},{-6,24,.7,19,44},{19,-8,-.1,18,37},{44,19,.4,16,31},
            {-56,-20,.1,15,28},{12,47,1.,15,30}};
        for(const auto& S:Stalk)
        {
            const double Flex=S[4]/32.;
            const FArc Arc=Arch(V(S[0],S[1],0),S[2],S[3],S[4],.22*S[4],15.,.3,3);
            Bed.Blade(Arc,1.3,{Olive,Gold,Pale,Pale},0.,Flex,1.2);
            Bed.Whorl(Arc,.56,1.,6,5.8,2.1,.25,1.5,Gold,Bone,Flex,.7);
        }
        const FSward Turf{{Olive,Reed,Pale,Bone},22.,2.6,.8,.5,.75,.35};
        Bed.Tuft(Turf,V(-26,-5,0),7,7,17.,1.,V(.25,0,0));
        Bed.Tuft(Turf,V(24,15,0),5,6,14.,.86,V(.25,0,0));
        break;
    }
    case 2:
    {
        // Barley: bristling ears that bow downwind on thin straws.
        const double Stalk[][5]={{-27,-7,.15,19,50},{-9,11,.4,20,56},{5,-13,-.3,18,46},{20,7,.2,17,43},{-37,20,.5,16,38},
            {31,-22,-.1,16,36},{-16,-30,-.5,15,33}};
        for(const auto& S:Stalk)
        {
            const V Foot(S[0],S[1],0);
            const double Flex=S[4]/40.;
            const FArc Arc=Arch(Foot,S[2],S[3],S[4],.12*S[4],16.,.26,3);
            const V Axis=(Arc.Along(1.)+Ray(S[2])*.3).GetSafeNormal(),Top=Axis^Arc.Side;
            Bed.Blade(Arc,1.5,{Olive,Gold,Pale,Pale},0.,Flex,1.2);
            for(int J=0;J<10;++J)
            {
                // Two close rows of grain, each with its own long beard.
                const double Hand=J%2?1.:-1.,Slim=1.-.06*J;
                const V Base=Arc.Tip+Axis*(J-1.5);
                Bed.Fleck(Base,Base+Axis*(10.-.3*J)+(Arc.Side*(2.6*Hand)+Top*(J%3-1.))*Slim,(Arc.Side+Top*Hand)*(.5*Slim),
                    Gold,Pale,Flex,Flex*1.12);
            }
            Bed.Blade(Arch(Foot,S[2]+2.2,15.,24.,9.),3.,{Olive,Reed,Gold,Gold},0.,.6,.6);
        }
        Bed.Tuft(Swell,V(-6,0,0),8,7,21.,.66,V(.3,0,0));
        Bed.Tuft(Swell,V(27,-7,0),5,4,14.,.56,V(.3,0,0));
        break;
    }
    case 3:
    {
        // Windmill anemones: six pitched sails round a brass hub, faced upwind.
        // The last figure is the length of a sail.
        const C Sail=Tone(0xfff2da),Red=Tone(0xde5a48),Hub=Tone(0x28706f);
        const double Stalk[][6]={{-31,-7,.2,10,45,8.8},{-15,11,.5,10,36,7.4},{19,-10,-.2,9,30,8.},{44,6,.1,8,25,6.6}};
        for(int K=0;K<4;++K)
        {
            const auto& S=Stalk[K];
            const double Flex=S[4]/44.,R=S[5];
            const V Foot(S[0],S[1],0),Axis=V(-.5,.12*K-.15,.85).GetSafeNormal();
            const FArc Arc=Upright(Foot,S[2],S[3],S[4]);
            Bed.Stem(Arc,1.,0.,Olive,Reed,Flex);
            Bed.Petals(Arc.Tip,Axis,6,1.,R,.34*R,.8,Red,Sail,Flex,.5*K,.55,.6);
            Bed.Turn(Arc.Tip,Axis,{{-.3,1.7,Hub,Flex},{2.,0.,Gold,Flex}},5);
            for(int J=0;J<(K<2?2:1);++J)
            {
                // Feathered leaves stream from the foot of each stalk.
                const double A=S[2]+((J+K)%2?1.:-1.)*Bed.Vary(.25,1.1),Reach=Bed.Vary(20.,28.),Curl=Bed.Vary(-.4,.4);
                Bed.Frond(Arch(Foot+Ray(A)*4.,A,Reach,.65*Reach,.3*Reach,.45*Reach,.42,2,Curl),9.,5,Olive,Reed,Pale,.4);
            }
        }
        Bed.Tuft(Swell,V(3,-4,0),7,6,20.,.66,V(.35,0,0));
        break;
    }
    default:
        Bed.Lawn({Swell.Hue,20.,2.4,.6,.4,.65},13,106.,V(.45,.04,0));
    }
}

// Mirror flats: salt grass, glasswort, salt needles and sea lavender.
static void Saltglass(FBed& Bed,int Variant)
{
    const C Brine=Tone(0x5a9fa4),Mist=Tone(0x8ac6c4),Salt=Tone(0xe2f4ef),White=Tone(0xf6fdfb);
    const C Teal=Tone(0x35908c),Mint=Tone(0x8fdcc6),Blush=Tone(0xf7c0cb),Coral=Tone(0xee7f88);
    const C Shoal=Mix(Teal,Mint,.35);
    const FSward Cord{{Brine,Mist,Salt,White},29.,2.4,.65,.35,.7};
    switch(Variant)
    {
    case 0:
    {
        // Cordgrass, pale with salt, that leans under blushing seed.
        const double Seed[][5]={{-38,13,.5,11,38},{-28,3,-.3,9,34},{15,-3,.6,11,33},{38,-31,-.1,8,26}};
        Bed.Tuft(Cord,V(-33,8,0),13,12,11.,1.08,V(.12,.03,0));
        Bed.Tuft(Cord,V(13,-5,0),10,9,9.,.88,V(.13,-.05,0));
        Bed.Tuft(Cord,V(37,-33,0),7,7,7.,.66,V(.11,.04,0));
        for(const auto& S:Seed)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.05*S[4]),.6,7,4.8,1.6,.5,Cord.Hue,Coral,Blush,0.,.9);
        break;
    }
    case 1:
    {
        // Glasswort: jointed little candles that redden from the tip. One large
        // flock and one small bend the same way. X, Y and height.
        const double Candle[][3]={{-53,-13,16},{-44,-2,22},{-36,-17,25},{-27,-6,18},{-16,-22,14},{16,12,23},{28,4,16},{44,19,13}};
        for(int K=0;K<8;++K)
        {
            const auto& S=Candle[K];
            const double H=S[2]*Bed.Vary(.9,1.12),Flex=.15+.01*H,A=.15+Bed.Vary(-.6,.6),Curl=Bed.Vary(-.4,.4);
            const FArc Arc=Upright(V(S[0],S[1],0),A,.5*H,H,2,Curl);
            Bed.Blade(Arc,1.8,{Shoal,Shoal,Mint,Mint},0.,Flex,1.3);
            Bed.Whorl(Arc,.3,1.,8,8.5,2.5,1.6,0.,Shoal,K%3==0?Mint:K%3==1?Blush:Coral,Flex,.7);
        }
        Bed.Tuft(Cord,V(-32,-9,0),5,6,20.,.6);
        break;
    }
    case 2:
    {
        // Salt grows here in needles, and all but one lean to the lee. A small
        // stand of them is stained lilac. X, Y, heading, lean, length and girth.
        const C Blue=Tone(0x4f9fc6),Clear=Tone(0x9fdcf2),Violet=Tone(0x8a7cd0),Haze=Tone(0xc6bbf5);
        const double Needle[][6]={{-19,-3,.3,.22,33,2.6},{-25,4,.9,.36,26,2.2},{-14,-9,-.3,.42,24,2.1},{-9,3,.4,.62,19,1.8},
            {-29,-6,2.6,.3,17,1.7},{-20,9,1.3,.66,15,1.5},{-5,-6,-.1,.85,14,1.5},{-17,-16,-.8,.7,12,1.4},{31,11,.2,.3,15,1.7},
            {37,7,-.4,.6,11,1.4},{29,16,.9,.7,9,1.3},{8,-28,-.2,.35,12,1.5},{13,-31,-.7,.7,8,1.2},{50,18,.3,.5,8,1.2}};
        for(int K=0;K<14;++K)
        {
            const auto& N=Needle[K];
            const bool Stained=K>7 && K<11;
            Bed.Shard(V(N[0],N[1],0),Ray(N[2])*sin(N[3])+Lift(cos(N[3])),N[4],N[5],K,Stained?Violet:Blue,Stained?Haze:Clear,White);
        }
        Bed.Tuft(Cord,V(-37,-25,0),7,8,8.,.68);
        Bed.Tuft(Cord,V(17,29,0),4,4,6.,.52);
        break;
    }
    case 3:
    {
        // Sea lavender: a papery haze on wires that fork to the lee, over spoon
        // leaves.
        const C Lilac=Tone(0xa78fdc),Paper=Tone(0xf6c9da);
        const double Stalk[][5]={{-32,-6,.4,9,36},{-14,9,-.2,8,30},{13,-9,.3,7,26},{44,7,.1,7,22}};
        const double Fork[]={-.9,.75,-.15};
        for(const auto& S:Stalk)
        {
            const double Flex=S[4]/42.;
            const FArc Arc=Upright(V(S[0],S[1],0),S[2],S[3],S[4]);
            Bed.Stem(Arc,.9,0.,Teal,Mint,Flex);
            for(int J=0;J<3;++J)
            {
                const double T=.52+.17*J,Sway=Flex*Bend(T),Long=S[4]*(.48-.08*J),A=S[2]+Fork[J]+Bed.Vary(-.3,.3);
                Bed.Spray(Arch(Arc.On(T),A,.85*Long,.72*Long,.06*Long,0.,.42),.38,6,3.6,2.4,1.,
                    {Teal,Mint,Lilac,Lilac},Lilac,Paper,Sway,Sway+.2);
            }
            Bed.Whorl(Arc,.86,1.,3,3.8,2.5,.9,0.,Lilac,Paper,Flex);
        }
        Bed.Skirt(V(-28,-3,0),.1,5,19.,6.5,4.,Shoal,Mint,true);
        Bed.Skirt(V(14,-8,0),.3,5,13.,5.2,3.,Shoal,Mint,true);
        break;
    }
    default:
        // Thin salt grass, flakes curled up by the sun and two small needles.
        Bed.Lawn({Cord.Hue,18.,2.,.75,.35,.5},8,103.);
        for(int K=0;K<6;++K)
        {
            const V Spot=Bed.Flock(K,92.);
            const double A=Bed.Vary(0.,Tau),Long=Bed.Vary(6.,9.6);
            Bed.Kite(Spot-Lift(1.5),Spot+Ray(A)*Long+Lift(2.4),Ray(A+Tau*.25)*(.4*Long),Lift(1.),Mist,White,0.,0.);
        }
        Bed.Shard(V(38,-25,0),V(.3,.15,1.).GetSafeNormal(),8.5,1.4,.4,Brine,Mist,White);
        Bed.Shard(V(41,-23,0),V(.75,.5,1.).GetSafeNormal(),6.,1.1,2.1,Brine,Mist,White);
    }
}

// Moonlit marsh: dusk rushes, pennywort, parasol mushrooms and lure lilies.
static void Moon(FBed& Bed,int Variant)
{
    const C Dusk=Tone(0x352c66),Tide=Tone(0x5480aa),Lilac=Tone(0xb8aaf0),Glow=Tone(0xdafff3,.1f);
    const C Plum=Tone(0x503a96),Violet=Tone(0x8a62d2),Rim=Tone(0xe6b0f7,.04f);
    const FSward Rush{{Dusk,Tide,Lilac,Glow},31.,2.5,.75,.75,.95,.4};
    // 56 triangles with ten sides, 48 with eight or 21 for a young one with six,
    // whose stem runs out to a hair where the cap hides it.
    auto Parasol=[&](V Foot,double Heading,double Reach,double Height,double R,int Sides)
    {
        const bool Open=Sides>6;
        const double Flex=.018*Height;
        const FArc Arc=Upright(Foot,Heading,Reach,Height,Open?2:1);
        Bed.Stem(Arc,.17*R,Open?.11*R:0.,Dusk,Rim,Flex,Open?4:3);
        Bed.Cap(Arc.Tip,(Arc.Along(1.)+Lift(.8)).GetSafeNormal(),R,Sides,Open,Plum,Violet,Rim,Glow,Flex);
    };
    switch(Variant)
    {
    case 0:
    {
        // Dusk rushes, their seed still holding the moon.
        const double Seed[][5]={{-35,-1,.5,15,38},{-25,-13,-.3,13,33},{-1,14,.8,15,34},{47,-11,.1,12,26}};
        Bed.Tuft(Rush,V(-30,-7,0),12,11,11.,1.06,V(.17,.04,0));
        Bed.Tuft(Rush,V(-2,18,0),9,8,9.,.86,V(.13,.11,0));
        Bed.Tuft(Rush,V(47,-9,0),6,6,7.,.66,V(.19,-.03,0));
        for(const auto& S:Seed)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],S[3],S[4],.12*S[4]),.6,6,4.4,1.7,.7,Rush.Hue,Lilac,Glow,0.,1.1);
        Bed.Skirt(V(14,-19,0),-.2,5,13.,6.,4.,Mix(Dusk,Tide,.5),Mix(Tide,Lilac,.3));
        break;
    }
    case 1:
    {
        // Marsh pennywort. Leaves of every size crowd along one crooked runner,
        // lap over each other and turn their notches upwind, with two young
        // mushrooms among them. X, Y, height, radius and notch.
        const double Disc[][5]={{-43,-9,13,13,2.9},{-30,4,9,9.5,3.6},{-26,-17,15.5,11,2.5},{-13,-6,6.5,7.5,3.3},{-9,11,11.5,12,2.7},
            {11,3,8,8.5,3.9},{20,-9,12.5,10,3.},{38,-3,6.5,6.5,2.4},{49,-14,9,8,3.4}};
        for(int K=0;K<9;++K)
        {
            const auto& S=Disc[K];
            Bed.Pad(V(S[0]-5.,S[1]+2.,0),V(S[0],S[1],S[2]),S[3],S[4],Dusk,K%3==1?Mix(Tide,Violet,.4):Tide,Lilac,.024*S[2]);
        }
        Parasol(V(-2,-18,0),.3,3.,12.,4.8,6);
        Parasol(V(6,-22,0),.9,2.,8.,3.6,6);
        Bed.Tuft(Rush,V(-20,33,0),8,8,9.,.72,V(.14,.07,0));
        Bed.Tuft(Rush,V(30,20,0),5,5,6.,.56,V(.17,.02,0));
        break;
    }
    case 2:
        // Ribbed like the paper parasols of the town and lit from under the
        // brim. The two eldest stand close and the young ones have strayed.
        Parasol(V(-26,5,0),.5,9.,41.,14.,10);
        Parasol(V(-13,-10,0),-.2,8.,28.,10.2,8);
        Parasol(V(17,5,0),.3,6.,19.,7.2,8);
        Parasol(V(31,-6,0),-.3,3.,13.,5.2,6);
        Parasol(V(-47,-12,0),.9,3.,9.,4.2,6);
        Bed.Tuft(Rush,V(38,25,0),7,7,9.,.68,V(.14,.06,0));
        break;
    case 3:
    {
        // Lure lilies. The stems all bow downwind, each under a ragged bell, closed
        // at the shoulder, and its lit drop. X, Y, heading, reach, rise, drop and
        // curl.
        const C Amber=Tone(0xffa84a,.06f),Honey=Tone(0xffe08c,.1f);
        const double Lure[][7]={{-29,-4,.3,38,58,21,-.25},{-20,10,.9,31,47,18,-.35},{-13,-14,-.5,29,39,14,.3},{9,2,.05,25,31,11,.2}};
        for(int K=0;K<4;++K)
        {
            const auto& B=Lure[K];
            const double Flex=B[4]/48.,R=K%2?4.2:4.8;
            const FArc Arc=Arch(V(B[0],B[1],0),B[2],B[3],B[4],B[5],16.,.3,3,B[6]);
            Bed.Stem(Arc,1.2,0.,Dusk,Tide,Flex);
            Bed.Corolla(Arc.Tip,V::UpVector,5,.74*R,-.6*R,1.15*R,-1.7*R,1,Plum,Mix(Plum,Rim,.3),Rim,Flex,K);
            Bed.Turn(Arc.Tip,-V::UpVector,{{0.,0.,Plum,Flex},{1.5*R,.5*R,Honey,Flex*1.06},{2.4*R,0.,Amber,Flex*1.1}},5,K);
        }
        const FFoil Lance{4.8,.34,.3,Dusk,Tide,Lilac};
        for(int K=0;K<6;++K)
        {
            // One leaf to each side of the first three stems, and one of the six
            // is thrown back.
            const auto& B=Lure[K%3];
            const double A=B[2]+(K==4?2.6:(K<3?-1.:1.)*Bed.Vary(.3,1.2)),Size=Bed.Vary(.75,1.15),Curl=Bed.Vary(-.4,.4);
            Bed.Leaf(Arch(V(B[0],B[1],0)+Ray(A)*4.,A,27.*Size,21.*Size,13.*Size,15.,.4,2,Curl),Lance,0.,.45);
        }
        Bed.Tuft(Rush,V(34,-27,0),8,8,11.,.7,V(.17,-.05,0));
        break;
    }
    default:
    {
        // Thin dusk grass and a few bent sprigs of lit buds. X, Y, heading and
        // height.
        const double Sprig[][4]={{-42,-6,.5,18},{-28,-19,-.1,14},{39,23,.2,16}};
        Bed.Lawn({Rush.Hue,19.,2.2,1.,.5,.6},9,104.);
        for(const auto& S:Sprig)
            Bed.Spray(Arch(V(S[0],S[1],0),S[2],.9*S[3],S[3],.45*S[3],13.),.45,6,3.6,2.6,1.,{Dusk,Tide,Lilac,Lilac},Lilac,Glow,0.,.5);
    }
    }
}

using FRecipe=void(*)(FBed&,int);
constexpr FRecipe Recipes[]={Lantern,Beacon,Koi,NightMarket,Sunwash,Windward,Saltglass,Moon};
}

int PatchCount(int Region)
{
    return Region>=0 && Region<UE_ARRAY_COUNT(Understory::Recipes)?5:0;
}
void WildPatch(Reef::FReefMesh& M,int Region,int Variant)
{
    if(Variant<0 || Variant>=PatchCount(Region))return;
    const int First=M.P.Num();
    Understory::FBed Bed(M,60427+97*Region+Variant);
    Understory::Recipes[Region](Bed,Variant);
    Bed.Settle(First);
}
}
