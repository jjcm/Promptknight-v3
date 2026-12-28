#include "NightBrambles.h"

namespace ShoalArt
{
namespace Brambles
{
// Named one by one: other files in a unity build alias V at global scope.
using Reef::V;
using Reef::C;
using Reef::Dye;
using Reef::FPaint;
using Reef::FReefMesh;

constexpr double Tau=UE_DOUBLE_TWO_PI;
// Successive leaves turn by this angle, so no two ever stack.
constexpr double Golden=2.39996323;
// Every stem is rooted this far below the ground.
constexpr double Rooting=35.;

static V Ray(double A,double Z=0.){return V(cos(A),sin(A),Z);}
static V Lift(double Z){return V(0,0,Z);}
static V Unit(V P,V Otherwise=V(0,0,1)){return P.GetSafeNormal(1.e-8,Otherwise);}
static C Blend(C A,C B,double T){return FMath::Lerp(A,B,float(FMath::Clamp(T,0.,1.)));}
// Two axes across a unit direction, chosen so that X ^ Y = Z.
static void Basis(V Z,V& X,V& Y)
{
    X=Unit((FMath::Abs(Z.Z)>.9?V::ForwardVector:V::UpVector)^Z);
    Y=Z^X;
}

// Four pigments, from the shaded heart of a bush to its sunlit edge. A trace
// of glow reads as light through leaves.
struct FTone
{
    C Deep,Body,Lit,Spark;
    FTone(uint32 Shade,uint32 Mid,uint32 Bright,uint32 Rim,float Glow=.014f)
        :Deep(Dye(Shade,.4f*Glow)),Body(Dye(Mid,.6f*Glow)),Lit(Dye(Bright,Glow)),Spark(Dye(Rim,Glow)){}
    C At(double T) const
    {
        if(T<.36)return Blend(Deep,Body,T/.36);
        if(T<.72)return Blend(Body,Lit,(T-.36)/.36);
        return Blend(Lit,Spark,(T-.72)/.28);
    }
};
// Springs from its root towards a shoulder and ends at its tip.
struct FStem
{
    V Root,Bend,Tip;
    V At(double T) const {return FMath::Lerp(FMath::Lerp(Root,Bend,T),FMath::Lerp(Bend,Tip,T),T);}
    V Run(double T) const {return Unit(FMath::Lerp(Bend-Root,Tip-Bend,T));}
};
// Leaves the ground at Foot. The shoulder stands Rise high and Lean of the way
// out, and the tip hangs Drop below it. The curve itself stays under Rise.
static FStem Arch(V Foot,double Heading,double Reach,double Rise,double Drop,double Lean=.4)
{
    const V D=Ray(Heading),Climb=D*(Reach*Lean)+Lift(Rise);
    return {Foot-Climb*(Rooting/Rise),Foot+Climb,Foot+D*Reach+Lift(Rise-Drop)};
}
// Where a stem of Cuts pieces bends. Its foot is straight and partly buried, so
// the joints gather toward the arch, where a kink would show.
static double Station(int J,int Cuts){return 1.-pow(1.-double(J)/Cuts,1.25);}
// A point on a stem as it is drawn, in straight pieces from stop to stop. What
// is tied there meets the skin, where the true curve would stand clear of it.
static V Traced(const FStem& Stem,TArrayView<const double> Stops,double T)
{
    int J=1;
    while(J+1<Stops.Num() && Stops[J]<T)++J;
    return FMath::Lerp(Stem.At(Stops[J-1]),Stem.At(Stops[J]),(T-Stops[J-1])/(Stops[J]-Stops[J-1]));
}
// One ring of a turned form. A ring without girth is a point.
struct FRing
{
    V At;
    double R;
    C Tint;
};
// A pad of leaf: the middle of its widest ring, then half its length, half its
// width and the rise of its crown. Dial turns about it. Fall runs from zero at
// the crown to a quarter turn at the widest ring.
struct FPad
{
    V At,Size;
    double Yaw=0.;
    V Turned(V L) const {return Ray(Yaw)*L.X+Ray(Yaw+.25*Tau)*L.Y+Lift(L.Z);}
    static V Way(double Dial,double Fall){return V(cos(Dial)*sin(Fall),sin(Dial)*sin(Fall),cos(Fall));}
    V Skin(double Dial,double Fall,double Swell=1.) const {return At+Turned(Way(Dial,Fall)*Size*Swell);}
    V Facing(double Dial,double Fall) const {return Unit(Turned(Way(Dial,Fall)/Size));}
};

struct FBush
{
    FReefMesh& Mesh;
    const bool Far;
    const uint32 Seed;
    // The clump in hand. Light turns around it as one form, so its leaves
    // never shade like loose cards.
    V Hub=V(0,0,0);
    double Span=110.,Crest=60.;
    double Finish=.84;

    FBush(FReefMesh& In,bool Distant,uint32 Number):Mesh(In),Far(Distant),Seed(Number){}

    // Noise by index, never by sequence. Leaving detail out of the distant
    // bush cannot move a stem of the one it stands in for.
    double Dice(int K) const
    {
        uint32 H=(uint32(K)*0x9e3779b1u)^Seed;
        H^=H>>15;H*=0x85ebca6bu;
        H^=H>>13;H*=0xc2b2ae35u;
        H^=H>>16;
        return H/4294967296.;
    }
    double Dice(int K,double Lo,double Hi) const {return FMath::Lerp(Lo,Hi,Dice(K));}

    void Clump(V At,double Radius,double Height){Hub=At;Span=Radius;Crest=Height;}
    V Sky(V P) const {return Unit((P-Hub)/V(Span,Span,Crest)+Lift(.45));}
    // Zero in the heart of the clump and one at its outer crown.
    double Sun(V P) const
    {
        const V L=(P-Hub)/V(Span,Span,Crest);
        return FMath::Clamp(.1+.5*L.Z+.34*L.Size2D(),0.,1.);
    }
    // Bright on its own crown and dark at its own hem, so that every cloud lifts
    // off the one behind it.
    double Relief(const FPad& Pad,V P) const {return .16+.28*Sun(P)+.36*(P.Z-Pad.At.Z)/Pad.Size.Z;}
    // The side of a leaf that an eye outside the clump will meet: its face while
    // it lies down, its back once it stands. Some sky is mixed in.
    V Open(V P,V Along) const
    {
        const V Run=Unit(Along),Away=Unit((P-Hub)*V(1,1,0)+V(Run.X,Run.Y,0)*8.,V(1,0,0));
        return Unit((Run.Z>.45?Unit(Away-Run*(Run|Away)):Unit(Lift(1)-Run*Run.Z))+Lift(.5));
    }
    // Shades a sheet for both of its sides. The material turns this normal about
    // for the back of a leaf, so a face that looks inward leans just under the
    // horizon. Its back then meets the sky, where it would have been black.
    V Bask(V P,V Front) const
    {
        const V Flat(Front.X,Front.Y,0);
        if((Flat|(P-Hub))<0.)return Unit(Flat+Lift(FMath::Max(Front.Z-1.3*Flat.SizeSquared(),-.35)));
        return Unit(Front+Lift(.5-.6*Front.Z));
    }

    // The one place that packs a vertex for the material.
    int Put(V At,V Normal,C Tint)
    {
        Mesh.Vertex(At,Unit(Normal),FPaint(Tint,float(Finish)));
        return Mesh.P.Num()-1;
    }
    // Reef front faces wind clockwise. Out picks the side that faces the world.
    void Face(int A,int B,int D,V Out)
    {
        const V Front=(Mesh.P[D]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A]);
        if((Front|Out)<0.)Mesh.Tri(A,D,B);
        else Mesh.Tri(A,B,D);
    }
    void Face(int A,int B,int D){Face(A,B,D,Mesh.N[A]+Mesh.N[B]+Mesh.N[D]);}

    // LEAVES

    // One leaf, creased along its midrib. 2 triangles.
    void Leaf(V Base,V Along,V Out,double Width,C Low,C High,double Waist=.45,double Fold=.16)
    {
        const V Side=Unit(Out^Along,V(1,0,0)),Up=Unit(Along^Side),Normal=Bask(Base+Along*.5,Up)*.6+Out*.4;
        const V Mid=Base+Along*Waist-Up*(Width*Fold),Half=Side*(.5*Width);
        const C Middle=Blend(Low,High,.55);
        const int K=Put(Base,Normal,Low);
        Put(Mid-Half,Normal-Side*.34,Middle);
        Put(Base+Along,Normal,High);
        Put(Mid+Half,Normal+Side*.34,Middle);
        Face(K,K+1,K+2,Up);
        Face(K,K+2,K+3,Up);
    }
    // A broad leaf with round shoulders, arched from heel to tip. One half takes
    // more light than the other, which draws the midrib. 4 triangles.
    void Oval(V Base,V Along,V Out,double Width,C Low,C High,double Arc=.15)
    {
        const V Side=Unit(Out^Along,V(1,0,0)),Up=Unit(Along^Side),Normal=Bask(Base+Along*.5,Up)*.6+Out*.4;
        const V Half=Side*(.5*Width),Rise=Up*(Arc*Along.Size());
        const int K=Put(Base,Normal,Low);
        Put(Base+Along*.3+Rise*.8-Half,Normal-Side*.4,Blend(Low,High,.62));
        Put(Base+Along*.36+Rise*.86+Half,Normal+Side*.4,Blend(Low,High,.2));
        Put(Base+Along*.7+Rise*.72-Half*.8,Normal-Side*.4,Blend(Low,High,.94));
        Put(Base+Along*.76+Rise*.6+Half*.7,Normal+Side*.4,Blend(Low,High,.46));
        Put(Base+Along,Normal,High);
        for(int J=0;J<4;++J)Face(K+J,K+J+1,K+J+2,Up);
    }
    // The leaves round the end of a shoot, cut as one star. Each midrib stands
    // proud, and the folds between them sink into shade. A negative Droop cups
    // them like a young tip. 2*Leaves triangles.
    void Whorl(V At,V Axis,double R,int Leaves,double Droop,C Heart,C Fold,C Edge,int Key,double Notch=.6)
    {
        V X,Y;
        Basis(Axis,X,Y);
        // A deep cup shows its outside too. Its normals lie almost level, so that
        // neither side is lit from below.
        const bool Cup=Droop<-.5;
        const int K=Put(At,Axis,Heart),Rim=2*Leaves;
        for(int J=0;J<Rim;++J)
        {
            const bool Tip=J%2==0;
            const double A=Tau*(J+Dice(Key+J,-.26,.26))/Rim+Key,Long=R*(Tip?1.:Notch)*Dice(Key+J+20,.86,1.13);
            const V D=X*cos(A)+Y*sin(A),Normal=Cup?Axis*.35-D:Axis+D*(Tip?Droop+.35:Droop);
            Put(At+D*Long-Axis*(Long*(Tip?Droop:Droop+.2)),Normal,Tip?Edge:Fold);
        }
        for(int J=0;J<Rim;++J)Face(K,K+1+J,K+1+(J+1)%Rim,Axis);
    }
    // Three leaves from one heel, cut as a single stroke. 4 triangles.
    void Trefoil(V Base,V Along,V Out,double Width,C Low,C High)
    {
        const V Side=Unit(Out^Along,V(1,0,0)),Up=Unit(Along^Side),Normal=Bask(Base+Along*.5,Up)*.5+Out*.5;
        const V Half=Side*(.5*Width),Sag=Up*(.12*Width);
        const C Middle=Blend(Low,High,.55);
        const int K=Put(Base,Normal,Low);
        Put(Base+Along*.6-Half-Sag,Normal-Side*.34,High);
        Put(Base+Along*.48-Half*.32,Normal,Middle);
        Put(Base+Along,Normal,High);
        Put(Base+Along*.53+Half*.32,Normal,Middle);
        Put(Base+Along*.7+Half-Sag,Normal+Side*.34,High);
        for(int J=1;J<5;++J)Face(K,K+J,K+J+1,Up);
    }
    // A ruffled scallop: the frill of a fan, or a blade of sea lettuce. Its rim
    // rises and falls, and the light goes with it. 4 triangles.
    void Ruffle(V Base,V Along,V Out,double Width,C Low,C High)
    {
        // How far along, how far to the side in half widths, and the wave.
        static constexpr double Rim[][3]={{.52,-1.,-.6},{.76,-.5,.8},{1.,0.,-.5},{.79,.46,1.},{.6,1.,-.7}};
        const V Side=Unit(Out^Along,V(1,0,0)),Up=Unit(Along^Side),Normal=Bask(Base+Along*.5,Up)*.5+Out*.5;
        const int K=Put(Base,Normal,Low);
        for(const auto& Q:Rim)
        {
            const V D=Along*Q[0]+Side*(.5*Width*Q[1]);
            Put(Base+D+Up*(.1*Width*Q[2]),Normal-Unit(D)*(.45*Q[2]),Blend(Low,High,.8+.25*Q[2]));
        }
        for(int J=1;J<5;++J)Face(K,K+J,K+J+1,Up);
    }
    // A long leaf that bends at its belly. 4 triangles.
    void Blade(const FStem& Stem,double Width,V Out,C Low,C Mid,C High,double Belly=.5,double Fold=.18)
    {
        const V Chord=Stem.Tip-Stem.Root,Side=Unit(Out^Chord,V(1,0,0)),Up=Unit(Chord^Side);
        const V Knee=Stem.At(Belly),Edge=Knee-Up*(Width*Fold),Half=Side*(.5*Width),Normal=Bask(Knee,Up)*.6+Out*.4;
        const C Rim=Blend(Mid,High,.35);
        const int K=Put(Stem.Root,Normal,Low);
        Put(Edge-Half,Normal-Side*.36,Rim);
        Put(Knee,Normal,Mid);
        Put(Edge+Half,Normal+Side*.36,Rim);
        Put(Stem.Tip,Normal,High);
        Face(K,K+1,K+2,Up);Face(K,K+2,K+3,Up);
        Face(K+1,K+4,K+2,Up);Face(K+2,K+4,K+3,Up);
    }
    // Grass or a thin shoot. It is widest at the foot and shaded along its arch.
    // 2*Cuts-1 triangles.
    void Reed(const FStem& Stem,double Width,V Out,C Low,C High,int Cuts=2)
    {
        const V Chord=Stem.Tip-Stem.Root,Side=Unit(Out^Chord,V(1,0,0));
        const int K=Mesh.P.Num();
        for(int J=0;J<=Cuts;++J)
        {
            const double T=Station(J,Cuts);
            const V P=Stem.At(T),Normal=Bask(P,Unit(Stem.Run(T)^Side))*.7+Out*.3,Half=Side*(.5*Width*(1.-.52*T));
            const C Tint=Blend(Low,High,T);
            if(J==Cuts){Put(P,Normal,Tint);break;}
            Put(P-Half,Normal-Side*.2,Tint);
            Put(P+Half,Normal+Side*.2,Tint);
        }
        for(int J=0;J<2*Cuts-1;++J)Face(K+J,K+J+1,K+J+2,Chord^Side);
    }
    // A soft round arm. It is drawn as a ribbon and lit as a rod, with the light
    // rolling from one edge to the other, and it ripens through its own tones
    // from Low to High before it reaches End. Stops run from 0 to 1 and belong
    // where it bends hardest. Two triangles a piece, and one for the last.
    void Feeler(const FStem& Stem,double Width,V Out,const FTone& Tone,double Low,double High,C End,TArrayView<const double> Stops)
    {
        const V Chord=Stem.Tip-Stem.Root,Side=Unit(Out^Chord,V(1,0,0));
        const int K=Mesh.P.Num(),Last=Stops.Num()-1;
        for(int J=0;J<=Last;++J)
        {
            const double T=Stops[J];
            const V P=Stem.At(T),Normal=Unit(Bask(P,Unit(Stem.Run(T)^Side))*.7+Out*.3);
            if(J==Last){Put(P,Normal,End);break;}
            const V Half=Side*(.5*Width*(1.-.52*T));
            const C Tint=Tone.At(FMath::Lerp(Low,High,T));
            Put(P-Half,Normal-Side*.45,Tint);
            Put(P+Half,Normal+Side*.45,Tint);
        }
        for(int J=0;J<2*Last-1;++J)Face(K+J,K+J+1,K+J+2,Chord^Side);
    }
    // A rounded lobe that bends along its stem. It has no crease: the light
    // rolls across it as over a shell. 2*Rows triangles.
    void Lobe(const FStem& Stem,double Width,V Out,C Low,C Mid,C High,int Rows)
    {
        const V Chord=Stem.Tip-Stem.Root,Side=Unit(Out^Chord,V(1,0,0)),Up=Unit(Chord^Side);
        const int K=Mesh.P.Num();
        for(int J=0;J<=Rows+1;++J)
        {
            const double T=double(J)/(Rows+1);
            const V P=Stem.At(T),Normal=Unit(Bask(P,Unit(Stem.Run(T)^Side))*.6+Out*.4);
            const C Tint=T<.5?Blend(Low,Mid,2.*T):Blend(Mid,High,2.*T-1.);
            if(J==0 || J>Rows){Put(P,Normal,Tint);continue;}
            const V Half=Side*(.5*Width*pow(sin(.5*Tau*T),.6));
            Put(P-Half,Normal-Side*.5,Tint);
            Put(P+Half,Normal+Side*.5,Tint);
        }
        for(int J=0;J<2*Rows;++J)Face(K+J,K+J+1,K+J+2,Up);
    }
    // A pointed blade folded across its belly. It keeps an arch in the distance
    // for 2 triangles.
    void Crook(const FStem& Stem,double Width,V Out,C Low,C Mid,C High,double Belly=.5)
    {
        const V Chord=Stem.Tip-Stem.Root,Side=Unit(Out^Chord,V(1,0,0)),Up=Unit(Chord^Side);
        const V Knee=Stem.At(Belly),Half=Side*(.5*Width),Normal=Bask(Knee,Up)*.6+Out*.4;
        const int K=Put(Stem.Root,Normal,Low);
        Put(Knee-Half,Normal-Side*.2,Mid);
        Put(Knee+Half,Normal+Side*.2,Mid);
        Put(Stem.Tip,Normal,High);
        Face(K,K+1,K+2,Up);Face(K+1,K+3,K+2,Up);
    }
    // A feathered frond, 2*Teeth triangles. Swept teeth meet along the rib and
    // the last pair makes a spear. In the distance a single blade of 4.
    void Frond(const FStem& Stem,double Width,int Teeth,const FTone& Tone,double Value,double From=.2)
    {
        const V Run=Stem.Run(.6),Side=Unit(V::UpVector^Run,V(1,0,0)),Up=Unit(Run^Side);
        if(Far)
        {
            Blade(Stem,.84*Width,Up,Tone.At(Value-.24),Tone.At(Value+.04),Tone.At(Value+.34),.54);
            return;
        }
        // The rib stands at its foot and lies down at its tip, and the light
        // follows it over.
        auto Shade=[&](double T,double Hand){return Bask(Stem.At(T),Unit(Stem.Run(T)^Side))+Side*(.3*Hand);};
        const double Step=(1.-From)/Teeth;
        for(const double Hand:{-1.,1.})for(int K=0;K<Teeth;++K)
        {
            const bool Spear=K+1==Teeth;
            const double T=From+K*Step,Next=T+Step,Barb=Next+Step*(Spear?-.4:.55);
            const double Half=Width*(Spear?.11:.5*pow(sin(.5*Tau*(.06+.84*T)),.8));
            const int A=Put(Stem.At(T),Shade(T,Hand),Tone.At(Value-.18+.26*T));
            Put(Stem.At(Barb)+(Side*Hand-Up*.26)*Half,Shade(Barb,Hand),Tone.At(Value+.12+.3*T));
            Put(Stem.At(Next),Shade(Next,Hand),Tone.At(Value-.18+.26*Next));
            Face(A,A+1,A+2,Up);
        }
    }
    // An arching twig with its leaves in two ranks, like olive. Both ranks turn
    // their light side out and cup forward a little, so a bush of them never
    // breaks into loose chips. 5+2*Leaves triangles, or in the distance one
    // broad blade of 4.
    void Wand(const FStem& Stem,int Leaves,double Long,double Broad,double From,const FTone& Tone,C Bark,int Key)
    {
        const V Show=Open(Stem.At(.6),Stem.Run(.6));
        if(Far)
        {
            Blade(Stem,1.5*Long,Show,Tone.At(.14),Tone.At(.48),Tone.At(.84),.62);
            return;
        }
        Reed(Stem,2.6,Show,Bark,Blend(Bark,Tone.Body,.8),3);
        for(int J=0;J<Leaves;++J)
        {
            // The last one closes the tip.
            const bool Last=J+1==Leaves;
            const double U=(J+.5)/Leaves,T=Last?.97:FMath::Lerp(From,1.,U),Hand=J%2?1.:-1.,Size=(1.12-.44*U)*Dice(Key+J,.82,1.16);
            const V P=Stem.At(T),Run=Stem.Run(T),Out=Open(P,Run),Side=Unit(Out^Run)*Hand;
            const V Way=Last?Run:Unit(Side+Run*(.62+.5*U)+Out*Dice(Key+J+20,-.06,.38));
            const double Value=.2+.56*Sun(P)+Dice(Key+J+40,-.1,.1)+(Last?.1:0.);
            Leaf(P,Way*(Long*Size),Unit(Out+Side*.35),Broad*Size,Tone.At(Value-.24),Tone.At(Value+.2),.4);
        }
    }
    // A maple leaf: five lobes fanned from the stalk, 8 triangles. Three lobes
    // are left in the distance, 4 triangles.
    void Palm(V Base,V Along,V Out,double Width,C Low,C High)
    {
        if(Far){Trefoil(Base,Along,Out,Width,Low,High);return;}
        static constexpr double Turns[]={-1.95,-1.42,-.9,-.45,0.,.45,.9,1.42,1.95};
        static constexpr double Lobes[]={.52,.3,.88,.42,1.,.42,.88,.3,.52};
        const V Side=Unit(Out^Along,V(1,0,0)),Up=Unit(Along^Side),Normal=Bask(Base+Along*.5,Up)*.5+Out*.5;
        const int K=Put(Base,Normal,Low);
        for(int J=0;J<9;++J)
        {
            const V D=Along*cos(Turns[J])+Side*(.72*Width*sin(Turns[J]));
            Put(Base+D*Lobes[J]-Up*(J%2?0.:.1*Width),Normal+Side*(.3*sin(Turns[J])),Blend(Low,High,J%2?.4:1.));
        }
        for(int J=1;J<9;++J)Face(K,K+J,K+J+1,Up);
    }

    // FLOWERS

    // An open flower cut as one piece, so no sky shows between its petals. A
    // shaded notch parts each from the next. 2*Petals triangles, or one each in
    // the distance.
    void Bloom(V At,V Axis,double R,int Petals,double Cup,C Eye,C Rim,double Turn=0.)
    {
        V X,Y;
        Basis(Axis,X,Y);
        const int K=Put(At,Axis,Eye),Points=Far?Petals:2*Petals;
        for(int J=0;J<Points;++J)
        {
            const bool Notch=!Far && J%2;
            const double A=Turn+Tau*J/Points,Long=Notch?.76*R:R;
            const V D=X*cos(A)+Y*sin(A);
            Put(At+D*Long+Axis*(Long*Cup*(Notch?.72:1.)),Axis-D*(.7*Cup),Notch?Blend(Rim,Eye,.34):Rim);
        }
        for(int J=0;J<Points;++J)Face(K,K+1+J,K+1+(J+1)%Points,Axis);
    }
    // Loose down with sky between the tufts. One triangle each.
    void Tuft(V At,V Axis,double R,int Petals,double Cup,C Eye,C Rim,double Turn=0.)
    {
        V X,Y;
        Basis(Axis,X,Y);
        const double Half=.42*Tau/Petals;
        const int K=Put(At,Axis,Eye);
        for(int J=0;J<Petals;++J)
        {
            for(const double Hand:{-1.,1.})
            {
                const double A=Turn+Tau*J/Petals+Hand*Half;
                const V D=X*cos(A)+Y*sin(A);
                Put(At+(D+Axis*Cup)*R,Axis-D*Cup,Hand<0.?Rim:Blend(Rim,Eye,.16));
            }
            Face(K,K+1+2*J,K+2+2*J,Axis);
        }
    }
    // A camellia: six broad petals lie open behind four that still cup the
    // heart. 20 triangles, or 5 in the distance.
    void Rosette(V At,V Axis,double R,C Heart,C Petal,C Edge,double Turn)
    {
        if(Far){Bloom(At,Axis,R*1.05,5,.2,Petal,Edge,Turn);return;}
        Bloom(At,Axis,R,6,.12,Petal,Edge,Turn);
        Bloom(At+Axis*(.1*R),Axis,.6*R,4,.55,Heart,Edge,Turn+.4);
    }

    // TURNED FORMS

    // A skin through rings, 2*Sides triangles a step or Sides where it closes.
    // The frame is carried along, so a coil never pinches, and a profile that
    // turns back down its own axis lines the mouth it has made. Every other
    // corner stands out by Pleat, and the ones between are darker by Seam. From
    // ring Fine on there are twice as many corners, for a form that opens wide.
    // That one step takes 3*Sides, and neither of its rings may be a point.
    void Tube(TArrayView<const FRing> Rings,int Sides,double Pleat=0.,double Twist=0.,double Seam=0.,int Fine=MAX_int32)
    {
        const int Last=Rings.Num()-1;
        V Heading=Unit(Rings[Last].At-Rings[0].At),Axis=FMath::Abs(Heading.X)>.8?V::RightVector:V::ForwardVector;
        int Prior=0;
        for(int J=0;J<=Last;++J)
        {
            const FRing& Here=Rings[J];
            // Turning back keeps the old sense, so the corners stay paired.
            const V Fresh=Unit(Rings[FMath::Min(J+1,Last)].At-Rings[FMath::Max(J-1,0)].At,Heading);
            Heading=(Fresh|Heading)<0.?-Fresh:Fresh;
            Axis=Unit(Axis-Heading*(Axis|Heading));
            const V Across=Heading^Axis;
            // How the skin between two rings faces: away from the axis, then along it.
            auto Slope=[&](int K)
            {
                return FVector2D((Rings[K+1].At-Rings[K].At)|Heading,Rings[K].R-Rings[K+1].R).GetSafeNormal();
            };
            const FVector2D Flat(0.,0.),Below=J?Slope(J-1):Flat,Mean=Below+(J<Last?Slope(J):Flat);
            const bool Shut=Here.R<=0.,Opens=J && Rings[J-1].R<=0.,Parts=J && J==Fine;
            const int Row=Mesh.P.Num(),Corners=J<Fine?Sides:2*Sides;
            for(int S=0;S<(Shut?1:Corners);++S)
            {
                const double A=Tau*S/Corners+Twist*J;
                const V Out=Axis*cos(A)+Across*sin(A);
                Put(Here.At+Out*(Here.R*(S%2?1.+Pleat:1.-Pleat)),Shut?Heading*(J?1.:-1.):Out*Mean.X+Heading*Mean.Y,
                    Here.Tint*float(S%2?1.:1.-Seam));
            }
            for(int S=0;Parts && S<Sides;++S)
            {
                // One side below meets two above.
                const int Next=(S+1)%Sides,Middle=Row+2*S+1;
                const double A=Tau*(S+.5)/Sides+Twist*(J-.5);
                const V Skin=(Axis*cos(A)+Across*sin(A))*Below.X+Heading*Below.Y;
                Face(Prior+S,Middle,Row+2*S,Skin);
                Face(Prior+S,Prior+Next,Middle,Skin);
                Face(Prior+Next,Row+(2*S+2)%Corners,Middle,Skin);
            }
            for(int S=0;J && !Parts && S<Corners;++S)
            {
                const int Next=(S+1)%Corners;
                const double A=Tau*(S+.5)/Corners+Twist*(J-.5);
                const V Skin=(Axis*cos(A)+Across*sin(A))*Below.X+Heading*Below.Y;
                if(!Opens)Face(Prior+S,Prior+Next,Shut?Row:Row+S,Skin);
                if(!Shut)Face(Opens?Prior:Prior+Next,Row+Next,Row+S,Skin);
            }
            Prior=Row;
        }
    }
    // A woody stem that closes to a point, 6*Cuts-3 triangles. A single long
    // sliver stands for it in the distance.
    void Stalk(const FStem& Stem,double Thick,C Low,C High,int Cuts=2)
    {
        if(Far)
        {
            const V Out=Sky(Stem.At(.6)),Side=Unit(Out^(Stem.Tip-Stem.Root),V(1,0,0))*(1.2*Thick);
            const int K=Put(Stem.Root-Side,Out,Low);
            Put(Stem.Root+Side,Out,Low);
            Put(Stem.Tip,Out,High);
            Face(K,K+1,K+2,Out);
            return;
        }
        TArray<FRing,TInlineAllocator<5>> Rings;
        for(int J=0;J<=Cuts;++J)
        {
            const double T=Station(J,Cuts);
            Rings.Add({Stem.At(T),J<Cuts?Thick*(1.-.62*T*T):0.,Blend(Low,High,T)});
        }
        Tube(Rings,3);
    }
    // A berry, a bud or a paper husk: a spindle with its belly at Belly.
    // 2*Sides triangles.
    void Bud(V At,V Along,double R,int Sides,C Low,C Mid,C High,double Belly=.45,double Pleat=0.)
    {
        Tube({{At,0.,Low},{At+Along*Belly,R,Mid},{At+Along,0.,High}},Sides,Pleat);
    }
    // Skirts of bells down a stem, each hanging over the one below and smaller
    // toward the tip. 2*Bells triangles a tier.
    void Spire(const FStem& Stem,double From,int Tiers,int Bells,double R,const FTone& Tone,double Low,double High,int Key)
    {
        for(int J=0;J<Tiers;++J)
        {
            const double U=double(J)/(Tiers-1),T=FMath::Lerp(From,1.,U),Value=FMath::Lerp(Low,High,U);
            Whorl(Stem.At(T),Stem.Run(T),R*(1.-.64*U*U)*Dice(Key+J,.88,1.12),Bells,.9+.3*U,
                Tone.At(Value-.08),Tone.At(Value-.3),Tone.At(Value+.18),Key+J*37+60);
        }
    }

    // PADS

    // A kidney leaf, held where its stalk meets the cleft. Pale veins run to
    // every other point of the rim, the flesh puckers up between them and no
    // two parts of the rim hang level. 3*N triangles, or N in the distance.
    void Kidney(V Joint,V Axis,V Fore,double R,int N,const FTone& Tone,double Value,C Vein,int Key)
    {
        const V Side=Unit(Axis^Fore,V(0,1,0)),Front=Side^Axis;
        const int Rows=Far?1:2,Rays=N+1,Heel=Put(Joint,Axis,Far?Tone.At(Value+.16):Vein);
        for(int J=0;J<Rows;++J)for(int S=0;S<Rays;++S)
        {
            const bool Hem=J+1==Rows,Rib=S%2==0;
            const double A=FMath::Lerp(-2.7,2.7,double(S)/N),Wave=Dice(Key+S,-.07,.07);
            const double Long=R*(.98+.27*cos(A))*(Hem?(Rib?1.04:.93)+Wave:.54);
            const double Rise=R*(Hem?(Rib?-.15:-.24)+1.4*Wave:Rib?.02:.11);
            const V D=Front*cos(A)+Side*sin(A);
            Put(Joint+D*Long+Axis*Rise,Axis+D*(Hem?.6:.12),
                Blend(Tone.At(Value+(Hem?(Rib?.2:-.04):0.)+1.2*Wave),Vein,Far || !Rib?0.:Hem?.3:.62));
        }
        for(int S=0;S<N;++S)
        {
            const int A=Heel+1+S;
            Face(Heel,A,A+1);
            if(Far)continue;
            Face(A,A+1,A+Rays);
            Face(A+1,A+Rays,A+1+Rays);
        }
    }
    // The dark heart of a cloud, well inside its leaves. 7 triangles.
    void Core(const FPad& Pad,C Crown,C Hem)
    {
        const int Top=Put(Pad.Skin(0.,0.,.8),Lift(1),Crown);
        for(int S=0;S<7;++S)Put(Pad.Skin(Tau*S/7.,1.3,.86),Pad.Facing(Tau*S/7.,1.3),Hem);
        for(int S=0;S<7;++S)Face(Top,Top+1+S,Top+1+(S+1)%7);
    }
    // A billow of blossom or snow, open underneath, with a scalloped hem that
    // lets the stems show. Leafy clouds are made of these in the distance.
    // 3*Sides triangles.
    void Billow(const FPad& Pad,const FTone& Tone,double Shade,int Sides,int Key,double Swell=1.)
    {
        const V Peak=Pad.Skin(0.,0.,Swell);
        const int Top=Put(Peak,Lift(1),Tone.At(Relief(Pad,Peak)+Shade));
        for(int J=0;J<2;++J)for(int S=0;S<Sides;++S)
        {
            const double Grain=Dice(Key+J*11+S)-.5,Dial=Tau*(S+.5*J+.34*Grain)/Sides;
            const double Fall=J?1.64+(S%2?.2:-.12):.84+.2*Grain;
            const V P=Pad.Skin(Dial,Fall,Swell*(1.+.16*Grain));
            Put(P,Pad.Facing(Dial,Fall)*.7+Sky(P)*.3,Tone.At(Relief(Pad,P)+Shade+.1*Grain));
        }
        for(int S=0;S<Sides;++S)
        {
            const int A=Top+1+S,D=Top+1+(S+1)%Sides;
            Face(Top,A,D);
            Face(A,D,A+Sides);
            Face(D,A+Sides,D+Sides);
        }
    }
    // Visits Count evenly spread points of a pad, from one fall to another.
    // Each stroke is told where it is, which way is out and which is downhill.
    template<class TStroke>
    void Scatter(const FPad& Pad,int Count,double From,double To,int Key,TStroke Stroke) const
    {
        for(int J=0;J<Count;++J)
        {
            const double Fall=acos(FMath::Lerp(cos(From),cos(To),(J+Dice(Key+J,.25,.75))/Count));
            const double Dial=J*Golden+Tau*Dice(Key+97);
            const V P=Pad.Skin(Dial,Fall);
            Stroke(J,P,Pad.Facing(Dial,Fall),Unit(Pad.Skin(Dial,Fall+.12)-P));
        }
    }
};

// ---- 0 Tea Terraces. Emerald meadows.

// A tea bank clipped into clouds. Each is a crowd of leaf whorls round a dark
// heart, pale where it was cut last, and stands on its own stem so that daylight
// and boots pass underneath.
static void TeaCloud(FBush& B)
{
    const FTone Tea(0x12403b,0x237a49,0x74bf4a,0xe2f28e,.02f);
    const C Bark=Dye(0x4b3040,0.f),Rind=Dye(0x9a6c55,0.f),Cream=Dye(0xfff4e0,.04f),Pollen=Dye(0xffb83a,.03f);
    const FPad Pads[]={
        {V(-12,4,27),V(47,43,34),.3},{V(50,-28,20),V(44,38,28),-.5},{V(-66,-34,17),V(42,36,26),.9},
        {V(-42,60,14),V(40,34,25),2.2},{V(44,50,12),V(38,33,23),.7},{V(100,10,9),V(24,21,16),0.}};
    static constexpr int Whorls[]={10,8,8,7,5,3},Sides[]={6,6,6,5,5,4};
    B.Clump(V(0,0,0),112.,64.);
    for(int J=0;J<6;++J)
    {
        const FPad& Pad=Pads[J];
        const int Key=300+J*700;
        const V Foot=V(Pad.At.X,Pad.At.Y,0)*.4;
        const FStem Stem{Foot*.7-Lift(Rooting),Foot+Lift(.7*Pad.At.Z),Pad.At+Lift(.3*Pad.Size.Z)};
        if(J<4)B.Stalk(Stem,3.8-.4*J,Bark,Rind);
        else if(!B.Far)B.Reed(Stem,4.,Lift(1),Bark,Rind);
        if(B.Far)
        {
            // Toned to the average of the leaves and the shade between them.
            B.Billow(Pad,Tea,-.05,Sides[J],Key,1.1);
            continue;
        }
        B.Core(Pad,Tea.At(.16),Tea.Deep);
        const double R=8.+.28*Pad.Size.X;
        B.Scatter(Pad,Whorls[J],.1,1.6,Key,[&](int K,V P,V Out,V)
        {
            // Old whorls keep their blue-green and young ones run to yellow.
            const double Value=B.Relief(Pad,P)+B.Dice(Key+K+100,-.13,.14);
            B.Whorl(P+Out*2.,Unit(Out+Lift(.22)+Ray(Key+K)*.2),R*B.Dice(Key+K+130,.86,1.14),5,.42,
                Tea.At(Value+.02),Tea.At(Value-.38),Tea.At(Value+.22),Key+K*31+200);
        });
        // The next picking: tender cups on every crown, and a few flowers let go.
        if(J<5)B.Whorl(Pad.Skin(J*2.4,.34)+Lift(2),Unit(Ray(J*2.4)*.3+Lift(1)),9.5,3,-.85,Tea.Lit,Tea.Lit,Tea.Spark,Key+600,.5);
        if(J%2==0 && J<5)
        {
            const V Out=Pad.Facing(J*1.9+.8,.95);
            B.Bloom(Pad.Skin(J*1.9+.8,.95)+Out*7.,Unit(Out*.6+Lift(1)),8.,5,.28,Pollen,Cream,J);
        }
    }
}

// Camellia. Shoots climb out of one stool with their leaves in two glossy
// ranks, and open cream flowers where they turn over.
static void Camellia(FBush& B)
{
    const FTone Gloss(0x103a38,0x1c6a49,0x4fa850,0xc9ea8c,.02f);
    const C Bark=Dye(0x5f3f4a,0.f),Gold=Dye(0xffbe40,.04f),Cream=Dye(0xffe2cc,.04f),White=Dye(0xfffaf0,.045f);
    // Heading, reach, rise and drop.
    static constexpr double Shoots[][4]={
        {.2,50,88,13},{1.05,62,72,16},{1.8,44,95,12},{2.7,60,76,18},{3.5,66,63,17},{4.2,46,84,14},{5.05,64,70,18},{5.75,58,60,15}};
    B.Clump(V(0,0,0),84.,84.);
    for(int J=0;J<8;++J)
    {
        const auto& S=Shoots[J];
        const int Key=100+J*90;
        const FStem Stem=Arch(Ray(S[0])*(5.+J%3*3.),S[0],S[1],S[2],S[3],.34);
        const V Tip=Stem.At(.96),Out=B.Sky(Tip);
        B.Finish=.5;
        if(B.Far)
        {
            const V Along=Ray(S[0],-.1)*36.;
            B.Blade(Stem,31.,B.Open(Stem.At(.6),Stem.Run(.6)),Gloss.At(.12),Gloss.At(.44),Gloss.At(.8),.6);
            B.Trefoil(Tip-Along*.5,Along,Unit(Out+Lift(.8)),36.,Gloss.At(.4),Gloss.At(.78));
        }
        else B.Reed(Stem,3.,Ray(S[0],.2),Bark,Gloss.Body,3);
        for(int K=0;K<11 && !B.Far;++K)
        {
            // Eight up the shoot, longest at the foot, then a collar of three.
            const bool Collar=K>7;
            const double U=(K+.5)/8.,T=Collar?.95:FMath::Lerp(.2,.93,U),Long=(Collar?18.:25.-8.*U)*B.Dice(Key+K,.86,1.14);
            const V P=Stem.At(T),Run=Stem.Run(T),Show=B.Open(P,Run),Side=Unit(Show^Run)*(K%2?1.:-1.);
            const V Way=Collar?Ray(S[0]+(K-9)*1.9+.3,B.Dice(Key+K+20,-.3,.1)):
                Unit(Side+Run*(.3+.5*U)+Show*B.Dice(Key+K+20,.05,.5)-Lift(.18));
            const double Value=.16+.5*B.Sun(P+Way*Long)+B.Dice(Key+K+40,-.12,.12);
            B.Oval(P,Way*Long,Unit((Collar?Out:Show+Side*.3)+Lift(.35)),.54*Long,Gloss.At(Value-.22),Gloss.At(Value+.24));
        }
        B.Finish=.7;
        // Flowers look up more than out, so their faces show from every side.
        if(J%4!=3)B.Rosette(Tip+Out*5.,Unit(Out*.4+Lift(1)),B.Dice(Key+88,11.5,14.),Gold,Cream,White,J);
        else if(!B.Far)B.Bud(Tip+Out*2.,Out*13.,4.6,5,Gloss.Lit,Cream,White,.4);
    }
}

// Butterbur. Kidney leaves lap over one another at every height, each tipped out
// to its own patch of sky, and candles of pink blossom stand in the gaps.
static void Butterbur(FBush& B)
{
    const FTone Pad(0x164f43,0x2f8c55,0x8fcc5a,0xe9f3a6,.02f),Floret(0xa85f86,0xe594b5,0xffd0da,0xfff6ec,.03f);
    const C Stem=Dye(0x8a5468,0.f),Pale=Dye(0xcfe08e,.01f),Vein=Dye(0xeef5b8,.02f);
    // Heading, how far out the stalk stands, its height, the size of the leaf and
    // how far it tips. The last six are two companions.
    static constexpr double Leaves[][5]={
        {.5,7,81,31,.26},{2.75,22,69,31,.46},{4.9,27,59,32,.5},{1.3,32,48,30,.54},{3.75,36,38,29,.56},{5.95,38,29,27,.5},{2.2,41,22,24,.42},
        {.3,10,34,19,.4},{2.6,9,24,16,.45},{4.6,10,16,14,.4},{3.9,9,30,18,.4},{1.4,10,20,15,.45},{5.6,9,13,12,.4}};
    for(int J=0;J<13;++J)
    {
        const auto& L=Leaves[J];
        const bool Great=J<7;
        const V Home=Great?V(0,0,0):J<10?V(90,31,0):V(-71,-75,0),D=Ray(L[0]);
        const int Key=40+J*30,Rays=B.Far?(Great?6:4):J<3?12:Great?8:6;
        B.Clump(Home,Great?82.:30.,Great?82.:31.);
        // Every stalk springs from one crown and bows out under its own leaf.
        const V Foot=Home+D*(.2*L[1]),Joint=Home+D*L[1]+Lift(L[2]);
        const FStem Rise{Foot-Lift(Rooting),Foot+D*(.1*L[1])+Lift(.72*L[2]),Joint};
        if(B.Far || J<3)B.Stalk(Rise,Great?1.9:1.4,Stem,Pale,3);
        else B.Reed(Rise,Great?3.4:2.4,D,Stem,Pale,Great?3:2);
        B.Kidney(Joint,Unit(Lift(1)+D*L[4]),Ray(L[0]+B.Dice(Key+20,-.35,.35)),L[3],Rays,
            Pad,.3+.4*L[2]/82.+B.Dice(Key+21,-.08,.08),Vein,Key);
    }
    B.Clump(V(0,0,0),82.,60.);
    for(int J=0;J<2;++J)
    {
        const double A=J?.4:4.95;
        const V Foot=Ray(A)*50.;
        const FStem Core{Foot-Lift(Rooting),Foot+Lift(18),Foot+Ray(A)*6.+Lift(J?32:41)};
        if(B.Far){B.Blade(Core,17.,Ray(A,.4),Pale,Floret.Body,Floret.Spark,.8);continue;}
        B.Stalk(Core,3.2,Stem,Pale);
        B.Spire(Core,.46,5,4,8.8,Floret,.34,.8,500+J*300);
    }
    // Next year's leaves are still rolled.
    for(int J=0;J<3 && !B.Far;++J)
    {
        const V D=Ray(J*Golden+.9);
        B.Bud(D*(17.+4.*J)-Lift(12),D*5.+Lift(42.-5.*J),4.2-.4*J,5,Stem,Pad.Body,Pad.Spark,.62,.16);
    }
}

// ---- 1 Beacon Hill. Indigo firs and pale birches under snow.

// Creeping juniper after the first snow. Every other bough carries its own
// small load, a last one has slipped down into the heart, and frosted berries
// sit where the boughs fork.
static void SnowPillow(FBush& B)
{
    const FTone Fir(0x173f50,0x2a7076,0x68b2a4,0xdcf2ec,.02f),Snow(0x7f97d8,0xbacff6,0xeaf2ff,0xffffff,.01f);
    const C Plum=Dye(0x3a3f8c,0.f),Bloom=Dye(0xaab6f2,.01f);
    // Heading, reach, rise and drop.
    static constexpr double Boughs[][4]={
        {.1,106,46,24},{.72,84,38,14},{1.2,100,48,26},{1.85,80,36,12},{2.35,102,44,24},{2.95,88,40,16},
        {3.5,110,48,28},{4.1,82,38,12},{4.6,98,46,24},{5.15,88,38,16},{5.7,102,44,22}};
    static constexpr double Spires[][4]={{.42,56,72,17},{1.5,50,78,15},{2.5,60,66,20},{3.6,52,76,17},{4.6,60,68,20},{5.5,56,72,18}};
    B.Clump(V(0,0,0),112.,54.);
    for(int J=0;J<11;++J)
    {
        const auto& S=Boughs[J];
        const FStem Stem=Arch(Ray(S[0])*8.,S[0]+B.Dice(J,-.1,.1),S[1],S[2],S[3]);
        B.Frond(Stem,42.,J%2?8:10,Fir,.42+B.Dice(J+20,-.08,.08));
        if(J%2==0)
        {
            // A load sits where the bough is level. It hides the rib and lets the
            // needles show all round.
            const double Size=B.Dice(J+40,.82,1.2);
            const FPad Load{Stem.At(.58+.05*(J%3))+Lift(1),V(25,15,11)*Size,S[0]};
            if(B.Far)B.Bloom(Load.Skin(0.,0.),Lift(1),20.*Size,4,-.5,Snow.At(.8),Snow.At(.34),S[0]);
            else B.Billow(Load,Snow,.1,7,400+J*30);
            continue;
        }
        if(B.Far)continue;
        // The boughs between are only dusted.
        const FStem Dust{Stem.At(.46)+Lift(2),Stem.At(.68)+Lift(6),Stem.At(.92)+Lift(2)};
        B.Blade(Dust,15.*B.Dice(J+40,.8,1.2),Lift(1),Snow.Body,Snow.Lit,Snow.Spark,.45,.22);
        for(const double Hand:{-1.,1.})
            B.Bud(Stem.At(.45+.05*Hand)+Ray(S[0]+1.6*Hand)*5.,Lift(7.6),3.8,3,Plum,Plum,Bloom,.5);
    }
    for(int J=0;J<6 && !B.Far;++J)
    {
        const auto& S=Spires[J];
        B.Frond(Arch(Ray(S[0])*6.,S[0],S[1],S[2],S[3],.3),31.,8,Fir,.54+B.Dice(J+60,-.1,.1),.3);
    }
    B.Billow({V(-7,5,24),V(29,23,17),.4},Snow,.06,B.Far?5:9,760);
}

// Candle heather. Stiff wands wound with hanging bells, plum at the foot and
// frost at the tip. One in three has already frozen blue.
static void CandleHeath(FBush& B)
{
    const FTone Bells(0x4a2a68,0x9450ac,0xdd9cde,0xfcf2ff,.024f),Rime(0x3a4a9a,0x6d8edc,0xbcd9fa,0xffffff,.024f);
    const FTone Needle(0x1d4a55,0x36766e,0x7ab69c,0xdaf0e4,.02f),Snow(0x7f97d8,0xbacff6,0xeaf2ff,0xffffff,.01f);
    B.Clump(V(0,0,0),86.,90.);
    for(int J=0;J<11;++J)
    {
        const double U=(J+.4)/11.,A=J*Golden+B.Dice(J,-.2,.2),Out=44.*sqrt(U);
        const double Tall=FMath::Lerp(92.,50.,pow(U,1.2))*B.Dice(J+20,.9,1.04);
        const V Foot=Ray(A)*Out;
        const FStem Stem{Foot*.7-Lift(Rooting),Foot+Lift(.62*Tall),Foot+Ray(A+B.Dice(J+40,-.3,.3))*(8.+.6*Out)+Lift(Tall)};
        const FTone& Tone=J%3==1?Rime:Bells;
        if(B.Far)
        {
            B.Blade(Stem,19.,Ray(A,.5),Tone.At(.05),Tone.At(.46),Tone.At(.94),.62);
            continue;
        }
        // The five in the heart are the oldest and carry the longest spires.
        const bool High=J<5;
        B.Reed(Stem,2.6,Ray(A,.5),Needle.Deep,Tone.Deep);
        B.Spire(Stem,High?.38:.46,High?8:5,3,High?11.:9.6,Tone,.2,.86,700+J*350);
    }
    // Needled sprays spread round the foot, and two of them hold a little snow.
    for(int J=0;J<8;++J)
    {
        if(B.Far && J%2)continue;
        const double A=J*Tau/8.+B.Dice(J+70,-.2,.2);
        const FStem Stem=Arch(Ray(A)*16.,A,B.Dice(J+90,46.,60.),B.Dice(J+110,20.,29.),12.);
        B.Frond(Stem,B.Far?26.:19.,4,Needle,.44+B.Dice(J+80,-.1,.12),.16);
        if(J%4)continue;
        const FPad Load{Stem.At(.62),V(17,12,8),A};
        if(B.Far)B.Bloom(Load.Skin(0.,0.),Lift(1),14.,4,-.5,Snow.At(.8),Snow.At(.34),A);
        else B.Billow(Load,Snow,.1,6,560+J*20);
    }
}

// Frost thistle. Steel cones stand in two ruffs of silver thorn over a star
// of toothed leaves.
static void FrostThistle(FBush& B)
{
    const FTone Steel(0x243a7a,0x4570c4,0x9cc6f2,0xf6fcff,.02f),Thorn(0x25495f,0x46848e,0xa6d0d2,0xf0fafb,.02f);
    struct FHead
    {
        V Home,At;
        double Size;
        int Leaves;
    };
    const FHead Heads[]={
        {V(0,0,0),V(-7,5,69),1.,9},{V(0,0,0),V(37,24,55),.86,0},{V(0,0,0),V(-38,-25,49),.8,0},
        {V(82,-38,0),V(86,-42,37),.74,5},{V(-68,62,0),V(-74,64,31),.68,5}};
    for(int J=0;J<5;++J)
    {
        const FHead& Head=Heads[J];
        const bool Great=J<3;
        const int Key=30+J*60;
        const double Size=Head.Size;
        B.Clump(Head.Home,Great?72.:26.,Great?80.:42.);
        const V Lean=(Head.At-Head.Home)*V(1,1,0),Axis=Unit(Lean*.012+Lift(1));
        const FStem Stem{Head.Home+Lean*.1-Lift(Rooting),Head.Home+Lean*.35+Lift(.7*Head.At.Z),Head.At};
        B.Stalk(Stem,Great?2.4:1.8,Thorn.Deep,Steel.Body);
        V X,Y;
        Basis(Axis,X,Y);
        if(B.Far)
        {
            // Five broad thorns keep the star.
            B.Tuft(Head.At,Axis,27.*Size,5,.16,Steel.Body,Steel.Spark,J);
            if(Great)B.Bud(Head.At,Axis*(18.*Size),8.4*Size,3,Steel.Deep,Steel.Body,Steel.Lit,.36);
        }
        else
        {
            B.Bud(Head.At,Axis*(18.*Size),7.6*Size,Great?5:4,Steel.Deep,Steel.Body,Steel.Spark,.36,.12);
            const int Lower=Great?11:9,Upper=Great?8:0;
            for(int K=0;K<Lower+Upper;++K)
            {
                const bool High=K>=Lower;
                const double A=High?Tau*(K-Lower+.5)/Upper:Tau*K/Lower,Long=(High?18.:28.)*Size*B.Dice(Key+K,.86,1.1);
                const V D=X*cos(A)+Y*sin(A),Along=(D+Axis*(High?.75:.12))*Long;
                // The young heads keep a blue ruff, which holds its shape on snow.
                B.Leaf(Head.At+D*(3.*Size)+Axis*(High?2.:0.),Along,Unit(Axis-D*(High?.7:.1)),(High?5.4:Great?7.4:9.4)*Size,
                    High?Steel.Body:Great?Thorn.Body:Steel.Deep,High?Steel.Spark:Great?Thorn.Spark:Steel.Lit,.4,.1);
            }
            for(int K=0;K<(Great?2:0);++K)
            {
                const V Fork=Stem.At(.6+.14*K),D=Ray(J*2.1+K*2.6);
                B.Frond({Fork,Fork+D*10.+Lift(9),Fork+D*23.+Lift(5)},12.,4,Thorn,.6,0.);
            }
        }
        for(int K=0;K<Head.Leaves;++K)
        {
            if(B.Far && K%2)continue;
            const double A=K*Tau/Head.Leaves+B.Dice(Key+K+20,-.2,.2),Long=Great?B.Dice(Key+K+30,50.,66.):22.;
            B.Frond(Arch(Head.Home+Ray(A)*4.,A,Long,Great?30.:19.,Great?14.:8.),Great?25.:13.,Great?6:4,Thorn,.46+B.Dice(Key+K+40,-.08,.1));
        }
    }
}

// ---- 2 Koi Gardens. Blossom, bamboo and magnolia.

// Azalea terraces. Full cushions step down like petals on still water. Open
// flowers crowd over the deep rose of the ones behind, above a dark green hem.
static void AzaleaTerrace(FBush& B)
{
    const FTone Petal(0x86336c,0xcf5a88,0xf89fbd,0xffe6e8,.026f),Leafage(0x173f36,0x2f7a4c,0x74b65a,0xcfe58e,.02f);
    const C Bark=Dye(0x4a2f47,0.f),Rind=Dye(0x8a5d63,0.f),Eye=Dye(0xb02a62,.01f);
    const FPad Pads[]={
        {V(-16,-10,33),V(59,46,25),.2},{V(56,30,24),V(47,37,21),.9},{V(-66,46,18),V(44,34,19),-.5},{V(42,-52,14),V(40,32,17),.1}};
    static constexpr int Flowers[]={11,8,6,6},Leaves[]={7,5,5,4};
    B.Clump(V(0,0,0),112.,58.);
    for(int J=0;J<4;++J)
    {
        const FPad& Pad=Pads[J];
        const int Key=300+J*700;
        const V Foot=V(Pad.At.X,Pad.At.Y,0)*.38;
        B.Stalk({Foot*.7-Lift(Rooting),Foot+Lift(.6*Pad.At.Z),Pad.At+Lift(.2*Pad.Size.Z)},3.8-.4*J,Bark,Rind);
        // Up close the cushion is only the shade between flowers. In the distance
        // it takes the average of the two.
        B.Billow(Pad,Petal,B.Far?-.06:-.14,B.Far?6:7,Key,B.Far?1.08:.94);
        // The hem is leaf. A few longer strokes stand for it in the distance.
        B.Scatter(Pad,B.Far?(J?1:2):Leaves[J],1.44,1.74,Key+20,[&](int K,V P,V Out,V Down)
        {
            const double Size=B.Dice(Key+K+30,.88,1.2)*(B.Far?1.6:1.),Value=.34+B.Dice(Key+K+50,-.12,.18);
            if(B.Far)
            {
                const V Along=Unit(Out+Down*.5)*(24.*Size);
                B.Trefoil(P-Along*.4-Lift(2),Along,Unit(Out*.4+Lift(1)),21.*Size,Leafage.At(Value-.24),Leafage.At(Value+.24));
            }
            else B.Whorl(P,Unit(Out+Lift(.5)),18.*Size,3,.4,Leafage.At(Value),Leafage.At(Value-.34),Leafage.At(Value+.26),Key+K*31+300,.56);
        });
        if(B.Far)continue;
        B.Scatter(Pad,Flowers[J],.12,1.34,Key+100,[&](int K,V P,V Out,V)
        {
            // Open to the light near the crown, still blushing near the hem.
            const double Value=B.Relief(Pad,P)+B.Dice(Key+K+140,.06,.3);
            B.Bloom(P+Out*2.,Unit(Out+Lift(.4)),B.Dice(Key+K+160,12.,17.),5,.24,Eye,Petal.At(Value),K*1.3);
        });
    }
}

// Dwarf bamboo. Slim canes spring from one crown and open loose hands of
// pale-edged leaf at every node.
static void Sasa(FBush& B)
{
    const FTone Leafage(0x174738,0x36904f,0x9ccf5c,0xf4f3bc,.018f);
    const C Cane=Dye(0x6f9a4a,0.f),Gold=Dye(0xd9c468,0.f),Husk=Dye(0x7a4a3c,0.f);
    B.Clump(V(0,0,0),88.,86.);
    auto Hand=[&](V Node,V Run,double Turn,double Long,int Count,double Value)
    {
        const V Out=Ray(Turn),Side=Ray(Turn+.25*Tau);
        for(int K=0;K<Count;++K)
        {
            const double Splay=1.9*(double(K)/(Count-1)-.5),Size=Long*(1.-.18*FMath::Abs(Splay));
            const V Way=Unit(Out*cos(Splay)+Side*sin(Splay)+Run*.35);
            const FStem Stem{Node,Node+Way*(.5*Size)+Lift(.14*Size),Node+Way*Size-Lift(.3*Size)};
            B.Blade(Stem,.26*Long,Lift(1),Leafage.At(Value-.26),Leafage.At(Value),Leafage.At(Value+.34),.4,.14);
        }
    };
    for(int J=0;J<9;++J)
    {
        const double U=(J+.4)/9.,A=J*Golden+B.Dice(J,-.25,.25),Tall=FMath::Lerp(94.,58.,U)*B.Dice(J+20,.94,1.04);
        const FStem Stem=Arch(Ray(A)*(6.+22.*U),A,20.+22.*U,Tall,.1*Tall,.22);
        if(B.Far)
        {
            B.Stalk(Stem,1.6,Cane,Gold);
            for(int K=0;K<2;++K)
            {
                const V Node=Stem.At(K?.98:.68);
                const V Along=Ray(A+(K?.3:2.2),-.1)*(K?36.:30.);
                B.Trefoil(Node-Along*.42,Along,Lift(1),K?34.:28.,Leafage.At(K?.36:.2),Leafage.At(K?.74:.56));
            }
            continue;
        }
        B.Stalk(Stem,1.9,J%4==1?Gold:Cane,Gold);
        // Two leaves, then three, then four at the head.
        for(int K=0;K<3;++K)
        {
            const double T=.56+.21*K;
            Hand(Stem.At(T),Stem.Run(T),A+(K==2?0.:K?-1.5:1.7),(26.+2.*K)*B.Dice(J*5+K+40,.9,1.12),2+K,
                .3+.13*K+B.Dice(J*5+K+90,-.07,.07));
        }
    }
    // Young growth round the foot, and new canes still in their sheaths.
    for(int J=0;J<3;++J)
    {
        const double A=1.1+J*Tau/3.;
        const V Node=Ray(A)*46.+Lift(17);
        if(B.Far)
        {
            B.Trefoil(Node-Ray(A)*24.-Lift(18),Ray(A,.5)*42.,Lift(1),40.,Leafage.At(.12),Leafage.At(.58));
            continue;
        }
        B.Reed({Ray(A)*38.-Lift(Rooting),Ray(A)*40.+Lift(8),Node},2.2,Ray(A),Cane,Leafage.Body);
        Hand(Node,Lift(1),A,29.,4,.34);
        const V Foot=Ray(A+.9)*(17.+J*4.);
        B.Bud(Foot-Lift(10),Ray(A+.9)*4.+Lift(34.+J*9.),3.6,5,Husk,Blend(Husk,Gold,.6),Leafage.Lit,.5,.12);
    }
}

// Bleeding heart. Bowed wands carry a row of hearts, largest at the shoulder,
// each about to let go of one white drop.
static void HeartWand(FBush& B)
{
    const FTone Fern(0x1b4c43,0x3f8f63,0x96cd7a,0xe4f2b8,.016f);
    const C Wine=Dye(0xa62f62,.01f),Rose=Dye(0xe64a80,.03f),Pink=Dye(0xffa9c2,.045f),Milk=Dye(0xfff5ee,.045f);
    auto Heart=[&](V Hang,V Way,double R)
    {
        if(B.Far)
        {
            B.Leaf(Hang+Lift(.3*R),-Lift(2.5*R),Way,2.1*R,Pink,Rose,.36,.12);
            return;
        }
        // Half the outline, from the deep cleft over a round lobe to the point.
        // Each face swells between them and is lit along its shoulder.
        static constexpr double Edge[][2]={{0,-.46},{.5,0},{1.,-.5},{0,-1.95},{-1.,-.5},{-.5,0}};
        const V Side=Unit(V::UpVector^Way);
        for(const double Hand:{-1.,1.})
        {
            const V Out=Way*Hand;
            const int K=B.Put(Hang-Lift(.84*R)+Out*(.5*R),Out+Lift(.35),Pink);
            for(int J=0;J<6;++J)
                B.Put(Hang+Side*(Edge[J][0]*R)+Lift(Edge[J][1]*R),Out*.8+Side*Edge[J][0]+Lift(.75+.6*Edge[J][1]),J==3?Wine:Rose);
            for(int J=0;J<6;++J)B.Face(K,K+1+J,K+1+(J+1)%6,Out);
        }
        B.Leaf(Hang-Lift(1.6*R),-Lift(.95*R),Way,.72*R,Pink,Milk,.6,0.);
    };
    // Where it grows, heading, reach, rise and drop. How many hearts it holds
    // and the size of the first.
    struct FBow
    {
        V Foot;
        double Heading,Reach,Rise,Drop;
        int Hearts;
        double Size;
    };
    const FBow Bows[]={
        {V(6,-4,0),.35,82,104,38,6,8.4},{V(-6,4,0),2.6,74,96,36,5,7.9},{V(2,-8,0),4.4,66,80,30,4,7.3},{V(4,8,0),1.45,52,70,26,3,6.7},
        {V(-70,-62,0),3.9,36,50,19,2,5.7},{V(62,70,0),.9,34,45,17,2,5.3}};
    for(int J=0;J<6;++J)
    {
        const FBow& Bow=Bows[J];
        const bool Great=J<4;
        const int Key=40+J*60;
        const V D=Ray(Bow.Heading),Side=Ray(Bow.Heading+.25*Tau);
        B.Clump(Great?V(0,0,0):Bow.Foot,Great?84.:36.,Great?74.:36.);
        const FStem Stem=Arch(Bow.Foot,Bow.Heading,Bow.Reach,Bow.Rise,Bow.Drop,.3);
        if(B.Far)B.Reed(Stem,3.2,Unit(Lift(1)-D*.3),Wine,Rose);
        else B.Stalk(Stem,Great?1.35:1.,Wine,Rose,J<2?4:Great?3:2);
        for(int K=0;K<Bow.Hearts;++K)
        {
            if(B.Far && K%2)continue;
            const double T=FMath::Lerp(.54,.99,double(K)/(Bow.Hearts-1)),R=Bow.Size*(1.-.4*K/Bow.Hearts);
            // They turn a little on their threads.
            Heart(Stem.At(T)-Lift(2),Unit(Side+D*B.Dice(Key+K,-.5,.5)),B.Far?R*1.25:R);
        }
        // Ferny leaf springs from the foot and fills in beneath the wands.
        const int Leaves=Great?6:5;
        for(int K=0;K<Leaves;++K)
        {
            if(B.Far && K%3)continue;
            const double A=Bow.Heading+K*Golden,Long=(Great?B.Dice(Key+K+20,34.,46.):19.)*(B.Far?1.3:1.);
            const double Value=.32+.1*(K%3)+B.Dice(Key+K+40,-.08,.08);
            B.Trefoil(Bow.Foot+Ray(A)*(2.+2.*K)-Lift(4),Ray(A,.5+.24*(K%3))*Long,Ray(A,1.4),.8*Long,Fern.At(Value-.24),Fern.At(Value+.26));
        }
    }
}

// ---- 3 Night Market. Vermilion, copper and gold.

// Bracken on the turn. Long fronds roll over in copper and vermilion with a
// green one here and there, and maple leaves have settled in the litter.
static void CopperBracken(FBush& B)
{
    const FTone Turns[]={
        {0x5a2430,0xb24d2a,0xf08e3a,0xffd980,.016f},{0x681d33,0xcd3d2b,0xff7a39,0xffc766,.016f},{0x47472a,0x8a8035,0xd8b84b,0xf9e8a2,.016f}};
    const C Wine=Dye(0x8c2440,0.f),Flame=Dye(0xff9a3c,.016f),Gold=Dye(0xffd052,.016f);
    B.Clump(V(0,0,0),114.,66.);
    for(int J=0;J<11;++J)
    {
        // The outer fronds have fallen open and almost touch the ground.
        const double A=J*Tau/11.+B.Dice(J,-.16,.16),Reach=B.Dice(J+20,88.,108.),Rise=B.Dice(J+40,54.,66.);
        B.Frond(Arch(Ray(A)*7.,A,Reach,Rise,.64*Rise),46.,10,Turns[J%4==2?1:J%5==4?2:0],.4+B.Dice(J+60,-.08,.1));
    }
    for(int J=0;J<8;++J)
    {
        if(B.Far && J%2)continue;
        // No two of the young ones have opened as far, so the crown stays loose.
        const double A=J*Golden+B.Dice(J+180,.2,.8),Reach=B.Dice(J+80,34.,70.),Rise=B.Dice(J+100,66.,89.);
        B.Frond(Arch(Ray(A)*B.Dice(J+200,3.,14.),A,Reach,Rise,B.Dice(J+220,.22,.46)*Rise,B.Dice(J+240,.2,.38)),
            B.Dice(J+260,30.,40.),9,Turns[J%3==1?0:1],.6+B.Dice(J+120,-.12,.12),.28);
    }
    for(int J=0;J<7;++J)
    {
        if(B.Far && J%3)continue;
        const double A=J*Golden+1.4,Turn=B.Dice(J+140)*Tau;
        const V Rest=Ray(A)*(46.+8.*J)+Lift(3);
        B.Palm(Rest-Ray(Turn)*9.,Ray(Turn,.16)*21.,Ray(A+1.,3.),25.,J%2?Wine:Flame,J%2?Flame:Gold);
    }
    // Rust-coloured seedlings close the gaps at the foot.
    for(int J=0;J<10;++J)
    {
        if(B.Far && J%3)continue;
        const double A=J*Golden+2.6,Long=B.Dice(J+160,24.,34.);
        const FTone& Tone=Turns[J%3==2?2:0];
        B.Trefoil(Ray(A)*(18.+5.*J)-Lift(3),Ray(A,.7)*Long,Ray(A,1.2),.9*Long,Tone.At(.12),Tone.At(.6));
    }
}

// A maple in its third autumn. Five whips from one stool hold their leaves in
// level tiers, scarlet above and gold where the light comes through.
static void YoungMaple(FBush& B)
{
    const FTone Scarlet(0x7c2140,0xd0402e,0xff8636,0xffd768,.026f);
    const C Bark=Dye(0x5c3347,0.f),Rind=Dye(0xb45f5c,0.f);
    static constexpr double Whips[][4]={{.3,50,99,20},{1.6,62,83,23},{2.8,45,93,16},{4.,64,75,21},{5.2,56,89,23}};
    B.Clump(V(0,0,0),88.,88.);
    auto Spread=[&](V Node,double Heading,double Long,int Key)
    {
        // A tier dips toward its rim, so the leaves shingle like roof tiles and
        // turn their faces to anyone who walks by.
        const double Value=.2+.62*B.Sun(Node)+B.Dice(Key,-.12,.14);
        const V Along=Ray(Heading,B.Dice(Key+400,-.62,-.24))*Long;
        B.Palm(Node-Along*.12,Along,Unit(Ray(Heading,1.7)),1.08*Long,Scarlet.At(Value-.2),Scarlet.At(Value+.26));
    };
    for(int J=0;J<5;++J)
    {
        const auto& S=Whips[J];
        const int Key=30+J*40;
        const FStem Stem=Arch(Ray(S[0])*(4.+J%2*3.),S[0],S[1],S[2],S[3],.3);
        B.Stalk(Stem,1.75,Bark,Rind,3);
        for(int K=0;K<3;++K)
        {
            // The lowest tier begins at the knee and hides the bare wood.
            const double T=.33+.24*K,Heading=S[0]+(K%2?-1.15:1.15)+B.Dice(Key+K,-.3,.3),Reach=B.Dice(Key+K+5,14.,24.);
            const V Node=Stem.At(T),End=Node+Ray(Heading)*Reach+Lift(6);
            if(B.Far)
            {
                Spread(End-Ray(Heading)*10.,Heading,45.,Key+K+10);
                continue;
            }
            B.Reed({Node,FMath::Lerp(Node,End,.5)+Lift(4),End},1.8,Lift(1),Bark,Rind);
            Spread(End,Heading+.5,B.Dice(Key+K+15,25.,31.),Key+K+10);
            Spread(FMath::Lerp(Node,End,.7)-Lift(1),Heading-.8,B.Dice(Key+K+20,22.,28.),Key+K+12);
        }
        const V Tip=Stem.At(.98);
        if(B.Far){Spread(Tip-Ray(S[0])*14.,S[0],47.,Key+30);continue;}
        for(int K=0;K<3;++K)Spread(Tip-Lift(K),S[0]+(K-1)*1.35,B.Dice(Key+K+25,25.,31.),Key+K+30);
    }
    if(B.Far)return;
    // Suckers at the foot carry a few late leaves.
    for(int J=0;J<4;++J)
    {
        const double A=J*1.6+.9;
        const V Foot=Ray(A)*(20.+4.*J),Node=Foot+Ray(A)*5.+Lift(13.+4.*J);
        B.Reed({Foot-Lift(Rooting),Foot+Lift(6),Node},1.8,Ray(A),Bark,Rind);
        Spread(Node,A,B.Dice(J+300,21.,27.),J+310);
    }
}

// Paper lanterns. Husks hang from bowed stems in order of age, from new gold
// at the tip to old vermilion, and keep a coal of light inside.
static void PaperLantern(FBush& B)
{
    const FTone Leafage(0x4f4230,0x91793a,0xdcb44e,0xffe99c,.024f);
    const C Bark=Dye(0x6b3540,0.f),Rind=Dye(0xc96a42,0.f);
    const C Old=Dye(0xd83a2f,.07f),Ripe=Dye(0xff7030,.09f),New=Dye(0xffba4a,.1f),Seam=Dye(0x9c2a38,.02f);
    struct FBow
    {
        V Foot;
        double Heading,Reach,Rise,Drop;
        int Husks;
        double Size;
    };
    const FBow Bows[]={
        {V(5,-3,0),.5,64,112,34,3,1.05},{V(-5,3,0),2.5,58,98,34,3,.96},{V(0,-6,0),4.3,60,86,30,2,.92},{V(2,6,0),1.5,42,74,24,2,.84},
        {V(-78,-34,0),3.4,30,60,20,2,.62},{V(66,-66,0),5.6,28,54,18,2,.56}};
    for(int J=0;J<6;++J)
    {
        const FBow& Bow=Bows[J];
        const bool Great=J<4;
        const int Key=50+J*50;
        const V D=Ray(Bow.Heading),Side=Ray(Bow.Heading+.25*Tau);
        B.Clump(Great?V(0,0,0):Bow.Foot,Great?76.:32.,Great?80.:42.);
        const FStem Stem=Arch(Bow.Foot,Bow.Heading,Bow.Reach,Bow.Rise,Bow.Drop,.26);
        if(B.Far)B.Blade(Stem,Great?34.:21.,Unit(Lift(1)-D*.2),Leafage.At(.02),Leafage.At(.4),Leafage.At(.8),.6);
        else B.Stalk(Stem,Great?1.55:1.15,Bark,Rind,Great?3:2);
        for(int K=0;K<Bow.Husks;++K)
        {
            const double U=double(K)/(Bow.Husks-1),T=FMath::Lerp(.5,.97,U),Size=Bow.Size*(1.08-.22*U);
            const V Node=Stem.At(T),Hang=Node+Side*(K%2?4.:-4.)-Lift(3.4);
            const C Paper=U<.5?Blend(Old,Ripe,2.*U):Blend(Ripe,New,2.*U-1.);
            if(B.Far)
            {
                if(K%2==0)B.Bud(Hang,-Lift(27.*Size),12.*Size,4,Seam,Paper,Old,.42);
                continue;
            }
            // Three folds of paper wound round by hand, dark along the creases,
            // full at the shoulder and pinched shut below.
            B.Tube({{Hang,0.,Seam},{Hang-Lift(5.*Size),8.8*Size,Old},{Hang-Lift(15.*Size),10.6*Size,Paper},
                {Hang-Lift(28.*Size),0.,Ripe}},Great?6:4,.07,.34,.5);
            const double Value=.4+.3*U+B.Dice(Key+K,-.1,.1);
            B.Leaf(Node,Hang-Node,D,1.5,Bark,Seam,.5,0.);
            for(const double Hand:{-1.,1.})
                B.Leaf(Node,(Side*Hand+D*.45+Lift(.12))*(20.*Size),Lift(1)-D*.1,14.*Size,Leafage.At(Value-.24),Leafage.At(Value+.2));
        }
        if(B.Far)continue;
        const V Tip=Stem.At(.96);
        B.Trefoil(Tip,(D-Lift(.2))*(Great?21.:13.),Lift(1)+D*.2,Great?20.:12.,Leafage.At(.5),Leafage.Spark);
        // Broad old leaves cool the base.
        for(int K=0;K<(Great?3:2);++K)
        {
            const double A=Bow.Heading+K*Golden+.8,Long=Great?B.Dice(Key+K+20,28.,36.):18.;
            B.Trefoil(Bow.Foot+Ray(A)*4.-Lift(3),Ray(A,.55)*Long,Ray(A,1.3),.9*Long,Leafage.At(.06),Leafage.At(.5));
        }
    }
}

// ---- 4 Sunwash. Ochre desert.

// Saltbush. Silver twigs, leafed like olive, that the wind has rolled outward in
// low drifts. Gold daisies stand clear of the leaf on wiry stalks.
static void Saltbush(FBush& B)
{
    const FTone Silver(0x43675f,0x8aab96,0xcbdcbe,0xfdf9e2,.028f);
    const C Bark=Dye(0x7a5044,0.f),Eye=Dye(0xc25a1c,.02f),Gold=Dye(0xffc53d,.045f);
    B.Clump(V(0,0,0),108.,62.);
    for(int J=0;J<17;++J)
    {
        // Ten low twigs sprawl and seven short ones heap up the middle.
        const bool Low=J<10;
        const double A=Low?J*Tau/10.+B.Dice(J,-.2,.2):J*Golden+B.Dice(J,-.3,.3);
        const double Reach=Low?B.Dice(J+20,74.,102.):B.Dice(J+20,24.,54.),Rise=Low?B.Dice(J+40,38.,56.):B.Dice(J+40,60.,75.);
        const FStem Stem=Arch(Ray(A)*(Low?9.:5.),A,Reach,Rise,(Low?.5:.24)*Rise,Low?.42:.3);
        B.Wand(Stem,Low?12:10,Low?20.:18.,7.4,.16,Silver,Bark,100+J*60);
        if(J%3)continue;
        const V Foot=Stem.At(.62),Out=B.Sky(Foot),Top=Foot+Out*B.Dice(J+60,9.,15.)+Lift(Low?16.:9.);
        if(!B.Far)B.Reed({Foot,FMath::Lerp(Foot,Top,.5)+Out*2.,Top},1.3,Out,Silver.Body,Silver.Lit);
        B.Bloom(Top,Unit(Out*.35+Lift(1)),B.Far?10.:7.8,B.Far?3:5,.16,Eye,Gold,J);
    }
}

// Plume grass. A fountain of bleached blades throws up seven plumes that nod
// at different heights, still pink where the seed is young.
static void PlumeGrass(FBush& B)
{
    const FTone Straw(0x7d4a2a,0xc0883e,0xecc97e,0xfff2cc,.014f),Plume(0xb8707a,0xe8b09a,0xfbdcb6,0xfffaea,.022f);
    B.Clump(V(0,0,0),88.,84.);
    for(int J=0;J<64;++J)
    {
        if(B.Far && J%4)continue;
        // The first blades stand in the heart, the last lie nearly flat.
        const double U=(J+.5)/64.,A=J*Golden+B.Dice(J,-.3,.3);
        const double Reach=FMath::Lerp(18.,78.,U)*B.Dice(J+80,.8,1.06),Rise=FMath::Lerp(88.,50.,U)*B.Dice(J+160,.84,1.08);
        const FStem Stem=Arch(Ray(A)*(3.+9.*U),A,Reach,Rise,Rise*(.12+.62*U),.34);
        const double Value=.3+.34*(1.-U)+B.Dice(J+240,-.1,.16);
        B.Reed(Stem,B.Far?10.:4.6,Ray(A,.7),Straw.At(Value-.3),Straw.At(Value+.3),J>42 && !B.Far?3:2);
    }
    for(int J=0;J<7;++J)
    {
        const double A=J*Golden+.6,Tall=96.-5.5*J;
        const FStem Stem=Arch(Ray(A)*4.,A,22.+5.*J,Tall,.05*Tall,.16);
        B.Stalk(Stem,1.3,Straw.Body,Straw.Lit);
        // The last third of the stem is feather.
        const V Base=Stem.At(.6),Run=Stem.Run(.8),Droop=Ray(A)*5.-Lift(3);
        const FStem Vane{Base,Stem.At(.82)+Lift(2),Stem.At(1.)+Droop};
        B.Blade(Vane,B.Far?17.:9.,Ray(A,.8),Plume.At(.12),Plume.At(.52),Plume.At(.92),.5);
        if(B.Far)continue;
        for(int K=0;K<11;++K)
        {
            const double T=.04+.082*K;
            const V Way=Ray(K*Golden+J);
            B.Leaf(Vane.At(T),(Run*.9+Way*.62)*(17.-.8*K),Unit(Way+Lift(.6)),5.4,Plume.At(.16+.05*K),Plume.At(.6+.04*K),.5,.08);
        }
    }
    // Last year's blades, broken over at the base.
    for(int J=0;J<8 && !B.Far;++J)
    {
        const double A=J*Tau/8.+B.Dice(J+700,-.3,.3);
        B.Blade(Arch(Ray(A)*8.,A,B.Dice(J+720,46.,66.),24.,22.,.5),6.4,Lift(1),Straw.At(.02),Straw.At(.3),Straw.At(.62),.44);
    }
}

// An agave and her pups. Deep blue channels edged in coral, round one candle
// of amber bells.
static void AgavePups(FBush& B)
{
    const FTone Jade(0x1d5563,0x3f8f8d,0x8accb0,0xf2f0c0,.012f);
    const C Coral=Dye(0xef7a5c,.012f),Thorn=Dye(0x7c2c3c,0.f),Mast=Dye(0xa8485a,0.f);
    const C Amber=Dye(0xf08a2a,.02f),Honey=Dye(0xffd66a,.03f);
    B.Finish=.56;
    B.Clump(V(0,0,0),70.,64.);
    static constexpr double Stops[]={0.,.38,.76},Shares[]={.62,1.,.64};
    for(int J=0;J<22;++J)
    {
        // Every other sword stands in the distance, a little broader.
        if(B.Far && J%2)continue;
        const double U=(J+.5)/22.,A=J*Golden,Climb=FMath::Lerp(1.3,.24,pow(U,.8)),Half=(B.Far?12.5:9.)-1.5*U;
        const double Long=FMath::Lerp(50.,68.,U)*B.Dice(J,.92,1.08);
        const V Out=Ray(A),Side=Ray(A+.25*Tau),Way=Out*cos(Climb)+Lift(sin(Climb)),Up=Lift(cos(Climb))-Out*sin(Climb);
        const V Base=Out*(2.+7.*U)+Lift(9.-13.*U);
        const FStem Stem{Base,Base+Way*(.55*Long)-Up*(.05*Long),Base+Way*Long+Up*(.1*Long)};
        const double Value=.34+.2*U+B.Dice(J+40,-.08,.08);
        if(B.Far)
        {
            B.Blade(Stem,2.*Half,Up,Jade.At(Value-.3),Jade.At(Value+.04),Blend(Coral,Jade.Lit,.5),.42,-.16);
            continue;
        }
        // Three stations of a channel with a raised coral edge, then the thorn.
        const int K=B.Mesh.P.Num();
        for(int L=0;L<3;++L)for(int S=-1;S<2;++S)
        {
            const C Flesh=Jade.At(Value-.28+.2*L);
            B.Put(Stem.At(Stops[L])+Side*(S*Half*Shares[L])-Up*(S?0.:.36*Half*Shares[L]),Up-Side*(.34*S),
                S && L?Blend(Flesh,Coral,.34+.22*L):Flesh);
        }
        B.Put(Stem.Tip,Up,Thorn);
        for(int L=0;L<2;++L)for(int S=0;S<2;++S)
        {
            const int P=K+3*L+S;
            B.Face(P,P+1,P+3,Up);
            B.Face(P+1,P+4,P+3,Up);
        }
        B.Face(K+6,K+7,K+9,Up);
        B.Face(K+7,K+8,K+9,Up);
    }
    const V Pups[]={V(78,-34,0),V(-62,64,0),V(-52,-74,0)};
    for(int J=0;J<3;++J)
    {
        const double Size=1.-.16*J;
        B.Clump(Pups[J],26.,30.);
        B.Stalk({Pups[J]-Lift(Rooting),Pups[J]-Lift(12),Pups[J]+Lift(9)},6.*Size,Jade.Deep,Jade.Body);
        for(int K=0;K<9;++K)
        {
            if(B.Far && K%2)continue;
            const double A=K*Golden+J,Climb=1.24-.1*K,Long=27.*Size;
            const V Way=Ray(A)*cos(Climb)+Lift(sin(Climb)),Up=Lift(cos(Climb))-Ray(A)*sin(Climb),Base=Pups[J]+Ray(A)*2.-Lift(3);
            if(B.Far)B.Leaf(Base,Way*Long,Up,14.*Size,Jade.At(.1),Blend(Jade.Lit,Coral,.4),.42,-.14);
            else B.Blade({Base,Base+Way*(.5*Long)-Up*2.,Base+Way*Long+Up*3.},9.6*Size,Up,Jade.At(.12),Jade.At(.44),Coral,.42,-.2);
        }
    }
    // The candle stands off centre and leans with its own weight.
    B.Finish=.7;
    B.Clump(V(0,0,0),70.,64.);
    const FStem Candle{V(3,-2,-Rooting),V(5,-3,56),V(13,-6,88)};
    if(B.Far)
    {
        B.Stalk(Candle,2.6,Mast,Amber);
        B.Blade({Candle.At(.5),Candle.At(.76),Candle.At(1.)},17.,V(-.4,-.9,.2),Mast,Amber,Honey,.4);
        return;
    }
    B.Stalk(Candle,2.6,Mast,Amber,3);
    for(int K=0;K<14;++K)
    {
        const double T=.56+.031*K,Size=1.-.045*K;
        B.Bud(Candle.At(T),(Ray(K*Golden)*.9+Lift(.25))*(11.*Size),2.9*Size,3,Mast,Amber,Honey,.62);
    }
}

// ---- 5 Windward. Golden hills under a steady sea wind.

// Sea broom, combed into the shape of a breaking wave: a low back to windward,
// a crest, and yellow blossom thrown forward over the hollow. Each switch is
// green to its shoulder, and from there on two ranks of pea flowers.
static void SeaBroom(FBush& B)
{
    const FTone Broom(0x2a5a40,0x6ea246,0xbfd04e,0xfff0a2,.024f),Gorse(0xb8791c,0xf2b425,0xffdf45,0xfff6a8,.04f);
    const C Bark=Dye(0x5c5a45,0.f);
    // Foot, then how far the crest is thrown, how far it drifts and its height.
    static constexpr double Waves[][5]={
        {-74,8,70,8,46},{-62,-34,74,-10,52},{-58,44,68,16,50},{-38,-8,84,-6,72},{-36,26,82,10,70},{-34,-52,78,-22,60},
        {-30,66,72,26,54},{-10,6,92,4,84},{-6,-30,88,-14,80},{-4,42,84,20,76},{8,-60,74,-32,58},{16,20,88,10,72},{20,-14,84,-8,68},{14,64,66,34,52}};
    B.Clump(V(-4,0,0),104.,64.);
    for(int J=0;J<14;++J)
    {
        const auto& W=Waves[J];
        const int Key=60+J*50;
        const V Foot(W[0],W[1],0),Lean(-.22*W[2],-.3*W[3],W[4]);
        const FStem Stem{Foot-Lean*(Rooting/W[4]),Foot+Lean,Foot+V(W[2],W[3],.62*W[4])};
        const V Show=B.Open(Stem.At(.6),Stem.Run(.6));
        if(B.Far)
        {
            B.Blade(Stem,21.,Show,Broom.At(.16),Gorse.At(.36),Gorse.At(.8),.6);
            if(J%2==0)B.Bloom(Stem.At(.78)+Show*5.,Unit(Show+V(.35,0,.4)),11.5,3,.3,Gorse.At(.3),Gorse.At(.8),J);
            continue;
        }
        B.Reed(Stem,3.,Show,Bark,Broom.Lit,3);
        // Every other switch has a thinner one beside it that never flowered.
        if(J%2)B.Reed({Stem.Root,Stem.Bend+V(-7,5,5),Stem.Tip+V(-10,9,9)},2.2,Show,Bark,Broom.Spark);
        for(int K=0;K<15;++K)
        {
            const double T=FMath::Lerp(.2,.98,(K+.5)/15.);
            const V P=Stem.At(T),Run=Stem.Run(T),Out=B.Open(P,Run),Side=Unit(Out^Run)*(K%2?1.:-1.),Turned=Unit(Out+Side*.3);
            const double Value=.26+.5*B.Sun(P)+B.Dice(Key+K,-.13,.13);
            // Pea flowers are short, keeled and thrown open. Leaves lie close.
            if(T>.48)B.Leaf(P,Unit(Side+Run*.35+Out*.5)*(B.Dice(Key+K+20,11.,15.)*(1.24-.5*T)),Turned,9.4,Gorse.At(Value-.3),Gorse.At(Value+.18),.6,.24);
            else B.Leaf(P,Unit(Side*.7+Run+Out*.2)*B.Dice(Key+K+20,13.,18.),Turned,4.8,Broom.At(Value-.24),Broom.At(Value+.2),.4);
        }
    }
    // Dry bents stand in the lee.
    for(int J=0;J<12 && !B.Far;++J)
    {
        const V Foot(B.Dice(J+900,10.,72.),B.Dice(J+920,-56.,60.),0);
        B.Reed(Arch(Foot,B.Dice(J+940,-.4,.4),B.Dice(J+960,24.,40.),B.Dice(J+980,26.,40.),9.),3.4,V(.4,0,.9),Broom.Body,Broom.Spark);
    }
}

// Wild oats. Golden blades pour one way like water and carry long nodding
// sprays of grain, with three poppies burning low in the straw.
static void WildOats(FBush& B)
{
    const FTone Gold(0x6f6326,0xb8952f,0xefcf5c,0xfff6c2,.018f);
    const C Grain=Dye(0xd8a63e,.012f),Husk=Dye(0xfff0b4,.024f),Poppy=Dye(0xf04a30,.045f),Heart=Dye(0x3a1a2c,0.f),Olive=Dye(0x6b6a2a,0.f);
    B.Clump(V(4,0,0),86.,84.);
    // Everything grown here is carried a little downwind.
    auto Drift=[](double A,double Reach){return Ray(A)*Reach+V(.3*Reach+5.,0,0);};
    for(int J=0;J<58;++J)
    {
        if(B.Far && J%4)continue;
        const double U=(J+.5)/58.,A=J*Golden+B.Dice(J,-.3,.3);
        const V Way=Drift(A,FMath::Lerp(12.,62.,U)*B.Dice(J+70,.84,1.08));
        const double Rise=FMath::Lerp(84.,52.,U)*B.Dice(J+140,.86,1.08),Value=.3+.3*(1.-U)+B.Dice(J+210,-.1,.18);
        B.Reed(Arch(Ray(A)*(3.+10.*U),atan2(Way.Y,Way.X),Way.Size2D(),Rise,Rise*(.1+.6*U),.36),B.Far?10.:4.4,Ray(A,.7),
            Gold.At(Value-.3),Gold.At(Value+.3),J>38 && !B.Far?3:2);
    }
    for(int J=0;J<9;++J)
    {
        const double A=J*Golden+.9;
        const V Way=Drift(A,38.+3.*(J%4));
        const FStem Stem=Arch(Ray(A)*7.,atan2(Way.Y,Way.X),Way.Size2D(),118.-5.*J,40.-2.*J,.24);
        if(B.Far)
        {
            B.Blade(Stem,14.,Ray(A,.8),Olive,Grain,Husk,.74);
            continue;
        }
        B.Stalk(Stem,1.1,Olive,Grain);
        for(int K=0;K<9;++K)
        {
            // Grain hangs to either side and swings clear of the stalk.
            const double T=.56+.053*K;
            const V Side=Unit(V(-Way.Y,Way.X,0))*(K%2?1.:-1.),P=Stem.At(T);
            B.Leaf(P,Side*(6.4-.4*K)+Stem.Run(T)*4.-Lift(11.-.5*K),Unit(Side+Lift(.6)),4.8,Grain,Husk,.62,.2);
        }
    }
    for(int J=0;J<3;++J)
    {
        const double A=.7+J*2.2;
        const FStem Stem=Arch(Ray(A)*(34.+6.*J),A,16.,56.-7.*J,3.,.3);
        const V Axis=Unit(Ray(A)*.6+Lift(1));
        if(!B.Far)B.Reed(Stem,1.6,Ray(A),Olive,Olive);
        B.Bloom(Stem.Tip,Axis,B.Far?11.:10.,B.Far?3:5,.42,Heart,Poppy,J);
    }
    for(int J=0;J<8 && !B.Far;++J)
    {
        const double A=J*Tau/8.+B.Dice(J+500,-.3,.3);
        B.Blade(Arch(Ray(A)*7.,A,B.Dice(J+520,44.,62.),24.,20.,.5),6.6,Lift(1),Olive,Gold.At(.34),Gold.At(.7),.44);
    }
}

// Wind clocks. Seed globes balance on hollow stems above a rosette of toothed
// leaves. The wind has already emptied one side of the smallest.
static void WindClock(FBush& B)
{
    const FTone Leafage(0x2c5230,0x5f9440,0xb4cf5c,0xf8f0a8,.014f);
    const C Milk=Dye(0xfffbee,.03f),Silk=Dye(0xe9dfc4,.014f),Seed=Dye(0x7a5232,0.f),Stemlit=Dye(0xc08a5a,0.f);
    const C Eye=Dye(0xf59a1c,.014f),Sun=Dye(0xffdd38,.028f);
    struct FClock
    {
        V At;
        double R;
        int Seeds;
    };
    const FClock Clocks[]={{V(-10,4,68),17.,24},{V(34,-20,52),14.,20},{V(-34,-32,41),12.,13}};
    B.Clump(V(0,0,0),72.,72.);
    for(int J=0;J<3;++J)
    {
        const FClock& Clock=Clocks[J];
        const V Lean=Clock.At*V(1,1,0);
        B.Stalk({Lean*.1-Lift(Rooting),Lean*.4+Lift(.75*Clock.At.Z),Clock.At},2.1,Leafage.Body,Stemlit);
        if(B.Far)
        {
            const double R=1.02*Clock.R;
            B.Tube({{Clock.At-Lift(R),0.,Silk},{Clock.At-Lift(.36*R),.94*R,Silk},{Clock.At+Lift(.4*R),.92*R,Milk},{Clock.At+Lift(R),0.,Milk}},4,0.,.6);
            continue;
        }
        B.Bud(Clock.At-Lift(.24*Clock.R),Lift(.48*Clock.R),.24*Clock.R,4,Seed,Seed,Stemlit);
        for(int K=0;K<Clock.Seeds;++K)
        {
            // Evenly over the sphere. A bare cap faces upwind on the last one.
            const double Z=1.-2.*(K+.5)/Clock.Seeds*(J==2?.62:1.),A=K*Golden+J;
            V Way=Ray(A)*sqrt(1.-Z*Z)+Lift(Z);
            if(J==2)Way=V(Way.Z,Way.Y,-Way.X);
            const V Side=Unit(Way^V(.3,.5,.8),V(1,0,0))*.55,Tip=Clock.At+Way*(.84*Clock.R);
            const int P=B.Put(Clock.At+Way*(.2*Clock.R)-Side,Way,Seed);
            B.Put(Clock.At+Way*(.2*Clock.R)+Side,Way,Seed);
            B.Put(Tip,Way,Silk);
            B.Face(P,P+1,P+2,Way^Side);
            B.Tuft(Tip,Way,.36*Clock.R,3,.44,Silk,Milk,K);
        }
    }
    for(int J=0;J<11;++J)
    {
        if(B.Far && J%2)continue;
        const double A=J*Tau/11.+B.Dice(J+20,-.2,.2),Rise=B.Dice(J+40,22.,38.);
        B.Frond(Arch(Ray(A)*4.,A,B.Dice(J+60,54.,74.),Rise,.5*Rise),19.,6,Leafage,.44+B.Dice(J+80,-.1,.12),.16);
    }
    // Two younger flowers are still only suns.
    for(int J=0;J<2;++J)
    {
        const V Home=J?V(-66,54,0):V(76,48,0),At=Home+(J?V(-4,5,22):V(5,-3,31));
        B.Clump(Home,26.,34.);
        B.Stalk({Home-Lift(Rooting),Home+Lift(.7*At.Z),At},1.6,Leafage.Body,Leafage.Lit);
        const V Axis=Unit(V(.3,J?.3:-.2,1.));
        B.Bloom(At,Axis,B.Far?12.:11.,B.Far?3:9,.2,Eye,Sun,J);
        if(!B.Far)B.Bloom(At+Axis*2.,Axis,6.6,6,.5,Eye,Sun,J+.4);
        for(int K=0;K<5;++K)
        {
            if(B.Far && K%2)continue;
            const double A=K*Tau/5.+J;
            B.Leaf(Home+Ray(A)*2.-Lift(4),Ray(A,.42)*(27.-2.*K),Ray(A,2.),B.Far?12.:8.,Leafage.At(.16),Leafage.At(.62));
        }
    }
}

// ---- 6 Saltglass. Brine, salt and crystal.

// Salt anemones. Crowns of glassy feelers open on low pleated feet that grip the
// ground. The long ones roll over, the young ones still stand, and daylight
// falls between.
static void SaltAnemone(FBush& B)
{
    const FTone Brine(0x24678f,0x4fb6cf,0xaeece6,0xffffff,.024f),Lilac(0x5357a8,0x918fe0,0xd8d4ff,0xffffff,.024f);
    const C Blush=Dye(0xffbfc6,.03f),Coral=Dye(0xf27f88,.024f);
    struct FCrown
    {
        V Home;
        double Neck,Size;
        int Arms;
    };
    const FCrown Crowns[]={
        {V(-12,6,0),20.,1.,16},{V(70,-36,0),15.,.84,14},{V(-72,-50,0),13.,.76,12},{V(38,68,0),11.,.68,10},{V(-60,70,0),9.,.6,9}};
    // Every long arm turns over at the same share of its length. The joints
    // close in on that place, so that none of them bends much more than another.
    static constexpr double Steep[]={0.,.4,.58,.76,1.},Slack[]={0.,.45,.69,1.},Young[]={0.,.55,1.};
    B.Finish=.52;
    for(int J=0;J<5;++J)
    {
        const FCrown& Crown=Crowns[J];
        const FTone& Tone=J%3==1?Lilac:Brine;
        const double Size=Crown.Size;
        const int Key=40+J*60;
        const V Lip=Crown.Home+Lift(Crown.Neck);
        B.Clump(Crown.Home,62.*Size,74.*Size);
        if(B.Far)B.Stalk({Crown.Home-Lift(Rooting),Crown.Home,Lip+Lift(8)},9.*Size,Tone.Deep,Tone.Body);
        else B.Tube({{Crown.Home-Lift(Rooting),24.*Size,Tone.Deep},{Crown.Home+Lift(.62*Crown.Neck),8.*Size,Tone.At(.24)},
            {Lip,10.6*Size,Tone.At(.56)},{Lip+Lift(3),0.,Coral}},6,.12,.3,.3);
        for(int K=0;K<Crown.Arms;++K)
        {
            if(B.Far && K%2)continue;
            // Every third arm hangs lower than the rest and ends in blush.
            const double A=J+K*Tau/Crown.Arms+B.Dice(Key+K,-.13,.13),Long=Size*B.Dice(Key+K+20,50.,62.);
            const double Climb=Size*(K%3?B.Dice(Key+K+40,50.,66.):34.);
            const V Way=Ray(A),Root=Lip+Way*(7.*Size),Out=Way*.4+Lift(1);
            const FStem Arm{Root,Root+Way*(.42*Long)+Lift(Climb),Root+Way*Long+Lift(.4*Climb)};
            const C End=K%3?Tone.Spark:Blush;
            if(B.Far)B.Crook(Arm,19.*Size,Out,Tone.At(.14),Tone.At(.54),End);
            // The tall ones on the three great crowns get a joint more.
            else if(K%3 && J<3)B.Feeler(Arm,9.4*Size,Out,Tone,.16,.9,End,Steep);
            else B.Feeler(Arm,9.4*Size,Out,Tone,.16,.9,End,Slack);
        }
        for(int K=0;K<Crown.Arms/2;++K)
        {
            if(B.Far && K%2)continue;
            const double A=J+(2.*K+.5)*Tau/Crown.Arms,Tall=Size*B.Dice(Key+K+80,39.,50.);
            const V Way=Ray(A),Root=Lip+Way*(4.*Size);
            const FStem Arm{Root,Root+Way*(.16*Tall)+Lift(.6*Tall),Root+Way*(.56*Tall)+Lift(Tall)};
            if(B.Far)B.Crook(Arm,15.*Size,Way,Tone.At(.3),Tone.At(.66),Tone.Spark);
            else B.Feeler(Arm,7.4*Size,Way,Tone,.26,.9,K%3?Tone.Spark:Coral,Young);
        }
    }
}

// Glasswort. Jointed fingers stand like a candelabrum, sea green at the foot
// and blushing from the top down as the brine dries.
static void Glasswort(FBush& B)
{
    const FTone Wort(0x1d6a74,0x4bb3a4,0xaeeccb,0xf4fff0,.02f),Ripe(0x6f4a86,0xdc7591,0xffb3b6,0xfff0ea,.022f);
    B.Clump(V(0,0,0),84.,88.);
    B.Finish=.5;
    // One plant in three has turned early.
    auto Hue=[&](double Z,double Early)
    {
        const double T=FMath::Clamp(Z/94.,0.,1.);
        return Blend(Wort.At(.12+.76*T),Ripe.At(.2+.7*T),1.6*T-.52+Early);
    };
    for(int J=0;J<7;++J)
    {
        const int Key=50+J*40;
        const double U=(J+.4)/7.,A=J*Golden+B.Dice(J,-.2,.2),Early=J%3==1?.34:0.;
        const double Tall=FMath::Lerp(97.,62.,U)*B.Dice(J+10,.95,1.03);
        const FStem Stem=Arch(Ray(A)*(6.+30.*U),A,12.+36.*U,Tall,.04*Tall,.24);
        if(B.Far)B.Blade(Stem,11.5,Ray(A,.5),Hue(0.,Early),Hue(.44*Tall,Early),Hue(Tall,Early),.56);
        else
        {
            // Three swollen joints on a narrow foot, fluted. Each is fullest
            // just below its end and stands in the shoulder of the last, so the
            // pinch between two is a true fold with light on both its sides.
            static constexpr double Stops[][3]={{0.,.43,.478},{.448,.655,.718},{.675,.87,1.}};
            static constexpr double Girths[][3]={{1.6,4.7,1.2},{2.3,4.3,1.1},{2.1,3.6,0.}};
            static constexpr double Blush[][3]={{-9.,0.,-9.},{-9.,0.,-9.},{-9.,0.,6.}};
            for(int K=0;K<3;++K)
            {
                FRing Rings[3];
                for(int L=0;L<3;++L)
                {
                    const V P=Stem.At(Stops[K][L]);
                    Rings[L]={P,Girths[K][L],Hue(P.Z+Blush[K][L],Early)};
                }
                B.Tube(Rings,4,.1,.4,.24);
            }
        }
        for(int K=0;K<3;++K)
        {
            // Side fingers leave below a joint and turn up to the light.
            static constexpr double Forks[]={.31,.47,.71};
            const double Long=(31.-4.5*K)*B.Dice(Key+K,.88,1.14);
            const V Node=Stem.At(Forks[K]),Way=Ray(A+1.2+K*2.3);
            const V First=Unit(Way+Lift(.55))*(.46*Long),Second=Unit(Way*.34+Lift(1))*(.6*Long),Knee=Node+First;
            if(B.Far)
            {
                B.Crook({Node,Knee,Knee+Second},9.5,Way,Hue(Node.Z,Early),Hue(Knee.Z,Early),Hue(Knee.Z+Second.Z+14.,Early));
                continue;
            }
            // They are blunt too, and full near the end.
            B.Bud(Node,First,3.3,3,Hue(Node.Z-8.,Early),Hue(Node.Z+6.,Early),Hue(Knee.Z,Early),.76);
            B.Bud(Knee-Second*.06,Second,3.,K<2?4:3,Hue(Knee.Z-6.,Early),Hue(Knee.Z+14.,Early),Hue(Knee.Z+Second.Z+14.,Early),.78);
        }
    }
}

// Sea fans. Lace of rib and thread, cupped to the light. Each stands at an
// angle of its own, so one of them always shows its face.
static void SeaFan(FBush& B)
{
    const FTone Orchid(0x6d3c86,0xc765b4,0xfba9c4,0xfff1ee,.024f),Lilac(0x4a56ac,0x8791e6,0xcfd4ff,0xffffff,.024f);
    const FTone Weed(0x1f6672,0x4aa99c,0xa9e6c6,0xf2fff0,.016f);
    struct FFan
    {
        V Home;
        double Yaw,Tall,Spread;
        int Ribs;
    };
    const FFan Fans[]={
        {V(-10,4,0),.35,80.,1.16,9},{V(26,-26,0),1.9,66.,1.1,9},{V(-44,-38,0),-.6,49.,1.06,7},{V(72,46,0),.9,36.,1.,5},{V(-62,62,0),2.5,31.,1.,5}};
    // The ribs of the two great fans show their curve, so they get a joint more.
    static constexpr double Bowed[]={0.,.4,.74,1.},Plain[]={0.,.58,1.};
    for(int J=0;J<5;++J)
    {
        const FFan& Fan=Fans[J];
        const FTone& Tone=J%2?Lilac:Orchid;
        const int Key=40+J*60,Gaps=Fan.Ribs-1;
        const TArrayView<const double> Stops=J<2?TArrayView<const double>(Bowed):TArrayView<const double>(Plain);
        const V Side=Ray(Fan.Yaw),Front=Ray(Fan.Yaw+.25*Tau),Node=Fan.Home+Lift(.2*Fan.Tall),Out=Unit(Front+Lift(.5));
        // The outer ribs are shorter and come forward, as in a shell.
        auto Rib=[&](int K)
        {
            const double U=2.*K/Gaps-1.,A=U*Fan.Spread,Long=.8*Fan.Tall*(1.-.2*U*U)*B.Dice(Key+K,.93,1.05);
            return FStem{Node,Node+(Side*sin(.72*A)+Lift(cos(.72*A)))*(.55*Long)-Front*(.08*Long),
                Node+(Side*sin(A)+Lift(cos(A)))*Long+Front*(.26*Long*U*U)};
        };
        // They face inward by as much, and the light turns with them across the cup.
        auto Cup=[&](int K){return Unit(Front+Lift(.5)-Side*(.6*(2.*K/Gaps-1.)));};
        // Lit from a hub behind it, a fan takes the sky as one sheet.
        B.Clump(Fan.Home-Front*Fan.Tall,.7*Fan.Tall,Fan.Tall);
        B.Stalk({Fan.Home-Lift(Rooting),Fan.Home-Front*2.,Node+Lift(4)},.04*Fan.Tall+.4,Tone.Deep,Tone.Body);
        for(int K=0;K<Fan.Ribs;++K)
        {
            const FStem Here=Rib(K);
            if(B.Far)
            {
                // One wedge a rib, with the sky left between them.
                B.Crook(Here,.66*Fan.Spread*Fan.Tall/Gaps,Out,Tone.At(.16),Tone.At(.56),Tone.At(.98),.7);
                continue;
            }
            const V Facing=Cup(K);
            B.Feeler(Here,2.8,Facing,Tone,.08,.66,Tone.At(.7),Stops);
            // A frilled edge, just clear of the end of the rib.
            const V Tip=Here.At(.93)+Facing*.3;
            if(J<3)B.Ruffle(Tip,Here.Run(1.)*(.15*Fan.Tall),Facing,.12*Fan.Tall,Tone.At(.6),Tone.Spark);
            else B.Leaf(Tip,Here.Run(1.)*(.2*Fan.Tall),Facing,.15*Fan.Tall,Tone.At(.6),Tone.Spark);
            if(K==Gaps)continue;
            // Threads step up and down across the gaps. Each end lies along its
            // rib and a hair behind it, so the lace is all of one piece.
            const FStem There=Rib(K+1);
            const V Beyond=Cup(K+1);
            const double Gauge=.3+.005*Fan.Tall,Near=Gauge/(Here.Tip-Here.Root).Size(),Next=Gauge/(There.Tip-There.Root).Size();
            for(int L=0;L<3;++L)
            {
                const double T=.44+.19*L,Step=K%2?.07:-.07;
                const V Corners[]={
                    Traced(Here,Stops,T-Step-Near),Traced(Here,Stops,T-Step+Near),
                    Traced(There,Stops,T+Step+Next),Traced(There,Stops,T+Step-Next)};
                const int First=B.Mesh.P.Num();
                for(int S=0;S<4;++S)
                {
                    const V Sheet=S<2?Facing:Beyond;
                    B.Put(Corners[S]-Sheet*.35,Unit(B.Bask(Corners[S],Sheet)*.7+Sheet*.3)+Unit(Corners[S]-Corners[S^1])*.35,
                        Tone.At((S<2?.34:.46)+.14*L));
                }
                B.Face(First,First+1,First+2,Facing);
                B.Face(First,First+2,First+3,Facing);
            }
        }
    }
    // Sea lettuce holds the ground around their feet.
    B.Clump(V(0,0,0),80.,40.);
    for(int J=0;J<7;++J)
    {
        if(B.Far && J%3)continue;
        const double A=J*Golden+.4,Long=B.Dice(J+400,20.,29.),Value=B.Dice(J+420,.3,.48);
        if(B.Far)B.Trefoil(Ray(A)*(14.+9.*J)-Lift(3),Ray(A+.5,.6)*Long,Ray(A,1.2),.95*Long,Weed.At(Value-.24),Weed.At(Value+.3));
        else B.Ruffle(Ray(A)*(14.+9.*J)-Lift(3),Ray(A+.5,.6)*Long,Ray(A,1.2),.8*Long,Weed.At(Value-.24),Weed.At(Value+.3));
    }
}

// ---- 7 Moon Steps. Violet wetlands that keep their own light.

// Moon buttons. One family at every age: buds still shut at the foot, bells half
// open, and broad old caps whose hems have begun to ripple. Light gathers in the
// gills and leaks out along the hem.
static void MoonButton(FBush& B)
{
    const FTone Violet(0x4a378f,0x8357d2,0xb988f5,0xf6d6ff,.026f),Rose(0x7a3a84,0xcb5fa9,0xf49fca,0xffe6f3,.026f);
    const FTone Moss(0x2c2f68,0x3f7f94,0x86cbbd,0xe2ffe8,.026f);
    const C Flesh=Dye(0xa392cb,.01f),Cream=Dye(0xf3e5f5,.02f),Moon=Dye(0xfff2dc,.05f);
    const C Gill=Dye(0x8ff0ea,.1f),Fold=Dye(0x2a7a96,.06f);
    // X, Y, height of the hem, radius, rise of the crown and half its corners.
    static constexpr double Caps[][6]={
        {-14,8,43,37,28,7},{58,-34,33,31,24,6},{-66,-42,27,28,22,6},
        {36,56,25,20,19,5},{-46,62,19,18,18,5},
        {4,-68,10,11,13,0},{102,16,11,12,14,0},{-106,2,8,10,12,0},{84,-84,7,9,11,0}};
    for(int J=0;J<9;++J)
    {
        const auto& S=Caps[J];
        const FTone& Hide=J%3==1?Rose:Violet;
        const bool Great=J<3,Bud=J>4;
        const int Key=700+J*60,Half=int(S[5]),N=2*Half;
        const double R=S[3],Rise=S[4];
        // Each cap leans out of the crowd, and its stem leans with it.
        const V Home(S[0],S[1],0),Axis=Unit(Home*.003+Ray(J*2.3)*.08+Lift(1)),Brim=Home+Lift(S[2]),Crown=Brim+Axis*Rise;
        const V Foot=Home-V(Axis.X,Axis.Y,0)*(.9*S[2]),Neck=Brim+Axis*(.2*Rise);
        const C Hem=Blend(Hide.Spark,Gill,.3);
        const FStem Stem{Foot-Lift(Rooting),Foot+Lift(.4*S[2]),Neck};
        B.Clump(Home,1.3*R,S[2]+Rise);
        B.Finish=.7;
        if(B.Far)B.Stalk(Stem,.13*R,Flesh,Cream);
        else if(Bud)B.Reed(Stem,.5*R,Ray(J*2.),Flesh,Cream);
        else if(Great)B.Tube({{Stem.Root,.14*R,Flesh},{Stem.At(.6),.08*R,Cream},{Neck,.12*R,Gill}},4);
        else B.Tube({{Stem.Root,.15*R,Flesh},{Neck,.1*R,Cream}},4);
        B.Finish=.46;
        if(Bud)
        {
            // Deep in colour at the hem, since nothing in there is awake yet.
            if(B.Far)B.Tube({{Brim,1.05*R,Hide.At(.3)},{Crown+Axis*2.,0.,Hide.At(.7)}},3);
            else B.Tube({{Brim,.94*R,Hide.At(.26)},{Brim+Axis*(.72*Rise),.7*R,Hide.At(.58)},{Crown,0.,Hide.At(.86)}},7,0.,.22);
            continue;
        }
        if(B.Far)
        {
            B.Tube({{Brim,1.03*R,Hem},{Brim+Axis*(.38*Rise),.92*R,Hide.At(.4)},{Crown,0.,Hide.At(.68)}},Great?5:4,0.,.3);
            continue;
        }
        // The cap is shaded as a true dome. Its lower rings have twice the
        // corners, because that is where its outline shows.
        const V X=Unit(V::ForwardVector-Axis*(V::ForwardVector|Axis)),Y=Axis^X;
        auto Way=[&](double Corner){const double A=Tau*Corner/N+J;return X*cos(A)+Y*sin(A);};
        auto Dome=[&](V D,double Out,double Up,C Tint)
        {
            return B.Put(Brim+D*(Out*R)+Axis*(Up*Rise),D*Out+Axis*(Up*R/Rise),Tint);
        };
        const int Skin=B.Mesh.I.Num(),Top=Dome(X,0.,1.,Hide.At(.7));
        for(int K=0;K<Half;++K)Dome(Way(2*K+1),.57,.82,Hide.At(.55+B.Dice(Key+K,-.07,.07)));
        for(int K=0;K<N;++K)Dome(Way(K),.93,.29,Hide.At(.37+B.Dice(Key+K+10,-.05,.05)));
        for(int K=0;K<N;++K)
        {
            // Old hems ripple in three long waves.
            const double Wave=(Great?.09:.03)*sin(3.*Tau*K/N+J)+B.Dice(Key+K+30,-.03,.03);
            Dome(Way(K),1.+.4*Wave,Wave,Hem);
        }
        const int Upper=Top+1,Lower=Upper+Half,Rim=Lower+N;
        for(int K=0;K<Half;++K)B.Face(Top,Upper+K,Upper+(K+1)%Half);
        for(int K=0;K<Half;++K)
        {
            B.Face(Upper+K,Lower+2*K,Lower+2*K+1);
            B.Face(Upper+K,Lower+2*K+1,Lower+(2*K+2)%N);
            B.Face(Upper+K,Lower+(2*K+2)%N,Upper+(K+1)%Half);
        }
        for(int K=0;K<N;++K)
        {
            B.Face(Lower+K,Lower+(K+1)%N,Rim+K);
            B.Face(Lower+(K+1)%N,Rim+K,Rim+(K+1)%N);
        }
        // Gills run from the neck to the hem, one bright and one in shade.
        const int Throat=B.Put(Neck,-Axis,Fold);
        for(int K=0;K<N;++K)B.Put(B.Mesh.P[Rim+K],Way(K)*.3-Axis,K%2?Gill:Blend(Gill,Fold,.6));
        for(int K=0;K<N;++K)B.Face(Throat,Throat+1+K,Throat+1+(K+1)%N,-Axis);
        // Cream moons. Each lies within one facet of the skin, so none can sink.
        for(int K=0;K<(Great?4:1);++K)
        {
            const int Facet=Skin+3*(K==0?J%Half:Half+3*((2*K+J)%Half)+2);
            const V P0=B.Mesh.P[B.Mesh.I[Facet]],P1=B.Mesh.P[B.Mesh.I[Facet+1]],P2=B.Mesh.P[B.Mesh.I[Facet+2]],Heart=(P0+P1+P2)/3.;
            V Out=Unit((P1-P0)^(P2-P0)),U,W;
            if((Out|(Heart-Brim))<0.)Out=-Out;
            Basis(Out,U,W);
            const int First=B.Mesh.P.Num();
            for(int L=0;L<6;++L)
            {
                const double A=Tau*L/6.+K;
                B.Put(Heart+Out*.6+(U*cos(A)+W*sin(A))*(R*(.128-.016*K)*B.Dice(Key+K*6+L+45,.82,1.08)),Out,Moon);
            }
            for(int L=1;L<5;++L)B.Face(First,First+L,First+L+1,Out);
        }
    }
    // Small ferny moss closes the ground between the stems.
    B.Finish=.84;
    B.Clump(V(0,0,0),112.,60.);
    for(int J=0;J<6;++J)
    {
        const double A=J*Golden+.7,Value=B.Dice(J+420,.3,.5);
        const V P=Ray(A)*(24.+13.*J)+Lift(5);
        if(!B.Far)B.Whorl(P,Unit(Ray(A)*.3+Lift(1)),B.Dice(J+400,17.,24.),4,-.3,Moss.Deep,Moss.At(Value-.2),Moss.At(Value+.3),J*31+440,.44);
        else if(J%3==1)B.Trefoil(P-Ray(A)*14.-Lift(6),Ray(A,.5)*28.,Ray(A,1.3),26.,Moss.At(Value-.24),Moss.At(Value+.3));
    }
}

// Stag fern. Broad antlers of dusk-blue leaf fork twice, and some hold a bead
// of light on the longest tine. Three young fronds are still coiled.
static void StagFern(FBush& B)
{
    const FTone Dusk(0x332f74,0x4c69bd,0x79ccce,0xeaffe0,.028f),Plum(0x4d2f7c,0x8a52b8,0xd394e4,0xfff0f4,.028f);
    const C Pearl=Dye(0xe6fff0,.15f),Rind=Dye(0x5c4f9c,0.f);
    B.Clump(V(0,0,0),92.,88.);
    // One antler, mirrored by Hand. Its two halves are unequal, like a real
    // pair. Returns the tip of the longest tine.
    auto Antler=[&](const FStem& Stem,double Wide,const FTone& Tone,double Value,double Hand)
    {
        // Along the stem, then to the side in half widths. Up close stalk and
        // tines are each rounded by themselves: the third number turns the
        // light aside, and the last sinks the forks into shade. The last two
        // points bow the inner tines, so the great fork is a curve.
        static constexpr double Full[][4]={{0,-.1,-.4,0},{0,.1,.4,0},{.36,-.2,-.4,0},{.36,.2,.4,0},{.58,0,0,-.12},{.62,-.5,-.4,0},{.56,.46,.4,0},
            {.77,-.5,-.05,-.07},{.72,.54,.05,-.07},{1.,-.3,0,.03},{.93,-1.,-.35,.03},{.96,.28,0,.03},{.84,1.,.35,.03},{.8,-.175,.4,0},{.78,.165,-.4,0}};
        static constexpr double Lean[][2]={{0,0},{.5,-.5},{.6,0},{.46,.5},{.98,-.62},{.92,.6}};
        static constexpr int FullFaces[][3]={
            {0,1,2},{1,3,2},{2,3,4},{2,4,5},{3,6,4},{4,7,5},{4,13,7},{13,9,7},{5,7,10},{4,6,8},{4,8,14},{8,11,14},{6,12,8}};
        static constexpr int LeanFaces[][3]={{0,2,1},{0,3,2},{1,2,4},{2,3,5}};
        const V Run=Stem.Run(.6),Side=Unit(V::UpVector^Run,V(1,0,0)),Up=Unit(Run^Side);
        const int First=B.Mesh.P.Num();
        // Cupped across, with every tine a shade lighter than its palm. The
        // tall ones in the heart are lit on their backs, where they are seen.
        auto Mark=[&](double T,double Across,double Roll,double Shade)
        {
            const double S=Across*Hand;
            const V P=Stem.At(T)+Side*(.5*Wide*S)-Up*(.11*Wide*S*S);
            B.Put(P,B.Bask(P,Unit(Stem.Run(T)^Side))+Side*(.26*S+Roll*Hand),Tone.At(Value-.3+.68*T+.1*FMath::Abs(S)+Shade));
        };
        if(B.Far)
        {
            for(const auto& Q:Lean)Mark(Q[0],Q[1],0.,0.);
            for(const auto& F:LeanFaces)B.Face(First+F[0],First+F[1],First+F[2],Up);
        }
        else
        {
            for(const auto& Q:Full)Mark(Q[0],Q[1],Q[2],Q[3]);
            for(const auto& F:FullFaces)B.Face(First+F[0],First+F[1],First+F[2],Up);
        }
        return Stem.Tip-Side*(.15*Wide*Hand);
    };
    B.Finish=.6;
    for(int J=0;J<17;++J)
    {
        // The first stand upright in the heart, the last nearly touch the ground.
        const double U=(J+.5)/17.,A=J*Golden+B.Dice(J,-.2,.2);
        const double Rise=FMath::Lerp(101.,56.,U)*B.Dice(J+20,.92,1.02),Reach=FMath::Lerp(18.,80.,U)*B.Dice(J+40,.9,1.06);
        const FStem Stem=Arch(Ray(A)*(3.+8.*U),A,Reach,Rise,Rise*(.05+.5*U),.34);
        const V Tip=Antler(Stem,FMath::Lerp(50.,64.,U),J%4==1?Plum:Dusk,.5+.16*(1.-U)+B.Dice(J+60,-.07,.07),J%2?1.:-1.);
        if(J%3!=1 && !B.Far)B.Bud(Tip-Stem.Run(1.)*3.,Stem.Run(1.)*6.,1.7,3,Dusk.Spark,Pearl,Pearl,.58);
    }
    // Lobed shield leaves lap over the crown of the root.
    for(int J=0;J<6;++J)
    {
        if(B.Far && J%2)continue;
        const double A=J*Tau/6.+B.Dice(J+80,-.2,.2),Long=B.Dice(J+90,30.,38.);
        B.Palm(Ray(A)*8.-Lift(4),Ray(A,.42)*Long,Ray(A,1.4),1.1*Long,Plum.At(.04),J%2?Dusk.At(.4):Plum.At(.42));
    }
    for(int J=0;J<3;++J)
    {
        // A crozier climbs, turns outward over its top and winds in.
        const double A=1.9+J*2.2,Ring=12.5-1.5*J,Tall=50.-8.*J;
        const V Out=Ray(A),Foot=Out*(30.+4.*J),Neck=Foot+Out*5.+Lift(Tall),Eye=Neck+Out*Ring;
        const FStem Stem{Foot-Lift(Rooting),Foot+Lift(.4*Tall),Neck};
        if(B.Far)
        {
            B.Stalk(Stem,3.,Rind,Dusk.Lit);
            B.Bloom(Eye,Ray(A+.25*Tau),1.05*Ring,4,0.,Pearl,Dusk.Lit);
            continue;
        }
        // The coil is cut finest on its outer turn, where its outline shows.
        constexpr int Cuts=10;
        FRing Rings[Cuts+3];
        Rings[0]={Stem.Root,2.8,Rind};
        Rings[1]={Stem.At(.62),2.4,Dusk.At(.3)};
        for(int K=0;K<=Cuts;++K)
        {
            const double U=double(K)/Cuts,T=U*(.72+.28*U),Turn=1.3*Tau*T,Close=Ring*(1.-.76*T);
            Rings[K+2]={Eye-Out*(Close*cos(Turn))+Lift(Close*sin(Turn)),K<Cuts?2.3-1.1*T:0.,Dusk.At(.4+.4*T)};
        }
        B.Tube(Rings,3);
        B.Bud(Eye-Lift(3),Lift(6),2.9,5,Pearl,Pearl,Pearl,.5);
    }
}

// Lantern pitchers. Tall throats flare open under little hoods, and the light
// they lure with shows through a ring of amber panes.
static void LanternPitcher(FBush& B)
{
    const FTone Dusk(0x3a2f7c,0x7d55c2,0xdb9be6,0xffe9f2,.026f),Moss(0x2c2f68,0x3f7f94,0x86cbbd,0xe2ffe8,.02f);
    const C Honey=Dye(0xffe08c,.1f),Amber=Dye(0xffa84a,.08f),Vein=Dye(0xa83f8c,.01f);
    struct FPitcher
    {
        V Home;
        double Heading,Tall,Size;
    };
    const FPitcher Pitchers[]={
        {V(-6,4,0),.5,73.,1.},{V(20,-16,0),5.1,58.,.86},{V(-24,-14,0),3.3,47.,.76},
        {V(70,46,0),.9,33.,.6},{V(58,64,0),2.2,24.,.5},{V(-72,50,0),2.8,29.,.56}};
    for(int J=0;J<6;++J)
    {
        const FPitcher& Pitcher=Pitchers[J];
        const bool Great=J<3;
        const double Tall=Pitcher.Tall,Size=Pitcher.Size;
        const V D=Ray(Pitcher.Heading),Side=Ray(Pitcher.Heading+.25*Tau);
        const FStem Stem{Pitcher.Home-Lift(Rooting),Pitcher.Home-D*(.04*Tall)+Lift(.6*Tall),Pitcher.Home+D*(.26*Tall)+Lift(Tall)};
        // Lip points to the low front of the mouth. The hood springs from the back.
        const V Run=Stem.Run(1.),Mouth=Stem.Tip,Lip=Unit(D-Run*(D|Run)),Back=Mouth-Lip*(10.4*Size);
        const FStem Hood{Back,Back+Run*(14.*Size)-Lip*Size,Mouth+Run*(14.*Size)+Lip*(6.*Size)};
        B.Clump(Pitcher.Home,Great?48.:26.,Tall);
        B.Finish=.5;
        if(B.Far)
        {
            if(Great)B.Tube({{Stem.Root,2.6*Size,Moss.Deep},{Stem.At(.68),5.8*Size,Dusk.At(.4)},{Mouth,11.4*Size,Dusk.At(.86)}},4);
            else B.Tube({{Stem.Root,2.6*Size,Moss.Deep},{Mouth,11.6*Size,Dusk.At(.76)}},3);
            if(Great)B.Bloom(Mouth-Run*Size,Run,10.4*Size,4,0.,Honey,Amber);
            B.Crook(Hood,20.*Size,Run,Dusk.At(.5),Dusk.Lit,Dusk.Spark);
            continue;
        }
        // Up the outside, over the lip and down a lining that glows from below.
        // The throat of a great one has twice the corners of its stalk. Its lip
        // is a wedge, wide enough that the light on its crest faces the sky.
        const int First=B.Mesh.P.Num();
        if(Great)
            B.Tube({{Stem.Root,1.7*Size,Moss.Deep},{Stem.At(.44),2.7*Size,Moss.At(.4)},{Stem.At(.67),5.3*Size,Dusk.At(.3)},
                {Stem.At(.93),9.*Size,Dusk.At(.62)},{Mouth,11.*Size,Dusk.Spark},{Stem.At(.93),7.4*Size,Amber},{Stem.At(.7),0.,Honey}},5,0.,0.,0.,2);
        else B.Tube({{Stem.Root,1.9*Size,Moss.Deep},{Stem.At(.64),4.8*Size,Dusk.At(.3)},{Mouth,11.*Size,Dusk.Spark},{Stem.At(.74),0.,Honey}},7);
        B.Lobe(Hood,17.5*Size,Run,Vein,Dusk.Lit,Dusk.Spark,Great?3:2);
        // Each pane lies flat within one facet of the throat, between the ring
        // where it starts to swell and the next one up.
        const int Panes=Great?5:3,Corners=Great?10:7,Lower=First+Corners,Upper=Lower+Corners;
        auto Facet=[&](int S,double T)
        {
            const TArray<V>& P=B.Mesh.P;
            return FMath::Lerp((P[Lower+S]+P[Lower+S+1])*.5,(P[Upper+S]+P[Upper+S+1])*.5,T);
        };
        for(int K=0;K<Panes;++K)
        {
            const int S=(Corners*K+1)/Panes;
            const V Low=Facet(S,Great?.22:.28),High=Facet(S,Great?.86:.75);
            V Out=Unit((B.Mesh.P[Lower+S+1]-B.Mesh.P[Lower+S])^(High-Low));
            if((Out|(Low-Stem.At(.7)))<0.)Out=-Out;
            B.Leaf(Low+Out*.4,High-Low,Out,(Great?3.2:3.6)*Size,Amber,Honey,.6,0.);
        }
        // A keel runs down the front.
        const V Keel=Stem.At(.36)+D*Size;
        B.Leaf(Keel,Stem.At(.88)+Lip*(11.*Size)-Keel,Side,5.*Size,Moss.At(.3),Vein,.7,0.);
    }
    // Straps of leaf, and three pitchers that have not opened.
    B.Finish=.78;
    B.Clump(V(0,0,0),78.,44.);
    for(int J=0;J<11;++J)
    {
        if(B.Far && J%3)continue;
        const double A=J*Golden+1.,Rise=B.Dice(J+300,24.,40.),Value=B.Dice(J+320,.32,.5);
        const FStem Stem=Arch(Ray(A)*5.,A,B.Dice(J+340,48.,64.),Rise,.66*Rise,.42);
        if(B.Far)B.Crook(Stem,15.,Lift(1),Moss.At(.04),Moss.At(Value),Moss.At(Value+.34));
        else B.Blade(Stem,10.,Lift(1),Moss.At(.04),Moss.At(Value),Moss.At(Value+.34),.46);
    }
    for(int J=0;J<3 && !B.Far;++J)
    {
        const double A=2.+J*2.3;
        B.Bud(Ray(A)*(17.+3.*J)-Lift(10),Ray(A)*5.+Lift(44.-7.*J),3.8-.4*J,5,Moss.Deep,Moss.Lit,Dusk.Lit,.7,.1);
    }
    for(int J=3;J<6 && !B.Far;++J)for(int K=0;K<3;++K)
    {
        const double A=Pitchers[J].Heading+1.3+K*1.9;
        B.Leaf(Pitchers[J].Home+Ray(A)*2.-Lift(4),Ray(A,.5)*(25.-3.*K),Ray(A,1.6),7.4,Moss.At(.1),Moss.At(.62));
    }
}

using FRecipe=void(*)(FBush&);
// Regions in ENightRegion order: a spreader, an upright and a statement.
static constexpr FRecipe Recipes[][3]={
    {TeaCloud,Camellia,Butterbur},
    {SnowPillow,CandleHeath,FrostThistle},
    {AzaleaTerrace,Sasa,HeartWand},
    {CopperBracken,YoungMaple,PaperLantern},
    {Saltbush,PlumeGrass,AgavePups},
    {SeaBroom,WildOats,WindClock},
    {SaltAnemone,Glasswort,SeaFan},
    {MoonButton,StagFern,LanternPitcher}};

static void Grow(FReefMesh& M,int Region,int Variant,bool Distant)
{
    if(Region<0 || Region>=int(UE_ARRAY_COUNT(Recipes)) || Variant<0 || Variant>2)return;
    // One seed for both distances, so they share every stem.
    FBush Bush(M,Distant,0x5bd1e995u*uint32(Region*3+Variant+1));
    Recipes[Region][Variant](Bush);
}
}

void WildShrub(Reef::FReefMesh& M,int Region,int Variant){Brambles::Grow(M,Region,Variant,false);}
void WildShrubFar(Reef::FReefMesh& M,int Region,int Variant){Brambles::Grow(M,Region,Variant,true);}
}
