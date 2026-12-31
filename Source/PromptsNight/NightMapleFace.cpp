#include "NightRockFace.h"

// MAPLE VALE. A quarry nobody finished: amber domes split along their iron seams, drill barrels
// still standing in the last clean faces, gray fins snapped by frost, and maples letting their
// roots down every joint. Five hand placed layouts, mirrored or not, with each stone reshaped by
// the seed. Numbers are looked up by name, never drawn in turn, so the distant pass can leave
// out the fine work without moving one large stone.
namespace ShoalArt::MapleRock
{
using V=Reef::V;
using C=Reef::C;
constexpr double Tau=6.283185307179586;

struct FDice
{
    uint32 Root;
    FDice Fork(int Key) const
    {
        uint32 H=Root+0x9E3779B9u*(static_cast<uint32>(Key)+1u);
        H^=H>>16; H*=0x7FEB352Du; H^=H>>15; H*=0x846CA68Bu; H^=H>>16;
        return FDice{H};
    }
    double Unit(int Key) const { return Fork(Key).Root/4294967296.; }
    double Side(int Key) const { return Unit(Key)*2-1; }
    double Span(int Key,double Lo,double Hi) const { return Lo+(Hi-Lo)*Unit(Key); }
};

static C Hue(uint32 Hex) { return Reef::Dye(Hex,0.f); }
static C Mix(const C& A,const C& B,double T)
{
    const float K=static_cast<float>(FMath::Clamp(T,0.,1.));
    return C(A.R+(B.R-A.R)*K,A.G+(B.G-A.G)*K,A.B+(B.B-A.B)*K,0.f);
}
static C Hue(uint32 Low,uint32 High,double T) { return Mix(Hue(Low),Hue(High),T); }

// Crevice, body, second mineral, worn edge. Dry runs from the damp talus at 0 to the crest at 1.
struct FHues { C Deep,Body,Warm,Edge; };
static FHues Amber(double Dry) { return {Hue(0x43261B),Hue(0xB56C30,0xCB8C48,Dry),Hue(0x934D2B,0xDD9E56,Dry),Hue(0xF4CF92)}; }
static FHues Gray(double Dry) { return {Hue(0x312F38),Hue(0x747278,0x8F8C8C,Dry),Hue(0x5D5A63,0xA59D92,Dry),Hue(0xD6CDBC)}; }
static FHues Fresh() { return {Hue(0x5B341F),Hue(0xDBA967),Hue(0xC4864A),Hue(0xF9DFAE)}; }
static FHues Barrel() { return {Hue(0x3C2017),Hue(0x8A5230),Hue(0x6D3C25),Hue(0xE2B67C)}; }
static FHues Iron() { return {Hue(0x2A1512),Hue(0x6B2F1E),Hue(0x4A1F19),Hue(0xB8633A)}; }
static FHues Bark() { return {Hue(0x34100F),Hue(0x952D24),Hue(0x6F1E1F),Hue(0xDB6A50)}; }

// Broad mineral clouds, light from above, and a dark contact line where stone meets the slope.
static C Tone(const FHues& K,const V& P,const V& Up,const V& Sky,double Facet)
{
    const double Cloud=.5+.5*FMath::Sin(P.X*.019+2.1*FMath::Sin(P.Y*.017))*FMath::Cos(P.Y*.013-P.X*.007);
    const double Lit=Up|Sky,Foot=FMath::Clamp((P.Z+8)/42,0.,1.);
    C Shade=Mix(K.Body,K.Warm,.62*Facet+.38*Cloud);
    Shade=Lit>0?Mix(Shade,K.Edge,.24*Lit):Mix(Shade,K.Deep,-.30*Lit);
    return Mix(K.Deep,Shade,.22+.78*Foot*(2-Foot));
}

struct FScene
{
    Reef::FReefMesh& M;
    const FRockFace& Face;
    FDice Dice;
    double Flip,Size;   // mirrored or not, and how large this face is against an ordinary one
    V Sky;              // straight away from gravity
    int First,Last;     // indices of bare stone, which everything that grows is laid upon

    V Spot(double X,double Y) const { return V(X*Flip*Face.Width,Y*Face.Height,0); }
    static double Within(double X,double Full) { return FMath::Clamp(X,-.555*Full,.555*Full); }
    V Hold(const V& P) const { return V(Within(P.X,Face.Width),Within(P.Y,Face.Height),P.Z); }
    // The outermost stone over one point of the slope.
    bool Drop(int From,int To,double X,double Y,V& Hit,V& Up) const
    {
        const V* P=M.P.GetData(); const int* I=M.I.GetData();
        bool Found=false;
        for(int T=From;T<To;T+=3){
            const V& A=P[I[T]];
            const V B=P[I[T+2]]-A,D=P[I[T+1]]-A;
            const double Area=B.X*D.Y-B.Y*D.X,QX=X-A.X,QY=Y-A.Y,S=QX*D.Y-QY*D.X,R=B.X*QY-B.Y*QX;
            if(Area<.01 || S<0 || R<0 || S+R>Area)continue;
            const double Z=A.Z+(B.Z*S+D.Z*R)/Area;
            if(Found && Z<=Hit.Z)continue;
            Found=true; Hit=V(X,Y,Z); Up=(B^D).GetSafeNormal();
        }
        return Found;
    }
};

// Heights above this are pressed down, so crests stay broken yet never leave the allowed depth.
static double Crest(double Z) { return Z>64?64+(Z-64)*.45:Z; }
static bool Thin(const V& A,const V& B,const V& D) { return ((B-A)^(D-A)).SizeSquared()<.05; }

struct FDot { V At,Up; Reef::FPaint Tint; };
static void Patch(Reef::FReefMesh& M,const FDot& A,const FDot& B,const FDot& D,const FDot& E)
{
    const FDot* Dots[4]={&A,&B,&D,&E};
    const int K=M.P.Num(),I=(A.At-D.At).SizeSquared()<=(B.At-E.At).SizeSquared()?0:1;   // shorter diagonal
    for(const FDot* Dot:Dots)M.Vertex(Dot->At,Dot->Up,Dot->Tint);
    for(int Half=1;Half<3;++Half){
        const int J=(I+Half)%4,L=(I+Half+1)%4;
        if(!Thin(Dots[I]->At,Dots[J]->At,Dots[L]->At))M.Tri(K+I,K+L,K+J);
    }
}

static void Blade(Reef::FReefMesh& M,const V& A,const V& B,const V& D,const C& CA,const C& CB,const C& CD,float Rough)
{
    if(Thin(A,B,D))return;
    const V Up=((B-A)^(D-A)).GetSafeNormal();
    const int K=M.P.Num();
    M.Vertex(A,Up,Reef::FPaint(CA,Rough)); M.Vertex(B,Up,Reef::FPaint(CB,Rough)); M.Vertex(D,Up,Reef::FPaint(CD,Rough));
    M.Tri(K,K+2,K+1);
}

// One flat fracture, painted like the rest of its stone. Rim lightens the first two corners.
static void Chip(const FScene& S,const V& A,const V& B,const V& D,const FHues& K,double Facet,double Rim=0)
{
    const V Up=((B-A)^(D-A)).GetSafeNormal();
    const auto Ink=[&](const V& P) { return Tone(K,P,Up,S.Sky,Facet); };
    Blade(S.M,A,B,D,Mix(Ink(A),K.Edge,Rim),Mix(Ink(B),K.Edge,Rim),Ink(D),.84f);
}

// Normals are weighted by area, so broad faces stay flat and only the worn edges roll over.
// Lid is what the crown adds to the last row. Tint gets the cell, then the corner of it.
struct FGrid { TArray<V> P; int Cols=0; bool Loop=false; };
template<class FTint>
static void Skin(Reef::FReefMesh& M,const FGrid& G,double Crisp,const TArray<V>& Lid,const FTint& Tint)
{
    const int Rows=G.P.Num()/G.Cols,Cells=G.Loop?G.Cols:G.Cols-1;
    const auto Area=[&G](int R,int Q){
        const int Low=R*G.Cols,High=Low+G.Cols,Next=(Q+1)%G.Cols;
        return (G.P[High+Next]-G.P[Low+Q])^(G.P[High+Q]-G.P[Low+Next]);
    };
    TArray<V> Soft; Soft.Init(V::ZeroVector,G.P.Num());
    for(int R=0;R+1<Rows;++R)for(int Q=0;Q<Cells;++Q){
        const V Push=Area(R,Q);
        const int Low=R*G.Cols,Next=(Q+1)%G.Cols;
        for(const int Id:{Low+Q,Low+Next,Low+G.Cols+Q,Low+G.Cols+Next})Soft[Id]+=Push;
    }
    for(int Q=0;Q<Lid.Num();++Q)Soft[(Rows-1)*G.Cols+Q]+=Lid[Q];
    for(int R=0;R+1<Rows;++R)for(int Q=0;Q<Cells;++Q){
        const V Flat=Area(R,Q).GetSafeNormal();
        const auto Dot=[&](int Row,int Col){
            const int Id=Row*G.Cols+Col;
            const V Up=(Soft[Id].GetSafeNormal()*(1-Crisp)+Flat*Crisp).GetSafeNormal();
            return FDot{G.P[Id],Up,Tint(R,Q,Row,Col,G.P[Id],Up)};
        };
        const int Next=(Q+1)%G.Cols;
        Patch(M,Dot(R,Q),Dot(R,Next),Dot(R+1,Next),Dot(R+1,Q));
    }
}

// The last clean face of the quarry. Half barrels run down it from the upper edge E..D and
// stop where the drill did, above the lower edge A..B.
static void Comb(const FScene& S,const V& A,const V& B,const V& D,const V& E,const FDice& Own)
{
    const FHues Clean=Fresh(),Bore=Barrel();
    const double Long=FMath::Max(1.,FMath::Min((B-A).Size(),(D-E).Size()));
    const int Count=FMath::Clamp(static_cast<int>(Long/36),2,5);
    const V Out=((D-A)^(E-B)).GetSafeNormal();
    const auto Point=[&](double U,double T) { const V Low=A+(B-A)*U; return Low+(E+(D-E)*U-Low)*T; };
    const auto Land=[&](double L,double R,double Top,int Key){
        const V Up=(Out+V(.08*Own.Side(Key),.08*Own.Side(Key+1),0)).GetSafeNormal();
        const auto Dot=[&](double U,double T){
            const V P=Point(U,T);
            return FDot{P,Up,Reef::FPaint(Tone(Clean,P,Up,S.Sky,Own.Unit(Key+2)),.76f)};
        };
        Patch(S.M,Dot(L,0),Dot(R,0),Dot(R,Top),Dot(L,Top));
    };
    double Past=0;
    for(int J=0;J<Count;++J){
        const double Mid=(J+.5+.27*Own.Side(J))/Count,Half=Own.Span(10+J,3.6,5.4)*S.Size/Long,L=Mid-Half,R=Mid+Half;
        const double Stop=J%2==0?Own.Span(20+J,.05,.3):Own.Span(20+J,.34,.7),Deep=FMath::Min(5.,Half*Long);
        const double Rate=Deep/FMath::Max(40.,(Point(Mid,1)-Point(Mid,0)).Size());
        const V Foot=Point(Mid,Stop+1.5*Rate)-Out*Deep,Head=Point(Mid,1-.8*Rate)-Out*Deep;
        const V LS=Point(L,Stop),RS=Point(R,Stop),LT=Point(L,1),RT=Point(R,1);
        Land(Past,L,1,30+J*6); Land(L,R,Stop,33+J*6);
        Chip(S,LS,Foot,Head,Bore,.3); Chip(S,LS,Head,LT,Bore,.3);
        Chip(S,Foot,RS,RT,Bore,.8); Chip(S,Foot,RT,Head,Bore,.8);
        Chip(S,LS,RS,Foot,Bore,0,.6); Chip(S,RT,LT,Head,Bore,1);
        Past=R;
    }
    Land(Past,1,1,70);
}

enum class EStone : uint8 { Dome,Cut,Block,Sheet,Loose };
struct FStone { double X,Y,Long,Short,Turn,Rise; EStone Kind; };   // shares of the face, degrees, cm
struct FRing { bool Used; double In,Share,Lift,Base; };            // cm and share inward, share of the rise, cm
struct FCorner { V At; double Rise,Slant,Nick,Wear; };

// Every stone is one irregular outline drawn in toward the crown ring by ring. All rings keep
// the bearings of the outline, so no face can fold, and the lowest is buried deep in the slope.
static V Carve(const FScene& S,const FStone& Plan,int Id)
{
    const FDice Own=S.Dice.Fork(100+Id);
    const bool Far=S.Face.Far,Dome=Plan.Kind==EStone::Dome,Cut=Plan.Kind==EStone::Cut,Block=Plan.Kind==EStone::Block;
    const bool Sheet=Plan.Kind==EStone::Sheet,Loose=Plan.Kind==EStone::Loose,Nicked=!Far && !Loose;
    const int Spare=Own.Unit(0)<.5?1:0,Sides=Cut?4:Dome?6+Spare:Block?5+Spare:5;
    const double Turn=FMath::DegreesToRadians(Plan.Turn+6*Own.Side(2))*S.Flip;
    const double Cos=FMath::Cos(Turn),Sin=FMath::Sin(Turn),Grow=Own.Span(1,.94,1.06);
    const V Heart=S.Spot(Plan.X+.012*Own.Side(3),Plan.Y+.012*Own.Side(4));
    TArray<FCorner> Rim; double Least=1e6;
    for(int J=0;J<Sides;++J){
        const double A=Tau*(J+.5+(Cut?.08:.21)*Own.Side(10+J))/Sides,CA=FMath::Cos(A),SA=FMath::Sin(A);
        const double Swell=Grow*(1+.12*Own.Side(20+J));
        const double U=FMath::Sign(CA)*FMath::Pow(FMath::Abs(CA),.78)*Plan.Long*Swell;
        const double W=FMath::Sign(SA)*FMath::Pow(FMath::Abs(SA),.78)*Plan.Short*Swell;
        const V At=S.Hold(Heart+V((U*Cos-W*Sin)*S.Face.Width,(U*Sin+W*Cos)*S.Face.Height,0))-Heart;
        const double Tip=1+.19*(CA*Own.Side(5)+SA*Own.Side(6))+.08*Own.Side(30+J);
        Rim.Add({At,Plan.Rise*Tip,.15*(CA*Own.Side(7)+SA*Own.Side(8)),Own.Span(40+J,.10,.21),1+.22*Own.Side(50+J)});
        Least=FMath::Min(Least,At.Size());
    }
    // Root, foot, the two lips of the iron seam that only domes carry, shoulder, brow, inner crown.
    const double Bite=FMath::Min(Plan.Rise,.7*Least),Wall=(Dome?.30:Cut?.10:Loose?.22:.14)*Bite;
    const double Roll=Wall+(Dome?.38*Bite:Loose?.33*Bite:7.);
    const bool Fine=Nicked && Dome;
    const FRing Rings[7]={{true,-9,0,0,Dome?-135.:Sheet || Loose?-65.:-105.},{Nicked && !Sheet,0,0,.06,0},
        {Fine,.10*Bite,0,.36,0},{Fine,.03*Bite,0,.50,0},{!Far || Dome,Wall,0,Dome?.83:Loose?.66:.9,0},
        {true,Roll,0,1,0},{Fine,Roll,.2,1.06,0}};
    FGrid G; G.Loop=true; G.Cols=Nicked?Sides*2:Sides;
    TArray<int> Names;
    for(int N=0;N<7;++N){
        const FRing& Ring=Rings[N];
        if(!Ring.Used)continue;
        Names.Add(N);
        for(int Q=0;Q<G.Cols;++Q){
            const int J=Nicked?Q/2:Q;
            const FCorner& Now=Rim[J];
            const V Before=Rim[(J+Sides-1)%Sides].At,After=Rim[(J+1)%Sides].At;
            const V Toward=!Nicked?(Before+After)*.5:Q%2==1?After:Before;
            const V Edge=Now.At+(Toward-Now.At)*Now.Nick;
            V P=Heart+Edge*(1-FMath::Min(.8,Ring.In*Now.Wear/FMath::Max(1.,Edge.Size())+Ring.Share));
            P.Z=Crest((Ring.Lift+(N==2 || N==3?Now.Slant:0.))*Now.Rise)+Ring.Base;
            G.P.Add(S.Hold(P));
        }
    }
    const int Top=G.P.Num()-G.Cols;
    const auto Brow=[&](int Q) { return G.P[Top+Q%G.Cols]; };
    V Mid=V::ZeroVector; TArray<V> Lid;
    for(int Q=0;Q<G.Cols;++Q)Mid+=Brow(Q)/G.Cols;
    for(int Q=0;Q<G.Cols;++Q)Lid.Add(((Brow(Q+G.Cols-1)-Mid)^(Brow(Q)-Mid))+((Brow(Q)-Mid)^(Brow(Q+1)-Mid)));

    // Neighbours differ a little in age, which keeps the large shapes apart from a distance.
    const double Dry=.6*S.Face.Level+.4*Own.Unit(8);
    const FHues K=(Loose || Block) && Own.Unit(9)<.38?Gray(Dry):Amber(Dry),Ore=Iron(),Clean=Fresh();
    const C Halo=Hue(0xA44E27);
    Skin(S.M,G,Loose?.7:.3,Lid,[&](int R,int Q,int,int,const V& P,const V& Up){
        const int N=Names[R];
        const double Facet=Own.Unit(60+N*9+(Nicked?Q/2:Q));
        if(N==2)return Reef::FPaint(Tone(Ore,P,Up,S.Sky,Facet),.44f,.35f);
        C Shade=Tone(K,P,Up,S.Sky,Facet);
        if(Dome && N<2)   // rust weeps downhill from the seam
            Shade=Mix(Shade,Halo,(Far?.2:.5)*FMath::Clamp(P.Z/20,0.,1.)*(.6-.4*Up.Y));
        if(N==4 || (Nicked && Q%2==0 && N>0))
            Shade=Mix(Shade,K.Edge,(Dome?.24:.46)*FMath::Clamp(.5+(Up|S.Sky),0.,1.));
        return Reef::FPaint(Shade,.84f);
    });
    if(Cut){
        // Eight worn brow points, 1..2 above and 5..6 below, or only the four corners when far.
        const int Fill[4][3]={{6,7,0},{6,0,1},{2,3,4},{2,4,5}},Bare[2][3]={{0,1,2},{0,2,3}};
        for(int J=0;J<(Far?2:4);++J){
            const int* Id3=Far?Bare[J]:Fill[J];
            Chip(S,Brow(Id3[0]),Brow(Id3[1]),Brow(Id3[2]),Clean,J<2?.2:.85);
        }
        if(!Far)Comb(S,Brow(5),Brow(6),Brow(1),Brow(2),Own.Fork(90));
        return Heart;
    }
    // The crown has split along a chord. One half lifts, the other drops, a rusty riser between,
    // and both flake into long splinters that run with the break instead of meeting at a point.
    const int Step=Nicked?2:1,Start=FMath::Min(Sides-1,static_cast<int>(Own.Unit(57)*Sides))*Step,Stop=Start+Sides/2*Step;
    const double Rise=Plan.Rise*Own.Span(58,.05,.14),Fall=Plan.Rise*Own.Span(59,.07,.18);
    V Peak=(Brow(Start)+Brow(Stop))*.5;
    const V Away=(Brow(Stop+1)+Brow(Start+G.Cols-1))*.5-Peak;   // short of this the low half cannot fold
    const V Sunk=Peak+Away*FMath::Min(.6,(.8*(Rise+Fall)+3)/FMath::Max(1.,Away.Size()))-V(0,0,Fall);
    Peak.Z+=Rise;
    const auto Splinter=[&](int Lo,int Hi,const V& Hub){
        const auto Flake=[&](const V& A,const V& B,const V& D) { Chip(S,A,B,D,K,Own.Unit(130+Lo*7+Hi),.2); };
        Flake(Brow(Lo),Brow(Lo+1),Hub); ++Lo;
        if(Hi>Lo){Flake(Brow(Hi-1),Brow(Hi),Hub); --Hi;}
        if(Hi>Lo)Flake(Brow(Lo),Brow(Hi),Hub);
        while(Hi-Lo>1){
            if((Hi-Lo)%2==0){Flake(Brow(Lo),Brow(Lo+1),Brow(Hi)); ++Lo;}
            else{Flake(Brow(Lo),Brow(Hi-1),Brow(Hi)); --Hi;}
        }
    };
    Splinter(Start,Stop,Peak); Splinter(Stop,Start+G.Cols,Sunk);
    const FHues Split{K.Deep,Mix(K.Body,Ore.Body,.55),Mix(K.Warm,Ore.Edge,.5),K.Edge};
    Chip(S,Brow(Start),Peak,Sunk,Split,.2,.3); Chip(S,Brow(Stop),Sunk,Peak,Split,.8);
    return Heart;
}

struct FRidge { double AX,AY,BX,BY,Rise,Half,Lean; };   // ends as shares of the face, then cm, cm, share
struct FRib { double At,Lift,Fat,Sink; };

// A thick gray fin in three blocks, snapped twice along its crest. Both ends dive underground.
static void Fin(const FScene& S,const FRidge& Plan,int Id)
{
    const FDice Own=S.Dice.Fork(300+Id);
    const bool Far=S.Face.Far,Stained=Own.Unit(7)<.65;
    const V From=S.Spot(Plan.AX,Plan.AY),Run=S.Spot(Plan.BX,Plan.BY)-From,Right=V(Run.Y,-Run.X,0).GetSafeNormal();
    const double Tall=Plan.Rise*FMath::Lerp(.84,1.14,S.Face.Level)*Own.Span(0,.92,1.06);
    const double Half=Plan.Half*S.Size*Own.Span(1,.88,1.14),Bow=.9*Half*Own.Side(2);
    const double Low=Own.Span(3,.56,.82),Last=Own.Span(4,.44,.76),Snap=Own.Span(5,.2,.34),Crack=Own.Span(6,.56,.72);
    const FRib Ribs[8]={{0,.1,.55,62},{.05,Low*.76,.84,0},{Snap-.02,Low,1,0},{Snap+.02,.93,1.1,0},
        {Crack-.02,1,1.02,0},{Crack+.02,Last,.9,0},{.945,Last*.8,.72,0},{1,.1,.42,62}};
    // Across and up. A height below zero is the root.
    constexpr double Close[7][2]={{-1.32,-1},{-1,.05},{-.50,.80},{.02,1},{.55,.56},{1.02,.04},{1.34,-1}};
    constexpr double Away[4][2]={{-1.5,-1},{-.42,.9},{.22,.96},{1.5,-1}};
    const double (*Shape)[2]=Far?Away:Close;
    FGrid G; G.Cols=Far?4:7;
    for(int T=0;T<8;++T)if(!Far || (T!=2 && T!=3 && T!=6))for(int Q=0;Q<G.Cols;++Q){
        const FRib& Rib=Ribs[T];
        const double High=Crest(Tall*Rib.Lift),Up=FMath::Max(0.,Shape[Q][1]),Chew=Far?0.:.11*Own.Side(40+T*8+Q);
        const double Across=(Shape[Q][0]*Rib.Fat+Chew)*Half+Plan.Lean*S.Flip*High*Up;
        V P=From+Run*Rib.At+Right*(Across+Bow*FMath::Sin(Rib.At*Tau*.5));
        P.Z=(Shape[Q][1]<0?-95.:High*Up*(1+.5*Chew))-Rib.Sink;
        G.P.Add(S.Hold(P));
    }
    const FHues K=Gray(.6*S.Face.Level+.4*Own.Unit(8));
    const C Raw=Hue(0xC4A283),Rust=Hue(0x9A4A2B);
    Skin(S.M,G,.55,TArray<V>(),[&](int R,int Q,int,int Col,const V& P,const V& Up){
        C Shade=Tone(K,P,Up,S.Sky,Own.Unit(110+R*7+Q));
        if(!Far && (R==2 || R==4))Shade=Mix(Shade,Raw,.42);   // the breaks are still fresh
        if(!Far && Stained && Q==3 && R>2)Shade=Mix(Shade,Rust,Col==4?.55:.12);
        return Reef::FPaint(!Far && Col==3?Mix(Shade,K.Edge,.5):Shade,.88f);
    });
}

struct FVine { double AX,AY,BX,BY,Sway,Fat; };   // ends and sway as shares of the face, cm
static V Trail(const FScene& S,const FVine& Plan,const FDice& Own,double T)
{
    const V From=S.Spot(Plan.AX,Plan.AY),Run=S.Spot(Plan.BX,Plan.BY)-From,Right=V(Run.Y,-Run.X,0).GetSafeNormal();
    const double Wave=FMath::Sin(T*5.3+Own.Unit(0)*Tau)+.45*FMath::Sin(T*12.1+Own.Unit(1)*Tau);
    return S.Hold(From+Run*T+Right*(Wave*FMath::Sin(T*Tau*.5)*Plan.Sway*S.Face.Width));
}

// A root or an iron vein draped over the finished stone. It spans narrow clefts like a taut
// rope, but its keel always reaches into the rock and both ends go under.
static void Cord(const FScene& S,const FVine& Plan,const FDice& Own,int Count,bool Vein=false)
{
    const bool Round=Count>8;   // only main roots seen up close
    const double Fat=Plan.Fat*S.Size,Cap=Vein?77.:81-1.1*Fat;   // the top of it stays inside the allowed depth
    const FHues K=Vein?Iron():Bark();
    TArray<V> Path,Bed;
    for(int T=0;T<Count;++T){
        V P=Trail(S,Plan,Own,T/(Count-1.)),Hit=P,Up=P;
        P.Z=S.Drop(S.First,S.Last,P.X,P.Y,Hit,Up)?FMath::Clamp(Hit.Z,-3.,Cap):-3.;
        Path.Add(P); Bed.Add(P);
    }
    for(int Pass=0;Pass<2;++Pass)for(int T=1;T+1<Count;++T)
        Path[T].Z=FMath::Max(Path[T].Z,(Path[T-1].Z+Path[T+1].Z)*.5-5);
    Path[0].Z-=2.2*Fat+8; Path.Last().Z-=Fat+8;
    constexpr double Thick[5][2]={{-1,-1.3},{-.88,.28},{0,.95},{.88,.28},{1,-1.3}};
    constexpr double Slim[3][2]={{-1.15,-1.1},{0,.85},{1.15,-1.1}};
    const double (*Shape)[2]=Round?Thick:Slim;
    FGrid G; G.Cols=Round?5:3;
    for(int T=0;T<Count;++T){
        const V Along=(Path[FMath::Min(T+1,Count-1)]-Path[FMath::Max(T-1,0)]).GetSafeNormal();
        const V Right=V(Along.Y,-Along.X,0).GetSafeNormal(),Out=Right^Along;
        const double Girth=Fat*(1-.66*T/(Count-1.))*(1+.13*Own.Side(20+T));
        for(int Q=0;Q<G.Cols;++Q){
            const double Lift=Shape[Q][1];
            V P=Path[T]+Right*(Shape[Q][0]*Girth)+Out*(Girth*(.12+Lift*(Vein && Lift>0?.42:1.)));
            if(Lift<0)P.Z=FMath::Min(P.Z,Bed[T].Z)-10;
            G.P.Add(S.Hold(P));
        }
    }
    Skin(S.M,G,.2,TArray<V>(),[&](int R,int Q,int,int Col,const V& P,const V& Up){
        const C Shade=Tone(K,P,Up,S.Sky,Own.Unit(40+R*5+Q));
        const bool Keel=Col==0 || Col==G.Cols-1;
        return Reef::FPaint(Keel?Mix(Shade,K.Deep,.8):Mix(Shade,K.Edge,Col==G.Cols/2?.38:0.),Vein?.42f:.7f,Vein?.4f:0.f);
    });
}

// Five stiff rusty fronds. They have real undersides, since the road is as often below as above.
static void Fern(const FScene& S,const V& Foot,const V& Out,double Reach,const FDice& Own)
{
    const C Dark=Hue(0x56231A),Rust=Hue(0xA84C22),Gold=Hue(0xEDA64C),Under=Mix(Dark,Rust,.3);
    constexpr double Width[4]={.20,.31,.25,.15};
    for(int J=0;J<5;++J){
        const double Fan=(J-2)*.42+.2*Own.Side(J),Length=Reach*Own.Span(10+J,.72,1.06);
        const V Dir=(S.Sky*(.8*FMath::Cos(Fan))+V(FMath::Sin(Fan),0,.5)+Out*.2).GetSafeNormal();
        const V Side=(Dir^S.Sky).GetSafeNormal();
        V A=Foot;
        for(int T=0;T<4;++T){
            const double Gone=(T+1)*.25*Length,Wide=Width[T]*Length;
            const V B=Foot+Dir*Gone-S.Sky*(.55*Gone*Gone/Length),Run=(B-A).GetSafeNormal();
            const V Up=(Side^Run).GetSafeNormal(),Low=Up*-.9,Middle=(A+B)*.5+Run*(.5*Wide)-Up*(.2*Wide);
            const V L=Middle-Side*Wide,R=Middle+Side*Wide;
            const C Rib=Mix(Dark,Rust,.15+T*.25),Tip=Mix(Rust,Gold,.3+T*.2);
            Blade(S.M,A,R,B,Rib,Tip,Rib,.7f); Blade(S.M,A,B,L,Rib,Rib,Tip,.7f);
            Blade(S.M,A+Low,B+Low,R,Dark,Dark,Under,.8f); Blade(S.M,B+Low,A+Low,L,Dark,Dark,Under,.8f);
            A=B;
        }
    }
}

// A fallen maple leaf of three or five lobes, its points curling up as it dries.
static void Leaf(const FScene& S,const V& At,const V& Up,double Size,const FDice& Own)
{
    constexpr uint32 Inks[5]={0xC7301F,0xE2571F,0x9C1C22,0xF08D26,0xE9B83C};
    const double Pick=Own.Unit(20),Spin=Own.Unit(0)*Tau;
    const C Ink=Hue(Inks[FMath::Min(4,static_cast<int>(5*Pick*Pick))]),Vein=Mix(Ink,Hue(0x5A1518),.35),Tip=Mix(Ink,Hue(0xFFC65A),.3);
    const int Lobes=Own.Unit(21)<.4?5:3;
    const V East=(V(1,0,0)-Up*Up.X).GetSafeNormal(),North=Up^East;
    const auto Ray=[&](double Turn,double Reach,double Lift){
        const double A=Spin+Tau*Turn/Lobes;
        return At+(East*FMath::Cos(A)+North*FMath::Sin(A))*Reach+Up*Lift;
    };
    for(int J=0;J<Lobes;++J){
        const V Notch=Ray(J,.36*Size,.9),Next=Ray(J+1,.36*Size,.9);
        const V Point=Ray(J+.5,Size*Own.Span(1+J,.78,1.1),.8+Size*Own.Span(8+J,-.02,.24));
        Blade(S.M,Notch,Point,Next,Vein,Tip,Vein,.62f);
        if(J>0 && J+1<Lobes)Blade(S.M,Ray(0,.36*Size,.9),Notch,Next,Vein,Vein,Vein,.62f);
    }
}

// One stone and where its triangles are. Ledge walks down from above it to the flank facing the sky.
struct FBed { V Heart; double Wide,High; int From,To; };
static bool Ledge(const FScene& S,const FBed& Bed,double X,V& Hit,V& Up)
{
    const auto On=[&](double Y) { return S.Drop(Bed.From,Bed.To,X,Bed.Heart.Y+Y,Hit,Up) && Hit.Z>7; };
    double Row=Bed.High,Step=11;
    while(Row>-.3*Bed.High && !On(Row))Row-=Step;
    for(int T=0;T<4;++T){Step*=.5; Row+=On(Row+Step)?Step:0.;}   // then feels back out to the very edge
    return S.Drop(S.First,S.Last,X,Bed.Heart.Y+Row,Hit,Up) && Hit.Z>7 && (Up|S.Sky)>.42;
}

struct FLayout { TArray<FStone> Stones; TArray<FRidge> Fins; TArray<FVine> Roots; };
static FLayout Arrange(int Pick)
{
    constexpr EStone Dome=EStone::Dome,Cut=EStone::Cut,Block=EStone::Block,Sheet=EStone::Sheet,Loose=EStone::Loose;
    switch(Pick){
    case 0: return {   // the quarry: a drilled face and its lower bench, an uncut brow, spoil at the foot
        {{.14,.04,.33,.36,7,40,Cut},{-.24,-.16,.19,.25,-9,23,Cut},{-.10,.385,.34,.095,8,54,Dome},{.43,-.32,.17,.075,84,47,Block},
         {-.02,-.42,.10,.06,15,28,Loose},{.22,-.40,.08,.07,-20,22,Loose},{-.20,-.47,.07,.045,5,18,Loose},{.10,-.48,.05,.04,30,14,Loose}},
        {{-.47,-.30,-.40,.30,68,22,.3}},{{-.06,.52,-.10,-.34,.025,9},{.34,.50,.41,-.12,.03,7.5}}};
    case 1: return {   // a broken stair climbing across the slope between two opposed fins
        {{-.35,-.36,.16,.10,24,26,Block},{-.15,-.09,.205,.11,30,39,Dome},{.13,.19,.205,.11,34,51,Dome},{.365,.395,.12,.075,28,54,Block},
         {.06,-.36,.10,.07,25,28,Loose},{-.08,-.48,.06,.045,0,17,Loose},{.46,.10,.05,.06,10,24,Loose}},
        {{-.46,.02,-.30,.48,62,24,.3},{.24,-.48,.42,-.02,58,26,-.3}},{{-.12,.52,-.28,-.20,.04,8},{.30,.16,.16,-.44,.035,7}}};
    case 2: return {   // one great dome split down the middle, peeling on its high side
        {{-.19,.07,.36,.17,80,52,Dome},{.13,-.08,.30,.13,74,37,Dome},{-.24,.20,.13,.09,58,64,Sheet},{-.36,-.38,.13,.085,20,30,Block},
         {.02,-.45,.07,.05,10,20,Loose},{.36,-.36,.09,.065,-15,28,Loose},{-.12,-.42,.05,.04,40,15,Loose}},
        {{.33,-.02,.46,.47,70,26,.3},{.14,.26,.24,.51,56,20,-.25}},{{.10,.53,-.07,-.36,.015,9},{-.34,.50,-.44,-.12,.03,6.5}}};
    case 3: return {   // two knuckles of rock held by a maple, an old cut below them
        {{.21,.25,.25,.18,-28,54,Dome},{-.26,.12,.27,.15,64,44,Dome},{-.02,-.30,.23,.20,-10,28,Cut},{-.39,-.36,.12,.09,70,34,Block},
         {-.22,-.48,.07,.045,0,18,Loose},{.10,-.49,.06,.04,20,16,Loose}},
        {{.31,-.46,.47,.02,64,26,.3},{.21,-.50,.32,-.14,46,19,.3}},
        {{-.02,.53,-.05,-.42,.035,10},{.10,.50,.25,-.28,.04,7.5},{-.14,.50,-.42,-.22,.04,6}}};
    default: return {  // a run of raked fins with amber wedged between them
        {{-.18,.12,.20,.075,72,38,Dome},{.03,-.12,.22,.07,72,45,Dome},{-.37,.405,.13,.08,20,40,Block},
         {.28,-.20,.11,.06,68,32,Loose},{-.34,-.44,.07,.05,0,18,Loose},{.05,-.47,.08,.05,-10,22,Loose}},
        {{-.47,-.36,-.27,.30,66,24,.35},{-.20,-.50,.02,.36,58,28,.3},{.10,-.32,.30,.50,76,30,.35},{.38,-.48,.48,.06,50,22,.2}},
        {{.14,.52,-.02,-.40,.03,8},{-.10,.50,-.26,-.10,.03,6}}};
    }
}

static void Compose(Reef::FReefMesh& Out,const FRockFace& Face)
{
    const FDice Dice=FDice{Face.Seed}.Fork(17);
    const double Slope=FMath::DegreesToRadians(Face.Slope),Size=FMath::Clamp(FMath::Sqrt(Face.Width*Face.Height)/820,.7,1.4);
    FScene S{Out,Face,Dice,Dice.Unit(1)<.5?1.:-1.,Size,V(0,FMath::Sin(Slope),FMath::Cos(Slope)),Out.I.Num(),Out.I.Num()};
    // The foot of the range leans toward quarry and stair, the crest toward roots and fins.
    const FLayout Plan=Arrange(FMath::Clamp(static_cast<int>(5*(.74*Dice.Unit(2)+.26*Face.Level)),0,4));
    TArray<FBed> Beds;
    for(int J=0;J<Plan.Stones.Num();++J){
        const FStone& Stone=Plan.Stones[J];
        const bool Loose=Stone.Kind==EStone::Loose;
        if(Loose && (Face.Far || Dice.Unit(40+J)<.8*Face.Level-.2))continue;   // crests are swept clean
        const double Turn=FMath::DegreesToRadians(Stone.Turn),Cos=FMath::Abs(FMath::Cos(Turn)),Sin=FMath::Abs(FMath::Sin(Turn));
        const double Wide=(Stone.Long*Cos+Stone.Short*Sin)*Face.Width,High=1.15*(Stone.Long*Sin+Stone.Short*Cos)*Face.Height;
        const int From=Out.I.Num();
        const V Heart=Carve(S,Stone,J);
        if(!Loose && Stone.Kind!=EStone::Sheet)Beds.Add({Heart,Wide,High,From,Out.I.Num()});
    }
    for(int J=0;J<Plan.Fins.Num();++J)Fin(S,Plan.Fins[J],J);
    S.Last=Out.I.Num();
    for(int J=0;J<Plan.Roots.Num();++J){
        const FVine& Main=Plan.Roots[J];
        const FDice Own=Dice.Fork(500+J);
        if(!Face.Far || Main.Fat>=7)Cord(S,Main,Own,Face.Far?6:10);
        for(int T=0;T<2 && !Face.Far;++T){   // side roots leave left and right and feel their way down
            const V Fork=Trail(S,Main,Own,Own.Span(30+T,.2,.42)+.3*T);
            const double X=Fork.X*S.Flip/Face.Width,Y=Fork.Y/Face.Height,Hand=(T+J)%2==0?1.:-1.;
            Cord(S,{X,Y,X+Hand*Own.Span(32+T,.07,.15),Y-Own.Span(34+T,.09,.19),.014,.52*Main.Fat},Own.Fork(50+T),6);
        }
    }
    if(Face.Far)return;
    for(int J=0;J<Plan.Stones.Num();++J){
        const FStone& Stone=Plan.Stones[J];
        if(Stone.Kind!=EStone::Dome)continue;
        // An iron vein crosses the crown at an angle to the grain and dives in at both shoulders.
        const FDice Own=Dice.Fork(600+J);
        const double Skew=FMath::DegreesToRadians(Own.Span(0,30,62)*(Own.Unit(1)<.5?-1.:1.)),Turn=FMath::DegreesToRadians(Stone.Turn)+Skew;
        const double Reach=.82/FMath::Sqrt(FMath::Square(FMath::Cos(Skew)/Stone.Long)+FMath::Square(FMath::Sin(Skew)/Stone.Short));
        const double DX=Reach*FMath::Cos(Turn),DY=Reach*FMath::Sin(Turn);
        Cord(S,{Stone.X-DX,Stone.Y-DY,Stone.X+DX,Stone.Y+DY,.012,Own.Span(2,5,7.5)},Own,8,true);
    }
    // Ferns root on the ledges. Litter settles wherever stone faces the sky enough to hold it.
    const int Ferns=Face.Level<.35?3:2,Drifts=Face.Level<.35?8:Face.Level<.7?6:4;
    const auto Room=[&](int Need) { return (Out.I.Num()-S.First)/3+Need<=1440; };
    for(int J=0;J<Ferns+Drifts;++J){
        const FDice Own=Dice.Fork(650+J);
        const FBed& Bed=Beds[(J+1)%Beds.Num()];
        V Hit=V::ZeroVector,Up=V::ZeroVector;
        if(!Ledge(S,Bed,Bed.Heart.X+.56*Bed.Wide*Own.Side(0),Hit,Up))continue;
        if(J<Ferns && Hit.Z<70 && Room(80))Fern(S,Hit-Up*2.5,Up,FMath::Min(Own.Span(1,27,44)*FMath::Sqrt(Size),1.5*(80-Hit.Z)),Own);
        for(int T=0;T<6 && J>=Ferns && Room(8);++T){
            const FDice One=Own.Fork(10+T);
            V At=Hit,Lie=Up;
            if(!S.Drop(S.First,S.Last,Hit.X+27*Size*One.Side(30),Hit.Y-5+8*One.Side(31),At,Lie))continue;
            if(At.Z>2 && At.Z<68 && (Lie|S.Sky)>.35)Leaf(S,At+Lie*(.45*T),Lie,One.Span(32,6.5,10.5),One);
        }
    }
}
}

void ShoalArt::MapleFace(Reef::FReefMesh& Out,const FRockFace& Face)
{
    MapleRock::Compose(Out,Face);
}
