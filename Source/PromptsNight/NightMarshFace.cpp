#include "NightRockFace.h"

// Moonlit Marsh: drowned teal karst. Split pillars stand proud of hooded grottoes that weep rust and
// calcite, while vines, bracket fungi and rimstone pools live off the seepage. Every big form is a hide
// whose hem is buried on all four sides, so none shows its back, and every accent is seated by probing
// the finished stone. Dice are stateless, and the distant pass takes a subset of the same knots.
namespace ShoalArt::MarshRock
{
using V=Reef::V;
using C=Reef::C;
constexpr double Tau=6.283185307179586;
constexpr int Spokes=14;       // around a grotto, the distant pass keeps every other one
constexpr int Strips=12;       // height bands that file the finished stone for Probe
constexpr int Ceiling=1440;    // most triangles in a close patch

// Place, size and relief of the big forms. X, Y and widths are in half extents, Front in cm.
struct FPlan { double X0,Y0,X1,Y1,Half,Front; };
struct FHole { double X,Y,RX,RY,Cant; };
struct FScene { int Bigs,Slims,Holes; FPlan Big[3],Slim[2]; FHole Hole[2]; };
constexpr int NumScenes=6;
constexpr FScene Scenes[NumScenes]=
{
    // Leaning choir: three pipes tilt one way above a low grotto.
    {3,2,1,{{-.78,-1.02,-.42,1.04,.27,46.},{-.10,-.30,.16,.80,.21,36.},{.70,-1.04,.86,.34,.25,42.}},
     {{.46,.22,.60,.98,.13,29.},{-.34,-1.0,-.28,-.44,.12,32.}},{{.16,-.62,.25,.21,.18}}},
    // Drowned chapel: a great high mouth beside one heavy tower, a small one at its foot.
    {2,2,2,{{.44,-.28,.62,1.05,.27,46.},{-.74,-1.04,-.62,-.22,.28,40.}},
     {{-.12,-1.0,-.02,-.34,.14,33.},{-.92,.54,-.80,1.02,.12,29.}},{{-.34,.30,.33,.27,-.16},{.50,-.66,.20,.17,.24}}},
    // Fallen lintel: a toppled pillar lies across two stumps and shades the grotto under it.
    {3,2,1,{{-.92,.10,.66,.72,.23,47.},{-.66,-1.04,-.58,.02,.26,37.},{.74,-1.02,.66,.36,.23,40.}},
     {{.04,.68,.12,1.05,.15,30.},{-.50,.54,-.66,1.0,.13,28.}},{{.10,-.42,.29,.25,.14}}},
    // Split tooth: two blades part above a narrow cleft, the grotto hangs off one shoulder.
    {3,1,1,{{-.22,-1.04,-.62,1.03,.26,47.},{.16,-.98,.22,.76,.21,39.},{.86,-1.0,.74,-.02,.20,34.}},
     {{-.86,-1.0,-.92,-.22,.14,32.}},{{.70,.46,.24,.24,-.26}}},
    // Giant's stair: fat stumps step down across the face below a corner grotto.
    {3,2,1,{{-.74,-.36,-.66,1.04,.28,43.},{-.24,-.98,-.10,.34,.25,47.},{.46,-1.04,.40,-.20,.27,39.}},
     {{.90,-.90,.94,-.10,.13,31.},{-.80,-1.02,-.74,-.52,.15,33.}},{{.38,.40,.29,.25,.20}}},
    // Sunken arcade: a sinuous rib divides one low mouth from one high.
    {2,2,2,{{.08,-1.04,-.12,1.04,.25,47.},{.72,-1.0,.62,-.26,.26,38.}},
     {{-.74,.30,-.62,.98,.16,32.},{.34,.68,.40,1.04,.12,29.}},{{-.66,-.34,.25,.26,.22},{.60,.30,.27,.22,-.18}}},
};

// The columns and rows each pillar weaves: big, slim and shard, then the big one seen from afar.
struct FWeave { int NumCols,NumRows,Cols[7],Rows[11]; };
constexpr FWeave Weaves[4]=
{
    {7,11,{0,1,2,3,4,5,6},{0,1,2,3,4,5,6,7,8,9,10}},{5,6,{0,1,2,4,6},{0,1,4,6,9,10}},
    {4,4,{0,1,4,6},{0,1,9,10}},{5,5,{0,1,2,4,6},{0,1,6,9,10}},
};

struct FHues
{
    const C Abyss=Reef::Dye(0x08191Fu,0.f),Karst=Reef::Dye(0x2B6163u,0.f),Slate=Reef::Dye(0x2C4F6Bu,0.f);
    const C Jade=Reef::Dye(0x3F7F6Cu,0.f),Moon=Reef::Dye(0x93C9BAu,0.f),Bone=Reef::Dye(0xCFD3B6u,0.f);
    const C Rust=Reef::Dye(0x8F421Fu,0.f),Ember=Reef::Dye(0xCF7F3Eu,0.f),Algae=Reef::Dye(0x14382Fu,0.f);
    const C Moss=Reef::Dye(0x4C7A3Au,0.f),Lichen=Reef::Dye(0xA6BF9Au,0.f),Bark=Reef::Dye(0x5B4433u,0.f);
    const C Shoot=Reef::Dye(0x6E7F45u,0.f),Leaf=Reef::Dye(0x1F6A48u,0.f),Vein=Reef::Dye(0xA9D88Cu,0.f);
    const C Wine=Reef::Dye(0x8A3A4Cu,0.f),Cap=Reef::Dye(0xA64B28u,0.f),Cream=Reef::Dye(0xF3DBA8u,0.f);
    const C Water=Reef::Dye(0x0F4B55u,0.f);
};
struct FKnot { V At=V::ZeroVector; C Tint=C(0.f,0.f,0.f,0.f); float Rough=.7f; };
// Rank is 0 for a big pillar, 1 for a slim one, 2 for a loose shard.
struct FPillar { V Foot,Along,Side; double Length,Half,Front,Crack,Gap,Slip,Tilt,Bow; int Peak,Rank; uint32 Key; bool Turned; };
struct FGrotto { V Heart; double RX,RY,Cant,Cos,Sin,Lobe,Relief; int Corner; uint32 Key; };
struct FSeep { double X,Y,Wide,Long; };
struct FSprig { V At,Side; };

inline double Roll(uint32 Seed,uint32 Salt)
{
    uint32 H=(Seed*0x9E3779B1u)^((Salt+0x3C6EF372u)*0x85EBCA6Bu);
    H=(H^(H>>15))*0x2C1B3C6Du;
    H=(H^(H>>12))*0x297A2D39u;
    return (H^(H>>15))/4294967296.0;
}
inline C Mix(const C& A,const C& B,double T) { return A+(B-A)*static_cast<float>(FMath::Clamp(T,0.0,1.0)); }

struct FMarsh
{
    Reef::FReefMesh& Mesh;
    const FRockFace& Site;
    const int Start;                                   // the mesh may already hold other work
    const double SpanX,SpanY,Level,Phase,Flip,Scale;
    const V Down;                                      // gravity in the frame of the face
    const FHues Hue{};
    TArray<FPillar,TInlineAllocator<9>> Pillars;       // the big ones come first
    TArray<FGrotto,TInlineAllocator<2>> Grottoes;
    TArray<FSeep,TInlineAllocator<8>> Seeps;
    TArray<FSprig,TInlineAllocator<20>> Sprigs;
    TArray<int> Bands[Strips];

    FMarsh(Reef::FReefMesh& InMesh,const FRockFace& InSite):
        Mesh(InMesh),Site(InSite),Start(InMesh.I.Num()),SpanX(.5*InSite.Width),SpanY(.5*InSite.Height),
        Level(FMath::Clamp(InSite.Level,0.0,1.0)),Phase(Tau*Roll(InSite.Seed,1u)),Flip(Roll(InSite.Seed,2u)<.5?-1.0:1.0),
        Scale(FMath::Clamp(FMath::Sqrt(InSite.Width*InSite.Height)/900.0,.75,1.3)),
        Down(0.0,-FMath::Sin(FMath::DegreesToRadians(InSite.Slope)),-FMath::Cos(FMath::DegreesToRadians(InSite.Slope)))
    {
        const FScene& Scene=Scenes[static_cast<int>(NumScenes*Dice(3u))];
        const int Shards=Site.Far?0:Scale>.95?4:3;
        for(int K=0;K<Scene.Bigs;++K)Raise(Scene.Big[K],0);
        for(int K=0;K<Scene.Slims;++K)Raise(Scene.Slim[K],1);
        for(int K=0;K<Shards;++K)Raise(Shard(K,Shards),2);
        for(int K=0;K<Scene.Holes;++K)Hollow(Scene.Hole[K]);
    }
    double Dice(uint32 Key,int K=0) const { return Roll(Site.Seed,Key+static_cast<uint32>(K)); }
    double Sign(uint32 Key,int K) const { return Dice(Key,K)<.5?-1.0:1.0; }
    int Count() const { return (Mesh.I.Num()-Start)/3; }

    // ---- Surfaces. Corners run anticlockwise seen from outside, and Skin turns them for Unreal.
    int Put(const FKnot& Knot,const V& Normal)
    {
        Mesh.Vertex(Knot.At,Normal,Reef::FPaint(Knot.Tint,Knot.Rough));
        return Mesh.P.Num()-1;
    }
    void Skin(int A,int B,int D)    // slivers never reach the index buffer
    {
        const V& At=Mesh.P[A];
        if(((Mesh.P[B]-At)^(Mesh.P[D]-At)).SizeSquared()>.25)Mesh.Tri(A,D,B);
    }
    // A chiselled facet, split along its shorter diagonal. Repeating the last corner makes a triangle.
    void Slab(const FKnot& A,const FKnot& B,const FKnot& D,const FKnot& E)
    {
        const V Normal=((D.At-A.At)^(E.At-B.At)).GetSafeNormal();
        const bool Rising=(D.At-A.At).SizeSquared()<(E.At-B.At).SizeSquared();
        const int K=Put(A,Normal);
        Put(B,Normal);Put(D,Normal);Put(E,Normal);
        Skin(K,K+1,Rising?K+2:K+3);Skin(Rising?K:K+1,K+2,K+3);
    }
    // One solution scallop: a smooth bowl inside a crisp crest, dark and stained at the bottom.
    void Cup(const FKnot& A,const FKnot& B,const FKnot& D,const FKnot& E,double Sink,double Gloom,uint32 Key)
    {
        const V Outward=((D.At-A.At)^(E.At-B.At)).GetSafeNormal();
        const double Across=.36+.28*Dice(Key),Upward=.44+.24*Dice(Key,1);
        const double Broad=.5*FMath::Min((B.At-A.At).Size()+(D.At-E.At).Size(),(E.At-A.At).Size()+(D.At-B.At).Size());
        const V Middle=FMath::Lerp(FMath::Lerp(A.At,B.At,Across),FMath::Lerp(E.At,D.At,Across),Upward);
        const FKnot Pit=Stone(Middle-Outward*FMath::Min(Broad*Sink,.35*Middle.Z),0.0,Gloom);
        const V AB=(B.At-A.At)^(Pit.At-A.At),BD=(D.At-B.At)^(Pit.At-B.At);
        const V DE=(E.At-D.At)^(Pit.At-D.At),EA=(A.At-E.At)^(Pit.At-E.At);
        const int K=Put(A,(EA+AB).GetSafeNormal());
        Put(B,(AB+BD).GetSafeNormal());Put(D,(BD+DE).GetSafeNormal());Put(E,(DE+EA).GetSafeNormal());
        Put(Pit,(AB+BD+DE+EA).GetSafeNormal());
        for(int S=0;S<4;++S)Skin(K+S,K+(S+1)%4,K+4);
    }
    // ---- Bounds and paint
    static double Ease(double Value,double Limit)
    {
        const double Knee=.9*Limit,Past=FMath::Abs(Value)-Knee;
        return Past<=0?Value:FMath::Sign(Value)*(Knee+(Limit-Knee)*(1-FMath::Exp(-Past/(Limit-Knee))));
    }
    // Whatever strays is eased back into the volume we were given.
    V Fit(const V& At) const { return V(Ease(At.X,.555*Site.Width),Ease(At.Y,.555*Site.Height),Ease(At.Z,80.0)); }
    double Stain(const V& At) const
    {
        double Most=0;
        for(const FSeep& Seep:Seeps)
        {
            const double Run=(Seep.Y-At.Y)/Seep.Long;
            if(Run<-.04 || Run>1)continue;
            const double Off=(At.X-Seep.X-16*FMath::Sin(At.Y*.017+Phase+Seep.X))/(Seep.Wide*(.8+.45*Run));
            Most=FMath::Max(Most,(1-Off*Off)*(1-.85*Run*Run));
        }
        return Most;
    }
    // Ridge is a worn, moonlit crest. Open is how much sky a place sees: 0 in a cleft, 1 in front.
    FKnot Stone(const V& Raw,double Ridge,double Open,double Green=0.0) const
    {
        const V At=Fit(Raw);
        const double Rise=At.Y/Site.Height+.5,Ochre=Stain(At);
        const double Swirl=FMath::Sin(At.X*.012+Phase+1.6*FMath::Sin(At.Y*.0085-Phase));
        const double Soak=(1-Level)*FMath::Clamp((.24-Rise)*5,0.0,1.0);         // an old high water
        const double Bleach=Level*FMath::Clamp((Rise-.6)*2.5,0.0,1.0);
        C Tone=Mix(Hue.Karst,Swirl>0?Hue.Jade:Hue.Slate,.65*FMath::Abs(Swirl));
        Tone=Mix(Hue.Abyss,Tone,Open*FMath::Clamp((At.Z+14)/40,.3,1.0));
        Tone=Mix(Tone,Hue.Moon,Ridge*(Site.Far?.26:.42)*(.7+.5*Rise));
        Tone=Mix(Tone,Ridge>.5?Hue.Ember:Hue.Rust,.74*Ochre*(.25+.75*Open));
        Tone=Mix(Mix(Tone,Hue.Algae,.7*Soak),Hue.Lichen,.5*Bleach*Ridge);
        Tone=Mix(Tone,Hue.Moss,Green*(.6+.35*Swirl));
        return FKnot{At,Tone,static_cast<float>(FMath::Max(.28,.82-.16*Ochre-.42*Soak-.08*Ridge))};
    }
    // ---- Big forms
    // Fallen blocks gather at the foot of the mountain, standing splinters break its crest.
    FPlan Shard(int K,int Shards) const
    {
        const uint32 Key=600u+16u*static_cast<uint32>(K);
        const bool Crest=Dice(Key)<Level;
        const double Turn=Crest?.25*Tau+.8*(Dice(Key,1)-.5):Tau*(.55*Dice(Key,1)-.025),Long=(95+65*Dice(Key,2))*Scale;
        const double X=1.7*(K+.15+.7*Dice(Key,3))/Shards-.85,Y=(Crest?.70:-.95)+.10*(Dice(Key,4)-.5);
        const double DX=.5*Long*FMath::Cos(Turn)/SpanX,DY=Long*FMath::Sin(Turn)/SpanY;
        return FPlan{X-DX,Y,X+DX,Y+DY,Long*(Crest?.24:.36)/SpanX,Crest?37.0:30.0};
    }
    void Raise(const FPlan& Plan,int Rank)
    {
        FPillar Q;
        const uint32 Key=1364u+512u*static_cast<uint32>(Pillars.Num());
        Q.Rank=Rank;Q.Key=Key-340u;
        const double Shake=Rank==2?.3:1.0;
        const V Head((Plan.X1+.14*Shake*(Dice(Key)-.5))*Flip*SpanX,(Plan.Y1+.10*Shake*(Dice(Key,1)-.5)+.04*Level)*SpanY,0.0);
        Q.Foot=V((Plan.X0+.10*Shake*(Dice(Key,2)-.5))*Flip*SpanX,(Plan.Y0+.08*Shake*(Dice(Key,3)-.5))*SpanY,0.0);
        Q.Length=(Head-Q.Foot).Size();Q.Along=(Head-Q.Foot)/Q.Length;Q.Side=V(Q.Along.Y,-Q.Along.X,0.0);
        Q.Half=FMath::Min(Plan.Half*SpanX*(.88+.24*Dice(Key,4)),.4*Q.Length);
        Q.Front=Plan.Front*(.92+.16*Dice(Key,5))*(.95+.10*Level);
        Q.Crack=.34+.20*Dice(Key,6);Q.Gap=FMath::Clamp(.028*Q.Length,8.0,19.0)/Q.Length;
        Q.Slip=Sign(Key,7)*(.08+.10*Dice(Key,8));Q.Tilt=Sign(Key,9)*(.12+.26*Dice(Key,10));
        Q.Bow=.5*Q.Half*(Dice(Key,11)-.5);Q.Peak=1+static_cast<int>(5*Dice(Key,12));Q.Turned=Dice(Key,13)<.5;
        Pillars.Add(Q);
        if(Rank>0)return;
        const V Spring=Axis(Q,Q.Crack)+Q.Side*(1.1*Q.Half*(Dice(Key,14)-.5));
        Seeps.Add(FSeep{Spring.X,Spring.Y+10,14+Q.Half*(.32+.2*Dice(Key,15)),FMath::Min(.45*Q.Length,.6*SpanY)});
    }
    void Hollow(const FHole& Hole)
    {
        FGrotto Q;
        const uint32 Key=8472u+512u*static_cast<uint32>(Grottoes.Num());
        const double Wide=Hole.RX*SpanX*(.90+.22*Dice(Key)),Tall=Hole.RY*SpanY*(.90+.22*Dice(Key,1));
        Q.Heart=V((Hole.X+.08*(Dice(Key,2)-.5))*Flip*SpanX,(Hole.Y+.07*(Dice(Key,3)-.5))*SpanY,0.0);
        Q.RX=FMath::Min(Wide,1.6*Tall);Q.RY=FMath::Min(Tall,1.5*Wide);
        Q.Cant=Flip*(Hole.Cant+.16*(Dice(Key,4)-.5));Q.Cos=FMath::Cos(Q.Cant);Q.Sin=FMath::Sin(Q.Cant);
        Q.Lobe=Tau*Dice(Key,5);Q.Relief=.88+.2*Dice(Key,6);Q.Corner=static_cast<int>(Spokes*Dice(Key,7));
        Q.Key=Key-280u;Grottoes.Add(Q);
        Seeps.Add(FSeep{Q.Heart.X+.5*Q.RX*(Dice(Key,8)-.5),Q.Heart.Y-.5*Q.RY,14+.5*Q.RX,50+1.5*Q.RY});
    }
    static V Axis(const FPillar& Q,double T) { return Q.Foot+Q.Along*(Q.Length*T)+Q.Side*(Q.Bow*FMath::Sin(.5*Tau*T)); }
    // Knot of a pillar: columns 0..6 wrap its front, rows 0..10 climb it. Row 5 is the fracture,
    // above which the upper drum has slipped sideways. The outermost knots all lie deep in the slope.
    FKnot Spot(const FPillar& Q,int Col,int Row) const
    {
        static constexpr double Across[7]={-1.10,-.91,-.44,.07,.53,.93,1.08},Swell[7]={0.,.50,1.,.78,.95,.44,0.};
        static constexpr double ColRidge[7]={0.,.30,.90,.12,.88,.25,0.},ColOpen[7]={0.,.62,1.,.66,1.,.58,0.};
        static constexpr double RowRidge[11]={0.,.35,.55,.60,1.,0.,1.,.60,.60,1.,.25},RowOpen[11]={0.,.62,.86,.92,.94,.08,1.,.96,.96,1.,.34};
        static constexpr double Wander[11]={0.,.25,.60,1.,.15,0.,.15,1.,1.,.15,0.},Shear[11]={0.,0.,.33,.67,1.,1.,1.,.67,.33,0.,0.};
        static constexpr double Upper[11]={0.,0.,0.,0.,0.,.5,1.,1.,1.,1.,1.},Broken[11]={0.,0.,0.,0.,0.,0.,0.,.33,.67,1.,1.};
        const double Low=(Q.Crack-Q.Gap-.06)/3,High=(.92-Q.Crack-Q.Gap)/3,Pace=Row<5?Low:High;
        const double Loft[11]={0.,.06,.06+Low,.06+2*Low,.06+3*Low,Q.Crack,.92-3*High,.92-2*High,.92-High,.92,1.};
        // Low on the mountain the foot spreads and is undercut by water, at the crest the crown narrows.
        const double Wide[11]={1.24,FMath::Lerp(1.22,1.02,Level),.95,.90,1.,.84,1.06,.91,.87,
                               FMath::Lerp(.82,.58,Level),FMath::Lerp(.62,.34,Level)};
        const double Deep[11]={0.,FMath::Lerp(.56,.78,Level),.90,.95,1.02,.56,1.07,.95,.93,.84,0.};
        const int Seen=Q.Turned?6-Col:Col,Cell=(Row*7+Col)*3;
        const bool Hem=Col==0 || Col==6 || Row==0 || Row==10;
        const double Reach=Q.Turned?-Across[Seen]:Across[Seen];
        const double Tooth=FMath::Min(.12,(.022+.028*Dice(Q.Key+300u,Col))*FMath::Abs(Col-Q.Peak));
        const double Ragged=Row<2?.45*Low*Dice(Q.Key+310u,Col):0.0;
        const double Stray=Pace*Wander[Row]*(.4*(Dice(Q.Key,Cell)-.5)+(Seen%2==0?-.2:.2));
        const double Skew=FMath::Clamp(Q.Tilt*Q.Half,-.06*Q.Length,.06*Q.Length);
        const double Flute=Seen==3?.12*FMath::Sin(Row*1.9+Q.Key):0.0;
        const double Out=(Site.Far && Hem?1.2:1.0)*Reach*Wide[Row]+Q.Slip*Upper[Row]+(Hem?0.0:.16*(Dice(Q.Key,Cell+1)-.5));
        V At=Axis(Q,Loft[Row]-Tooth*Broken[Row]+Ragged+Stray)+Q.Along*(Skew*Reach*Shear[Row])+Q.Side*(Out*Q.Half);
        At.Z=Hem?-58-18*Dice(Q.Key,Cell+2):Q.Front*Deep[Row]*(Swell[Seen]+Flute)*(.88+.24*Dice(Q.Key,Cell+2));
        const double Green=(Row==4 || Row==9)?.55*Dice(Q.Key,Cell+1):0.0;    // moss likes the ledges
        return Stone(At,ColRidge[Seen]*RowRidge[Row],ColOpen[Seen]*RowOpen[Row],Green);
    }
    void Carve(const FPillar& Q)
    {
        const FWeave& Weave=Weaves[Site.Far?3-Q.Rank:Q.Rank];
        const int Wide=Weave.NumCols;
        TArray<FKnot,TInlineAllocator<80>> Net;
        for(int R=0;R<Weave.NumRows;++R)for(int K=0;K<Wide;++K)Net.Add(Spot(Q,Weave.Cols[K],Weave.Rows[R]));
        for(int R=0;R+1<Weave.NumRows;++R)for(int K=0;K+1<Wide;++K)
        {
            const FKnot *Low=&Net[R*Wide+K],*High=Low+Wide;
            const uint32 Key=Q.Key+360u+2u*static_cast<uint32>(R*6+K);
            const bool Hem=K==0 || K+2==Wide || R==0 || R+2==Weave.NumRows;
            const bool Cleft=Weave.Rows[R]==4 || Weave.Rows[R]==5;
            const bool Flank=Q.Rank==0 && (K==1 || K==4) && ((R!=2 && R!=7) || Dice(Key)<.5);
            if(Site.Far || Q.Rank==2 || Hem || Cleft || Flank)Slab(Low[0],Low[1],High[1],High[0]);
            else Cup(Low[0],Low[1],High[1],High[0],.18,.46,Key);
        }
    }
    // Knot of a grotto: 0 floor, 1 throat, 2 lip, 3 brow, 4 shoulder, 5 buried hem. Overhead the
    // throat runs back behind the lip, which leaves a real hood to throw a shadow.
    FKnot Rim(const FGrotto& Q,int Spoke,int Ring) const
    {
        static constexpr double Ridge[6]={.10,.30,1.,.55,.45,0.},Open[6]={.06,.18,1.,.92,.62,0.};
        const double Turn=(Spoke+.5*(Dice(Q.Key+200u,Spoke)-.5))*Tau/Spokes;
        const double Lobe=1+.15*FMath::Cos(2*Turn+Q.Lobe)+.10*FMath::Cos(3*Turn-2*Q.Lobe)+.14*(Dice(Q.Key+220u,Spoke)-.5);
        const double X=Q.RX*Lobe*FMath::Cos(Turn),Y=Q.RY*Lobe*FMath::Sin(Turn);
        const V Ray(X*Q.Cos-Y*Q.Sin,X*Q.Sin+Y*Q.Cos,0.0);
        const double Rise=.5+.5*Ray.Y/Ray.Size(),A=Dice(Q.Key,Spoke*12+Ring*2)-.5,B=Dice(Q.Key,Spoke*12+Ring*2+1)-.5;
        const bool Spur=Spoke==Q.Corner || Spoke==Q.Corner+1;    // one shoulder juts out
        const double Outer=1.66+.40*Dice(Q.Key+240u,Spoke)+.16*Rise+(Spur?.22:0.0);
        const double Reach[6]={.50+.08*A,FMath::Lerp(.80,1.09,Rise)+.06*A,FMath::Lerp(1.0,.94,Rise),
                               1.30+.13*A,Outer,Outer*(Site.Far?1.18:1.10)};
        const double Z[6]={7.5+3*B,18+8*B,FMath::Lerp(26.0,48.0,Rise)*Q.Relief+7*B,
                           FMath::Lerp(21.0,45.0,Rise)*Q.Relief+9*B,FMath::Lerp(11.0,22.0,Rise)+9*B,-62+16*B};
        return Stone(Q.Heart+Ray*Reach[Ring]+V(0.0,0.0,Z[Ring]),Ridge[Ring],Open[Ring],Ring==3?.7*Rise*(A+.5):0.0);
    }
    void Carve(const FGrotto& Q)
    {
        const int Step=Site.Far?2:1;
        const FKnot Back=Stone(Q.Heart+V(0.0,.12*Q.RY,6.0),0.0,0.0);
        for(int S=0;S<Spokes;S+=Step)
        {
            const int Next=(S+Step)%Spokes;
            int Ring=Site.Far?1:0;
            FKnot Here=Rim(Q,S,Ring),There=Rim(Q,Next,Ring);
            Slab(Back,Here,There,There);
            while(Ring<5)
            {
                const int Beyond=Site.Far && Ring==2?4:Ring+1;
                const FKnot HereOut=Rim(Q,S,Beyond),ThereOut=Rim(Q,Next,Beyond);
                const uint32 Key=Q.Key+420u+static_cast<uint32>(4*S+Ring);
                if(!Site.Far && Ring%3==0)Cup(Here,HereOut,ThereOut,There,Ring==0?.10:.17,Ring==0?.05:.42,Key);
                else Slab(Here,HereOut,ThereOut,There);
                Here=HereOut;There=ThereOut;Ring=Beyond;
            }
        }
    }
    // ---- Anchoring: the outermost stone over a place on the slope, found on the real triangles
    int BandOf(double Y) const { return FMath::Clamp(static_cast<int>((Y/Site.Height+.56)/1.12*Strips),0,Strips-1); }
    void File()
    {
        for(int K=Start;K<Mesh.I.Num();K+=3)
        {
            const double A=Mesh.P[Mesh.I[K]].Y,B=Mesh.P[Mesh.I[K+1]].Y,D=Mesh.P[Mesh.I[K+2]].Y;
            for(int Band=BandOf(FMath::Min3(A,B,D)),Top=BandOf(FMath::Max3(A,B,D));Band<=Top;++Band)Bands[Band].Add(K);
        }
    }
    bool Probe(double X,double Y,V& At,V& Normal) const
    {
        bool Found=false;
        At=V(X,Y,-4.0);Normal=V(0.0,0.0,1.0);
        for(const int K:Bands[BandOf(Y)])
        {
            const V& A=Mesh.P[Mesh.I[K]];
            const V B=Mesh.P[Mesh.I[K+2]]-A,D=Mesh.P[Mesh.I[K+1]]-A;
            const double Area=B.X*D.Y-B.Y*D.X,S=(X-A.X)*D.Y-(Y-A.Y)*D.X,T=B.X*(Y-A.Y)-B.Y*(X-A.X);
            if(Area<1 || S<0 || T<0 || S+T>Area)continue;
            const double Z=A.Z+(S*B.Z+T*D.Z)/Area;
            if(Z<=At.Z)continue;
            At.Z=Z;Normal=(B^D).GetSafeNormal();Found=true;
        }
        return Found;
    }
    // ---- Accents
    // A stem, a rib or a tooth of dripstone. A radius of zero closes either end in a point.
    void Limb(const FKnot* Path,const double* Radius,int Num,int Sides,double Flute,uint32 Key)
    {
        const int First=Mesh.P.Num();
        for(int K=0;K<Num;++K)
        {
            const V Way=(Path[FMath::Min(K+1,Num-1)].At-Path[FMath::Max(K-1,0)].At).GetSafeNormal();
            const V Fore=(V(0.0,0.0,1.0)-Way*Way.Z).GetSafeNormal(),Beam=Way^Fore;
            const int Near=FMath::Min(K,Num-2);
            const double Taper=(Radius[Near]-Radius[Near+1])/FMath::Max(1.0,(Path[Near+1].At-Path[Near].At).Size());
            for(int S=0;S<Sides;++S)
            {
                const double Turn=S*Tau/Sides;
                const V Ray=Fore*FMath::Cos(Turn)+Beam*FMath::Sin(Turn);
                const V At=Fit(Path[K].At+Ray*(Radius[K]*(1-Flute*Dice(Key,S))));
                Put(FKnot{At,Path[K].Tint*static_cast<float>(.74+.34*FMath::Cos(Turn)),Path[K].Rough},(Ray+Way*Taper).GetSafeNormal());
            }
        }
        for(int K=0;K+1<Num;++K)for(int S=0;S<Sides;++S)
        {
            const int A=First+K*Sides+S,B=First+K*Sides+(S+1)%Sides;
            Skin(A,B,B+Sides);Skin(A,B+Sides,A+Sides);
        }
    }
    // Ragged dripstone under a hood. Every third tooth is long and stays in the distant pass.
    void Drip(const FGrotto& Q,int Teeth)
    {
        for(int K=0;K<Teeth;++K)
        {
            const bool Hero=K%3==1;
            if(Site.Far && !Hero)continue;
            const uint32 Key=Q.Key+300u+12u*static_cast<uint32>(K);
            const double Place=FMath::Lerp(1.25,5.75,(K+.15+.7*Dice(Key))/Teeth)-Q.Cant*Spokes/Tau;
            const int Spoke=static_cast<int>(Place),Num=Site.Far?2:Hero?4:3;
            const V Lip=FMath::Lerp(Rim(Q,Spoke,2).At,Rim(Q,Spoke+1,2).At,Place-Spoke);
            const V Brow=FMath::Lerp(Rim(Q,Spoke,3).At,Rim(Q,Spoke+1,3).At,Place-Spoke);
            const double Girth=(Hero?7.5:4.6)*(.8+.5*Dice(Key,1))*Scale,Rusty=Dice(Key,2);
            const V Root=FMath::Lerp(Lip,Brow,.16)-V(0.0,0.0,1.3*Girth);
            const double Wish=Hero?FMath::Clamp(Q.RY*(.55+.55*Dice(Key,3)),34.0,125.0):FMath::Clamp(Q.RY*(.16+.28*Dice(Key,3)),14.0,48.0);
            const double Long=FMath::Clamp((Root.Z-8)/FMath::Max(.05,-Down.Z),10.0,Wish);
            FKnot Path[4];double Radius[4]={};
            for(int S=0;S<Num;++S)
            {
                const double T=S/(Num-1.0),Stray=S==0?0.0:Girth*(Dice(Key,4+S)-.5);
                const C Tint=Mix(Mix(Hue.Karst,Hue.Bone,.25+.75*T),T>.6?Hue.Ember:Hue.Rust,.8*Rusty*Rusty);
                Path[S]=FKnot{Root+Down*(S==0?-.5*Girth:Long*T)+V(Stray,0.0,.4*Stray),Tint,.32f};
                Radius[S]=Girth*(1-T)*(1.15-.35*T);
            }
            Limb(Path,Radius,Num,Site.Far?3:Hero?5:4,.42,Key+6u);
        }
    }
    // A level half disc grown out of the stone: a frilled bracket fungus or a brimming rimstone pool.
    void Shelf(const V& Root,const V& Normal,double Reach,bool Pool,float Glow,uint32 Key)
    {
        const int Arcs=Pool?6:5,First=Mesh.P.Num();
        const V Rise=-Down,Fore=(Normal-Rise*(Normal|Rise)+V(0.0,Down.Z,-Down.Y)*.75).GetSafeNormal(),Span=Rise^Fore;
        const V Core=Root-Fore*(.16*Reach),Deep=Core-Fore*(.10*Reach);
        FKnot Inner{Core,Pool?Mix(Hue.Water,Hue.Moon,.3):Hue.Cap,Pool?.07f:.55f};
        FKnot Band{Core,Mix(Pool?Hue.Bone:Hue.Cap,Hue.Ember,Pool?.3:.7),.5f};
        FKnot Edge{Core,Pool?Hue.Bone:Hue.Cream,Pool?.35f:.6f};
        FKnot Under{Core,Mix(Pool?Hue.Rust:Hue.Cream,Pool?Hue.Bone:Hue.Ember,.35),.5f};
        Edge.Tint.A=Under.Tint.A=Glow*.25f;
        for(int K=0;K<=Arcs;++K)
        {
            const double Turn=3.7*K/Arcs-1.85,Frill=Reach*(.86+.28*Dice(Key,K));
            const V Ray=Fore*(.84*FMath::Cos(Turn))+Span*FMath::Sin(Turn);
            Inner.At=Band.At=Fit(Core+Ray*(Frill*(Pool?.80:.60))+Rise*(Reach*(Pool?-.07:.07)));
            Edge.At=Under.At=Fit(Core+Ray*Frill-Rise*(Pool?0.0:.10*Frill));
            Put(Inner,(Rise+Ray*(Pool?0.0:.2)).GetSafeNormal());Put(Band,(Rise+Ray*(Pool?-.3:.3)).GetSafeNormal());
            Put(Edge,(Rise+Ray*.7).GetSafeNormal());Put(Under,(Ray*.8-Rise).GetSafeNormal());
        }
        const FKnot Eye{Fit(Deep+Rise*(Reach*(Pool?-.07:.15))),Pool?Hue.Water:Mix(Hue.Cap,Hue.Abyss,.6),Inner.Rough};
        const FKnot Keel{Fit(Deep-Rise*(.56*Reach)),Mix(Hue.Rust,Hue.Abyss,.6),.7f};
        const int Hub=Put(Eye,Rise),Heel=Put(Keel,(Fore*.6-Rise).GetSafeNormal());
        for(int A=First;A<Hub-4;A+=4)
        {
            Skin(Hub,A,A+4);Skin(Heel,A+7,A+3);
            Skin(A+1,A+2,A+6);Skin(A+1,A+6,A+5);
        }
    }
    // Brackets stacked down one flank, each seated on its own patch of stone.
    void Colony(V Seat,double Reach,int Brackets,float Glow,uint32 Key)
    {
        V At,Normal;
        for(int K=0;K<Brackets;++K)
        {
            if(Probe(Seat.X,Seat.Y,At,Normal) && At.Z>5)Shelf(At,Normal,Reach,false,Glow,Key+16u*static_cast<uint32>(K));
            Seat+=V(Reach*(1.5*Dice(Key,K*16+10)-.75),-Reach*(.75+.35*Dice(Key,K*16+11)),0.0);Reach*=.80;
        }
    }
    // Something that wanders over whatever stone it meets: a woody vine, which bridges the gaps and
    // puts out sprigs, or a rib of mineral built up where a seep still runs.
    void Creep(const V& From,const V& Goal,double Most,int Num,int Sides,double Girth,bool Living,uint32 Key)
    {
        const V Whole=Goal-From,Way=Whole*(FMath::Clamp(Whole.Size(),.35*Most,Most)/FMath::Max(1.0,Whole.Size()));
        const V Sway=V(-Way.Y,Way.X,0.0)*.12;
        const double Lead=Tau*Dice(Key);
        FKnot Path[11];double Radius[11]={};V Normal;
        for(int K=0;K<Num;++K)
        {
            const double T=K/(Num-1.0);
            const V Plan=From+Way*T+Sway*(.8*FMath::Sin(1.3*Tau*T+Lead)+.4*FMath::Sin(2.9*Tau*T+2*Lead));
            Probe(Plan.X,Plan.Y,Path[K].At,Normal);
            Radius[K]=Girth*(Living?1-.62*T:1-T*T)*(.88+.24*Dice(Key,2+K));
            Path[K].Tint=Living?Mix(Mix(Hue.Bark,Hue.Shoot,T),Hue.Moss,.5*Dice(Key,16+K)):Mix(Hue.Ember,Hue.Rust,T);
            Path[K].Rough=Living?.74f:.28f;
        }
        Path[0].At.Z-=(Living?2.0:1.4)*Radius[0];Path[Num-1].At.Z-=2*Radius[Num-1];    // both ends go to ground
        for(int K=1;K+1<Num;++K)
        {
            V& At=Path[K].At;
            if(!Living){At.Z-=.3*Radius[K];continue;}
            At.Z=FMath::Max(At.Z,.5*(Path[K-1].At.Z+Path[K+1].At.Z)-8)+.35*Radius[K];
            const V Run=Path[K+1].At-Path[K-1].At;
            Sprigs.Add(FSprig{At+V(0.0,0.0,.7*Radius[K]),V(-Run.Y,Run.X,0.0).GetSafeNormal()*(K%2==0?-1.0:1.0)});
        }
        Limb(Path,Radius,Num,Sides,.22,Key+40u);
    }
    // Heart-shaped blade, folded on its rib and domed towards the stone so no underside shows.
    void Leaf(const FSprig& Sprig,double Size,uint32 Key)
    {
        static constexpr double Outline[5][3]={{0.,0.,0.},{.30,-.17,-.03},{.53,.16,-.15},{.36,.58,-.13},{0.,1.,-.09}};
        static constexpr double Shine[5]={.75,.18,.06,.24,.55};
        V Way=(Sprig.Side*(.5+.6*Dice(Key))+V(0.0,-.45-.5*Dice(Key,1),.2)).GetSafeNormal(),Ground,Normal;
        const V Tip=Sprig.At+Way*Size;
        Probe(Tip.X,Tip.Y,Ground,Normal);
        if(Tip.Z<Ground.Z+5)Way=(Way+V(0.0,0.0,(Ground.Z+5-Tip.Z)/Size)).GetSafeNormal();
        const V Facing(.3*(Dice(Key,2)-.5),.3,1.0);
        const V Blade=(Facing-Way*(Facing|Way)).GetSafeNormal(),Cross=Way^Blade;
        const C Flesh=Dice(Key,3)<.14?Hue.Wine:Mix(Hue.Leaf,Hue.Moss,.7*Dice(Key,4));
        for(const double Hand:{-1.0,1.0})
        {
            const int First=Mesh.P.Num();
            for(int K=0;K<5;++K)
            {
                const V At=Sprig.At+(Cross*(Hand*Outline[K][0])+Way*Outline[K][1]+Blade*Outline[K][2])*Size;
                Put(FKnot{Fit(At),Mix(Flesh,Hue.Vein,Shine[K]),.36f},(Blade+Cross*(.32*Hand)).GetSafeNormal());
            }
            for(int K=1;K<4;++K)Skin(First,First+(Hand>0?K:K+1),First+(Hand>0?K+1:K));
        }
    }

    void Build()
    {
        for(const FPillar& Q:Pillars)Carve(Q);
        for(const FGrotto& Q:Grottoes)Carve(Q);
        if(!Site.Far)File();
        for(int K=0;K<Grottoes.Num();++K)Drip(Grottoes[K],Grottoes.Num()==1?9:5-K);
        if(Site.Far)return;
        const FPillar &Host=Pillars[0],&Second=Pillars[1];
        const FGrotto& Den=Grottoes[0];
        for(int K=0;K<2;++K)
        {
            // Two pools: one under each mouth, or stepping down from the only one.
            const uint32 Key=700u+32u*static_cast<uint32>(K);
            const FGrotto& Q=Grottoes[FMath::Min(K,Grottoes.Num()-1)];
            const double Reach=FMath::Clamp(.36*Q.RX,22.0,42.0),Step=Grottoes.Num()==1?1.1*K*Reach:0.0;
            V At,Normal;
            if(Probe(Q.Heart.X+.5*Q.RX*(Dice(Key,10)-.5)+Flip*Step,Q.Heart.Y-1.18*Q.RY-Step,At,Normal))Shelf(At,Normal,Reach,true,0.f,Key);
            const V Spring(Seeps[K].X+.5*Seeps[K].Wide*(Dice(Key,11)-.5),Seeps[K].Y,0.0);
            Creep(Spring,Spring+V(50*(Dice(Key,12)-.5),-.7*Seeps[K].Long,0.0),160.0,5,3,6+3*Dice(Key,13),false,Key+800u);
        }
        const double Near=Den.Heart.X>Host.Foot.X?1.0:-1.0;
        Colony(Axis(Host,Host.Crack-.12)-Host.Side*(Near*.62*Host.Half),24*Scale,Level>.8?2:3,0.f,2000u);
        Colony(Den.Heart+V(Near*.74*Den.RX,.05*Den.RY,0.0),15*Scale,2,.3f,2100u);
        const double Stem=(6.2+2.2*Dice(800u))*Scale;
        Creep(Axis(Host,.80),Den.Heart+V(-Near*1.26*Den.RX,-.30*Den.RY,0.0),440*Scale,11,4,Stem,true,2200u);
        Creep(Axis(Second,.86)-Second.Side*(.45*Second.Half),Axis(Second,.16)+Second.Side*(.5*Second.Half),380*Scale,10,3,.85*Stem,true,2300u);
        const int Buds=Sprigs.Num();
        for(int K=0;K<Buds*3/2 && Count()+6<=Ceiling;++K)
        {
            const uint32 Key=2400u+8u*static_cast<uint32>(K);
            const bool Twin=K>=Buds;    // a smaller leaf opposite an earlier one
            const FSprig& Bud=Sprigs[Twin?2*(K-Buds):K];
            Leaf(FSprig{Bud.At,Bud.Side*(Twin?-1.0:1.0)},(20+12*Dice(Key,5))*Scale*(Twin?.65:1.0),Key);
        }
    }
};
}

void ShoalArt::MarshFace(Reef::FReefMesh& Out,const FRockFace& Face)
{
    ShoalArt::MarshRock::FMarsh(Out,Face).Build();
}
