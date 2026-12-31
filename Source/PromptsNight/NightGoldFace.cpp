#include "NightRockFace.h"

// Goldwind Downs. Bold chalk headlands stand clear of one another, with wind-cut clay, slate and
// a dark flint fin in the clefts. Every measure is a named roll of the seed, never the next one
// off a stream, so the distant pass lands on the very same headlands with fewer corners.
namespace ShoalArt::GoldRock
{
enum class EStone:uint8{Chalk,Clay,Flint};
// Each mass is nine lines across by nine up, and the outermost lines are always underground.
constexpr double SideAt[9]={-1.,-.955,-.82,-.49,-.03,.41,.78,.95,1.};
constexpr double ArchAt[9]={-1.,-.30,.42,.86,1.,.88,.47,-.26,-1.};
constexpr double RiseAt[9]={0.,.035,.13,.30,.48,.67,.86,.955,1.};
constexpr double SwellAt[9]={-1.,-.20,.68,.95,.84,1.,.84,.16,-1.};
constexpr double LooseAt[9]={0.,.012,.04,.09,.10,.09,.04,.012,0.};

// Prow, chine, slump, stair and cove. Each has three headlands and a chalk outlier, then the clay
// and the fin that stand in a cleft left open between them. Foot x y, head x y and half width are
// shares of the face, and after them come the front in cm, the keel and the tilt.
constexpr double Plans[5][6][8]=
{
    {{-.20,-.47,-.08,.46,.200,54.,.42,.16},{.30,-.47,.27,.04,.165,42.,-.40,-.22},{.34,.06,.28,.44,.140,32.,.30,-.18},
     {-.40,-.48,-.39,-.14,.100,32.,-.30,.25},{.06,-.50,.10,.30,.110,20.,.10,0.},{.09,-.24,.115,.49,.050,48.,.20,.10}},
    {{-.30,-.48,-.25,.46,.185,53.,.46,-.20},{.25,-.47,.33,.24,.170,46.,-.46,.24},{.13,.16,.08,.48,.180,32.,-.20,.20},
     {.02,-.49,0.,-.27,.095,38.,.25,-.20},{0.,-.40,.02,.20,.130,20.,0.,0.},{.10,-.36,-.04,.24,.045,46.,-.20,.10}},
    {{-.14,-.48,-.06,-.06,.280,52.,-.36,.14},{.26,-.12,.20,.47,.185,38.,.34,-.16},{-.31,.04,-.21,.40,.150,48.,.40,.42},
     {.37,-.48,.34,-.20,.110,38.,-.20,-.25},{-.02,-.08,-.02,.36,.110,22.,0.,0.},{.24,-.47,.16,-.02,.046,46.,.20,-.10}},
    {{-.09,-.46,-.06,.16,.150,54.,-.34,.20},{-.385,-.48,-.36,-.12,.125,44.,.36,-.20},{.27,-.30,.285,.47,.165,48.,.40,-.18},
     {.36,-.49,.35,-.26,.115,34.,-.20,.22},{.08,-.50,.06,0.,.120,22.,0.,0.},{-.22,-.16,-.17,.44,.048,46.,.10,.20}},
    {{-.02,-.24,.02,.30,.200,28.,.16,.06},{-.38,-.48,-.31,.40,.135,55.,.40,.24},{.10,.24,.06,.48,.230,46.,-.30,.16},
     {.35,-.47,.37,.08,.140,48.,-.42,-.24},{.02,-.50,0.,-.26,.170,22.,.10,0.},{.19,-.40,.25,.30,.042,46.,0.,-.10}}
};

static double Roll(uint32 Seed,int Key)
{
    uint32 H=(Seed^0x60D1D0A5u)*0x9E3779B1u+static_cast<uint32>(Key)*0x85EBCA6Bu;
    H^=H>>15;H*=0x2C1B3C6Du;H^=H>>12;H*=0x297A2D39u;H^=H>>15;
    return static_cast<double>(H)/4294967296.;
}
static double Span(uint32 Seed,int Key,double Lo,double Hi){return Lo+(Hi-Lo)*Roll(Seed,Key);}
static FLinearColor Tint(uint32 Hex){return Reef::Dye(Hex,0.f);}
static FLinearColor Mix(const FLinearColor& A,const FLinearColor& B,double Amount)
{
    const float K=static_cast<float>(FMath::Clamp(Amount,0.,1.));
    return FLinearColor(A.R+(B.R-A.R)*K,A.G+(B.G-A.G)*K,A.B+(B.B-A.B)*K,0.f);
}
// One unit spoke of a wheel that turns on Axis.
static FVector Spoke(const FVector& Axis,double Turn)
{
    FVector Ax,By;
    Axis.FindBestAxisVectors(Ax,By);
    return Ax*FMath::Cos(Turn)+By*FMath::Sin(Turn);
}

struct FCorner{FVector P,N;FLinearColor Hue;};
struct FSpot{FVector P,N;};
// Soft is the share of the corner normals in the shading, and the rest is the flat of the break.
// The corner normals also settle which way a triangle faces, whatever order it is given in.
static void Facet(Reef::FReefMesh& Out,const FCorner& A,const FCorner& B,const FCorner& D,float Rough,double Soft)
{
    FVector Flat=(B.P-A.P)^(D.P-A.P);
    if(Flat.SizeSquared()<.01)return;
    const bool Turned=(Flat|(A.N+B.N+D.N))<0.;
    Flat=(Turned?-Flat:Flat).GetSafeNormal();
    const int K=Out.P.Num();
    for(const FCorner* Corner:{&A,&B,&D})
        Out.Vertex(Corner->P,(Corner->N*Soft+Flat*(1.-Soft)).GetSafeNormal(1.e-8,Flat),Reef::FPaint(Corner->Hue,Rough));
    Out.Tri(K,K+(Turned?1:2),K+(Turned?2:1));
}
static void Patch(Reef::FReefMesh& Out,const FCorner& A,const FCorner& B,const FCorner& D,const FCorner& E,float Rough,double Soft)
{
    const bool Short=FVector::DistSquared(A.P,D.P)<FVector::DistSquared(B.P,E.P);
    Facet(Out,A,B,Short?D:E,Rough,Soft);
    Facet(Out,Short?A:B,D,E,Rough,Soft);
}
struct FScene
{
    FVector Up;
    double Wide,Tall,Crest,Toe,Salt,Bed;
    uint32 Seed;
    bool Far;
    // Nothing leaves the ground set aside for this face, or stands out past 80.
    FVector Keep(const FVector& P,double Inset=0.) const
    {
        const double X=.55*Wide-Inset,Y=.55*Tall-Inset;
        return FVector(FMath::Clamp(P.X,-X,X),FMath::Clamp(P.Y,-Y,Y),FMath::Min(P.Z,80.-Inset));
    }
};
struct FMass
{
    FVector2D Foot,Head;
    double Half=0.,Front=0.,Keel=0.,Tilt=0.,Bury=0.;
    EStone Stone=EStone::Chalk;
    int Ledge=0;
    uint32 Seed=0;
    TArray<int> Row,Col;
    TArray<FCorner> Node;
    const FCorner& At(int R,int Q) const{return Node[R*Col.Num()+Q];}
    // Up the lines to the widest clean stone away from the ledge, where fossils show best.
    double Calm() const{return Ledge==3?4.6:(Ledge==4?4.75:3.);}
    // Cells fold along the diagonal that stands proud. Whatever is set on the stone afterwards
    // reads the same fold, so it meets the surface that is really there.
    bool Proud(int R,int Q) const{return At(R,Q).P.Z+At(R+1,Q+1).P.Z>At(R,Q+1).P.Z+At(R+1,Q).P.Z;}
    const FCorner& Cut(int R,int Q,int Part,int K) const
    {
        static constexpr int Fold[2][2][3]={{{0,1,3},{1,2,3}},{{0,1,2},{0,2,3}}};
        const int Which=Fold[Proud(R,Q)?1:0][Part][K];
        return At(R+(Which>1?1:0),Q+((Which==1 || Which==2)?1:0));
    }
    // The stone at a place given in lines across and lines up, each from 0 to 8.
    FSpot On(double U,double T) const
    {
        int Q=0,R=0;
        while(Q+2<Col.Num() && U>=Col[Q+1])++Q;
        while(R+2<Row.Num() && T>=Row[R+1])++R;
        const double X=FMath::Clamp((U-Col[Q])/(Col[Q+1]-Col[Q]),0.,1.);
        const double Y=FMath::Clamp((T-Row[R])/(Row[R+1]-Row[R]),0.,1.);
        const FVector &A=At(R,Q).P,&B=At(R,Q+1).P,&D=At(R+1,Q+1).P,&E=At(R+1,Q).P;
        const bool Long=Proud(R,Q);
        if(Long && X>=Y)return FSpot{A+(B-A)*X+(D-B)*Y,((B-A)^(D-A)).GetSafeNormal()};
        if(Long)return FSpot{A+(E-A)*Y+(D-E)*X,((D-A)^(E-A)).GetSafeNormal()};
        if(X+Y<=1.)return FSpot{A+(B-A)*X+(E-A)*Y,((B-A)^(E-A)).GetSafeNormal()};
        return FSpot{D+(E-D)*(1.-X)+(B-D)*(1.-Y),((D-B)^(E-B)).GetSafeNormal()};
    }
    // P moved straight in or out onto this stone, then by Lift. Past the stone it only takes Lift.
    FVector Settle(const FVector& P,const FVector& Lift) const
    {
        double Best=-1.e6;
        for(int R=0;R+1<Row.Num();++R)for(int Q=0;Q+1<Col.Num();++Q)
        {
            if(P.X<FMath::Min(At(R,Q).P.X,At(R+1,Q).P.X) || P.X>FMath::Max(At(R,Q+1).P.X,At(R+1,Q+1).P.X))continue;
            for(int Part=0;Part<2;++Part)
            {
                const FVector &A=Cut(R,Q,Part,0).P,&B=Cut(R,Q,Part,1).P,&D=Cut(R,Q,Part,2).P;
                const double Area=((B-A)^(D-A)).Z;
                if(FMath::Abs(Area)<1.)continue;
                const double S=((P-A)^(D-A)).Z/Area,T=((B-A)^(P-A)).Z/Area;
                if(S>=0. && T>=0. && S+T<=1.)Best=FMath::Max(Best,A.Z+(B.Z-A.Z)*S+(D.Z-A.Z)*T);
            }
        }
        return FVector(P.X,P.Y,Best>-1.e5?Best:P.Z)+Lift;
    }
    // How far a point sits in the lee of this mass, from 0 in the open to .7 hard against it.
    double Crowd(const FVector& P) const
    {
        const double T=FMath::Clamp((P.Y-Foot.Y)/(Head.Y-Foot.Y),0.,1.);
        const double Off=(FMath::Abs(P.X-FMath::Lerp(Foot.X,Head.X,T))+FMath::Abs(P.Y-FMath::Lerp(Foot.Y,Head.Y,T)))/Half;
        return .7*FMath::Clamp((1.42-Off)/.42,0.,1.)*FMath::Clamp((Front-P.Z)/42.,0.,1.);
    }
};

static FVector Shape(const FScene& S,const FMass& M,int R,int Q)
{
    const auto Stray=[&M](int Key){return Span(M.Seed,Key,-1.,1.);};
    const double Long=M.Head.Y-M.Foot.Y,Across=SideAt[Q];
    // One hard bed juts over the soft marl below it, about 26 cm apart however tall the mass is.
    const bool Lip=R==M.Ledge,Notch=R==M.Ledge-1;
    const int Twin=Lip?R-1:R,Id=Twin*16+Q;
    const double T=RiseAt[Twin]+(Lip?FMath::Clamp(26./Long,.02,.055):0.);
    const double Girth=1.05+.10*S.Toe-(.20+.12*S.Toe)*T+.10*Stray(20+Twin);
    FVector P;
    P.X=FMath::Lerp(M.Foot.X,M.Head.X,T)+.16*M.Half*Stray(30)*FMath::Sin(UE_DOUBLE_PI*T)
        +M.Half*Girth*(Across+.5*M.Keel*(1.-Across*Across)+LooseAt[Q]*Stray(100+Id));
    P.Y=FMath::Lerp(M.Foot.Y,M.Head.Y,T)+M.Tilt*Across*FMath::Min(M.Half,.35*Long)*(.35+.65*T)
        +Long*(.5*LooseAt[Twin]*Stray(300+Id)-.10*T*FMath::Square(Across-M.Keel)+.07*(1.-T)*FMath::Square(Across+M.Keel));
    P.Z=-M.Bury*(.85+.15*Stray(500+Id));
    if(R==0 || R==8 || Q==0 || Q==8)return P;
    // Rain has cut a gully beside the ridge, and higher up it may step one line further out.
    const int Step=(R>3 && Roll(M.Seed,31)<.6)?1:0;
    const double Gully=(R<6 && Q==(M.Keel>0.?5+Step:3-Step))?Span(M.Seed,32,.20,.46):0.;
    const double Arch=ArchAt[Q]-Gully,Swell=SwellAt[R]+.06*Stray(40+R)+(Lip?.05:0.)-(Notch?Span(M.Seed,33,.20,.36):0.);
    P.Z=M.Front*(.45*Arch*Swell+.55*FMath::Min(Arch,Swell))+Stray(700+R*16+Q)*(1.5+.09*M.Front);
    if(P.Z>46.)P.Z=46.+(P.Z-46.)*.5;
    return P;
}

static FMass Raise(const FScene& S,const double (&Plan)[8],int Index,double Hand)
{
    FMass M;
    M.Seed=S.Seed+static_cast<uint32>(Index+1)*7919u;
    const auto Stray=[&M](int Key,double Reach){return Span(M.Seed,Key,-Reach,Reach);};
    M.Stone=Index==5?EStone::Flint:(Index==4?EStone::Clay:EStone::Chalk);
    M.Foot=FVector2D((Plan[0]*Hand+Stray(1,.014))*S.Wide,(Plan[1]+Stray(2,.014))*S.Tall);
    M.Head=FVector2D((Plan[2]*Hand+Stray(3,.018))*S.Wide,(Plan[3]+Stray(4,.018))*S.Tall);
    M.Half=Plan[4]*S.Wide*(1.+Stray(5,.08));M.Front=Plan[5]*(1.+Stray(6,.07));
    M.Keel=Plan[6]*Hand+Stray(7,.12);M.Tilt=Plan[7]*Hand+Stray(8,.06);
    M.Bury=Span(M.Seed,9,118.,165.);M.Ledge=3+static_cast<int>(3.*Roll(M.Seed,10));
    // Close up a headland keeps all 81 corners and a small mass 49. Far off they keep 25 and 20.
    const bool Major=Index<3;
    for(int I=0;I<9;++I)
    {
        const bool Even=I%2==0;
        if(S.Far?(Even && (Major || I!=4)):(Major || (I!=3 && I!=5)))M.Row.Add(I);
        if(S.Far?Even:(Major || (I!=1 && I!=7)))M.Col.Add(I);
    }
    for(const int R:M.Row)for(const int Q:M.Col)
        M.Node.Add(FCorner{S.Keep(Shape(S,M,R,Q)),FVector::ZeroVector,FLinearColor::Black});
    return M;
}

static void Colour(const FScene& S,TArray<FMass>& Masses)
{
    const auto Shelf=[](const FVector& P){return FVector(P.X,P.Y,FMath::Max(P.Z,-12.));};
    for(FMass& M:Masses)for(int R=0;R<M.Row.Num();++R)for(int Q=0;Q<M.Col.Num();++Q)
    {
        FCorner& Here=M.Node[R*M.Col.Num()+Q];
        const FVector &West=M.At(R,FMath::Max(Q-1,0)).P,&East=M.At(R,FMath::Min(Q+1,M.Col.Num()-1)).P;
        const FVector &South=M.At(FMath::Max(R-1,0),Q).P,&North=M.At(FMath::Min(R+1,M.Row.Num()-1),Q).P;
        Here.N=((East-West)^(North-South)).GetSafeNormal();
        // Edges that stand proud are rubbed pale. Hollows, roots and the joins between masses go dark.
        const FVector Mean=(Shelf(West)+Shelf(East)+Shelf(South)+Shelf(North))*.25;
        const double Worn=FMath::Clamp(((Shelf(Here.P)-Mean)|Here.N)/(S.Far?26.:13.),-1.,1.);
        const double Sky=Here.N|S.Up,Height=(Here.P|S.Up)+S.Bed;
        double Dark=FMath::Max(FMath::Clamp((10.-Here.P.Z)/34.,0.,.75),-.45*Worn);
        for(const FMass& Other:Masses)if(&Other!=&M)Dark=FMath::Max(Dark,Other.Crowd(Here.P));
        const int Bed=M.Row[R],Line=M.Col[Q];
        FLinearColor Hue=Mix(Tint(0xDCCBAA),Tint(0xFCF5E4),.55+.45*Worn+.22*Sky+.20*S.Crest);
        if(M.Stone==EStone::Chalk)
        {
            // Honey beds lie at true height above the sea, so neighbouring faces share the same ones.
            Hue=Mix(Hue,Tint(0xE0B373),.42*FMath::SmoothStep(.30,.95,FMath::Sin(Height*.0173)));
            if(Bed==M.Ledge-1)Hue=Mix(Hue,Tint(0xC08A55),.34);
            if(Bed>5)Hue=Mix(Hue,Tint(Bed==6?0xC79E68:0x7F9440),Bed==6?.26:.80);
            if(Bed<3)Hue=Mix(Hue,Tint(0x8F9A78),.40*FMath::Max(S.Toe,S.Salt));
            if(Roll(M.Seed,900+Bed*16+Line)>.6)Hue=Mix(Hue,Tint(0xD8B03E),.50*FMath::SmoothStep(.20,.70,Sky));
        }
        else if(M.Stone==EStone::Clay)
            Hue=Mix(Mix(Tint(0xAE5A36),Tint(0xE9AE6E),.50+.50*Worn+.20*Sky),Tint(0x8A4330),.45*FMath::SmoothStep(.20,.90,FMath::Sin(Height*.045)));
        else Hue=Mix(Mix(Tint(0x2A3547),Tint(0x8C9DB4),.30+.60*Worn+.12*Sky),Tint(0xE0D8C8),(Line<3 || Line>5)?.62:0.);
        Here.Hue=Mix(Hue,Tint(M.Stone==EStone::Chalk?0x6B6480:(M.Stone==EStone::Clay?0x4E2C33:0x1C2130)),Dark);
    }
}

static void Carve(Reef::FReefMesh& Out,const FMass& M)
{
    const float Rough=M.Stone==EStone::Flint?.31f:(M.Stone==EStone::Clay?.90f:.80f);
    const double Soft=M.Stone==EStone::Flint?.22:(M.Stone==EStone::Clay?.70:.42);
    for(int R=0;R+1<M.Row.Num();++R)for(int Q=0;Q+1<M.Col.Num();++Q)for(int Part=0;Part<2;++Part)
    {
        const double Grain=Span(M.Seed,1100+M.Row[R]*32+M.Col[Q]*2+Part,0.,.09);
        FCorner Chip[3]={M.Cut(R,Q,Part,0),M.Cut(R,Q,Part,1),M.Cut(R,Q,Part,2)};
        for(FCorner& Corner:Chip)Corner.Hue=Mix(Corner.Hue,FLinearColor::Black,Grain);
        Facet(Out,Chip[0],Chip[1],Chip[2],Rough,Soft);
    }
}

// A three sided blade from A to B, widest at Belly of the way along and a point at either end.
// With Belly at zero the foot is open, so it has to start inside whatever it grows from.
static void Blade(Reef::FReefMesh& Out,const FVector& A,const FVector& B,double Belly,double Radius,uint32 Low,uint32 High,float Rough)
{
    FCorner Ring[3];
    for(int K=0;K<3;++K)
    {
        const FVector Ray=Spoke((B-A).GetSafeNormal(),K*UE_DOUBLE_PI*2./3.);
        Ring[K]=FCorner{FMath::Lerp(A,B,Belly)+Ray*Radius,Ray,Mix(Tint(Low),Tint(High),Belly)};
    }
    for(int K=0;K<3;++K)
    {
        const FCorner &P=Ring[K],&Q=Ring[(K+1)%3];
        Facet(Out,P,Q,FCorner{B,P.N+Q.N,Tint(High)},Rough,.5);
        if(Belly>0.)Facet(Out,P,Q,FCorner{A,P.N+Q.N,Tint(Low)},Rough,.5);
    }
}

// Long grass spilling off a lip and streaming down the wind, a bare root, and two nodding oats.
static void Tuft(Reef::FReefMesh& Out,const FScene& S,const FVector& Root,uint32 Seed)
{
    for(int I=0;I<4;++I)
    {
        const bool Bare=I==3;
        const double Fall=Span(Seed,I,.10,.95);
        const FVector Way=(FVector(Span(Seed,30+I,.05,.95),0.,.85-.45*Fall)-S.Up*Fall).GetSafeNormal();
        const FVector From=Root+FVector(Span(Seed,20+I,-4.,4.),0.,0.),Tip=S.Keep(From+Way*Span(Seed,10+I,15.,29.));
        Blade(Out,From,Tip,0.,Bare?1.1:1.7,Bare?0x5A3A26:0x9A9A38,Bare?0x8F6642:0xF0CE62,.78f);
    }
    for(int I=0;I<2;++I)
    {
        const FVector Way=(S.Up*.9+FVector(Span(Seed,40+I,.15,.70),0.,Span(Seed,50+I,.15,.60))).GetSafeNormal();
        const FVector Tip=S.Keep(Root+Way*Span(Seed,60+I,24.,38.),14.),Stem=(Tip-Root).GetSafeNormal();
        const FVector Nod=(FVector(.8,0.,.25)-S.Up*Span(Seed,70+I,.15,.60)).GetSafeNormal();
        Blade(Out,Root,Tip,0.,1.,0xA79A3F,0xE9C25A,.75f);
        Blade(Out,Tip-Stem*3.,Tip+Nod*Span(Seed,80+I,10.,13.5),.45,2.4,0xCF9330,0xFFE08A,.6f);
    }
}

// A small sunflower. The front and back of its seven petals make one closed star round a domed eye.
static void Bloom(Reef::FReefMesh& Out,const FScene& S,const FVector& Root,uint32 Seed)
{
    const double Size=Span(Seed,1,7.5,10.5);
    const FVector Grow=(S.Up*.9+FVector(Span(Seed,2,0.,.4),0.,.4)).GetSafeNormal();
    const FVector Neck=S.Keep(Root+Grow*Span(Seed,3,20.,30.),12.),Joint=FMath::Lerp(Root,Neck,.5);
    const FVector Gaze=(FVector(Span(Seed,4,-.1,.45),0.,.8)+S.Up*.4).GetSafeNormal();
    Blade(Out,Root,Neck,0.,1.4,0x4F7A2C,0x86A63E,.7f);
    Blade(Out,Joint,Joint+FVector(Roll(Seed,5)<.5?-9.:9.,0.,4.5),.45,2.2,0x4F7A2C,0x9DBB48,.7f);
    const auto Fan=[&](double Lift,uint32 Core,int Sides,double Reach,double Fork,uint32 Tip,uint32 Notch)
    {
        const FVector Facing=Lift<0.?-Gaze:Gaze;
        const auto Rim=[&](int I)
        {
            const bool Long=I%2==0;
            const FVector Ray=Spoke(Gaze,I*UE_DOUBLE_PI*2./Sides);
            return FCorner{Neck+Ray*(Size*(Long?Reach:Fork))-Gaze*(Long?.8:0.),Facing+Ray*.3,Tint(Long?Tip:Notch)};
        };
        for(int K=0;K<Sides;++K)Facet(Out,FCorner{Neck+Gaze*Lift,Facing,Tint(Core)},Rim(K),Rim(K+1),.6f,.35);
    };
    Fan(1.5,0xF08A17,14,1.,.6,0xFFD93F,0xF7A81C);
    Fan(-4.2,0x4F7A2C,14,1.,.6,0xD9A62B,0x86962F);
    Fan(3.2,0x9A5B24,6,.46,.46,0x4A2814,0x4A2814);
}

// Torn sod over the shoulder of a mass, from From to To across it. Each station runs from the
// ground behind, over the crown and out to a ragged lip, then back into the chalk as bare soil.
static void Turf(Reef::FReefMesh& Out,const FScene& S,const FMass& M,double From,double To,int Tufts,int Blooms)
{
    const int Steps=S.Far?4:7;
    const FVector Z(0.,0.,1.);
    const double Phase=Span(M.Seed,1400,0.,6.28),Deep=FMath::Lerp(9.,13.,S.Crest);
    const double Per=1./FMath::Max(75.,FVector::Dist(M.On(4.,5.).P,M.On(4.,6.).P));
    FCorner Sod[8][4];
    for(int I=0;I<=Steps;++I)
    {
        const double U=FMath::Lerp(From,To,static_cast<double>(I)/Steps);
        const double Rag=.5+.29*FMath::Sin(U*2.3+Phase)+.21*FMath::Sin(U*5.3+2.*Phase);
        const double Fat=(I==0 || I==Steps)?-5.:Deep*(.62+.66*Rag);
        const FSpot Hem=M.On(U,6.-(16.+46.*Rag)*Per);
        const FVector Crown=M.On(U,6.92).P+S.Up*Fat+Z*(.25*Fat),Lip=M.On(U,6.-(3.+9.*Rag)*Per).P+S.Up*(.3*Fat)+Z*(.95*Fat);
        Sod[I][0]=FCorner{S.Keep(M.On(U,7.2).P-S.Up*6.),S.Up,Tint(0x55702F)};
        Sod[I][1]=FCorner{S.Keep(Crown),S.Up*.9+Z*.3,Mix(Tint(0x6E9436),Tint(0xB7BC46),Rag)};
        Sod[I][2]=FCorner{S.Keep(Lip),S.Up*.45+Z*.85,Mix(Tint(0x9DB140),Tint(0xEBCB58),.25+.75*Rag)};
        Sod[I][3]=FCorner{Hem.P-Hem.N*5.,S.Up*-.6+Z*.7,Tint(0x563826)};
    }
    // From far off the strip behind the crown is out of sight, and the chalk is closed under it.
    for(int I=0;I<Steps;++I)for(int K=S.Far?1:0;K<3;++K)
        Patch(Out,Sod[I][K],Sod[I+1][K],Sod[I+1][K+1],Sod[I][K+1],.86f,.5);
    if(S.Far)return;
    for(int I=0;I<Tufts+Blooms;++I)
    {
        const bool Oats=I<Tufts;
        const double T=Steps*(.16+.68*((Oats?I:I-Tufts)+Span(M.Seed,1420+I,.1,.9))/(Oats?Tufts:Blooms));
        const int Q=static_cast<int>(T);
        const FVector Lip=FMath::Lerp(Sod[Q][2].P,Sod[Q+1][2].P,T-Q),Crown=FMath::Lerp(Sod[Q][1].P,Sod[Q+1][1].P,T-Q);
        const uint32 Own=M.Seed+static_cast<uint32>(I)*271u+31u;
        if(Oats)Tuft(Out,S,Lip-Z*5.,Own);
        else Bloom(Out,S,FMath::Lerp(Crown,Lip,.35)-(S.Up+Z)*3.,Own);
    }
}

// Flint grows as a knotted bar along one bed, dark glass with a chalky rind where it is rooted.
static void Seam(Reef::FReefMesh& Out,const FMass& M,double From,double To,double Level)
{
    FCorner Bar[8][3];
    for(int I=0;I<8;++I)
    {
        const bool End=I==0 || I==7,Knot=I%2==1;
        const FSpot Seat=M.On(FMath::Lerp(From,To,I/7.),Level+Span(M.Seed,1440+I,-.1,.1));
        const double Girth=End?3.:Span(M.Seed,1450+I,.7,1.3)*(Knot?11.:6.5);
        const FVector Climb=(Seat.N^FVector(1.,0.,0.)).GetSafeNormal(),Root=Seat.P-Seat.N*4.;
        Bar[I][0]=FCorner{Root-Climb*Girth,Seat.N*.5-Climb,Tint(0xE2DACA)};
        Bar[I][1]=FCorner{Seat.P+Climb*(.15*Girth)+Seat.N*(End?-3.:.62*Girth),Seat.N,Tint(Knot?0x3A475C:0x232C3B)};
        Bar[I][2]=FCorner{Root+Climb*Girth,Seat.N*.5+Climb,Tint(0xD3CBBB)};
    }
    for(int I=0;I<7;++I)for(int K=0;K<2;++K)
        Patch(Out,Bar[I][K],Bar[I+1][K],Bar[I+1][K+1],Bar[I][K+1],.29f,.45);
}

// A giant ammonite, nearly two ribbed turns winding in. Every corner settles onto the stone before
// it is raised, so the coil follows the headland and both its rims stay rooted.
static void Ammonite(Reef::FReefMesh& Out,const FMass& M,const FSpot& Seat,double Radius)
{
    constexpr int Steps=20;
    const double Hand=Roll(M.Seed,1470)<.5?-1.:1.,First=Span(M.Seed,1471,0.,6.28);
    const auto Ray=[&](double Along){return Spoke(Seat.N,First+Hand*.59*Along);};
    FCorner Coil[Steps+1][3];
    for(int I=0;I<=Steps;++I)
    {
        const bool Rib=I%2==1;
        const FVector Way=Ray(I);
        const double Size=Radius*FMath::Exp(-.084*I);
        Coil[I][0]=FCorner{M.Settle(Seat.P+Way*(Size*(Rib?1.03:.96)),Seat.N*-3.),Seat.N*.5+Way,Tint(0x8A6546)};
        Coil[I][1]=FCorner{M.Settle(Seat.P+Way*(Size*.71),Seat.N*(Size*(Rib?.25:.15))),Seat.N,Tint(Rib?0xF2D39A:0xBD8B4B)};
        Coil[I][2]=FCorner{M.Settle(Seat.P+Way*(Size*.42),Seat.N*-1.),Seat.N*.6-Way,Tint(0x6E4F3A)};
    }
    for(int I=0;I<Steps;++I)for(int K=0;K<2;++K)
        Patch(Out,Coil[I][K],Coil[I+1][K],Coil[I+1][K+1],Coil[I][K+1],.44f,.5);
    // One break closes the mouth of the shell and another closes its heart.
    for(const int I:{0,Steps})
    {
        FCorner End[3]={Coil[I][0],Coil[I][1],Coil[I][2]};
        for(FCorner& Corner:End)Corner.N=(Ray(I+(I==0?-.3:.3))-Ray(I)).GetSafeNormal();
        Facet(Out,End[0],End[1],End[2],.5f,0.);
    }
}

// A fan shell hinged at its heel, with the rim pressed into the stone.
static void Scallop(Reef::FReefMesh& Out,const FMass& M,const FSpot& Seat,double Size,double Spin)
{
    constexpr int Ribs=6;
    const FCorner Hinge{M.Settle(Seat.P-Spoke(Seat.N,Spin)*(.55*Size),Seat.N*-.8),Seat.N,Tint(0x9C6E48)};
    FCorner Fan[Ribs+1][2];
    for(int I=0;I<=Ribs;++I)
    {
        const bool Edge=I==0 || I==Ribs,Rib=I%2==1;
        const FVector Way=Spoke(Seat.N,Spin+2.3*(static_cast<double>(I)/Ribs-.5)),Dome=Seat.N*(Edge?-1.2:(Rib?.30:.19)*Size);
        Fan[I][0]=FCorner{M.Settle(Hinge.P+Way*(.64*Size),Dome),Seat.N,Tint(Rib?0xF7DDB0:0xCE9A66)};
        Fan[I][1]=FCorner{M.Settle(Hinge.P+Way*(Size*(Rib?1.07:.95)),Seat.N*-2.6),Seat.N*.5+Way,Tint(Rib?0xE7B98A:0xA87450)};
    }
    for(int I=0;I<Ribs;++I)
    {
        Facet(Out,Hinge,Fan[I][0],Fan[I+1][0],.46f,.45);
        Patch(Out,Fan[I][0],Fan[I][1],Fan[I+1][1],Fan[I+1][0],.46f,.45);
    }
}

// A five sided block, from the ring that is rooted to the ring that shows.
static void Block(Reef::FReefMesh& Out,const FCorner (&Low)[5],const FCorner (&Top)[5],float Rough,bool Both)
{
    for(int K=0;K<5;++K)Patch(Out,Low[K],Low[(K+1)%5],Top[(K+1)%5],Top[K],Rough,.2);
    for(int K=1;K<4;++K)
    {
        Facet(Out,Top[0],Top[K],Top[K+1],Rough,.2);
        if(Both)Facet(Out,Low[0],Low[K],Low[K+1],Rough,.2);
    }
}
// A split leaf of slate standing out of the clay, stained at the foot and bright at the broken tip.
static void Shard(Reef::FReefMesh& Out,const FScene& S,const FVector& Root,const FVector& Way,const FVector& Flat,double Long,double Wide,uint32 Seed)
{
    static constexpr double Break[5][2]={{-.50,-.42},{.46,-.42},{.54,.40},{.12,1.},{-.42,.66}};
    const FVector Cross=(Way^Flat)*(Roll(Seed,50)<.5?-1.:1.),Slab=Flat*Span(Seed,51,1.9,3.4);
    const FLinearColor Blue=Mix(Tint(0x56657F),Tint(0x8C99AD),Roll(Seed,52));
    FCorner Back[5],Fore[5];
    for(int K=0;K<5;++K)
    {
        const double X=Break[K][0]+Span(Seed,60+K,-.09,.09),Y=Break[K][1]-.10*Roll(Seed,70+K);
        const FVector P=S.Keep(Root+Cross*(X*Wide)+Way*(Y*Long),4.),Ray=(Cross*X+Way*(Y-.3)).GetSafeNormal();
        Fore[K]=FCorner{P+Slab,Ray+Flat,K<2?Tint(0xA8623C):Mix(Blue,Tint(0xC3CCD8),K==3?.5:.1)};
        Back[K]=FCorner{P-Slab,Ray-Flat,Mix(Blue,Tint(0x2F384B),.6)};
    }
    Block(Out,Back,Fore,.42f,true);
}

static void Chunk(Reef::FReefMesh& Out,const FScene& S,const FMass& M,const FSpot& Seat,double Size,uint32 Seed,uint32 Pale,uint32 Deep,float Rough)
{
    const FVector Slip=Spoke(Seat.N,Span(Seed,11,0.,6.28))*(.22*Size);
    FCorner Low[5],Top[5];
    for(int K=0;K<5;++K)
    {
        const FVector Ray=Spoke(Seat.N,(K+Span(Seed,20+K,-.28,.28))*UE_DOUBLE_PI*.4);
        const FVector Rim=Seat.P+Ray*(Size*Span(Seed,30+K,.85,1.25)),Crown=Seat.P+Slip+Ray*(Size*Span(Seed,40+K,.50,.78));
        Low[K]=FCorner{S.Keep(M.Settle(Rim,Seat.N*(-.45*Size))),Ray,Tint(Deep)};
        Top[K]=FCorner{S.Keep(Crown+Seat.N*(Size*Span(Seed,50+K,.32,.62))),Ray+Seat.N,Tint(Pale)};
    }
    Block(Out,Low,Top,Rough,false);
}

static void Dress(Reef::FReefMesh& Out,const FScene& S,const TArray<FMass>& Masses)
{
    const bool High=S.Crest>.5,Low=S.Toe>.5;
    for(int I=0;I<4;++I)
    {
        const FMass& M=Masses[I];
        const double From=Span(M.Seed,1412,1.9,3.2);
        if(!S.Far && I<3)Seam(Out,M,From,From+Span(M.Seed,1413,2.2,3.),M.Ledge-.9);
        // At the talus one cap has gone with the slide. The outlier wears sod only near the crest,
        // and from far off the green already painted on its shoulder stands in for it.
        if((I==1 && Low) || (I==3 && (!High || S.Far)))continue;
        Turf(Out,S,M,Span(M.Seed,1410,1.75,2.7),Span(M.Seed,1411,5.3,6.25),I==3?1:2,I==0?(High?2:1):((I==2 && !Low)?1:0));
    }
    if(S.Far)return;
    // Two faces in three show an ammonite on the broad side of the first headland, and the rest a
    // bed of scallops. The other two headlands always carry one shell and one belemnite.
    const FMass &Hero=Masses[0],&Clay=Masses[4];
    const bool Coiled=Roll(S.Seed,5)<.68;
    if(Coiled)Ammonite(Out,Hero,Hero.On(Hero.Keel>0.?3.1:4.9,Hero.Calm()),FMath::Min3(.15*(Hero.Head.Y-Hero.Foot.Y),.36*Hero.Half,58.));
    for(int I=Coiled?5:0;I<7;++I)
    {
        const FMass& M=Masses[I<5?0:I-4];
        const double U=I<5?2.55+.72*I+Span(S.Seed,20+I,-.2,.2):Span(S.Seed,20+I,2.8,5.2);
        const FSpot Seat=M.On(U,M.Calm()+Span(S.Seed,30+I,-.4,.4));
        Scallop(Out,M,Seat,Span(S.Seed,40+I,10.,19.),Span(S.Seed,50+I,0.,6.28));
        if(I<5)continue;
        const FVector Lie=Spoke(Seat.N,Span(S.Seed,60+I,0.,6.28)),Heel=M.Settle(Seat.P+Lie*30.,FVector::ZeroVector);
        Blade(Out,Heel-Lie*8.,Heel+Lie*9.+Seat.N*1.5,.3,2.6,0x8C5A36,0xE8BE86,.4f);
    }
    const double Dip=Span(S.Seed,8,-.55,.55),Scale=FMath::Min(1.,Clay.Half/80.);
    const int Slates=Low?6:(High?2:4),Rubble=Low?9:(High?3:5);
    for(int I=0;I<Slates;++I)
    {
        const uint32 Own=Clay.Seed+static_cast<uint32>(I)*131u+17u;
        const FSpot Seat=Clay.On(Span(Own,1,2.6,5.4),FMath::Lerp(1.9,5.2,(I+Roll(Own,2))/Slates));
        const FVector Way=(S.Up*.85+FVector(Dip+Span(Own,3,-.16,.16),0.,.42)).GetSafeNormal(),Side(Dip<0.?.55:-.55,0.,.8);
        Shard(Out,S,Seat.P-Seat.N*6.,Way,(Side-Way*(Side|Way)).GetSafeNormal(),Scale*Span(Own,4,30.,66.),Scale*Span(Own,5,18.,34.),Own);
    }
    for(int I=0;I<Rubble;++I)
    {
        const FMass& M=Masses[I%4];
        const uint32 Own=M.Seed+static_cast<uint32>(I)*977u+5u;
        const bool Dark=Roll(Own,9)<.28;
        const FSpot Seat=M.On(Span(Own,1,2.2,5.8),I%3==2?M.Ledge+.2:Span(Own,2,1.7,2.6));
        Chunk(Out,S,M,Seat,Span(Own,3,8.,15.)*(Dark?.7:1.+.6*S.Toe),Own,Dark?0x64758C:0xF3E8CF,Dark?0x252D3B:0xAE9F88,Dark?.30f:.82f);
    }
}
}

void ShoalArt::GoldFace(Reef::FReefMesh& Out,const FRockFace& Face)
{
    const double Pitch=FMath::DegreesToRadians(Face.Slope),Level=FMath::Clamp(Face.Level,0.,1.);
    GoldRock::FScene S;
    S.Up=FVector(0.,FMath::Sin(Pitch),FMath::Cos(Pitch));
    S.Wide=Face.Width;S.Tall=Face.Height;S.Seed=Face.Seed;S.Far=Face.Far;
    S.Crest=FMath::SmoothStep(.45,.92,Level);S.Toe=1.-FMath::SmoothStep(.06,.38,Level);
    S.Salt=1.-FMath::Clamp(Face.Altitude/55.,0.,1.);S.Bed=Face.Altitude*100.;
    const int Plan=static_cast<int>(5.*GoldRock::Roll(Face.Seed,1));
    const double Hand=GoldRock::Roll(Face.Seed,2)<.5?-1.:1.;
    TArray<GoldRock::FMass> Masses;
    for(int I=0;I<6;++I)Masses.Add(GoldRock::Raise(S,GoldRock::Plans[Plan][I],I,Hand));
    GoldRock::Colour(S,Masses);
    for(const GoldRock::FMass& M:Masses)GoldRock::Carve(Out,M);
    GoldRock::Dress(Out,S,Masses);
}
