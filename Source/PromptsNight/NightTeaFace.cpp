#include "NightRockFace.h"

// Tea Terraces scarp. A few faulted masses of folded jade schist stand apart with real cuts between
// them. The peach quartz is one vein, thrown up or down by every fault. Water flutes the massive bed
// from its lip, so ferns root at the flute heads, an old pine grips the drier ledge beside them and
// the toe collects gravel. Each feature hashes its own key, so the near and far passes agree.
// Triangles: near 1184..1434, far 145..205.
namespace ShoalArt::TeaRock
{
using FSpot=Reef::V;
using FDye=Reef::C;
using FPaint=Reef::FPaint;

constexpr double Tau=6.283185307179586;
constexpr int MaxBeds=8,MaxCols=12,Layouts=5,Masses=5,Throat=4;
constexpr uint32 Ink=0x1D2833,Slate=0x34474F,Jade=0x4D7067,Sage=0x8DA58E,Moss=0x667F4B,Lichen=0xB3BE9C;
constexpr uint32 Clay=0xAC7663,Peach=0xD9A88F,Cream=0xF0D8C5,Umber=0x3C302B,Tan=0x8C6D57,Silver=0xA9A598;
constexpr uint32 Needle=0x23463B,Bough=0x487752,Bud=0x8CAD69,Shade=0x2B4F38,Leaf=0x5B8C4B,Tip=0xA3C270;

struct FStage
{
    Reef::FReefMesh& Out;
    const FRockFace& Face;
    FSpot Up;              // against gravity, in face space
    double Talus,Crest;    // 1 in the wet rubble at the foot, 1 on the wind-dried skyline
};

// Plans hold fractions of the patch. Sculpt turns them into centimetres and radians.
struct FMass
{
    double X,Y,Wide,Tall;     // centre and half size
    double Lean,Bow,Front;    // spine tilt, sideways curve as a share of Wide, proudest Z in cm
    double Dip,Fold,Nose;     // bedding tilt, kink height, where across (-1..1) it stands proudest
    int Form,Beds,Cols;       // outline family, strata, facets round the front (even)
};

// Four widths then four fronts, foot to top: buttress, blade, toe, brow.
constexpr double Outline[4][8]=
{
    {.80,1.0,.84,.50, .74,1.0,.94,.64},{.94,.90,.68,.30, .78,.96,1.0,.70},
    {.92,1.0,.74,.46, .84,1.0,.74,.48},{.52,.76,1.0,.78, .46,.74,1.0,.86}
};

// Hero mass, its faulted mate, a toe and a splinter. In order: a leaning buttress with a blade let
// down its flank; a split cleft with a chockstone jammed high; fins stepping up in echelon; a heavy
// folded brow over a fluted pillar; a lone hooked spire beside a broken shoulder.
constexpr FMass Plans[Layouts][Throat]=
{
    {{-.12,.06,.25,.39, .17,.10,48, .20,.34,.40, 0,7,10},{.25,-.13,.155,.29, -.10,-.08,36, -.28,-.22,-.35, 1,5,8},
     {-.29,-.35,.165,.125, .10,0,28, .10,.16,.20, 2,3,6},{.13,.31,.085,.14, .26,.10,25, .34,.10,-.30, 1,3,6}},
    {{-.24,.06,.19,.40, -.06,-.12,49, -.26,.26,.50, 1,7,10},{.20,-.09,.215,.32, .11,.08,38, .20,-.30,-.50, 0,5,8},
     {.04,-.38,.19,.095, -.08,0,27, -.10,.12,.15, 2,3,6},{-.02,.17,.07,.095, .35,0,22, .30,.05,.10, 3,3,6}},
    {{.03,.07,.17,.39, .27,.12,49, .34,.24,-.42, 1,7,10},{-.27,-.15,.15,.30, .31,.10,38, .30,-.20,-.45, 1,5,8},
     {.24,-.33,.19,.135, -.12,0,25, -.16,.20,.25, 2,3,6},{.30,.26,.105,.20, .34,.08,33, .36,.12,-.30, 1,3,6}},
    {{.05,.24,.35,.205, -.11,.04,50, -.16,.42,-.25, 3,7,10},{-.23,-.17,.15,.27, .07,.10,37, .14,-.20,.45, 0,5,8},
     {.25,-.33,.16,.13, .08,0,28, .20,.16,-.20, 2,3,6},{.04,-.22,.07,.19, -.18,.10,22, -.30,.10,.30, 1,3,6}},
    {{.16,.04,.15,.42, -.20,.30,50, -.30,.22,-.45, 1,7,10},{-.20,-.19,.235,.215, .08,-.06,36, .16,.34,.35, 0,5,8},
     {.31,-.37,.15,.10, .14,0,24, .10,.10,.05, 2,3,6},{.37,.03,.08,.13, .30,.10,23, .36,.10,-.20, 1,3,6}}
};

// Stateless noise in [0,1). No draw depends on any other draw.
static double Roll(uint32 Seed,int Key)
{
    uint32 H=Seed+0x9E3779B9u*static_cast<uint32>(Key+1);
    H=(H^(H>>16))*0x7FEB352Du;
    H=(H^(H>>15))*0x846CA68Bu;
    return static_cast<double>(H^(H>>16))/4294967296.0;
}
static double Span(uint32 Seed,int Key,double Low,double High){return Low+(High-Low)*Roll(Seed,Key);}
static uint32 Salt(uint32 Seed,int Lane){return (Seed^0x5EED7EA5u)*747796405u+static_cast<uint32>(Lane)*2891336453u;}
static FDye Tint(uint32 Hex){return Reef::Dye(Hex,0.f);}
static FDye Mix(const FDye& From,const FDye& To,double Share)
{
    return From+(To-From)*static_cast<float>(FMath::Clamp(Share,0.0,1.0));
}

// Edge runs from -1 in a crack to 1 on a worn arris. Wet is seep water, Vein is quartz.
static FPaint Schist(const FStage& S,const FSpot& At,const FSpot& Normal,double Tone,double Edge,double Wet,double Vein)
{
    const double Drift=.5+.5*FMath::Sin(At.X*.023+At.Y*.011+Tone*11)*FMath::Sin(At.Y*.031-At.X*.013);
    const double Rise=FMath::Clamp(At.Y/S.Face.Height+.5,0.0,1.0),Skyward=Normal|S.Up;
    const double Dry=FMath::Clamp(.3*Rise+.5*S.Face.Level+.3*Drift-.1,0.0,1.0);
    const double Sky=FMath::SmoothStep(.4,.9,Skyward),Under=FMath::SmoothStep(.1,.85,-Skyward);
    const double Deep=1-FMath::SmoothStep(-22.0,42.0,At.Z),Worn=FMath::Max(Edge,0.0),Crack=FMath::Max(-Edge,0.0);
    const double Gloom=FMath::Min(.58*Deep+.36*Crack+.34*Wet+.3*Under,.86);
    const FDye Milk=Mix(Tint(Clay),Tint(Peach),.3+.8*Drift),Growth=Mix(Tint(Moss),Tint(Lichen),Dry);
    FDye Stone=Mix(Tint(Slate),Tint(Jade),.1+.8*Tone+.35*(Drift-.5));
    Stone=Mix(Stone,Tint(Sage),.06+.4*Dry*Tone+.4*Worn);
    Stone=Mix(Stone,Mix(Milk,Tint(Cream),.7*Worn),Vein);
    Stone=Mix(Stone,Growth,Sky*(.3+.55*Drift)*(1-.75*Vein));
    Stone=Mix(Stone,Tint(Ink),Gloom*(1-.35*Vein));
    return FPaint(Stone,static_cast<float>(.84-.36*Wet-.12*S.Talus-.3*Vein));
}

// Rows climb the mass: a buried floor, a foot and a lip for every bed, a buried roof. In a big mass
// the massive bed has one more row at its belly, which lets the flutes wander on their way down.
struct FHull
{
    int Rows=0,Cols=0,Beds=0,Massive=0,Vein=-1;
    bool bBelly=false;
    TArray<FSpot> Node;
    int Foot(int Bed) const {return 2*Bed+1+(bBelly&&Bed>Massive?1:0);}
    int Lip(int Bed) const {return Foot(Bed)+(bBelly&&Bed==Massive?2:1);}
    int Owner(int Row,int Bed=0) const {return Bed+1<Beds&&Row>Lip(Bed)?Owner(Row,Bed+1):Bed;}
    bool Mid(int Row) const {return bBelly&&Row==Foot(Massive)+1;}
    const FSpot& At(int Row,int Col) const {return Node[Row*(Cols+1)+Col];}
    FSpot On(double Row,double Col) const
    {
        const int R=FMath::Clamp(static_cast<int>(Row),0,Rows-2),C=FMath::Clamp(static_cast<int>(Col),0,Cols-1);
        const FSpot Low=FMath::Lerp(At(R,C),At(R,C+1),Col-C),High=FMath::Lerp(At(R+1,C),At(R+1,C+1),Col-C);
        return FMath::Lerp(Low,High,Row-R);
    }
    FSpot Middle() const {return On(.5*Rows,.5*Cols);}
};

static double Contour(const double* Keys,double T)
{
    const int Slot=FMath::Clamp(static_cast<int>(3*T),0,2);
    return FMath::Lerp(Keys[Slot],Keys[Slot+1],3*T-Slot);
}

static FHull Sculpt(const FStage& S,FMass M,double Hand,int Lane)
{
    const uint32 Seed=Salt(S.Face.Seed,1+Lane);
    const double Broad=S.Face.Width,Long=S.Face.Height,Grow=M.Form==2?1+.18*S.Talus-.18*S.Crest:1.0;
    M.X=Hand*Broad*(M.X+Span(Seed,1,-.022,.022));
    M.Y=Long*(M.Y+Span(Seed,2,-.02,.02));
    M.Wide*=Broad*Grow*Span(Seed,3,.9,1.1);
    M.Tall*=Long*Grow*Span(Seed,4,.93,1.05);
    M.Lean=Hand*FMath::Clamp(Broad/Long,.42,1.1)*(M.Lean+Span(Seed,5,-.06,.06))*(1+.3*S.Crest);
    M.Bow*=Hand*Span(Seed,6,.6,1.4);
    M.Front*=Span(Seed,7,.92,1.0);
    M.Dip=Hand*(M.Dip+Span(Seed,8,-.07,.07))*FMath::Min(1.0,.75*M.Tall/M.Wide);
    M.Fold*=Span(Seed,9,.7,1.3)*FMath::Min(M.Wide,.6*M.Tall);
    M.Nose=Hand*FMath::Clamp(M.Nose+Span(Seed,10,-.15,.15),-.65,.65);

    // Quartz is thin and proud, a soft seam opens over the massive bed, the rest step in and out.
    const bool bBig=M.Beds>3;
    FHull H;
    H.Beds=M.Beds;H.Cols=M.Cols;H.bBelly=bBig;H.Rows=2*M.Beds+(bBig?3:2);
    H.Massive=static_cast<int>(Roll(Seed,11)*(bBig?M.Beds-3:FMath::Min(2,M.Beds)))+(bBig?1:0);
    H.Vein=H.Massive>0&&Roll(Seed,12)<.5?H.Massive-1:H.Massive+2;
    if(H.Vein>=M.Beds)H.Vein=H.Massive-1;
    double Edge[MaxBeds+1]={0.0},Proud[MaxBeds]={0.0};
    for(int Bed=0;Bed<M.Beds;++Bed)
    {
        const bool bMassive=Bed==H.Massive,bVein=Bed==H.Vein;
        const double Swell=Roll(Seed,30+Bed),Step=(2.5+5.5*Swell)*(((Bed+Lane)&1)!=0?1.0:-1.0);
        Edge[Bed+1]=Edge[Bed]+(bMassive?(bBig?3.2:1.7):bVein?.55:Span(Seed,20+Bed,.55,1.35));
        Proud[Bed]=bMassive?4.0:bVein?5+3*Swell:Bed==H.Massive+1?-6-4*Swell:Step;
    }

    // The section is lopsided: one long lit plane, one sheer broken side.
    double Across[MaxCols+1]={0.0},Body[MaxCols+1]={0.0};
    const double Plane=Span(Seed,13,1.05,1.45),Sheer=Span(Seed,14,3.0,4.6);
    const auto Give=[&](int Col){return Col%M.Cols==0?0.0:Col==1||Col==M.Cols-1?.01:.25/M.Cols;};
    for(int Col=0;Col<=M.Cols;++Col)
    {
        const double Even=FMath::Sin((static_cast<double>(Col)/M.Cols-.5)*.47*Tau)/.99556;
        const double A=Even+Span(Seed,50+Col,-1.0,1.0)*Give(Col);
        const double Off=FMath::Abs(A-M.Nose)/(A>M.Nose?1-M.Nose:1+M.Nose);
        const bool bSheer=(A>M.Nose)==(M.Nose>0);
        Across[Col]=A;
        Body[Col]=FMath::Pow(FMath::Max(0.0,1-FMath::Pow(Off,bSheer?Sheer:Plane)),bSheer?.55:.85);
    }

    const double Hinge=Span(Seed,15,-.45,.45),Phase=Span(Seed,16,0.0,Tau),Rim=FMath::Clamp(.045*M.Tall,8.0,22.0);
    const double LeanX=FMath::Sin(M.Lean),LeanY=FMath::Cos(M.Lean);
    const double Flute=FMath::Min(21.0,M.Wide/M.Cols)*FMath::Clamp(M.Front/40,.2,1.0);
    for(int Row=0;Row<H.Rows;++Row)
    {
        const int Bed=H.Owner(Row);
        const bool bFloor=Row==0,bRoof=Row==H.Rows-1,bLip=Row==H.Lip(Bed),bMid=H.Mid(Row);
        const double Thick=(Edge[Bed+1]-Edge[Bed])/Edge[M.Beds];
        const double T=bFloor?0.0:bRoof?1.0:Edge[Bed]/Edge[M.Beds]+Thick*(bLip?.93:bMid?.52:.05);
        const double Climb=(2*T-1)*M.Tall+(bFloor?-Rim:bRoof?Rim:0.0);
        const double Half=M.Wide*Contour(Outline[M.Form],T)*(bFloor||bRoof?.86:1.0)*(1-.22*S.Crest*T*T);
        const double Front=M.Front*Contour(Outline[M.Form]+4,T)+Proud[Bed],Fine=FMath::Min(1.8,.02*Half);
        for(int Col=0;Col<=M.Cols;++Col)
        {
            // Joints step sideways from bed to bed, while all rows of a bed share one block.
            const int Cell=Bed*16+Col,Grit=1000+Row*16+Col;
            const double A=Across[Col]+Span(Seed,100+Cell,-1.0,1.0)*Give(Col);
            const double Kink=.34-FMath::Sqrt(.035+(A-Hinge)*(A-Hinge))+.16*FMath::Sin(3.7*A+Phase);
            const double Flank=Span(Seed,(A<0?700:740)+Bed,.87,1.07);
            double U=A*Half*Flank+M.Bow*M.Wide*4*T*(1-T)+Span(Seed,Grit,-Fine,Fine);
            double R=Climb+M.Dip*A*Half+M.Fold*Kink*(.55+.45*T)+Span(Seed,Grit+400,-Fine,Fine);
            double Z=-18+(Front+18)*Body[Col]+Span(Seed,Grit+800,-Fine,Fine);
            if(Bed!=H.Massive)Z-=Roll(Seed,340+Cell)<.2?Span(Seed,500+Cell,5.0,12.0):0.0;
            else if((Col&1)!=0)
            {
                Z-=Flute*Span(Seed,300+Col,.65,1.15)*(bLip?1.0:bMid?.8:.5);
                if(bLip)R-=FMath::Min(.3*Thick*M.Tall,20.0)*Span(Seed,320+Col,.4,1.0);
            }
            else if(bMid)Z+=Span(Seed,920+Col,1.0,6.0);
            if(bMid)U+=Half*Span(Seed,900+Col,-.045,.045);
            if(Row>=H.Rows-2)R+=Thick*M.Tall*Span(Seed,620+Col,-.5,.25)*(.7+.6*S.Crest);
            if(Col%M.Cols==0)Z=-Span(Seed,640+Row,96.0,148.0);
            else if(bFloor||bRoof)Z=-Span(Seed,670+Col,58.0,92.0);
            H.Node.Add(FSpot(M.X+LeanY*U+LeanX*R,M.Y-LeanX*U+LeanY*R,Z));
        }
    }
    return H;
}

// Gentle bends share a normal and arrises stay crisp. The far pass keeps every arris, the massive
// bed and the quartz of the two big masses; its paint is a little darker for the grooves it lost.
static void Clad(const FStage& S,const FHull& H,int Lane)
{
    const uint32 Seed=Salt(S.Face.Seed,20+Lane);
    const int Stride=S.Face.Far?2:1;
    const auto Melt=[](const FSpot& A,const FSpot& B){return (A|B)>.88?(A+B).GetSafeNormal():A;};
    for(int Low=0,High=1;High<H.Rows;++High)
    {
        const bool bMark=Lane<2&&(High==H.Lip(H.Massive)||High==H.Foot(H.Vein)||High==H.Lip(H.Vein));
        if(S.Face.Far&&!bMark&&High>1&&High<H.Rows-2)continue;
        const bool bNext=High==Low+1;
        const bool bLedge=bNext&&(Low==0||High==H.Rows-1||H.Owner(Low)!=H.Owner(High));
        const int Bed=H.Owner(bLedge?Low:High);
        const double Tone=Lane==Throat?.05:Bed==H.Massive?Span(Seed,Bed,.4,.7):Span(Seed,Bed,.05,1.0);
        const double Vein=!bNext||Low==0||Bed!=H.Vein?0.0:bLedge?.45:1.0;
        FSpot Flat[MaxCols];
        for(int Col=0;Col<H.Cols;Col+=Stride)
            Flat[Col]=((H.At(High,Col+Stride)-H.At(Low,Col))^(H.At(High,Col)-H.At(Low,Col+Stride))).GetSafeNormal();
        for(int Col=0;Col<H.Cols;Col+=Stride)
        {
            const int Next=Col+Stride,K=S.Out.P.Num();
            const FSpot Corner[4]={H.At(Low,Col),H.At(Low,Next),H.At(High,Next),H.At(High,Col)};
            const FSpot West=Col>0?Melt(Flat[Col],Flat[Col-Stride]):Flat[Col];
            const FSpot East=Next<H.Cols?Melt(Flat[Col],Flat[Next]):Flat[Col];
            const bool bInnerLow=Corner[0].Z+Corner[1].Z<Corner[2].Z+Corner[3].Z;
            const double Grain=Tone+Span(Seed,64+Low*16+Col,-.07,.07);
            for(int Point=0;Point<4;++Point)
            {
                const bool bTop=Point>1,bWest=Point==0||Point==3,bMid=H.Mid(bTop?High:Low);
                const bool bGroove=!bLedge&&Bed==H.Massive&&((bWest?Col:Next)&1)!=0;
                const double Edge=bLedge?(bTop==bInnerLow?.35:-.75):bMid?.1:bTop?.6:-.5;
                const double Wet=!bGroove?0.0:bMid?.75:bTop?.55:.9,Dim=bGroove?.45:S.Face.Far?.2:0.0;
                const FSpot& Normal=bWest?West:East;
                S.Out.Vertex(Corner[Point],Normal,Schist(S,Corner[Point],Normal,Grain,Edge-Dim,Wet,Vein));
            }
            const bool bTurn=(Corner[2]-Corner[0]).SizeSquared()>(Corner[3]-Corner[1]).SizeSquared();
            S.Out.Tri(K,K+(bTurn?3:2),K+1);S.Out.Tri(bTurn?K+1:K,K+3,K+2);
        }
        Low=High;
    }
}

// One flat triangle, wound to face away from the body it belongs to. Slivers are dropped.
static void Facet(const FStage& S,FSpot A,FSpot B,FSpot D,const FSpot& Toward,FPaint Pa,FPaint Pb,FPaint Pd)
{
    FSpot Normal=(B-A)^(D-A);
    if(Normal.SizeSquared()<.01)return;
    if((Normal|Toward)<0){Swap(B,D);Swap(Pb,Pd);Normal=-Normal;}
    Normal=Normal.GetSafeNormal();
    const int K=S.Out.P.Num();
    S.Out.Vertex(A,Normal,Pa);S.Out.Vertex(B,Normal,Pb);S.Out.Vertex(D,Normal,Pd);
    S.Out.Tri(K,K+2,K+1);
}

// Five uneven sides under a slanted cleavage face: quartz, gravel and peeling flakes. Sink roots the
// block behind its seat and Flat thins it front to back.
static void Chunk(const FStage& S,const FSpot& Seat,const FSpot& Rise,double Girth,double Length,double Sink,
    double Flat,double Vein,bool bBevel,int Lane)
{
    constexpr int Sides=5;
    const uint32 Seed=Salt(S.Face.Seed,Lane);
    const FSpot Axis=Rise.GetSafeNormal(),Thin=(FSpot(1,0,0)^Axis).GetSafeNormal(),Broad=Axis^Thin;
    const double Slant=Span(Seed,1,.16,.34),Turned=Span(Seed,2,0.0,Tau);
    FSpot Ring[3][Sides];
    for(int K=0;K<Sides;++K)
    {
        const double Turn=Turned+Tau*(K+Span(Seed,10+K,-.24,.24))/Sides,Reach=Girth*Span(Seed,20+K,.78,1.14);
        const double High=Length*(1+Slant*FMath::Cos(Turn));
        const FSpot Ray=Broad*(Reach*FMath::Cos(Turn))+Thin*(Reach*Flat*FMath::Sin(Turn));
        Ring[0][K]=Seat-Axis*Sink+Ray*1.06;
        Ring[1][K]=Seat+Axis*(High*(bBevel?.72:1.0))+Ray*(bBevel?.94:.7);
        Ring[2][K]=Seat+Axis*High+Ray*.56;
    }
    const auto Dab=[&](const FSpot& At,double Tone,double Edge)
    {
        return Schist(S,At+FSpot(0,0,20),FSpot::ZeroVector,Tone,Edge,0.0,Vein);
    };
    const int Top=bBevel?2:1;
    for(int Tier=0;Tier<Top;++Tier)
        for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            const FSpot A=Ring[Tier][K],B=Ring[Tier][Next],D=Ring[Tier+1][Next],E=Ring[Tier+1][K];
            const double Tone=Span(Seed,30+K,.2,1.0);
            const FPaint Dark=Dab(A,Tone,Tier>0?.3:-.9),Light=Dab(D,Tone,Tier>0?1.0:.25);
            FSpot Toward=(A+B+D+E)*.25-Seat;
            Toward-=Axis*(Toward|Axis);
            Facet(S,A,B,D,Toward,Dark,Dark,Light);
            Facet(S,A,D,E,Toward,Dark,Light,Light);
        }
    const FSpot* Cap=Ring[Top];
    const FPaint Bright=Dab(Cap[0],.8,.9),Soft=Dab(Cap[2],.8,.45);
    for(int K=1;K+1<Sides;++K)Facet(S,Cap[0],Cap[K],Cap[K+1],Axis,Bright,Soft,Soft);
}

// A tapering, knuckled limb. Both ends finish inside stone, wood or needles.
static void Limb(const FStage& S,const TArray<FSpot>& Path,double Thick,double Thin,int Sides,bool bAlive,int Lane)
{
    const uint32 Seed=Salt(S.Face.Seed,Lane);
    const int Last=Path.Num()-1;
    const auto Put=[&](int Node,int Side)
    {
        const FSpot Along=(Path[FMath::Min(Node+1,Last)]-Path[FMath::Max(Node-1,0)]).GetSafeNormal();
        const FSpot Wide=(Along^FSpot(0,0,1)).GetSafeNormal();
        const double Turn=Tau*Side/Sides,Grain=Roll(Seed,Node*8+Side%Sides);
        const FSpot Normal=Wide*FMath::Cos(Turn)+(Wide^Along)*FMath::Sin(Turn);
        const double Girth=FMath::Lerp(Thick,Thin,static_cast<double>(Node)/Last)*(.84+.32*Grain);
        const double Lit=.2+.35*Normal.Z+.35*(Normal|S.Up)+.35*Grain;
        const FPaint Bark(Mix(Tint(Umber),Tint(bAlive?Tan:Silver),Lit),.84f);
        S.Out.Vertex(Path[Node]+Normal*Girth,Normal,Bark);
    };
    for(int Node=0;Node<Last;++Node)
        for(int Side=0;Side<Sides;++Side)
        {
            const int K=S.Out.P.Num();
            Put(Node,Side);Put(Node+1,Side);Put(Node+1,Side+1);Put(Node,Side+1);
            S.Out.Tri(K,K+2,K+1);S.Out.Tri(K,K+3,K+2);
        }
}

// A cloud of needles lying level: ragged skirt, smaller crown, shaded belly.
static void Pad(const FStage& S,const FSpot& Heart,double Size,int Lane)
{
    const uint32 Seed=Salt(S.Face.Seed,Lane);
    const int Rim=S.Face.Far?5:8;
    const FPaint Dark(Tint(Needle),.86f),Fresh(Tint(Bough),.78f),Light(Tint(Bud),.74f);
    for(int Tier=0;Tier<(S.Face.Far?1:2);++Tier)
    {
        const FSpot Base=Heart+S.Up*(.2*Size*Tier),Peak=Base+S.Up*(Size*(Tier>0?.24:.34));
        const auto Tuft=[&](int Slot)
        {
            const double Turn=Tau*(Slot+.5*Tier)/Rim;
            const double Reach=Size*(Tier>0?.62:1.0)*Span(Seed,Tier*16+Slot,.82,1.12),Away=.46*Reach*FMath::Sin(Turn);
            return Base+FSpot(Reach*FMath::Cos(Turn),-S.Up.Z*Away,S.Up.Y*Away)-S.Up*(.1*Size*(Slot&1));
        };
        for(int Slot=0;Slot<Rim;++Slot)
        {
            const FSpot A=Tuft(Slot),B=Tuft((Slot+1)%Rim);
            Facet(S,Peak,A,B,S.Up,Light,Tier>0?Fresh:Dark,Fresh);
            if(Tier==0)Facet(S,Base-S.Up*(.14*Size),A,B,-S.Up,Dark,Dark,Dark);
        }
    }
}

// Lee points away from the hero mass and the crown sweeps into that open air. Roots follow each lip,
// bridge the soft seams like cord pulled taut and end in a crack. Some trees are long dead.
static void Pine(const FStage& S,const FHull& H,double Lee)
{
    const uint32 Seed=Salt(S.Face.Seed,30);
    const bool bFar=S.Face.Far,bAlive=Roll(Seed,1)<.45+.45*S.Face.Level;
    const double Long=FMath::Clamp(FMath::Min(.19*S.Face.Width,.18*S.Face.Height),72.0,185.0)*(bAlive?1.0:.9);
    const double Girth=.06*Long+3.5,Spread[3]={-1.0,.24,.95};
    const int Crown=H.Rows-2;
    const FSpot Base=H.On(Crown+.12,.5*H.Cols);
    const double Sway[5]={.0,-.07,.13,.32,.66},Lift[5]={-.1,.17,.36,.62,.8},Away[5]={-.1,.07,.15,.19,.2};
    const auto Bole=[&](int K){return Base+FSpot(Lee*Sway[K]+Span(Seed,10+K,-.035,.035),Lift[K],Away[K])*Long;};
    TArray<FSpot> Trunk;
    for(int K=0;K<(bAlive?5:3);K+=bFar?2:1)Trunk.Add(Bole(K));
    Limb(S,Trunk,Girth,bAlive?.42*Girth:1.0,bFar?3:5,bAlive,40);
    if(bAlive)
    {
        const FSpot Fork=Bole(2),Spray=Fork+FSpot(-.36*Lee,.2,.05)*Long;
        TArray<FSpot> Arm={Fork,Spray};
        if(!bFar)Arm.Insert((Fork+Spray)*.5-FSpot(0,.05*Long,0),1);
        Limb(S,Arm,.42*Girth,.2*Girth,3,true,41);
        Pad(S,Bole(4)+S.Up*(.02*Long),.33*Long,50);
        Pad(S,Bole(3)+S.Up*(.06*Long),.23*Long,51);
        Pad(S,Spray+S.Up*(.02*Long),.25*Long,52);
    }
    for(int Root=0;Root<(bFar?0:3);++Root)
    {
        const int Drop=3+(Root*2)%3;
        const double Heft=Girth*Span(Seed,20+Root,.5,.68),Phase=Span(Seed,24+Root,0.0,Tau);
        const auto Seek=[&](double Way)
        {
            const double Col=.5*H.Cols+Spread[Root]*(.3+.45*Way)+.16*FMath::Sin(2.3*Way+Phase);
            return FMath::Clamp(Col,1.1,H.Cols-1.1);
        };
        TArray<FSpot> Path={Base+FSpot(.3*Spread[Root]*Girth,.03*Long,0)};
        for(int Step=0;Step<Drop;++Step)Path.Add(H.On(Crown-Step,Seek(Step))+FSpot(0,0,.4*Heft));
        for(int K=1;K<Drop;++K)Path[K].Z=FMath::Max(Path[K].Z,.5*(Path[K-1].Z+Path[K+1].Z)-1.5);
        Path.Add(H.On(Crown-Drop+.5,Seek(Drop-.5))-FSpot(0,0,9));
        Limb(S,Path,Heft,.24*Heft+.6,4,bAlive,42+Root);
    }
}

// Fronds press to the stone and arch at the tip, so their leaflets always face the open air.
static void Fern(const FStage& S,const FSpot& Root,double Size,int Lane)
{
    const uint32 Seed=Salt(S.Face.Seed,Lane);
    const double Leaflet[4]={.17,.25,.20,.11};
    const FSpot Facing=(FSpot(0,0,1)+S.Up*.35).GetSafeNormal();
    const FPaint Dark(Tint(Shade),.8f),Fresh(Tint(Leaf),.66f),Light(Tint(Tip),.6f);
    for(int Frond=0;Frond<4;++Frond)
    {
        const double Fan=(Frond-1.5)*.68+Span(Seed,Frond,-.16,.16),Long=Size*Span(Seed,8+Frond,.78,1.12);
        const FSpot Reach=FSpot(FMath::Sin(Fan),0,.5)+S.Up*(.8*FMath::Cos(Fan)),Side=(Reach^Facing).GetSafeNormal();
        const auto Rib=[&](double T){return Root+Reach*(Long*(T-.12))-S.Up*(.55*Long*T*T);};
        for(int Wing=-1;Wing<2;Wing+=2)
        {
            for(int K=0;K<4;++K)
            {
                const FSpot A=Rib(.25*K),B=Rib(.25*K+.25);
                const FSpot End=A+(B-A)*1.2+Side*(Wing*Long*Leaflet[K])-Facing*(.05*Long);
                Facet(S,A,B,End,Facing,Dark,Fresh,Light);
            }
            const FSpot Keel=Rib(.5)+Side*(.16*Wing*Long)-Facing*(.06*Long);
            Facet(S,Rib(0.0),Rib(1.0),Keel,-Facing,Dark,Dark,Dark);
        }
    }
}

// The vein bursts into chunky cleavage on both sides of the fault that sheared it.
static void Quartz(const FStage& S,const FHull& Hero,const FHull& Mate)
{
    const uint32 Seed=Salt(S.Face.Seed,31);
    const double Side=Mate.Middle().X>Hero.Middle().X?1.0:-1.0,Share[6]={1.0,.70,.84,.52,.74,.50};
    for(int K=0;K<(S.Face.Far?1:6);++K)
    {
        const bool bMate=K>3;
        const FHull& H=bMate?Mate:Hero;
        const int Foot=H.Foot(H.Vein),Centre=H.Cols/2;
        const double Facing=bMate?-Side:Side,Inset=1.5+.85*(bMate?K-4:K)+Span(Seed,K,-.2,.2);
        const double Seam=(H.At(Foot+1,Centre)-H.At(Foot,Centre)).Size(),Girth=FMath::Clamp(.46*Seam,11.0,30.0)*Share[K];
        const FSpot Seat=H.On(Foot+.5,Facing>0?H.Cols-Inset:Inset);
        const FSpot Axis(Facing*Span(Seed,10+K,.1,.7),Span(Seed,20+K,-.15,.45),1.0);
        const double Length=FMath::Min(Girth*Span(Seed,30+K,.9,1.5),72-Seat.Z);
        Chunk(S,Seat,Axis,Girth,Length,.9*Girth+16,1.0,1.0,!S.Face.Far&&!bMate,100+K);
    }
}

// Close-up dressing. Stones settle on the toe or lodge over the flutes, and scree lies only on gentler
// ground. Flakes lift from the lips of the thin beds. Ferns take the flute heads, more where it is wet.
static void Litter(const FStage& S,const FHull* Hull)
{
    const uint32 Seed=Salt(S.Face.Seed,32);
    const FHull& Hero=Hull[0];
    const int Stones=7+static_cast<int>(2*S.Talus+.5),Home[5]={0,1,0,1,2};
    const int Ferns=2+(S.Crest<.5?1:0)+(S.Talus>.3?1:0)+(S.Talus>.75?1:0);
    const double Slot[5]={.3,.4,.7,.62,.34};
    for(int K=0;K<Stones;++K)
    {
        const bool bLodged=K%3==1,bScree=K%3==2&&S.Face.Slope<64;
        const FHull& H=Hull[bLodged?K%2:2];
        const double Row=bLodged?H.Lip(H.Massive)+.5:bScree?1.0:H.Rows-1.86,Ran=bScree?Roll(Seed,60+K):0.0;
        const double Girth=FMath::Clamp(.014*S.Face.Width,8.0,15.0)*Span(Seed,K,.65,1.35)*(1+.4*Ran);
        const FSpot Axis=FSpot(Span(Seed,20+K,-.4,.4),0,.25)+(bScree?FSpot(0,.35,.75):S.Up);
        FSpot Seat=H.On(Row,Span(Seed,40+K,1.5,H.Cols-1.5))-FSpot(0,0,.35*Girth);
        if(bScree)Seat=FSpot(Seat.X,Seat.Y-(.02+.045*Ran)*S.Face.Height,-3);
        Chunk(S,Seat,Axis,Girth,Girth*Span(Seed,80+K,.4,.75),Girth+6,.85,K%5==3?1.0:0.0,false,110+K);
    }
    for(int K=0;K<3;++K)
    {
        int Bed=(Hero.Massive+2+2*K)%Hero.Beds;
        if(Bed==Hero.Vein)Bed=(Bed+1)%Hero.Beds;
        const double Girth=FMath::Clamp(.03*S.Face.Width,14.0,30.0)*Span(Seed,100+K,.75,1.2);
        const FSpot Seat=Hero.On(Hero.Lip(Bed),Span(Seed,104+K,2.0,Hero.Cols-2.0))-FSpot(0,0,2);
        const FSpot Axis=S.Up+FSpot(Span(Seed,108+K,-.35,.35),0,.3);
        Chunk(S,Seat,Axis,Girth,.6*Girth,1.2*Girth,.3,0.0,false,130+K);
    }
    for(int K=0;K<Ferns;++K)
    {
        const FHull& H=Hull[Home[K]];
        const int Groove=2*static_cast<int>(.5*Slot[K]*H.Cols)+1;
        const double Size=FMath::Clamp(.042*S.Face.Width,20.0,38.0)*Span(Seed,112+K,.8,1.2)*(1-.2*S.Crest);
        Fern(S,H.On(H.Lip(H.Massive)+.65,Groove)+FSpot(0,0,2),Size,140+K);
    }
}

// Leaves the middle alone and eases outliers under the host's limits without folding a facet.
static double Rein(double At,double Soft,double Hard)
{
    const double Over=(FMath::Abs(At)-Soft)/(Hard-Soft);
    return Over>0?(At<0?-1.0:1.0)*(Soft+(Hard-Soft)*(1-FMath::Exp(-Over))):At;
}

static void Build(Reef::FReefMesh& Out,const FRockFace& Face)
{
    const int First=Out.P.Num();
    const double Pitch=Face.Slope*Tau/360;
    const FStage S{Out,Face,FSpot(0,FMath::Sin(Pitch),FMath::Cos(Pitch)),
        1-FMath::SmoothStep(.06,.42,Face.Level),FMath::SmoothStep(.58,.94,Face.Level)};
    const uint32 Seed=Salt(Face.Seed,0);
    const int Layout=FMath::Min(static_cast<int>(Roll(Seed,1)*Layouts),Layouts-1);
    const double Hand=Roll(Seed,2)<.5?-1.0:1.0;
    const FMass& Lead=Plans[Layout][0];
    const FMass& Pair=Plans[Layout][1];
    const FMass Cut{.5*(Lead.X+Pair.X),.5*(Lead.Y+Pair.Y)-.03,.14,.27, .5*Lead.Lean,0,13, .1,.1,.1, 0,1,6};
    FHull Hull[Masses];
    for(int Lane=0;Lane<Masses;++Lane)
    {
        Hull[Lane]=Sculpt(S,Lane==Throat?Cut:Plans[Layout][Lane],Hand,Lane);
        if(Lane!=Throat||!Face.Far)Clad(S,Hull[Lane],Lane);
    }
    const FHull& Perch=Hull[Layout==3?2:1];
    Quartz(S,Hull[0],Hull[1]);
    Pine(S,Perch,Perch.Middle().X>Hull[0].Middle().X?1.0:-1.0);
    if(!Face.Far)Litter(S,Hull);
    for(int K=First;K<Out.P.Num();++K)
    {
        FSpot& At=Out.P[K];
        At.X=Rein(At.X,.47*Face.Width,.555*Face.Width);
        At.Y=Rein(At.Y,.47*Face.Height,.555*Face.Height);
        if(At.Z>0)At.Z=Rein(At.Z,64.0,81.5);
    }
}
}

void ShoalArt::TeaFace(Reef::FReefMesh& Out,const FRockFace& Face){TeaRock::Build(Out,Face);}
