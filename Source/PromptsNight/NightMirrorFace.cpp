#include "NightRockFace.h"

// Mirror Flats. Lilac and midnight columns shoulder out of buried buttresses, salt knits the joints
// between them, and a cracked geode spills the warm water that laid the travertine below it.
namespace ShoalArt
{
namespace MirrorRock
{
constexpr double FullTurn=6.283185307179586;

struct FInks
{
    Reef::FPaint Night{0x1D1E3Eu,.78f},Dusk{0x3D3769u,.74f},Lilac{0x9180C8u,.66f},Frost{0xCDBFEEu,.56f};
    Reef::FPaint Salt{0xF5F1EBu,.64f},Brine{0xBFBCDDu,.52f};
    Reef::FPaint Cream{0xF7DEB6u,.42f},Amber{0xDD9A60u,.50f},Rust{0xA65E3Du,.60f};
    Reef::FPaint Mint{0xCDF3E7u,.20f},Blush{0xF5C8E1u,.20f},Azure{0xA3B4F4u,.22f};
    Reef::FPaint Leaf{0x168C6Du,.15f},Teal{0x0D4A54u,.22f},Rose{0xE83D7Eu,.14f,0.f,.16f};    // only Rose glows
};

struct FSite
{
    Reef::FReefMesh& Mesh;
    FVector Up,Fore;       // against gravity, and level out of the hill, both in the local frame
    double Level,Crust;    // crust is how much blown salt settles on open ledges
    uint32 Seed;
    bool Far;
    FInks Inks;
    // A pure hash of seed and feature, so both passes ask the same questions and get the same rock.
    double Roll(int Part,int Item=0,int Detail=0) const
    {
        uint32 Hash=Seed*0x9E3779B1u+static_cast<uint32>(Part)*0x85EBCA77u;
        Hash+=static_cast<uint32>(Item)*0xC2B2AE3Du+static_cast<uint32>(Detail)*0x27D4EB2Fu;
        Hash^=Hash>>15;Hash*=0x2C1B3C6Du;Hash^=Hash>>12;Hash*=0x297A2D39u;Hash^=Hash>>15;
        return static_cast<double>(Hash)/4294967296.;
    }
    double Range(double Lo,double Hi,int Part,int Item=0,int Detail=0) const{return Lo+(Hi-Lo)*Roll(Part,Item,Detail);}
};

// Rings turn from Right to Front, clockwise when seen from the tip of Axis.
struct FAxes
{
    FVector Axis,Right,Front;
    explicit FAxes(const FVector& Toward):Axis(Toward.GetSafeNormal()),
        Right((Axis^(FMath::Abs(Axis.Z)<.8?FVector(0.,0.,1.):FVector(0.,-1.,0.))).GetSafeNormal()),Front(Right^Axis){}
    FVector Spoke(double Angle) const{return Right*FMath::Cos(Angle)+Front*FMath::Sin(Angle);}
};

static Reef::FPaint MixInk(const Reef::FPaint& From,const Reef::FPaint& To,double Amount)
{
    const float Share=static_cast<float>(FMath::Clamp(Amount,0.,1.));
    return Reef::FPaint(From.Color*(1.f-Share)+To.Color*Share,FMath::Lerp(From.Rough,To.Rough,Share));
}
static Reef::FPaint ShadeInk(const Reef::FPaint& Ink,double Light)
{
    const float Gain=static_cast<float>(Light);
    return Reef::FPaint(Reef::C(Ink.Color.R*Gain,Ink.Color.G*Gain,Ink.Color.B*Gain,Ink.Color.A),Ink.Rough,Ink.Metal);
}

// Contact shade. Stone darkens and cools as it sinks into the slope or into a pocket.
static void Put(const FSite& S,const FVector& At,const FVector& Normal,const Reef::FPaint& Ink)
{
    const float Open=static_cast<float>(FMath::Clamp((At.Z+8.)/50.,0.,1.));
    const float Warm=.46f+.54f*Open,Cool=.62f+.38f*Open;
    const Reef::C Hue(Ink.Color.R*Warm,Ink.Color.G*Warm,Ink.Color.B*Cool,Ink.Color.A);
    S.Mesh.Vertex(At,Normal,Reef::FPaint(Hue.GetClamped(),Ink.Rough,Ink.Metal));
}

struct FCoat
{
    Reef::FPaint Low,High,Sheen;
    double Swing,Blend;    // value difference between neighbours, and the most sheen one facet may take
    double Dust;           // salt gathered by facets that lie level
    double Scoop=0.;       // depth in cm of the spall cut into faces that look out over the valley
};

// One flat facet, anticlockwise from outside. Slivers are dropped.
static void Chip(const FSite& S,const FVector& A,const FVector& B,const FVector& D,
    const Reef::FPaint& InkA,const Reef::FPaint& InkB,const Reef::FPaint& InkD,double Dust)
{
    const FVector Area=(B-A)^(D-A);
    if(Area.SizeSquared()<.16)return;
    const FVector Normal=Area.GetSafeNormal();
    const double Settled=Dust*S.Crust*FMath::Clamp(((Normal|S.Up)-.60)*2.8,0.,1.);
    const int First=S.Mesh.P.Num();
    Put(S,A,Normal,MixInk(InkA,S.Inks.Salt,Settled));
    Put(S,B,Normal,MixInk(InkB,S.Inks.Salt,Settled));
    Put(S,D,Normal,MixInk(InkD,S.Inks.Salt,Settled));
    S.Mesh.Tri(First,First+2,First+1);
}

static Reef::FPaint Tone(const FSite& S,const FCoat& Coat,const Reef::FPaint& Ink,int Key,int Facet)
{
    return ShadeInk(MixInk(Ink,Coat.Sheen,S.Roll(Key,Facet,1)*Coat.Blend),1.+(S.Roll(Key,Facet)-.5)*Coat.Swing);
}

// Facets between two rings. An open strip has to run toward -X, or up the slope, to face out.
static void Band(const FSite& S,const FVector* Low,const FVector* High,int Count,bool Loop,const FCoat& Coat,int Key)
{
    for(int I=0;I<(Loop?Count:Count-1);++I)
    {
        const int J=(I+1)%Count;
        const FVector Facing=(((Low[I]-Low[J])^(High[I]-Low[J]))+((High[I]-Low[J])^(High[J]-Low[J]))).GetSafeNormal();
        const double Top=FMath::Max(FMath::Max(Low[I].Z,Low[J].Z),FMath::Max(High[I].Z,High[J].Z));
        if(Facing.Z<0. && (Top<-5. || (S.Far && Loop)))continue;
        const Reef::FPaint Dim=Tone(S,Coat,Coat.Low,Key,I),Lit=Tone(S,Coat,Coat.High,Key,I);
        if(Coat.Scoop>0. && Facing.Z>.88)
        {
            const double Slide=S.Range(.3,.7,Key,I,2);
            const FVector Core=FMath::Lerp(FMath::Lerp(Low[J],Low[I],Slide),FMath::Lerp(High[J],High[I],Slide),
                S.Range(.35,.75,Key,I,3))-Facing*Coat.Scoop;
            const Reef::FPaint Fresh=MixInk(Lit,S.Inks.Frost,.35);
            const FVector Ring[4]={Low[J],Low[I],High[I],High[J]};
            for(int K=0;K<4;++K)Chip(S,Ring[K],Ring[(K+1)%4],Core,K<2?Dim:Lit,K==0 || K==3?Dim:Lit,Fresh,Coat.Dust);
            continue;
        }
        Chip(S,Low[J],Low[I],High[I],Dim,Dim,Lit,Coat.Dust);
        Chip(S,Low[J],High[I],High[J],Dim,Lit,Lit,Coat.Dust);
    }
}

// Closes a ring, either to a point or, with no heart, as a plain fan.
static void Cap(const FSite& S,const FVector* Rim,int Count,const FVector* Heart,const FCoat& Coat,int Key)
{
    const FVector& Hub=Heart?*Heart:Rim[0];
    for(int I=Heart?0:1;I<(Heart?Count:Count-1);++I)
    {
        const int J=(I+1)%Count;
        if(FMath::Max(Hub.Z,FMath::Max(Rim[I].Z,Rim[J].Z))<-5.)continue;
        const Reef::FPaint Dim=Tone(S,Coat,Coat.Low,Key,I),Lit=Tone(S,Coat,Coat.High,Key,I);
        Chip(S,Rim[J],Rim[I],Hub,Dim,Dim,Heart?Lit:Dim,Coat.Dust);
    }
}

static void Spike(const FSite& S,const FVector& Root,const FVector& Tip,double Gauge,
    const Reef::FPaint& Low,const Reef::FPaint& High,int Key)
{
    const FAxes F(Tip-Root);
    FVector Base[3];
    for(int I=0;I<3;++I)Base[I]=Root+F.Spoke(FullTurn*(I+.4*S.Roll(Key,I,2))/3.)*Gauge;
    Cap(S,Base,3,&Tip,FCoat{Low,High,High,.24,.2,0.},Key);
}

// A blunt buttress of midnight stone, buried to its shoulders.
static void DrawMass(const FSite& S,const FVector& Heart,double Wide,double Tall,double Rise,int Item)
{
    const int Count=S.Far?5:8,Key=1000+Item*8;
    const double Phase=S.Roll(20,Item)*FullTurn;
    const FVector Peak=Heart+FVector(S.Range(-.14,.14,21,Item)*Wide,S.Range(-.05,.20,22,Item)*Tall,Rise*1.1);
    FVector Skirt[8],Brow[8],Crown[8];
    for(int I=0;I<Count;++I)
    {
        const double Angle=FullTurn*I/Count+Phase*.2;
        const double Reach=1.+.15*FMath::Sin(2.*Angle+Phase)+.09*FMath::Sin(3.*Angle-1.7*Phase);
        const double Out=S.Far?.76:S.Range(.80,.96,23,Item,I),Lift=S.Far?.66:S.Range(.12,.58,24,Item,I);
        const FVector Plan(FMath::Cos(Angle)*Wide*Reach,-FMath::Sin(Angle)*Tall*Reach,0.);
        Skirt[I]=Heart+Plan*1.1-FVector(0.,0.,96.);
        Brow[I]=Heart+Plan*Out+FVector(0.,0.,Rise*Lift);
        Crown[I]=Peak+Plan*S.Range(.36,.58,25,Item,I)-FVector(0.,0.,Rise*S.Range(-.02,.32,26,Item,I));
    }
    const FCoat Shoulder{S.Inks.Night,MixInk(S.Inks.Night,S.Inks.Dusk,.6),S.Inks.Lilac,.36,.30,.6};
    Band(S,Skirt,Brow,Count,true,FCoat{ShadeInk(S.Inks.Night,.8),S.Inks.Night,S.Inks.Dusk,.34,.55,.4},Key);
    if(S.Far)return Cap(S,Brow,Count,nullptr,Shoulder,Key+1);
    Band(S,Brow,Crown,Count,true,Shoulder,Key+1);
    Cap(S,Crown,Count,&Peak,Shoulder,Key+2);
}

struct FColumn{FVector Foot,Head;double Girth;};

// Stacked drums with chipped shoulders. Each starts inside the one below it, so that a joint is a
// groove and never a gap. The broken head rakes toward level ground and shows its cap to the valley.
static void DrawColumn(const FSite& S,const FColumn& Stem,int Item)
{
    const FAxes F(Stem.Head-Stem.Foot);
    const double Length=(Stem.Head-Stem.Foot).Size(),Girth=Stem.Girth;
    const int Count=S.Roll(1,Item)<.36?5:6,Drums=S.Far?1:(Item<5 && Length>Girth*7.5?3:2);
    const bool Dark=(Item+static_cast<int>(S.Seed%3u))%3==0;
    const Reef::FPaint Body=Dark?MixInk(S.Inks.Night,S.Inks.Dusk,S.Range(.25,.75,7,Item)):
        MixInk(S.Inks.Dusk,S.Inks.Lilac,S.Range(.42,.95,7,Item));
    const double Spin=S.Roll(2,Item)*FullTurn,Tilt=S.Range(-.34,.34,4,Item);
    const double Slant=FMath::Clamp((S.Up|F.Front)/FMath::Max(.3,S.Up|F.Axis),.2,.62)+S.Range(-.08,.16,3,Item);
    const double Give=FMath::Min(1.,Length/(Girth*5.));    // stubby columns break less deeply
    double Below=0.;
    for(int Drum=0;Drum<Drums;++Drum)
    {
        const bool Last=Drum==Drums-1;
        const int Key=2000+Item*16+Drum*4;
        const double Above=Last?1.:(Drums==3?(Drum?.72:.46):.60)+S.Range(-.04,.04,8,Item,Drum);
        const FVector Shift=(F.Right*S.Range(-.03,.03,10,Item,Drum)+F.Front*S.Range(-.03,.03,11,Item,Drum))*Girth;
        const FVector Base=Stem.Foot+F.Axis*(Length*Below-(Drum?Girth*.12:0.))+Shift;
        const FVector Peak=Stem.Foot+F.Axis*Length*Above+Shift;
        FVector Low[6],Shoulder[6],Top[6];
        for(int I=0;I<Count;++I)
        {
            const double Angle=Spin+FullTurn*(I+S.Range(-.17,.17,5,Item,I))/Count;
            const FVector Spoke=F.Spoke(Angle)*Girth*S.Range(.97,1.03,9,Item,Drum)*S.Range(.88,1.05,6,Item,I);
            const double Rake=Give*Girth*(Slant*FMath::Sin(Angle)+Tilt*FMath::Cos(Angle));
            const bool Broken=Last && S.Roll(12,Item,I)<.24+.30*S.Level;
            const double Bite=Give*(Broken?S.Range(.34,.78,13,Item,I):S.Range(.07,.17,14,Item,Drum*8+I));
            const double Cut=.89-.5*Bite,Fall=Rake*(Last?1.:.16);
            Low[I]=Base+Spoke-F.Axis*(Drum?Rake*.16:0.);
            Shoulder[I]=Peak+Spoke-F.Axis*(Fall+Bite*Girth);
            Top[I]=Peak+Spoke*Cut-F.Axis*Fall*Cut;
            if(S.Far)Top[I]=(Top[I]+Shoulder[I])*.5;
        }
        const double Lift=.80+.20*(Drum+1.)/Drums;
        const FCoat Side{ShadeInk(Body,Lift*.72),ShadeInk(MixInk(Body,S.Inks.Frost,.16),Lift*1.06),S.Inks.Lilac,
            .30,.24,0.,S.Far?0.:Girth*.085};
        Band(S,Low,S.Far?Top:Shoulder,Count,true,Side,Key);
        if(!S.Far)Band(S,Shoulder,Top,Count,true,FCoat{ShadeInk(MixInk(Body,S.Inks.Frost,.42),Lift),
            MixInk(Body,S.Inks.Frost,.68),S.Inks.Salt,.24,.28,.7},Key+1);
        Below=Above;
        if(!Last)continue;
        const FVector Hub=Peak+F.Axis*Girth*S.Range(-.10,.05,15,Item);
        Cap(S,Top,Count,S.Far?nullptr:&Hub,FCoat{MixInk(Body,S.Inks.Frost,.50),MixInk(Body,S.Inks.Frost,.22),
            S.Inks.Salt,.26,.22,.85},Key+2);
    }
}

// Where two neighbouring columns meet at one height, on the side that faces out.
static FVector Crevice(const FColumn& A,const FColumn& B,double Height)
{
    const FVector P=A.Foot+(A.Head-A.Foot)*((Height-A.Foot.Y)/FMath::Max(1.,A.Head.Y-A.Foot.Y));
    const FVector Q=B.Foot+(B.Head-B.Foot)*((Height-B.Foot.Y)/FMath::Max(1.,B.Head.Y-B.Foot.Y));
    const double Run=Q.X-P.X,Rise=Q.Z-P.Z,Near=A.Girth*.9,Next=B.Girth*.9;
    const double Gap=FMath::Max(1.,FMath::Sqrt(Run*Run+Rise*Rise));
    const double Along=FMath::Clamp((Near*Near-Next*Next+Gap*Gap)/(2.*Gap),0.,Gap);
    const double Proud=FMath::Sqrt(FMath::Max(0.,Near*Near-Along*Along))*(Run<0.?-1.:1.);
    return FVector(P.X+(Run*Along-Rise*Proud)/Gap,Height,P.Z+(Rise*Along+Run*Proud)/Gap);
}

// Salt that grew in the joint between two columns, pinched out at both ends.
static void DrawSeam(const FSite& S,const FColumn& A,const FColumn& B,int Item)
{
    const int Count=S.Far?3:6,Key=4000+Item*16;
    const double Bottom=FMath::Max(A.Foot.Y,B.Foot.Y);
    // Stop short of the broken heads, where there is no joint left to hold the salt.
    const double Climb=FMath::Min(A.Head.Y-A.Girth*.9,B.Head.Y-B.Girth*.9)-Bottom;
    if(Climb<60.)return;
    const double Gauge=FMath::Clamp(.09*(A.Girth+B.Girth),5.,13.);
    FVector Left[6],Ridge[6],Right[6];
    for(int I=0;I<Count;++I)
    {
        const double Share=static_cast<double>(I)/(Count-1),Swell=FMath::Sin(Share*FullTurn*.5);
        const double Wide=Gauge*(.45+.75*Swell)*S.Range(.8,1.25,61,Item,I),Sunk=S.Far?-2.:13.;
        FVector At=Crevice(A,B,Bottom+Climb*(.30+.64*Share));
        At.X+=Gauge*S.Range(-.35,.35,60,Item,I);
        At.Z=FMath::Max(At.Z,6.);
        Left[I]=At+FVector(-Wide,0.,-Sunk);
        Right[I]=At+FVector(Wide,0.,-Sunk);
        Ridge[I]=At+FVector(0.,S.Range(-5.,5.,62,Item,I),-5.+S.Range(8.,14.,63,Item,I)*Swell);
    }
    const FCoat Vein{S.Inks.Brine,S.Inks.Salt,S.Inks.Blush,.18,.22,0.};
    if(S.Far)return Band(S,Left,Right,Count,false,Vein,Key);
    Band(S,Left,Ridge,Count,false,Vein,Key);
    Band(S,Ridge,Right,Count,false,FCoat{S.Inks.Salt,S.Inks.Brine,S.Inks.Azure,.18,.20,0.},Key+1);
    for(int I=1;I<Count-1;++I)
    {
        const FVector Root=Ridge[I]-FVector(0.,0.,5.);
        const FVector Toward=FVector(S.Range(-.9,.9,64,Item,I),S.Range(-.2,.8,65,Item,I),1.).GetSafeNormal();
        Spike(S,Root,Root+Toward*Gauge*S.Range(1.3,2.3,66,Item,I),Gauge*.42,S.Inks.Brine,S.Inks.Salt,Key+2+I);
    }
}

// A pointed prism. Without wear it is tourmaline, broad and narrow faces by turns. Worn, it is a frost-split shard.
static void DrawCrystal(const FSite& S,const FVector& Root,const FVector& Toward,double Length,double Gauge,
    int Sides,double Wear,const FCoat& Shaft,const Reef::FPaint& Point,int Key)
{
    const FAxes F(Toward);
    FVector Base[6],Neck[6];
    for(int I=0;I<Sides;++I)
    {
        const double Angle=FullTurn*(I+.25+Wear*S.Roll(Key,I,3))/Sides;
        const FVector Spoke=F.Spoke(Angle)*Gauge*(Sides==6 && I%2==1?.78:1.);
        Base[I]=Root+Spoke;
        Neck[I]=Root+Spoke*(1.15-1.2*Wear)+F.Axis*Length*S.Range(.72-Wear,.86,Key,I,2);
    }
    const FVector Tip=Root+F.Axis*Length+F.Right*Gauge*(.25+Wear);
    if(!S.Far)Band(S,Base,Neck,Sides,true,Shaft,Key);
    Cap(S,S.Far?Base:Neck,Sides,&Tip,FCoat{Shaft.High,Point,Point,.34,.25,Shaft.Dust},Key+1);
}

// A nodule split open toward the valley. Its floor stays proud of the slope so that terrain never
// swallows the pocket, and its lip is broken on the downhill side, where the water got out.
static void DrawGeode(const FSite& S,const FVector& Heart,double Span,int Item)
{
    const int Count=S.Far?(Item?5:6):(Item?7:10),Key=6000+Item*64;
    // Tilt is set in cm at the rim, so a wide bowl cannot dip its floor below the slope.
    const FAxes F(FVector(S.Range(-8.,8.,40,Item)/Span,S.Range(-7.,5.,41,Item)/Span,1.));
    const double Phase=S.Roll(42,Item)*FullTurn;
    const FVector Pit=Heart+F.Axis*7.;
    FVector Skirt[10],Shell[10],Lip[10],Rim[10],Wall[10],Floor[10];
    for(int I=0;I<Count;++I)
    {
        const double Angle=FullTurn*(.25+static_cast<double>(I)/Count);    // the first spoke points downhill
        const double Lobe=1.+.13*FMath::Sin(2.*Angle+Phase)+.07*FMath::Sin(5.*Angle-Phase);
        const double Spill=FMath::Pow(FMath::Max(0.,FMath::Sin(Angle)),3.);
        const double Crest=(Item?37.:45.)-Spill*19.+S.Range(-4.,4.,43,Item,I);
        const FVector Spoke=F.Spoke(Angle)*Span*Lobe;
        Skirt[I]=Heart+Spoke*1.32-F.Axis*72.;
        Shell[I]=Heart+Spoke*S.Range(1.09,1.23,44,Item,I)+F.Axis*Crest*S.Range(.30,.58,45,Item,I);
        Lip[I]=Heart+Spoke+F.Axis*Crest;
        Rim[I]=Heart+Spoke*S.Range(.79,.87,46,Item,I)+F.Axis*(Crest-3.);
        Wall[I]=Heart+Spoke*S.Range(.54,.64,47,Item,I)+F.Axis*(9.+Crest*.28);
        Floor[I]=Heart+Spoke*.30+F.Axis*9.;
    }
    Band(S,Skirt,S.Far?Lip:Shell,Count,true,FCoat{S.Inks.Night,S.Inks.Dusk,S.Inks.Lilac,.34,.26,.5},Key);
    if(S.Far)Cap(S,Lip,Count,&Pit,FCoat{S.Inks.Mint,S.Inks.Azure,S.Inks.Blush,.14,.6,0.},Key+1);
    else
    {
        Band(S,Shell,Lip,Count,true,FCoat{S.Inks.Dusk,MixInk(S.Inks.Lilac,S.Inks.Frost,.5),S.Inks.Frost,.30,.30,.5},Key+1);
        Band(S,Lip,Rim,Count,true,FCoat{S.Inks.Frost,S.Inks.Mint,S.Inks.Blush,.12,.80,0.},Key+2);
        Band(S,Rim,Wall,Count,true,FCoat{S.Inks.Azure,S.Inks.Mint,S.Inks.Blush,.14,.85,0.},Key+3);
        Band(S,Wall,Floor,Count,true,FCoat{S.Inks.Azure,S.Inks.Teal,S.Inks.Lilac,.26,.55,0.},Key+4);
        Cap(S,Floor,Count,&Pit,FCoat{S.Inks.Teal,S.Inks.Night,S.Inks.Azure,.20,.25,0.},Key+5);
        for(int I=1;I<Count;I+=2)    // druse leans in from the wall and stays clear of the spill
        {
            const double Tall=FMath::Clamp(Span*.16,9.,19.)*S.Range(.7,1.25,48,Item,I);
            const FVector Root=Wall[I]-F.Axis*4.;
            const FVector Tip=Root+F.Axis*(Tall+4.)+(Heart-Wall[I]).GetSafeNormal()*Tall*.7;
            Spike(S,Root,Tip,Tall*.36,S.Inks.Azure,S.Inks.Mint,Key+8+I);
        }
    }
    const int Gems=S.Far?(Item?0:3):(Item?3:6);
    const double Gauge=FMath::Clamp(Span*.085,Item?4.:5.5,Item?8.:12.5);
    for(int I=0;I<Gems;++I)    // one tall crystal, and the rest splayed about it at the golden angle
    {
        const FVector Radial=F.Spoke(FullTurn*(I*.382+S.Roll(30,Item)));
        const FVector Root=Heart+Radial*Span*(I?S.Range(.12,.32,32,Item,I):.03)+F.Axis*2.;
        const FVector Toward=F.Axis+Radial*(I?S.Range(.28,.85,31,Item,I):.10);
        const double Tall=(I?S.Range(36.,60.,33,Item,I):70.)*(Item?.78:1.);
        const Reef::FPaint& Heel=I%3==1?S.Inks.Rose:S.Inks.Teal;
        const Reef::FPaint& Crest=I%3==1?S.Inks.Leaf:S.Inks.Rose;
        DrawCrystal(S,Root,Toward,Tall,Gauge*(I?S.Range(.48,.82,34,Item,I):.95),S.Far?3:6,0.,
            FCoat{Heel,Crest,Crest,.40,.30,0.},MixInk(Crest,S.Inks.Blush,.55),Key+24+I*4);
    }
}

// Bleached crust ledge. Level on top and corbelled back into the stone, so it never hangs loose.
static void DrawShelf(const FSite& S,const FVector& Heart,double Half,double Reach,double Thick,int Item)
{
    const int Count=S.Far?3:7,Key=8000+Item*32;
    const double Phase=S.Roll(80,Item)*FullTurn;
    FVector Throat[7],Brow[7],Edge[7],Root[7];
    for(int I=0;I<Count;++I)
    {
        const double Side=1.-2.*I/(Count-1),Round=FMath::Sqrt(FMath::Max(0.,1.-Side*Side));
        const double Scallop=S.Far?.94:.94+.11*FMath::Sin(Side*6.+Phase)+S.Range(-.09,.05,81,Item,I);
        const double Out=FMath::Lerp(-20.,Reach*Scallop,FMath::Pow(Round,.7));
        const FVector Spine=Heart+FVector(Side*Half,0.,0.)+S.Up*(6.*FMath::Sin(Side*3.+Phase));
        Root[I]=Spine-S.Fore*48.+S.Up*5.;
        Edge[I]=Spine+S.Fore*Out;
        Brow[I]=Spine+S.Fore*(Out+Thick*.2)-S.Up*Thick*S.Range(.36,.62,82,Item,I);
        Throat[I]=Spine-S.Fore*34.-S.Up*(Thick*1.1+FMath::Max(0.,Out)*.85);
    }
    const FCoat Under{ShadeInk(S.Inks.Brine,.50),S.Inks.Brine,S.Inks.Lilac,.24,.30,0.};
    Band(S,Edge,Root,Count,false,FCoat{S.Inks.Salt,ShadeInk(S.Inks.Salt,.92),S.Inks.Blush,.08,.16,0.},Key);
    if(S.Far)return Band(S,Throat,Edge,Count,false,Under,Key+1);
    Band(S,Brow,Edge,Count,false,FCoat{MixInk(S.Inks.Brine,S.Inks.Salt,.45),S.Inks.Salt,S.Inks.Cream,.12,.35,0.},Key+1);
    Band(S,Throat,Brow,Count,false,Under,Key+2);
    for(int I=1;I<Count-1;++I)
    {
        // Drips hang under the odd points of the brow, and crystals stand on the even ones.
        const bool Drip=(I&1)!=0;
        const FVector Seat=Drip?FMath::Lerp(Brow[I],Throat[I],.16)+S.Up*5.:Edge[I]-S.Fore*9.-S.Up*4.;
        const FVector Grow=Drip?S.Up*S.Range(-36.,-18.,83,Item,I):
            S.Up*S.Range(13.,25.,83,Item,I)+FVector(S.Range(-7.,7.,84,Item,I),0.,0.);
        Spike(S,Seat,Seat+Grow,S.Range(3.5,6.5,85,Item,I),S.Inks.Brine,S.Inks.Salt,Key+4+I);
    }
}

// Rimstone drape with smooth normals. Rows pair a swollen lip with the recess it shades.
static void DrawFlow(const FSite& S,const FVector& From,const FVector& To,double Width,int Item)
{
    constexpr int Rows=9,Sparse[4]={0,2,6,8};
    constexpr double Drop[Rows]={0.,.10,.25,.30,.49,.55,.75,.81,1.};
    constexpr double Swell[Rows]={-30.,17.,31.,19.,37.,23.,40.,20.,-40.};
    const int Tall=S.Far?4:Rows,Wide=S.Far?3:(Item?5:6),First=S.Mesh.P.Num();
    const double Phase=S.Roll(70,Item)*FullTurn,Thick=S.Range(.86,1.02,72,Item)+.10*(1.-S.Level);
    FVector At[Rows*6];
    for(int R=0;R<Tall;++R)for(int Q=0;Q<Wide;++Q)
    {
        const int Row=S.Far?Sparse[R]:R;
        const double Across=2.*Q/(Wide-1)-1.,Arch=1.-FMath::Pow(FMath::Abs(Across),2.6);
        const double Wave=Row>0 && Row<Rows-1?.028:0.;    // a lip and its recess ripple together
        const double Down=Drop[Row]+Wave*FMath::Cos(Across*4.3+Phase+(Row/2)*1.9);
        const double Flare=.52+.34*Down+.14*FMath::Sin(Down*8.+Phase);
        At[R*Wide+Q]=FVector(FMath::Lerp(From.X,To.X,Down)+Width*(Across*Flare+.22*FMath::Sin(Down*4.4+Phase)),
            FMath::Lerp(From.Y,To.Y,Down),FMath::Lerp(-40.,Swell[Row]*Thick+3.5*FMath::Cos(Across*6.5+Phase+Down*3.),Arch));
    }
    for(int R=0;R<Tall;++R)for(int Q=0;Q<Wide;++Q)
    {
        const int Row=S.Far?Sparse[R]:R;
        const bool Lipped=Row==2 || Row==4 || Row==6;
        const FVector Along=At[R*Wide+FMath::Min(Q+1,Wide-1)]-At[R*Wide+FMath::Max(Q-1,0)];
        const FVector Rise=At[FMath::Max(R-1,0)*Wide+Q]-At[FMath::Min(R+1,Tall-1)*Wide+Q];
        const Reef::FPaint Wash=Row==Rows-1?MixInk(S.Inks.Amber,S.Inks.Salt,.55):(Lipped?S.Inks.Cream:S.Inks.Amber);
        Put(S,At[R*Wide+Q],(Along^Rise).GetSafeNormal(),MixInk(Wash,S.Inks.Rust,S.Roll(71,Item,Q)*(Lipped?.20:.60)));
    }
    for(int R=0;R<Tall-1;++R)for(int Q=0;Q<Wide-1;++Q)
    {
        const int A=First+(R+1)*Wide+Q,D=First+R*Wide+Q+1;
        S.Mesh.Tri(A,D,A+1);
        S.Mesh.Tri(A,D-1,D);
    }
}

struct FStem{double Top,Crest,Length,Girth,Foot,Front;};    // shares of width and height, front in cm
struct FSpot{double Along,Climb,Wide,Tall,Rise;};
struct FPocket{double Along,Climb,Span;};                   // span is a share of the smaller side
struct FRun{double Along,Climb,ToAlong,ToClimb,Width;};     // the first run rises at the big geode instead

// Four hand-set compositions: a leaning fan, a split cleft, a falling stair and a broken crown.
constexpr FStem Stems[4][10]={
    {{-.38,.18,.58,.070,-.33,34.},{-.26,.35,.76,.078,-.24,46.},{-.13,.47,.90,.083,-.14,54.},{.01,.38,.78,.074,-.03,42.},
     {.13,.27,.60,.069,.06,50.},{.27,.36,.28,.064,.21,36.},{-.31,-.10,.36,.072,-.28,52.},{-.185,-.02,.42,.060,-.17,55.},
     {-.04,-.20,.30,.064,-.05,45.},{.41,.41,.30,.058,.37,30.}},
    {{-.42,.38,.64,.062,-.44,33.},{-.31,.49,.86,.076,-.35,48.},{-.17,.42,.62,.072,-.24,54.},{-.28,.04,.42,.066,-.33,51.},
     {-.41,-.16,.30,.060,-.42,40.},{.43,.14,.50,.060,.44,34.},{.32,.25,.64,.080,.37,52.},{.19,.09,.54,.070,.27,44.},
     {.28,-.17,.31,.068,.31,55.},{.13,-.31,.19,.052,.17,36.}},
    {{-.43,.46,.58,.064,-.41,40.},{-.31,.38,.70,.075,-.30,52.},{-.18,.27,.66,.070,-.18,44.},{-.06,.14,.55,.076,-.07,54.},
     {.07,.00,.45,.067,.05,46.},{.19,-.12,.36,.073,.17,55.},{.32,-.24,.25,.068,.29,43.},{-.36,-.06,.32,.064,-.37,55.},
     {-.23,-.20,.26,.058,-.24,47.},{.44,-.02,.34,.055,.42,34.}},
    {{-.07,.48,.42,.064,-.03,42.},{.07,.42,.66,.078,.10,54.},{.20,.30,.66,.073,.20,46.},{.32,.15,.58,.070,.29,52.},
     {.44,-.04,.42,.060,.39,36.},{-.40,-.06,.40,.066,-.36,44.},{-.28,-.13,.38,.074,-.25,55.},{-.155,-.22,.29,.064,-.14,48.},
     {.11,-.10,.36,.064,.10,55.},{.23,-.28,.21,.058,.21,44.}}};
constexpr FSpot Masses[4][3]={    // kept clear of the geode bowls, or they would rise through the floors
    {{-.20,-.08,.24,.28,20.},{.30,-.36,.17,.12,16.},{.24,.30,.20,.15,22.}},
    {{-.29,.10,.18,.30,22.},{.29,-.04,.18,.28,18.},{.04,-.36,.16,.12,14.}},
    {{-.24,.10,.21,.28,18.},{.30,-.08,.17,.16,20.},{.10,-.31,.26,.15,16.}},
    {{-.29,-.14,.18,.16,20.},{.20,.06,.21,.30,18.},{-.12,-.29,.24,.16,16.}}};
constexpr FPocket Pockets[4][2]={{{.29,-.03,.150},{.10,-.31,.062}},{{.00,.13,.135},{-.17,-.32,.070}},
    {{.24,.26,.150},{-.41,-.35,.062}},{{-.27,.21,.160},{.41,-.33,.064}}};
constexpr FSpot Ledges[4][3]={    // Tall is the thickness and Rise the reach, both in cm
    {{-.36,-.32,.14,20.,46.},{.02,-.41,.12,16.,38.},{.42,.17,.09,15.,42.}},
    {{-.01,.41,.12,18.,44.},{.38,-.37,.13,20.,47.},{-.37,-.41,.12,15.,36.}},
    {{.02,.43,.13,17.,42.},{.42,.09,.09,14.,38.},{-.05,-.40,.16,20.,46.}},
    {{-.32,.46,.13,17.,40.},{.41,.32,.10,16.,44.},{.02,-.40,.15,20.,47.}}};
constexpr FRun Runs[4][2]={
    {{0.,0.,.23,-.50,.085},{-.44,.02,-.43,-.27,.045}},{{0.,0.,-.01,-.48,.085},{-.19,.10,-.18,-.17,.045}},
    {{0.,0.,.33,-.20,.070},{-.10,-.02,-.08,-.34,.055}},{{0.,0.,-.02,-.37,.075},{.33,-.12,.32,-.40,.050}}};
constexpr int Joints[4][3][2]={{{1,2},{3,4},{0,1}},{{1,2},{5,6},{0,1}},{{1,2},{3,4},{4,5}},{{1,2},{5,6},{2,3}}};

static void Compose(const FSite& S,double W,double H)
{
    const int Plan=FMath::Min(3,static_cast<int>(S.Roll(200)*4.));
    const double Flip=S.Roll(201)<.5?-1.:1.,Skew=S.Range(-.05,.05,202),Unit=FMath::Min(W,1.15*H);
    const auto Place=[&](double Along,double Up,double Out){return FVector(Flip*(Along*.97+Skew*Up)*W,Up*H,Out);};
    for(int I=0;I<(S.Far?2:3);++I)
    {
        const FSpot& Spot=Masses[Plan][I];
        DrawMass(S,Place(Spot.Along,Spot.Climb,0.),Spot.Wide*W,Spot.Tall*H,Spot.Rise*(1.15-.3*S.Level),I);
    }
    // Some outcrops have lost one of the short front columns.
    const int Lost=S.Roll(203)<.45?7+FMath::Min(2,static_cast<int>(S.Roll(204)*3.)):-1;
    FColumn Columns[10];
    for(int I=0;I<10;++I)
    {
        const FStem& Stem=Stems[Plan][I];
        const double Girth=Stem.Girth*(W+70.)*S.Range(.95,1.07,50,I);
        const double Front=FMath::Clamp(Stem.Front+S.Range(-5.,4.,51,I),18.,55.);
        const double Climb=(Stem.Crest+S.Range(-.03,.03,52,I)+.03*(S.Level-.5))*(H*1.03-1.8*Girth);
        Columns[I].Girth=Girth;
        Columns[I].Head=Place(Stem.Top,Stem.Crest,FMath::Min(Front-Girth*1.06,-6.-Girth*.08));
        Columns[I].Foot=Place(Stem.Foot,Stem.Crest-Stem.Length,-14.-Girth);
        Columns[I].Head.Y=Climb;
        Columns[I].Foot.Y=FMath::Max(Climb-Stem.Length*H*S.Range(.92,1.04,53,I),-.53*H);
        if(I!=Lost)DrawColumn(S,Columns[I],I);
    }
    for(int I=0;I<(S.Far?2:3);++I)DrawSeam(S,Columns[Joints[Plan][I][0]],Columns[Joints[Plan][I][1]],I);
    FVector Pools[2];double Spans[2];
    for(int I=0;I<2;++I)
    {
        Pools[I]=Place(Pockets[Plan][I].Along,Pockets[Plan][I].Climb,0.);
        Spans[I]=Pockets[Plan][I].Span*Unit*S.Range(.92,1.06,54,I);
        DrawGeode(S,Pools[I],Spans[I],I);
    }
    for(int I=0;I<3;++I)
    {
        const FSpot& Spot=Ledges[Plan][I];
        const double Reach=Spot.Rise*S.Range(.84,1.06,55,I)/FMath::Max(.7,S.Fore.Z);
        DrawShelf(S,Place(Spot.Along,Spot.Climb,0.),Spot.Wide*W*S.Range(.85,1.08,56,I),Reach,Spot.Tall,I);
    }
    for(int I=0;I<(S.Far?1:2);++I)
    {
        const FRun& Run=Runs[Plan][I];
        const FVector Spring=I?Place(Run.Along,Run.Climb,0.):Pools[0]-FVector(0.,Spans[0]*.8,0.);
        DrawFlow(S,Spring,Place(Run.ToAlong,Run.ToClimb,0.),Run.Width*W*(1.12-.24*S.Level),I);
    }
    if(S.Far)return;
    // Fallen shards gather at the talus. Toward the crest they become split teeth instead.
    const int Talus=static_cast<int>(4.5-3.*S.Level),Teeth=static_cast<int>(1.5+3.*S.Level);
    for(int I=0;I<Talus+Teeth;++I)
    {
        const bool High=I>=Talus;
        const double Share=High?(I-Talus+S.Roll(57,I))/Teeth:(I+S.Roll(57,I))/Talus;
        const FVector Root=Place(-.42+.84*Share,High?S.Range(.33,.43,58,I):S.Range(-.46,-.38,58,I),-30.);
        // Leave the low pocket open. A shard across it would hide the crystals.
        if(!High && FMath::Abs(Root.X-Pools[1].X)<Spans[1]*1.6)continue;
        const FVector Toward=FVector(S.Range(-.5,.5,59,I),1.,S.Range(High?.25:.5,High?.45:.95,67,I)).GetSafeNormal();
        const double Length=FMath::Min(Unit*S.Range(.12,.20,68,I)+30.,FMath::Min(.535*H-Root.Y,78./Toward.Z));
        const Reef::FPaint Stone=MixInk(S.Inks.Night,S.Inks.Lilac,S.Range(.1,.8,94,I));
        DrawCrystal(S,Root,Toward,Length,Length*S.Range(.17,.27,69,I),3,.35,
            FCoat{ShadeInk(Stone,.8),MixInk(Stone,S.Inks.Frost,.3),S.Inks.Frost,.36,.25,.7},MixInk(Stone,S.Inks.Frost,.65),9000+I*4);
    }
}
}

void MirrorFace(Reef::FReefMesh& Out,const FRockFace& Face)
{
    const double Pitch=FMath::DegreesToRadians(FMath::Clamp(Face.Slope,40.,89.));
    const double Level=FMath::Clamp(Face.Level,0.,1.);
    // The crust thins with height above the flats, and the wind packs it back onto open crests.
    const double Crust=FMath::Clamp(.86-.0005*FMath::Max(0.,Face.Altitude),.50,.86)+.14*Level;
    const MirrorRock::FSite Site{Out,FVector(0.,FMath::Sin(Pitch),FMath::Cos(Pitch)),
        FVector(0.,-FMath::Cos(Pitch),FMath::Sin(Pitch)),Level,Crust,Face.Seed,Face.Far,MirrorRock::FInks()};
    MirrorRock::Compose(Site,Face.Width,Face.Height);
}
}
