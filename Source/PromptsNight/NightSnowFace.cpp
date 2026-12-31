#include "NightRockFace.h"

// Snowcap Ridge. Frost has wedged the blue granite open along its joints, dark columns stand behind
// it, melt has frozen in the cuts between and a single wind has laid all the snow. Every roll is a
// pure hash of the seed and a feature's own key, so the far pass drops detail without moving a form.
namespace ShoalArt::SnowRock
{
using FRim=TArray<FVector2D,TInlineAllocator<16>>;
using FRing=TArray<FVector,TInlineAllocator<32>>;
constexpr double Circle=6.283185307179586;
constexpr int Ceiling=1400; // triangles; optional close detail stops here

// Five compositions. Places and sizes are shares of the half width and half height, fronts are cm.
struct FBlock{double U,V,RU,RV,Lean,Front;int Cuts;};
struct FPipes{double U,V,Reach,Peak,Fan;int Count;};
struct FFall{double FootU,FootV,BrinkU,BrinkV,Girth;};
struct FPlan{FBlock Blocks[3];FPipes Pipes;FFall Fall;double HollowU,HollowV,HollowR;};
constexpr FPlan Plans[5]=
{
    {{{-.38,-.06,.48,.92,.42,47,2},{.60,-.62,.36,.36,-.30,38,1},{.42,.68,.20,.13,.15,31,0}},
     {.20,-.30,1.12,0,.16,6},{.10,-.98,.17,-.22,.13},.80,.60,.19}, // horn: a split tooth, a capstone left on falling columns
    {{{-.62,-.62,.36,.40,.20,48,2},{.76,.06,.26,.62,-.35,40,1},{.42,-.80,.27,.20,.10,31,0}},
     {-.52,-.42,1.36,.62,.20,9},{-.06,-.98,.02,-.34,.15},-.80,.40,.18}, // organ loft: a broken arch of columns
    {{{-.60,.06,.38,.80,.35,49,2},{.58,-.18,.37,.80,.40,42,2},{.02,.46,.22,.13,0,35,0}},
     {.32,.30,.60,.35,.12,5},{-.10,-.98,.04,.36,.15},-.62,-.90,.14}, // couloir: a chockstone over the fall
    {{{-.54,-.50,.44,.48,-.15,49,2},{.10,.10,.34,.42,.25,42,1},{.64,.54,.30,.34,.30,36,1}},
     {.28,-.96,.98,.75,-.14,6},{-.46,.02,-.56,.90,.17},.06,-.62,.12}, // stair: three masses climbing away
    {{{.08,.02,.46,.86,.75,50,3},{-.72,-.72,.26,.26,.10,33,1},{.74,-.72,.25,.26,.20,36,0}},
     {-.90,-.40,1.20,.20,-.26,6},{.38,-.98,.42,-.14,.11},.82,-.04,.17}, // sail: a fin thrown right over
};
// Snow over a ledge from heel to keel: way back, share of the stone's front, push past its lip.
constexpr double Drape[8][3]={{1.30,-.30,0},{1.02,.44,0},{.66,.92,.34},{.30,1,.88},
                              {0,1,1.08},{-.14,.97,.48},{-.27,.95,.74},{-.44,.50,-.30}};
constexpr int DrapeCols[3]={4,5,8};
constexpr int DrapePick[3][8]={{0,2,4,7,0,0,0,0},{0,2,3,4,7,0,0,0},{0,1,2,3,4,5,6,7}};
// Across and out: the front of a column between its buried flanks, then the flutes of a frozen fall.
constexpr double Arch[6][2]={{-.93,0},{-1,.34},{-.46,1},{.42,.93},{.98,.38},{.93,0}};
constexpr double Flute[7][2]={{-1,-1},{-.70,.55},{-.34,1},{.02,.70},{.36,1.08},{.72,.50},{1,-1}};

struct FPalette // only the last row, the ices, carries any glow
{
    Reef::C Granite[3]={Reef::Dye(0x7AA3D6,0.f),Reef::Dye(0x5480BC,0.f),Reef::Dye(0x6A7FC2,0.f)};
    Reef::C Spine[2]={Reef::Dye(0x2E3859,0.f),Reef::Dye(0x465889,0.f)};
    Reef::C Depth=Reef::Dye(0x0E1630,0.f),Edge=Reef::Dye(0xC4DCF4,0.f),Quartz=Reef::Dye(0xF0D9E4,0.f);
    Reef::C Lichen=Reef::Dye(0xD08A3A,0.f),Shadow=Reef::Dye(0x9CBDE9,0.f),Snow=Reef::Dye(0xDCEBFA,0.f),Powder=Reef::Dye(0xFBFDFF,0.f);
    Reef::C Frozen=Reef::Dye(0xD2F4FC,.03f),Ice=Reef::Dye(0x74CDEE,.05f),Blue=Reef::Dye(0x2B7FC6,.07f);
};
struct FStone{Reef::C Body;double Front;float Rough;};
struct FJoint{FVector2D From,To;double Front;};
struct FGrid
{
    int Cols;TArray<FVector> At;TArray<Reef::C> Tint;
    explicit FGrid(int Count):Cols(Count){}
    void Put(const FVector& Where,const Reef::C& Tone){At.Add(Where);Tint.Add(Tone);}
};

inline Reef::C Mix(const Reef::C& From,const Reef::C& To,double Share)
{
    const float T=static_cast<float>(FMath::Clamp(Share,0.0,1.0));
    return Reef::C(From.R+(To.R-From.R)*T,From.G+(To.G-From.G)*T,From.B+(To.B-From.B)*T,From.A+(To.A-From.A)*T);
}
inline double Ramp(double Low,double High,double At){const double T=FMath::Clamp((At-Low)/(High-Low),0.0,1.0);return T*T*(3-2*T);}

// One piece of granite: its outline on the slope, anticlockwise, and the plane of its front.
struct FShard
{
    FRim Rim;
    FVector2D Mid=FVector2D::ZeroVector,Least=FVector2D::ZeroVector,Most=FVector2D::ZeroVector;
    double Front=40,TiltX=0,TiltY=0,Area=0;
    int Key=0;bool Crown=false,Small=false;

    void Measure()
    {
        Least=Rim[0];Most=Rim[0];Mid=FVector2D::ZeroVector;Area=0;
        for(int K=0;K<Rim.Num();++K)
        {
            const FVector2D At=Rim[K];
            Least=FVector2D(FMath::Min(Least.X,At.X),FMath::Min(Least.Y,At.Y));
            Most=FVector2D(FMath::Max(Most.X,At.X),FMath::Max(Most.Y,At.Y));
            Mid+=At*(1.0/Rim.Num());Area+=(At^Rim[(K+1)%Rim.Num()])*.5;
        }
    }
    double Lift(double X,double Y) const{return Front+TiltX*(2*X-Least.X-Most.X)/(Most.X-Least.X)+TiltY*(2*Y-Least.Y-Most.Y)/(Most.Y-Least.Y);}
    // The outline's extent along one axis where it crosses At on the other.
    FVector2D Slice(int Axis,double At) const
    {
        FVector2D Reach(1e9,-1e9);
        for(int K=0;K<Rim.Num();++K)
        {
            const FVector2D A=Rim[K],B=Rim[(K+1)%Rim.Num()];
            if((A[Axis]<=At)==(B[Axis]<=At))continue;
            const double Hit=FMath::Lerp(A[1-Axis],B[1-Axis],(At-A[Axis])/(B[Axis]-A[Axis]));
            Reach=FVector2D(FMath::Min(Reach.X,Hit),FMath::Max(Reach.Y,Hit));
        }
        return Reach.X<Reach.Y?Reach:FVector2D(Mid[1-Axis],Mid[1-Axis]);
    }
    double Brow(double X) const{return Slice(0,X).Y;}
    FVector Seat(double Up,double Over) const // a place on the front, by shares of the way up and across
    {
        const double Y=FMath::Lerp(Least.Y,Most.Y,Up),X=FMath::Lerp(Slice(1,Y).X,Slice(1,Y).Y,Over);
        return FVector(X,Y,Lift(X,Y));
    }
    bool Holds(double X,double Y) const{const FVector2D Reach=Slice(0,X);return X>Least.X&&X<Most.X&&Y>Reach.X&&Y<Reach.Y;}
};

// Snow on one ledge: Along its lip from 0 to 1, Round it by row of Drape. Both ends close to a point in the stone.
struct FCornice
{
    const FShard* Shard=nullptr;
    double Left=0,Right=0,Depth=0,Over=0,Swing=0,Lee=0;
    FVector At(double Along,double Round) const
    {
        const double X=FMath::Lerp(Left,Right,Along),Top=Shard->Brow(X)-4,Stone=Shard->Lift(X,Top);
        const double Arc=FMath::Sqrt(FMath::Max(0.0,FMath::Sin(Along*Circle*.5)));
        const double Swell=Arc*(1+Lee*(Along-.5))*(1+.2*FMath::Sin(Along*8.5+Swing)),Full=FMath::Min(1.0,Swell*1.4);
        const int Low=FMath::Min(static_cast<int>(Round),6);
        const auto Blend=[Low,Round](int Axis){return FMath::Lerp(Drape[Low][Axis],Drape[Low+1][Axis],Round-Low);};
        return FVector(X,Top+Depth*Blend(0)*Swell,Stone*(.55+(Blend(1)-.55)*Full)+Over*Blend(2)*Swell);
    }
};

struct FCarver
{
    Reef::FReefMesh& Mesh;const FRockFace& Site;FPalette Ink;
    const double HalfX,HalfY,Side,Scale,Level,Rime,Phase;
    const FVector Down,Rise,Fore;
    const int Start;const bool Fine;
    TArray<FShard> Shards;TArray<FJoint> Joints;TArray<FCornice> Lips;TArray<FVector> Eaves;
    FCarver(Reef::FReefMesh& Target,const FRockFace& Face)
        :Mesh(Target),Site(Face),HalfX(Face.Width*.5),HalfY(Face.Height*.5),Side(Roll(1)<.5?-1.0:1.0),
         Scale(FMath::Clamp(FMath::Sqrt(Face.Width*Face.Height)/820.0,.72,1.3)),Level(FMath::Clamp(Face.Level,0.0,1.0)),
         Rime(.28*Level+.22*FMath::Clamp(Face.Altitude/240.0,0.0,1.0)),Phase(Roll(2)*Circle),
         Down(0.0,-FMath::Sin(Face.Slope*Circle/360.0),-FMath::Cos(Face.Slope*Circle/360.0)),Rise(-Down),
         Fore(Down^FVector(1,0,0)),Start(Target.I.Num()),Fine(!Face.Far){}

    double Roll(int Key) const
    {
        uint32 Bits=(Site.Seed^0x5EAF00D5u)*0x9E3779B1u+static_cast<uint32>(Key)*0x85EBCA6Bu;
        Bits=(Bits^(Bits>>15))*0x2C1B3C6Du;Bits=(Bits^(Bits>>12))*0x297A2D39u;
        return static_cast<double>((Bits^(Bits>>15))>>8)/16777216.0;
    }
    double Span(int Key,double Low,double High) const{return Low+(High-Low)*Roll(Key);}
    bool Room(int Cost) const{return (Mesh.I.Num()-Start)/3+Cost<=Ceiling;}

    // Ease back inside the permitted volume; a hard clamp would stack vertices on one plane.
    static double Ease(double At,double Soft,double Hard)
    {
        const double Past=FMath::Abs(At)-Soft,Slack=Hard-Soft;
        return Past<=0?At:(At<0?-1.0:1.0)*(Soft+Slack*Past/(Past+Slack));
    }
    FVector Fit(const FVector& At) const
    {
        return FVector(Ease(At.X,Site.Width*.485,Site.Width*.555),Ease(At.Y,Site.Height*.49,Site.Height*.555),At.Z>0?Ease(At.Z,58,80):Ease(At.Z,140,176));
    }
    double Clear(const FVector& At) const // height above the granite, or above the slope beside it
    {
        double Top=0;
        for(const FShard& Shard:Shards)if(Shard.Holds(At.X,At.Y))Top=FMath::Max(Top,Shard.Lift(At.X,At.Y)*.96);
        return At.Z-Top;
    }

    // One flat facet, anticlockwise from outside. Crust, hoar and dark go by place and run on across edges.
    void Rock(FVector A,FVector B,FVector D,const FStone& Stone,double Worn,int Key)
    {
        A=Fit(A);B=Fit(B);D=Fit(D);
        const FVector Cross=(B-A)^(D-A);
        const double Size=Cross.Size();if(Size<1)return;
        const FVector Normal=Cross/Size;
        const Reef::C Tone=Mix(Mix(Stone.Body,Ink.Depth,.26*Roll(Key)),Ink.Edge,Worn);
        const double Sky=Ramp(.60,.95,Normal|Rise);
        const int First=Mesh.P.Num();
        for(const FVector& At:{A,B,D})
        {
            const double Patch=.5+.5*FMath::Sin(At.X*.026+Phase)*FMath::Cos(At.Y*.019-Phase);
            Reef::C Skin=Mix(Tone,Ink.Lichen,(1-Level)*.6*Ramp(.80,.98,Patch));
            Skin=Mix(Skin,Ink.Snow,FMath::Max(Sky*(.45+.5*Patch),Rime*Ramp(.35,.9,1-Patch)));
            Mesh.Vertex(At,Normal,Reef::FPaint(Mix(Ink.Depth,Skin,.2+.8*Ramp(-8,Stone.Front*.75,At.Z)),Stone.Rough));
        }
        Mesh.Tri(First,First+2,First+1);
    }

    // Rock between two rings that run anticlockwise from outside, the lower or outer one first.
    void Band(const FRing& Low,const FRing& High,bool Closed,const FStone& Stone,double Worn,int Key)
    {
        const int Count=Low.Num();
        for(int K=0;K<(Closed?Count:Count-1);++K)
        {
            const int Next=(K+1)%Count;
            const bool Flip=Roll(Key+K+500000)<.5;
            Rock(Low[K],Low[Next],Flip?High[K]:High[Next],Stone,Worn,Key+K);
            Rock(Flip?Low[Next]:Low[K],High[Next],High[K],Stone,Worn,Key+K);
        }
    }

    // One smooth skin; columns crossed with rows face out. A row may close to a point. Loop welds the ends.
    void Sheet(const FGrid& Grid,float Rough,bool Loop)
    {
        const int First=Mesh.P.Num(),Cols=Grid.Cols;
        for(int K=0;K<Grid.At.Num();++K)Mesh.Vertex(Fit(Grid.At[K]),FVector::ZeroVector,Reef::FPaint(Grid.Tint[K],Rough));
        const auto Lay=[this](int A,int B,int D)
        {
            const FVector Cross=(Mesh.P[B]-Mesh.P[A])^(Mesh.P[D]-Mesh.P[A]);
            if(Cross.SizeSquared()<1)return;
            Mesh.Tri(A,D,B);
            Mesh.N[A]+=Cross;Mesh.N[B]+=Cross;Mesh.N[D]+=Cross;
        };
        for(int Row=First;Row+Cols<Mesh.P.Num();Row+=Cols)
            for(int K=Row;K+1<Row+Cols;++K){Lay(K,K+1,K+Cols+1);Lay(K,K+Cols+1,K+Cols);}
        if(Loop)for(int K=First;K<Mesh.P.Num();K+=Cols)Mesh.N[K]=Mesh.N[K+Cols-1]=Mesh.N[K]+Mesh.N[K+Cols-1];
        for(int K=First;K<Mesh.N.Num();++K)Mesh.N[K]=Mesh.N[K].IsNearlyZero()?FVector(0,0,1):Mesh.N[K].GetUnsafeNormal();
    }

    // A ridge through four places on a surface, keyed in well below it so that it can never float.
    template<class FPath>
    void Rib(const FPath& Path,double Wide,double Tall,double Keel,double Lean,const Reef::C& Low,const Reef::C& High,float Rough)
    {
        if(!Room(8))return;
        FGrid Grid(3);
        for(int K=0;K<4;++K)
        {
            const double Body=K==1?1.0:K==2?.8:0.0;
            const FVector Out=FVector(0.0,Lean*K,1.0).GetSafeNormal(),Base=Path(K)-Out*Keel;
            const FVector Flank=((Path(3)-Path(0))^Out).GetSafeNormal()*(Wide*Body);
            Grid.Put(Base-Flank,Low);Grid.Put(Base+Out*((Keel+Tall)*Body),High);Grid.Put(Base+Flank,Low);
        }
        Sheet(Grid,Rough,false);
    }

    // Hangs plumb from inside a lip, and gives up length where stone would swallow the tip.
    void Icicle(const FVector& Lip,double Long,double Stout)
    {
        for(int K=0;K<5&&Long>9&&Clear(Lip+Down*Long)<2;++K)Long*=.7;
        Long=FMath::Max(Long,8.0);
        const int Rows=Long>22?3:2; // the long ones get a waist
        if(!Room(Rows*10-15))return;
        const double Girth=FMath::Clamp(Long*.12*Stout,2.2,6.5);
        FGrid Grid(6);
        for(int Row=0;Row<Rows;++Row)for(int K=0;K<6;++K)
        {
            const bool Tip=Row==Rows-1;
            const double Angle=Circle*(K/5.0-.25),Thick=Row==0?Girth:Tip?0.0:Girth*.55; // seam to the stone
            const FVector Ring=(FVector(FMath::Cos(Angle),0.0,0.0)+Fore*FMath::Sin(Angle))*Thick;
            Grid.Put(Lip-Fore*(Girth*.9)+Down*(Row==0?-2.5:Tip?Long:Long*.4)+Ring,Row==0?Ink.Snow:Tip?Ink.Frozen:Ink.Ice);
        }
        Sheet(Grid,.14f,true);
    }

    // The part of an outline on one side of a joint. Scar collects where the joint crossed it.
    static FRim Keep(const FRim& Rim,const FVector2D& On,const FVector2D& Way,double Gap,FRim& Scar)
    {
        FRim Kept;
        for(int K=0;K<Rim.Num();++K)
        {
            const FVector2D A=Rim[K],B=Rim[(K+1)%Rim.Num()];
            const double PastA=((A-On)|Way)-Gap,PastB=((B-On)|Way)-Gap;
            if(PastA>=0)Kept.Add(A);
            if((PastA>=0)==(PastB>=0))continue;
            Scar.Add(A+(B-A)*(PastA/(PastA-PastB)));Kept.Add(Scar.Last());
        }
        return Kept;
    }

    // Rough out one mass, then part it: broad pieces on a steep joint, tall ones across into ledges.
    void Quarry(const FBlock& Block,bool Small)
    {
        const auto Settle=[this](FShard& Piece,int Index,double Front)
        {
            Piece.Key=1000+Index*500;Piece.Front=FMath::Clamp(Front,20.0,52.0);
            Piece.TiltX=Span(Piece.Key+4,-6,6);Piece.TiltY=Span(Piece.Key+5,-9,1);Piece.Measure();
        };
        const int First=Shards.Num(),Base=1000+First*500,Corners=Block.RV>.7?7:6;
        const double HomeX=(Side*Block.U+Span(Base+400,-.05,.05))*HalfX,HomeY=(Block.V+Span(Base+401,-.04,.04))*HalfY;
        const double Girth=Block.RU*HalfX*Span(Base+402,.9,1.1);
        FShard Whole;
        for(int K=0;K<Corners;++K) // the first corner is the summit, and the mass narrows towards it
        {
            const double Angle=Circle*(.25+(K+Span(Base+404+K,-.2,.2))/Corners),Climb=FMath::Sin(Angle);
            const double Reach=K==0?1.04:Span(Base+411+K,.86,1.06);
            Whole.Rim.Emplace(HomeX+(FMath::Cos(Angle)*Reach*(1-.28*Climb)+Side*Block.Lean*Climb)*Girth,HomeY+Climb*Reach*Block.RV*HalfY);
        }
        Settle(Whole,First,Block.Front+Span(Base+403,-5,6));Whole.Small=Small;Shards.Add(Whole);
        for(int Cut=0;Cut<Block.Cuts;++Cut)
        {
            int Pick=First,Dice=Base+420+Cut*8;
            for(int K=First+1;K<Shards.Num();++K)if(Shards[K].Area>Shards[Pick].Area)Pick=K;
            const FShard Old=Shards[Pick];
            const FVector2D Size=Old.Most-Old.Least;
            const bool Ledge=Size.Y>Size.X*2.1,Back=Ledge||Roll(Dice+6)<.5;
            const double Tilt=(Roll(Dice)<.5?-1.0:1.0)*(Ledge?Span(Dice+1,.16,.5):Span(Dice+1,.05,.24));
            const double Gap=Span(Dice+4,3,6.5)*Scale,Step=Span(Dice+5,9,18);
            const FVector2D Way=Ledge?FVector2D(FMath::Sin(Tilt),FMath::Cos(Tilt)):FVector2D(FMath::Cos(Tilt),FMath::Sin(Tilt));
            const FVector2D On=Old.Mid+FVector2D(Size.X*Span(Dice+2,-.16,.16),Size.Y*Span(Dice+3,-.10,.16));
            FShard Head,Foot;FRim Scar;
            Head.Rim=Keep(Old.Rim,On,Way,Gap,Scar);Foot.Rim=Keep(Old.Rim,On,-Way,Gap,Scar);
            if(Head.Rim.Num()<3||Foot.Rim.Num()<3||Scar.Num()!=4)continue;
            Settle(Head,Shards.Num(),Old.Front-(Back?Step:0.0));Settle(Foot,Pick,Old.Front-(Back?0.0:Step));
            Shards[Pick]=Foot;Shards.Add(Head);
            if(!Ledge)Joints.Add({Scar[0]-Way*Gap,Scar[1]-Way*Gap,FMath::Min(Head.Front,Foot.Front)}); // a ledge hides its own in snow
        }
        int Best=First;
        for(int K=First+1;K<Shards.Num();++K)if(Shards[K].Most.Y>Shards[Best].Most.Y)Best=K;
        Shards[Best].Crown=!Small;
    }

    // Root, waist and brow, then a front broken over a crooked ridge. The far pass loses only the chips.
    void Hew(const FShard& Shard)
    {
        const bool Chipped=Fine&&!Shard.Small;
        const int Corners=Shard.Rim.Num(),Count=Chipped?Corners*2:Corners,Peaks=Chipped?3:1,Hue=Shard.Key/500%3;
        const FStone Stone{Mix(Ink.Granite[Hue],Ink.Granite[(Hue+1)%3],Roll(Shard.Key)*.6),Shard.Front,.74f};
        FRing Root,Waist,Brow,Ridge;
        for(int K=0;K<Count;++K)
        {
            const bool Chip=Chipped&&K%2==1;
            const int Corner=Chipped?K/2:K,Dice=Shard.Key+10+Corner*16+(Chip?8:0);
            FVector2D At=Shard.Rim[Corner];
            const FVector2D Edge=Shard.Rim[(Corner+1)%Corners]-At,Inward(-Edge.Y,Edge.X);
            if(Chip)At+=Edge*Span(Dice,.34,.66)+Inward*(Span(Dice+1,-.3,1)*FMath::Min(.06,9/FMath::Max(Edge.Size(),1.0)));
            const FVector2D Away=At-Shard.Mid;
            const double Reach=FMath::Max(Away.Size(),1.0),Top=Shard.Lift(At.X,At.Y);
            const FVector2D Foot=At+Away*(Span(Dice+2,10,24)/Reach),Lip=At-Away*FMath::Min(Span(Dice+3,4,13)*Scale/Reach,.3);
            Root.Emplace(Foot.X,Foot.Y,-60-30*Roll(Dice+4));
            Waist.Emplace(At.X,At.Y,Top*Span(Dice+5,.36,.66));
            Brow.Emplace(Lip.X,Lip.Y,Top*.95+Span(Dice+6,-3,2));
        }
        Band(Root,Chipped?Waist:Brow,true,Stone,Chipped?.03:.10,Shard.Key+200);
        if(Chipped)Band(Waist,Brow,true,Stone,.26,Shard.Key+230); // the worn edge, bright with frost
        for(int K=0;K<Peaks;++K)
        {
            const int Dice=Shard.Key+270+K*3;
            const double Up=Peaks==1?.52:.22+.28*K+Span(Dice,-.05,.05),Proud=K%2==0?Span(Dice+2,3,9):Span(Dice+2,-6,0);
            Ridge.Add(Shard.Seat(Up,Span(Dice+1,.36,.64))+FVector(0.0,0.0,Proud));
        }
        const double Third=(Shard.Most.Y-Shard.Least.Y)/3;
        const auto Nearest=[&](int K){return FMath::Clamp(static_cast<int>(((Brow[K].Y+Brow[(K+1)%Count].Y)*.5-Shard.Least.Y)/Third),0,Peaks-1);};
        const auto Break=[&](const FVector& A,const FVector& B,const FVector& D,int Tone)
        {
            const bool Out=((B-A)^(D-A)).Z>0;Rock(A,Out?B:D,Out?D:B,Stone,.04,Shard.Key+260+Tone);
        };
        for(int K=0;K<Count;++K) // fan each edge to the peak at its height, and fill along the ridge where that changes
        {
            const int Next=(K+1)%Count,Mine=Nearest(K),Goal=Nearest(Next),Step=Goal>Mine?1:-1;
            Break(Brow[K],Brow[Next],Ridge[Mine],Mine);
            for(int J=Mine;J!=Goal;J+=Step)Break(Brow[Next],Ridge[J+Step],Ridge[J],J+4);
        }
    }

    // Dark columns shoulder to shoulder. Only their fronts are built, with the flanks run deep.
    void Colonnade(const FPipes& Row)
    {
        const double Girth=FMath::Clamp(Site.Width*.041,21.0,47.0);
        for(int K=0;K<Row.Count;++K)
        {
            const int Dice=20000+K*40;
            const double Share=(K+.5)/Row.Count,Radius=Girth*Span(Dice,.86,1.2),Crest=Span(Dice+1,28,49)+(K%2==0?4:-4);
            const double Long=Row.Reach*HalfY*(1-.72*FMath::Abs(Share-Row.Peak))*Span(Dice+2,.84,1.02),Loft=Span(Dice+9,9,15)*Scale;
            const double Angle=Side*Row.Fan*(2*Share-1)+Span(Dice+3,-.03,.03),Snap=FMath::Min(Span(Dice+4,8,26),Long*.16),Slant=Span(Dice+5,-13,13);
            const FVector Foot(Side*(Row.U*HalfX+K*Girth*1.56),(Row.V+Span(Dice+6,-.07,.07))*HalfY,0.0);
            const FVector Axis(FMath::Sin(Angle),FMath::Cos(Angle),0.0),Wide(FMath::Cos(Angle),-FMath::Sin(Angle),0.0);
            const FStone Stone{Mix(Ink.Spine[0],Ink.Spine[1],Roll(Dice+7)),Crest,.52f};
            // Stand is how proud the section is and Cut how far it follows the snapped top.
            const auto Section=[&](double Along,double Grow,double Stand,double Flank,double Cut)
            {
                FRing Ring;
                for(int J=0;J<6;J+=Fine?1:J==0?2:3) // far off, only the flanks and one edge between
                {
                    const double Out=Arch[J][0]+Span(Dice+10+J,-.07,.07),Up=Arch[J][1]*Span(Dice+20+J,.9,1.08);
                    Ring.Add(Foot+Axis*(Along-Cut*(Snap*Up+Slant*Out))+Wide*(Out*Grow*Radius)+FVector(0.0,0.0,J%5==0?Flank:Up*Crest*Stand));
                }
                return Ring;
            };
            FRing Low=Fine?Section(0,.8,-.6,-70,0):Section(Long*.07,1,.92,-70,0);
            const auto Raise=[&](const FRing& High){Band(Low,High,false,Stone,.06,Dice+30);Low=High;};
            if(!Fine)Rock(Low[0],Low[2],Low[1],Stone,0,Dice+38);
            if(Fine)Raise(Section(Long*Span(Dice+8,.10,.18),1,.92,-70,0));
            if(Fine&&K%2==1)Raise(Section(Long*Span(Dice+16,.42,.62),1.07,1.08,-70,0));
            Raise(Section(Long,.93,1,-70,1));
            const bool Bare=!Fine||Roll(Dice+36)>.3+.4*Level;
            if(Bare)for(int J=1;J+1<Low.Num();++J)Rock(Low[0],Low[J],Low[J+1],Stone,.3,Dice+37);
            if(Bare)continue;
            FGrid Grid(6); // powder, tucked in under the rim so that the cushion is closed from below
            for(const FVector& At:Section(Long-10,.86,.86,-14,1))Grid.Put(At,Ink.Shadow);
            for(const FVector& At:Section(Long-2,1.10,1.10,-14,1))Grid.Put(At,Ink.Snow);
            for(const FVector& At:Section(Long+Loft*.8,.74,.80,-14,.6))Grid.Put(At,Ink.Powder);
            for(int J=0;J<6;++J)Grid.Put(Foot+Axis*(Long+Loft)+FVector(0.0,0.0,Crest*.3),Ink.Powder);
            Sheet(Grid,.86f,false);
        }
    }

    // Melt that froze on its way down a cut, fluted along the fall and swollen in steps.
    void Runoff(const FFall& Fall)
    {
        const int Rows=Fine?7:3;
        const double Girth=Fall.Girth*HalfX,Drop=(Fall.BrinkV-Fall.FootV)*HalfY,Thick=Span(21000,17,26),Swing=Roll(21001)*Circle;
        FGrid Grid(Fine?7:3);
        for(int Row=0;Row<=Rows;++Row)for(int K=0;K<7;K+=Fine?1:3)
        {
            const double Climb=static_cast<double>(Row)/Rows,Ridge=Flute[K][1],Bulk=Thick*(!Fine?1.0:Row%2==1?1.2:.76);
            const double X=Side*FMath::Lerp(Fall.FootU,Fall.BrinkU,Climb)*HalfX+Girth*.35*FMath::Sin(Climb*4.2+Swing);
            const double Wide=Girth*(1.2-.5*Climb+.12*FMath::Sin(Climb*11+Swing)),Droop=Ridge*FMath::Min(Girth*.3,Drop/Rows*.45);
            const bool Sunk=Row%Rows==0||Ridge<0;
            Grid.Put(FVector(X+Flute[K][0]*Wide,Fall.FootV*HalfY+Drop*Climb-(Sunk?0.0:Droop),Sunk?-14.0:Bulk*Ridge),
                Ridge>.9?Ink.Frozen:Ridge>.6?Ink.Ice:Ink.Blue);
        }
        Sheet(Grid,.15f,false);
    }

    // A lobed outline, and a smooth dome over it: a lens of old ice, or snow banked by the wind.
    static FVector Lobe(double Angle,double Wide,double Tall,double Swing)
    {
        return FVector(FMath::Cos(Angle)*Wide,FMath::Sin(Angle)*Tall,0.0)*(1+.13*FMath::Sin(Angle*2+Swing)+.08*FMath::Sin(Angle*5-Swing));
    }
    void Dome(const FVector& Home,double Wide,double Tall,double Low,double High,double Lean,double Swing,const Reef::C (&Tints)[3],float Rough)
    {
        const int Sides=Fine?9:5;
        FGrid Grid(Sides+1);
        for(int Row=0;Row<3;Row+=Fine?1:2)for(int K=0;K<=Sides;++K)
            Grid.Put(Home+Lobe(Circle*(K%Sides)/Sides,Wide,Tall,Swing)*(1-Row*.5)+FVector(Lean*Row,0.0,Row==0?Low:Row==1?Low*.12+High*.88:High),Tints[Row]);
        Sheet(Grid,Rough,true);
    }

    // A frost-plucked socket, deepest under its upper lip, with ice left standing in the bottom.
    void Hollow(double U,double V,double R)
    {
        const int Sides=Fine?9:5;
        const double Wide=R*HalfX,Tall=FMath::Clamp(R*HalfY,Wide*.7,Wide*1.6);
        const FVector Home(Side*U*HalfX,V*HalfY,0.0);
        const FStone Outer{Mix(Ink.Granite[1],Ink.Spine[1],.4),36.0,.72f},Inner{Outer.Body,64.0,.6f};
        const Reef::C Cold[3]={Ink.Blue,Ink.Ice,Ink.Frozen};
        FRing Skirt,Crest,Throat;
        for(int K=0;K<Sides;++K)
        {
            const double Eave=FMath::Sin(Circle*K/Sides);
            const FVector Spoke=Lobe(Circle*K/Sides,Wide,Tall,Phase);
            Skirt.Add(Home+Spoke*Span(21100+K,1.36,1.55)+FVector(0,0,-48));
            Crest.Add(Home+Spoke*Span(21110+K,1.02,1.16)+FVector(0.0,0.0,28+12*Eave+Span(21120+K,-4,6)));
            Throat.Add(Home+Spoke*.86+FVector(0,0,9));
            if(Fine&&Eave>.6)Eaves.Add(FMath::Lerp(Crest[K],Throat[K],.35));
        }
        Band(Skirt,Crest,true,Outer,.16,21130);
        if(Fine)Band(Crest,Throat,true,Inner,0,21150);
        Dome(Home,Wide*.93,Tall*.93,7,17,0,Phase,Cold,.1f);
    }

    // A cornice over one shard: old blue snow below, fresh powder rolled out above it.
    void Blanket(const FShard& Shard)
    {
        const int Key=Shard.Key,Grade=!Fine?0:Shard.Crown?2:1;
        const double Inch=(Shard.Most.X-Shard.Least.X)*.04,Shoulder=FMath::Lerp(Shard.Least.Y,Shard.Most.Y,.58);
        FCornice Snow{&Shard,Shard.Least.X+Inch,Shard.Most.X-Inch,0,Span(Key+301,12,18)*(.8+.35*Level),Roll(Key+302)*Circle,Side*.36};
        for(int K=0;K<9&&Shard.Brow(Snow.Left)<Shoulder;++K)Snow.Left+=Inch;
        for(int K=0;K<9&&Shard.Brow(Snow.Right)<Shoulder;++K)Snow.Right-=Inch;
        const double Width=Snow.Right-Snow.Left;if(Width<34)return;
        Snow.Depth=FMath::Min(Span(Key+300,38,62)*Scale*(.75+.45*Level),Width*.46);
        const Reef::C Tints[8]={Ink.Snow,Ink.Powder,Ink.Powder,Ink.Powder,Ink.Powder,Ink.Shadow,Ink.Snow,Mix(Ink.Shadow,Ink.Blue,.55)};
        const int Rows=Grade==0?3:Grade==1?4:FMath::Clamp(static_cast<int>(Width/36+.5),4,7);
        FGrid Grid(DrapeCols[Grade]);
        for(int Row=0;Row<=Rows;++Row)for(int K=0;K<Grid.Cols;++K)
        {
            const int Pick=DrapePick[Grade][K];
            const double Along=(Row+(Row%Rows==0?0.0:Span(Key+303+Row,-.2,.2)))/Rows;
            Grid.Put(Snow.At(Along,Pick),Mix(Tints[Pick],Ink.Shadow,.28*Roll(Key+312+Row)));
        }
        Sheet(Grid,.86f,false);
        if(Grade==2)Lips.Add(Snow);
    }

    void Build()
    {
        const FPlan& Plan=Plans[static_cast<int>(Roll(3)*5)];
        const FFall& Fall=Plan.Fall;
        const Reef::C Fresh[3]={Ink.Shadow,Ink.Snow,Ink.Powder};
        for(const FBlock& Block:Plan.Blocks)Quarry(Block,false);
        if(Fine)for(int K=0;K<5-static_cast<int>(Level*3.5);++K) // thrown down by the frost, thickest at the foot
        {
            const double U=Span(21300+K,-.92,.92),V=Span(21310+K,-.98,-.6),Girth=Span(21320+K,16,36)*Scale;
            if(Clear(FVector(U*HalfX,V*HalfY,0.0))>=0)Quarry({Side*U,V,Girth/HalfX,Girth*.8/HalfY,0,12+Girth*.5,0},true);
        }
        for(const FShard& Shard:Shards)Hew(Shard);
        Colonnade(Plan.Pipes);Runoff(Fall);Hollow(Plan.HollowU,Plan.HollowV,Plan.HollowR);
        for(int K=0;K<(Level<.45?2:1);++K) // snow banked below the fall, and low down along the base as well
        {
            const double U=K==0?Fall.FootU-.05:Fall.FootU>.2?-.35:.45,V=K==0?Fall.FootV+.04:-.99,Wide=K==0?.30:.44;
            Dome(FVector(Side*U*HalfX,V*HalfY,0.0),Wide*HalfX,.1*HalfY,-14,Span(21200+K,20,30),Side*.04*HalfX,Roll(21210+K)*Circle,Fresh,.88f);
        }
        for(const FShard& Shard:Shards)if(Shard.Crown||(Fine&&!Shard.Small))Blanket(Shard);
        if(!Fine)return;
        // The rest is trimming, in order of worth, and every piece asks for room first.
        for(const FJoint& Joint:Joints) // ice still wedging the joints apart
            Rib([&](int K){return FVector(Joint.From+(Joint.To-Joint.From)*(.03+.313*K),0.0);},12*Scale,Joint.Front*.5,9,0,Ink.Blue,Ink.Frozen,.13f);
        for(const FCornice& Snow:Lips)
        {
            const int Key=Snow.Shard->Key,Drips=4+static_cast<int>(Roll(Key+354)*3),Combs=3+static_cast<int>(Level*2.9);
            const auto Crowd=[this](double Place){return .18+.64*(Side>0?Place*(2-Place):Place*Place);}; // to the lee
            for(int K=0;K<Drips;++K) // a few run long, most stay short
                Icicle(Snow.At(Crowd((K+Span(Key+355+K,.1,.9))/Drips),6),12+62*FMath::Square(Roll(Key+365+K))*Scale,Span(Key+375+K,.8,1.25));
            for(int K=0;K<Combs;++K) // the wind draws its combs slantwise back over the dome
                Rib([&](int J){return Snow.At(.26+.42*(K+Span(Key+330+K,.1,.9))/Combs+Side*Span(Key+336+K,.015,.035)*J,3.75-.83*J);},
                    Span(Key+342+K,4,7)*Scale,Span(Key+348+K,2.6,4.8),6,.28,Ink.Shadow,Ink.Powder,.86f);
        }
        for(int K=0;K<Eaves.Num();++K)Icicle(Eaves[K],Span(21400+K,16,44),.9);
        for(const FShard& Shard:Shards)if(!Shard.Small&&Roll(Shard.Key+322)<.6) // rose quartz, weathered proud
        {
            const double Begin=Span(Shard.Key+323,.2,.5),Climb=Span(Shard.Key+324,.02,.09);
            Rib([&](int K){return Shard.Seat(Begin+Climb*K,.16+.22*K)+FVector(0.0,0.0,1.5);},
                Span(Shard.Key+325,2.4,4.4),4.5,13,0,Mix(Ink.Quartz,Ink.Shadow,.5),Ink.Quartz,.34f);
        }
    }
};
}

void ShoalArt::SnowFace(Reef::FReefMesh& Out,const FRockFace& Face)
{
    SnowRock::FCarver(Out,Face).Build();
}
