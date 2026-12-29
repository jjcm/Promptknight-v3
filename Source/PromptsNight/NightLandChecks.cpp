#include "NightLandChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightAtlas.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightLandscape.h"
#include "NightRules.h"
#include "Wardrobe.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

namespace NightChecks::LandSurvey
{
using V=FVector;
using V2=FVector2D;

// One node per terrain cell, 3.75 m across and split into two triangles.
constexpr int Columns=NightReach::Grid,Total=Columns*Columns;
constexpr double Gauge=NightReach::Pitch;
// Four ways on. The other four are the same links seen from the far end.
constexpr int Ways[]={1,Columns,Columns+1,Columns-1};
// The body this survey measures for. Contract() holds the fighter to it.
constexpr double Girth=38.,Tall=176.,StepUp=43.;
// Points on a rival, standing and crouched, above the ground.
constexpr double HeadUp=140.,ChestUp=90.,DuckHead=100.,DuckChest=58.;
// Dry routes stay above the first. Anyone can wade to the second, which is
// still short of the depth where the sea begins to hurt.
constexpr double Dry=5.,Wade=60.;
// Room a planned route keeps from solids, and from the rim of firm ground.
constexpr double Berth=70.,Shoulder=45.;
constexpr double Ranges[]={2000.,4000.,7500.,14000.,25000.};
constexpr int Bands=UE_ARRAY_COUNT(Ranges);
// Recorded when nothing within twenty metres breaks a line of fire.
constexpr double Nowhere=2800.;

// Where the brief puts each named place, and the flat radius of the villages.
struct FAnchor {double X,Y,Flatten;};
constexpr FAnchor Anchors[]={{0,0,1250},{-64700,60300,1190},{-106000,-47200,1240},{-21600,-111000,1450},{89200,-77400,1270},
    {119000,26000,1280},{46700,106000,1300},{-42300,124000,870},{-115000,29500,0},{62800,46700,0}};
constexpr int Named=UE_ARRAY_COUNT(Anchors),Villages=8;

static FString Tag(const TCHAR* Kind,int I){return FString::Printf(TEXT("%s%02d"),Kind,I);}
// The named place whose streets reach this point, if any.
static int PlaceAt(V2 P)
{
    const auto& Places=ANightIsland::Places();
    for(int T=0;T<Named;++T)if((P-Places[T].At).SizeSquared()<FMath::Square(Places[T].Flatten+600.))return T;
    return INDEX_NONE;
}

struct FReport
{
    FString Rows=TEXT("section,id,place,metric,value,unit,limit,status,x,y,z\n");
    FString Finds=TEXT("kind,rank,place,x,y,z,square_m,detail\n");
    FString Courses=TEXT("route,leg,x,y,z,metres,run_s,sprint_s\n");
    FString Spots,Plots,Solids;
    int Passed=0,Failed=0,Found=0;

    void Row(const TCHAR* Section,const FString& Id,const TCHAR* Metric,double Value,const TCHAR* Unit,
             const TCHAR* Limit,const TCHAR* Status,const TOptional<V>& At)
    {
        const FString Name=At?ANightIsland::NameAt(*At):FString(TEXT("Lantern Shoals"));
        Rows.Appendf(TEXT("%s,%s,%s,%s,%.4f,%s,%s,%s,"),Section,*Id,*Name,Metric,Value,Unit,Limit,Status);
        if(At)Rows.Appendf(TEXT("%.1f,%.1f,%.1f\n"),At->X,At->Y,At->Z);
        else Rows+=TEXT(",,\n");
    }
    void Note(const TCHAR* Section,const FString& Id,const TCHAR* Metric,double Value,const TCHAR* Unit,
              const TOptional<V>& At=TOptional<V>())
    {
        Row(Section,Id,Metric,Value,Unit,TEXT(""),TEXT("info"),At);
    }
    // Tenth, middle and ninetieth percentile. Gives back the middle one.
    double Deciles(const TCHAR* Section,const FString& Id,const TCHAR* Metric,TArray<float> Data,const TCHAR* Unit)
    {
        if(Data.IsEmpty())return -1.;
        Data.Sort();
        for(int Rank:{10,50,90})
            Note(Section,Id,*FString::Printf(TEXT("%s_p%d"),Metric,Rank),Data[Rank*(Data.Num()-1)/100],Unit);
        return Data[(Data.Num()-1)/2];
    }
    bool Expect(bool Good,const TCHAR* Section,const FString& Id,const TCHAR* Metric,double Value,const TCHAR* Unit,
                const TCHAR* Limit,const TOptional<V>& At=TOptional<V>())
    {
        ++(Good?Passed:Failed);
        Row(Section,Id,Metric,Value,Unit,Limit,Good?TEXT("pass"):TEXT("fail"),At);
        if(!Good)
        {
            const V Here=At?*At:V::ZeroVector;
            UE_LOG(LogTemp,Error,TEXT("Landscape %s %s failed. %s is %.2f %s, limit %s, at %.0f %.0f %.0f"),
                Section,*Id,Metric,Value,Unit,Limit,Here.X,Here.Y,Here.Z);
        }
        return Good;
    }
    // Somewhere to go and look. The worst two of a kind reach the log.
    void Find(const TCHAR* Kind,int Rank,V At,double Area,const FString& Detail)
    {
        const FString Name=ANightIsland::NameAt(At);
        Finds.Appendf(TEXT("%s,%d,%s,%.1f,%.1f,%.1f,%.2f,%s\n"),Kind,Rank,*Name,At.X,At.Y,At.Z,Area,*Detail);
        ++Found;
        if(Rank<3)UE_LOG(LogTemp,Display,TEXT("Landscape look %s %d, %s at %.0f %.0f %.0f, %.0f sq m, %s"),
            Kind,Rank,*Name,At.X,At.Y,At.Z,Area,*Detail);
    }
    bool Save(const FString& Label) const
    {
        bool Ok=true;
        auto Put=[&](const TCHAR* Name,const FString& Text)
        {
            Ok&=FFileHelper::SaveStringToFile(Text,*(FPaths::ProjectSavedDir()/(Label+TEXT("-")+Name+TEXT(".csv"))),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        };
        Put(TEXT("metrics"),Rows);
        Put(TEXT("findings"),Finds);
        Put(TEXT("courses"),Courses);
        Put(TEXT("spots"),Spots);
        Put(TEXT("plots"),Plots);
        Put(TEXT("solids"),Solids);
        return Ok;
    }
};

struct FPatch
{
    TArray<int> Cells;
    int Middle=0;
};

// Touching samples of a raster make one patch, largest first and ties in order.
// The middle is always a member, since the average of a ring is not.
static TArray<FPatch> Patches(const TArray<int>& Samples,int Row,int Stride=1)
{
    TSet<int> Loose;
    Loose.Append(Samples);
    TArray<FPatch> Out;
    for(int Seed:Samples)
    {
        if(Loose.Remove(Seed)==0)continue;
        FPatch& Patch=Out.AddDefaulted_GetRef();
        Patch.Cells.Add(Seed);
        V2 Centre=V2::ZeroVector;
        for(int K=0;K<Patch.Cells.Num();++K)
        {
            const int Here=Patch.Cells[K];
            Centre+=V2(Here%Row,Here/Row);
            for(int DY=-1;DY<=1;++DY)for(int DX=-1;DX<=1;++DX)
            {
                const int Next=Here+Stride*(DY*Row+DX);
                if(Loose.Remove(Next)>0)Patch.Cells.Add(Next);
            }
        }
        Centre/=double(Patch.Cells.Num());
        double Closest=DBL_MAX;
        for(int Member:Patch.Cells)
        {
            const double D=(V2(Member%Row,Member/Row)-Centre).SizeSquared();
            if(D<Closest){Closest=D;Patch.Middle=Member;}
        }
    }
    Out.StableSort([](const FPatch& A,const FPatch& B){return A.Cells.Num()>B.Cells.Num();});
    return Out;
}

static uint64 Digest(FStringView Text)
{
    uint64 Sum=0xcbf29ce484222325ull;
    for(TCHAR Letter:Text)Sum=(Sum^uint64(Letter))*0x100000001b3ull;
    return Sum;
}

// Cuts the next piece off the front of a text.
static FStringView Cut(FStringView& Rest,TCHAR Mark)
{
    int32 End=INDEX_NONE;
    if(!Rest.FindChar(Mark,End))
    {
        const FStringView Last=Rest;
        Rest=FStringView();
        return Last;
    }
    const FStringView Piece=Rest.Left(End);
    Rest=Rest.RightChop(End+1);
    return Piece;
}

// Rows agree when each field does, give or take two counts in the last printed
// decimal. Another processor may round there. Whole numbers have to be equal.
static bool Agrees(FStringView A,FStringView B)
{
    while(!A.IsEmpty() || !B.IsEmpty())
    {
        const FStringView Mine=Cut(A,TEXT(',')),Other=Cut(B,TEXT(','));
        if(Mine.Equals(Other,ESearchCase::CaseSensitive))continue;
        int32 Point=INDEX_NONE,Twin=INDEX_NONE;
        if(!Mine.FindChar(TEXT('.'),Point) || !Other.FindChar(TEXT('.'),Twin) || Mine.Len()-Point!=Other.Len()-Twin)return false;
        const double Slack=2.5*FMath::Pow(10.,double(Point+1-Mine.Len()));
        if(FMath::Abs(FCString::Atod(*FString(Mine))-FCString::Atod(*FString(Other)))>Slack)return false;
    }
    return true;
}

struct FDrift
{
    bool Found=false;
    FString Detail;
    TOptional<V> At;
};

// Order matters, because panels travel over the network by number. One more
// house renumbers everything behind it though, so the shapes are also counted
// without their numbers, to tell a new wall from a new order.
static FDrift Compare(FStringView Ours,FStringView Theirs)
{
    FDrift Out;
    if(Ours.Equals(Theirs,ESearchCase::CaseSensitive))return Out;
    TMap<uint64,int> Shapes;
    auto Count=[&Shapes](FStringView Row,int Sign)
    {
        if(Row.IsEmpty())return;
        const uint64 Kind=Digest(Cut(Row,TEXT(',')));
        Cut(Row,TEXT(','));
        Cut(Row,TEXT(','));
        Shapes.FindOrAdd(Kind*31+Digest(Row))+=Sign;
    };
    for(int Line=1;!Ours.IsEmpty() || !Theirs.IsEmpty();++Line)
    {
        const FStringView Mine=Cut(Ours,TEXT('\n')),Other=Cut(Theirs,TEXT('\n'));
        if(!Out.Found)
        {
            if(Agrees(Mine,Other))continue;
            Out.Found=true;
            Out.Detail=FString::Printf(TEXT("Line %d reads [%s] here and [%s] there"),Line,*FString(Mine),*FString(Other));
            FStringView Rest=Mine.IsEmpty()?Other:Mine;
            for(int K=0;K<3;++K)Cut(Rest,TEXT(','));
            V Where=V::ZeroVector;
            for(int K=0;K<3;++K)Where[K]=FCString::Atod(*FString(Cut(Rest,TEXT(','))));
            Out.At=Where;
        }
        Count(Mine,1);
        Count(Other,-1);
    }
    if(!Out.Found)return Out;
    int Here=0,There=0;
    for(const auto& Shape:Shapes)
    {
        if(Shape.Value>0)Here+=Shape.Value;
        else There-=Shape.Value;
    }
    Out.Detail+=FString::Printf(TEXT(". %d shapes only here, %d only there"),Here,There);
    return Out;
}

static double Crc(const TArray<int>& List)
{
    return FCrc::MemCrc32(List.GetData(),int32(List.Num()*sizeof(int)));
}

// All that blocks or holds loot, as the server and each client must have it. No
// mode, time, label, art or damage, so equal islands give equal files.
static FString Manifest(const TArray<FNightBlock>& Blocks,const FNightArchitecture& Houses,
                        const TArray<FNightPassage>& Doors,const TArray<V>& Caches)
{
    FString Out;
    Out.Reserve(150*(Blocks.Num()+Houses.Panels.Num()+Houses.Rooms.Num()+Houses.Walks.Num()+Doors.Num()+Caches.Num()+1100));
    Out+=TEXT("kind,index,panel,x,y,z,ax,ay,az,bx,by,bz,w\n");
    auto Add=[&Out](const TCHAR* Kind,int I,int Panel,V At,V A,V B,double W)
    {
        Out.Appendf(TEXT("%s,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.6f,%.6f,%.6f,%.6f\n"),Kind,I,Panel,
            At.X,At.Y,At.Z,A.X,A.Y,A.Z,B.X,B.Y,B.Z,W);
    };
    const auto& Lots=NightReach::Lots();
    for(int I=0;I<Lots.Num();++I)
        Add(TEXT("lot"),I,Lots[I].Kind,Lots[I].Origin,V(Lots[I].Radius,Lots[I].Edition,0.),V(Lots[I].Yaw,0.,0.),0.);
    for(int I=0;I<Blocks.Num();++I)
    {
        const FQuat& Q=Blocks[I].Rotation;
        Add(TEXT("block"),I,Blocks[I].Panel,Blocks[I].Center,Blocks[I].Extent,V(Q.X,Q.Y,Q.Z),Q.W);
    }
    for(int I=0;I<Houses.Panels.Num();++I)
    {
        const FNightPanel& Panel=Houses.Panels[I];
        const bool Solid=!Panel.Boxes.IsEmpty() && Blocks.IsValidIndex(Panel.Boxes[0]);
        Add(TEXT("panel"),I,int(Panel.Type),Solid?Blocks[Panel.Boxes[0]].Center:V::ZeroVector,
            V(Panel.Strength,Panel.Boxes.Num(),Panel.Supports.Num()),V(Crc(Panel.Boxes),Crc(Panel.Supports),Crc(Panel.Dependents)),0.);
    }
    for(int I=0;I<Doors.Num();++I)Add(TEXT("door"),I,INDEX_NONE,Doors[I].Center,Doors[I].Item,Doors[I].Forward,Doors[I].Half);
    for(int I=0;I<Caches.Num();++I)Add(TEXT("cache"),I,INDEX_NONE,Caches[I],V::ZeroVector,V::ZeroVector,0.);
    for(int I=0;I<Houses.Rooms.Num();++I)
    {
        const FQuat& Q=Houses.Rooms[I].Facing;
        Add(TEXT("room"),I,Houses.Rooms[I].Floor,Houses.Rooms[I].Foot,V::ZeroVector,V(Q.X,Q.Y,Q.Z),Q.W);
    }
    for(int I=0;I<Houses.Walks.Num();++I)
    {
        const TArray<V>& Walk=Houses.Walks[I];
        double Length=0.;
        for(int K=1;K<Walk.Num();++K)Length+=(Walk[K]-Walk[K-1]).Size();
        const V Start=Walk.IsEmpty()?V::ZeroVector:Walk[0],End=Walk.IsEmpty()?V::ZeroVector:Walk.Last();
        Add(TEXT("walk"),I,Walk.Num(),Start,End,V::ZeroVector,Length);
    }
    return Out;
}

// A planned box as three slabs. From+Way*T is inside while it lies between all
// six faces. Pad widens the box sideways only, as the girth of a body does.
struct FSolid
{
    V Centre,Half,Axis[3];
    double Lean[3],X0,X1,Y0,Y1;

    explicit FSolid(const FNightBlock& B)
        :Centre(B.Center),Half(B.Extent),Axis{B.Rotation.GetAxisX(),B.Rotation.GetAxisY(),B.Rotation.GetAxisZ()}
    {
        V Span=V::ZeroVector;
        for(int K=0;K<3;++K)
        {
            Span+=Axis[K].GetAbs()*Half[K];
            Lean[K]=FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Axis[K].Z)));
        }
        X0=Centre.X-Span.X;X1=Centre.X+Span.X;
        Y0=Centre.Y-Span.Y;Y1=Centre.Y+Span.Y;
    }
    bool Around(V P,double Pad) const {return P.X>X0-Pad && P.X<X1+Pad && P.Y>Y0-Pad && P.Y<Y1+Pad;}
    bool Clip(V From,V Way,double Pad,double& In,double& Out) const
    {
        const V Arm=From-Centre;
        for(int K=0;K<3;++K)
        {
            const double Wall=Half[K]+Pad*Lean[K],At=Arm|Axis[K],Rate=Way|Axis[K];
            if(FMath::Abs(Rate)<1e-9)
            {
                if(FMath::Abs(At)>=Wall)return false;
                continue;
            }
            const double A=(-Wall-At)/Rate,B=(Wall-At)/Rate;
            In=FMath::Max(In,FMath::Min(A,B));
            Out=FMath::Min(Out,FMath::Max(A,B));
            if(In>=Out)return false;
        }
        return true;
    }
};

// Every box, filed under each 7.5 m bucket within Reach of it. One bucket then
// answers any question about a point, as long as its pad stays below Reach.
struct FSolids
{
    static constexpr int Rows=Columns/2;
    static constexpr double Reach=150.;
    TArray<FSolid> Boxes;
    TArray<int> First,Filed;

    static int Line(double A){return FMath::Clamp(FMath::FloorToInt32((A+NightReach::Half)/(2.*Gauge)),0,Rows-1);}
    static int Bucket(V P){return Line(P.Y)*Rows+Line(P.X);}
    explicit FSolids(const TArray<FNightBlock>& Plan)
    {
        Boxes.Reserve(Plan.Num());
        for(const auto& B:Plan)Boxes.Emplace(B);
        auto File=[](const FSolid& B,auto&& Visit)
        {
            for(int Y=Line(B.Y0-Reach);Y<=Line(B.Y1+Reach);++Y)
                for(int X=Line(B.X0-Reach);X<=Line(B.X1+Reach);++X)Visit(Y*Rows+X);
        };
        First.SetNumZeroed(Rows*Rows+1);
        for(const auto& B:Boxes)File(B,[this](int K){++First[K+1];});
        for(int K=0;K<Rows*Rows;++K)First[K+1]+=First[K];
        Filed.SetNumUninitialized(First.Last());
        TArray<int> Next=First;
        for(int I=0;I<Boxes.Num();++I)File(Boxes[I],[this,&Next,I](int K){Filed[Next[K]++]=I;});
    }
    // Asks each box in a bucket until one says yes.
    template<class F> bool Any(int K,F&& Test) const
    {
        for(int J=First[K];J<First[K+1];++J)if(Test(Filed[J]))return true;
        return false;
    }
    // Whether a body Pad wide, from Low to High above its foot, meets a solid.
    bool Meets(V Foot,double Pad,double Low,double High) const
    {
        return Any(Bucket(Foot),[&](int I)
        {
            double In=Low,Out=High;
            return Boxes[I].Around(Foot,Pad) && Boxes[I].Clip(Foot,V::UpVector,Pad,In,Out);
        });
    }
    // The highest surface on a plumb line, or the given ground.
    double Top(V Foot) const
    {
        double Best=0.;
        Any(Bucket(Foot),[&](int I)
        {
            double In=-1e6,Out=1e6;
            if(Boxes[I].Around(Foot,0.) && Boxes[I].Clip(Foot,V::UpVector,0.,In,Out))Best=FMath::Max(Best,Out);
            return false;
        });
        return Foot.Z+Best;
    }
    bool Cuts(V A,V B) const
    {
        // Wherever a box is hit, some step lies within Reach of that point, so
        // the box is filed under the bucket of that step.
        const V Way=B-A;
        const int N=FMath::Max(1,FMath::CeilToInt32(Way.Size2D()/(2.*Reach)));
        int Last=INDEX_NONE;
        for(int K=0;K<=N;++K)
        {
            const int Here=Bucket(A+Way*(double(K)/N));
            if(Here==Last)continue;
            Last=Here;
            if(Any(Here,[&](int I){double In=0.,Out=1.;return Boxes[I].Clip(A,Way,0.,In,Out);}))return true;
        }
        return false;
    }
    int Within(V2 P,double Radius) const
    {
        int Count=0;
        for(int Y=Line(P.Y-Radius);Y<=Line(P.Y+Radius);++Y)for(int X=Line(P.X-Radius);X<=Line(P.X+Radius);++X)
            Any(Y*Rows+X,[&](int I)
            {
                // Filed several times, counted once.
                const V& Here=Boxes[I].Centre;
                if(Bucket(Here)==Y*Rows+X && (V2(Here)-P).SizeSquared()<Radius*Radius)++Count;
                return false;
            });
        return Count;
    }
};

struct FCourse
{
    TArray<V2> Points;
    double Flat=0.,Sloped=0.,Climb=0.;
};

// The terrain as a fighter meets it. A cell that can be stood on has one
// standing point, moved off its centre where half the cell is a cliff or a wall,
// so that a bench no wider than a path still counts.
struct FGround
{
    // Two bits for each triangle, then one for solids close by.
    enum : uint8 {Even=1,Above=2,Sound=3,Whole=15,Busy=16,Shut=255};
    static constexpr double Stand[][2]={{.5,.5},{.67,.33},{.33,.67},{.78,.78},{.22,.22},{.86,.24},{.24,.86},{.5,.14},{.14,.5}};
    const FSolids& Solids;
    TArray<float> Level;
    TArray<uint8> Kind,Pick,Links;
    TArray<int> Zone,Sizes;
    int Home=INDEX_NONE;

    static int Line(double A){return FMath::Clamp(FMath::FloorToInt32((A+NightReach::Half)/Gauge),0,Columns-1);}
    static int CellAt(V2 P){return Line(P.Y)*Columns+Line(P.X);}
    static V2 Node(int I,double U,double W)
    {
        return V2((I%Columns+U)*Gauge-NightReach::Half,(I/Columns+W)*Gauge-NightReach::Half);
    }
    static int Beyond(int I,int K){return K<4?I+Ways[K]:I-Ways[K-4];}
    static int Price(int K){return K%4<2?5:7;}
    V2 Spot(int I) const
    {
        const int K=Pick[I]==Shut?0:Pick[I];
        return Node(I,Stand[K][0],Stand[K][1]);
    }
    int Face(V2 P) const
    {
        const int X=Line(P.X),Y=Line(P.Y);
        const double U=(P.X+NightReach::Half)/Gauge-X,W=(P.Y+NightReach::Half)/Gauge-Y;
        return (Kind[Y*Columns+X]>>(U>W?0:2))&Sound;
    }
    bool Linked(int I,int K) const {return ((K<4?Links[I]>>K:Links[I-Ways[K-4]]>>(K-4))&1)!=0;}
    bool Room(V2 P) const {return !Solids.Meets(ANightIsland::At(P.X,P.Y),Berth,20.,Tall+6.);}
    bool Stands(V2 P) const
    {
        for(const V2 Off:{V2(0,0),V2(Shoulder,0),V2(-Shoulder,0),V2(0,Shoulder),V2(0,-Shoulder)})
            if(Face(P+Off)!=Sound)return false;
        return Room(P);
    }

    FGround(const FSolids& Walls,double Upright):Solids(Walls)
    {
        constexpr int Span=Columns+1;
        Level.SetNumUninitialized(Span*Span);
        Kind.SetNumUninitialized(Total);
        Pick.Init(Shut,Total);
        Links.SetNumZeroed(Total);
        Zone.Init(INDEX_NONE,Total);
        ParallelFor(Span,[&](int Y)
        {
            for(int X=0;X<Span;++X)
                Level[Y*Span+X]=float(ANightIsland::Height(X*Gauge-NightReach::Half,Y*Gauge-NightReach::Half));
        });
        const double Steepest=(1./FMath::Square(Upright)-1.)*FMath::Square(Gauge);
        ParallelFor(Columns,[&](int Y)
        {
            for(int X=0;X<Columns;++X)
            {
                const float* Corner=Level.GetData()+Y*Span+X;
                const double A=Corner[0],B=Corner[1],D=Corner[Span],E=Corner[Span+1];
                auto Grade=[&](double DX,double DY,double Least)
                {
                    return (DX*DX+DY*DY<=Steepest?1:0)+(Least>=Dry?2:0);
                };
                Kind[Y*Columns+X]=uint8(Grade(B-A,E-B,FMath::Min3(A,B,E))+4*Grade(E-D,D-A,FMath::Min3(A,D,E)));
            }
        });
        for(const auto& B:Solids.Boxes)
        {
            const int X1=Line(B.X1+Berth+20.),Y1=Line(B.Y1+Berth+20.);
            for(int Y=Line(B.Y0-Berth-20.);Y<=Y1;++Y)for(int X=Line(B.X0-Berth-20.);X<=X1;++X)Kind[Y*Columns+X]|=Busy;
        }
        // The outermost cells stay shut, which keeps each search on the map.
        ParallelFor(Columns-2,[&](int Row)
        {
            for(int I=(Row+1)*Columns+1;I<(Row+2)*Columns-1;++I)
            {
                if((Kind[I]&(Whole|Busy))==Whole){Pick[I]=0;continue;}
                if((Kind[I]&Sound)!=Sound && ((Kind[I]>>2)&Sound)!=Sound)continue;
                for(int K=0;K<int(UE_ARRAY_COUNT(Stand));++K)
                    if(Stands(Node(I,Stand[K][0],Stand[K][1]))){Pick[I]=uint8(K);break;}
            }
        });
        auto Open=[&](int I){return (Kind[I]&(Whole|Busy))==Whole;};
        ParallelFor(Columns-2,[&](int Row)
        {
            for(int I=(Row+1)*Columns+1;I<(Row+2)*Columns-1;++I)
            {
                if(Pick[I]==Shut)continue;
                for(int K=0;K<4;++K)
                {
                    const int Next=I+Ways[K];
                    if(Pick[Next]==Shut)continue;
                    // Most of the island is open country and needs no march.
                    const bool Plain=Open(I) && Open(Next) && (K<2 || (Open(I+Columns) && Open(K==2?I+1:I-1)));
                    if(Plain || Straight(Spot(I),Spot(Next)))Links[I]|=uint8(1<<K);
                }
            }
        });
        TArray<int> Queue;
        for(int I=0;I<Total;++I)
        {
            if(Pick[I]==Shut || Zone[I]!=INDEX_NONE)continue;
            const int Id=Sizes.Num();
            Queue.Reset();
            Queue.Add(I);
            Zone[I]=Id;
            for(int J=0;J<Queue.Num();++J)for(int K=0;K<8;++K)
            {
                const int Next=Beyond(Queue[J],K);
                if(Zone[Next]!=INDEX_NONE || !Linked(Queue[J],K))continue;
                Zone[Next]=Id;
                Queue.Add(Next);
            }
            Sizes.Add(Queue.Num());
            if(Home==INDEX_NONE || Sizes[Id]>Sizes[Home])Home=Id;
        }
    }

    // Firm ground under the feet and beside them all the way, and no solid near.
    bool Straight(V2 A,V2 B) const
    {
        const V2 Way=B-A;
        const double Far=Way.Size();
        if(Far<1.)return true;
        const V2 Aside(-Way.Y*Shoulder/Far,Way.X*Shoulder/Far);
        const int N=FMath::CeilToInt32(Far/60.);
        for(int K=0;K<=N;++K)
        {
            const V2 P=A+Way*(double(K)/N);
            if(Face(P)!=Sound || Face(P+Aside)!=Sound || Face(P-Aside)!=Sound)return false;
            if((Kind[CellAt(P)]&Busy)!=0 && !Room(P))return false;
        }
        return true;
    }
    // Straight lines over folded ground are lowest at a fold, so only the edges
    // of the cells and their diagonals can hide anything.
    bool Cuts(V A,V B) const
    {
        const V Way=B-A;
        auto Folds=[&](double From,double To)
        {
            const double Run=To-From;
            if(FMath::Abs(Run)<1e-9)return false;
            const int Last=FMath::FloorToInt32(FMath::Max(From,To));
            for(int K=FMath::CeilToInt32(FMath::Min(From,To));K<=Last;++K)
            {
                const V P=A+Way*((K-From)/Run);
                if(P.Z<ANightIsland::Height(P.X,P.Y))return true;
            }
            return false;
        };
        const V2 U=(V2(A)+V2(NightReach::Half,NightReach::Half))/Gauge,W=(V2(B)+V2(NightReach::Half,NightReach::Half))/Gauge;
        return Folds(U.X,W.X) || Folds(U.Y,W.Y) || Folds(U.X-U.Y,W.X-W.Y);
    }
    // The closest standing point of the mainland.
    int Nearest(V2 P,double Far) const
    {
        int Best=INDEX_NONE;
        double Least=Far*Far;
        for(int Y=Line(P.Y-Far);Y<=Line(P.Y+Far);++Y)for(int X=Line(P.X-Far);X<=Line(P.X+Far);++X)
        {
            const int I=Y*Columns+X;
            if(Zone[I]!=Home)continue;
            const double D=(Spot(I)-P).SizeSquared();
            if(D<Least){Least=D;Best=I;}
        }
        return Best;
    }

    // Walking distance from the nearest start, in fifths of a cell. Stops as
    // soon as the goal is certain, if there is one.
    TArray<uint16> Spread(const TArray<int>& Starts,int Goal=INDEX_NONE) const
    {
        TArray<uint16> Far;
        Far.Init(MAX_uint16,Total);
        TArray<int> Rings[8];
        for(int I:Starts)if(Far[I]!=0){Far[I]=0;Rings[0].Add(I);}
        int Waiting=Rings[0].Num();
        for(int D=0;Waiting>0 && D<MAX_uint16-8;++D)
        {
            TArray<int>& Ring=Rings[D%8];
            Waiting-=Ring.Num();
            for(int Here:Ring)
            {
                if(Far[Here]!=D)continue;
                if(Here==Goal)return Far;
                for(int K=0;K<8;++K)
                {
                    const int Next=Beyond(Here,K),Cost=D+Price(K);
                    if(Far[Next]<=Cost || !Linked(Here,K))continue;
                    Far[Next]=uint16(Cost);
                    Rings[Cost%8].Add(Next);
                    ++Waiting;
                }
            }
            Ring.Reset();
        }
        return Far;
    }
    static double Metres(int Far){return Far*Gauge/500.;}

    // Down a field spread from the goal. Where several ways are as short it
    // keeps to the straight line, then pulls tight between the corners it has
    // to turn. The result is usually within a few percent of the shortest walk.
    FCourse Course(const TArray<uint16>& Far,int From,int To) const
    {
        FCourse Out;
        if(Far[From]==MAX_uint16)return Out;
        const V2 Begin=Spot(From),Ahead=Spot(To)-Begin;
        TArray<int> Path;
        Path.Add(From);
        while(Path.Last()!=To)
        {
            const int Here=Path.Last();
            int Best=INDEX_NONE;
            double Least=DBL_MAX;
            for(int K=0;K<8;++K)
            {
                const int Next=Beyond(Here,K);
                if(Far[Next]+Price(K)!=Far[Here] || !Linked(Here,K))continue;
                const double Off=FMath::Abs((Spot(Next)-Begin)^Ahead);
                if(Off<Least){Least=Off;Best=Next;}
            }
            if(Best==INDEX_NONE)return Out;
            Path.Add(Best);
        }
        Out.Points.Add(Begin);
        for(int At=0;At<Path.Num()-1;)
        {
            int Good=At+1;
            for(int Leap=512;Leap>0;Leap/=2)
                if(Good+Leap<Path.Num() && Straight(Spot(Path[At]),Spot(Path[Good+Leap])))Good+=Leap;
            Out.Points.Add(Spot(Path[Good]));
            At=Good;
        }
        for(int K=1;K<Out.Points.Num();++K)
        {
            const V2 Start=Out.Points[K-1],Leg=Out.Points[K]-Start;
            const double Length=Leg.Size();
            const int N=FMath::Max(1,FMath::CeilToInt32(Length/125.));
            double Last=ANightIsland::Height(Start.X,Start.Y);
            for(int J=1;J<=N;++J)
            {
                const V2 P=Start+Leg*(double(J)/N);
                const double Height=ANightIsland::Height(P.X,P.Y);
                Out.Climb+=FMath::Max(0.,Height-Last);
                Out.Sloped+=FMath::Sqrt(FMath::Square(Length/N)+FMath::Square(Height-Last));
                Last=Height;
            }
            Out.Flat+=Length;
        }
        return Out;
    }

    // One cell to the next on terrain alone. Any slope will do on the way down.
    bool Slides(int From,int To) const
    {
        if((Kind[From]&Whole)==Whole && (Kind[To]&Whole)==Whole)return true;
        const V2 A=Node(From,.5,.5),Way=Node(To,.5,.5)-A;
        double Last=ANightIsland::Height(A.X,A.Y);
        if(Last<-Wade)return false;
        for(int K=1;K<=6;++K)
        {
            const V2 P=A+Way*(K/6.);
            const double Next=ANightIsland::Height(P.X,P.Y);
            if(Next<-Wade || (Next>Last+1. && (Face(P)&Even)==0))return false;
            Last=Next;
        }
        return true;
    }
    // Each cell that feet can leave for the mainland, or else reach from it, by
    // walking, wading and sliding down. Solids are left out on purpose, since the
    // way out of a house is somebody else's test.
    TArray<uint8> Roam(bool Leaving) const
    {
        TArray<uint8> Out;
        Out.SetNumZeroed(Total);
        TArray<int> Queue;
        Queue.Reserve(Total);
        for(int I=0;I<Total;++I)if(Zone[I]==Home){Out[I]=1;Queue.Add(I);}
        for(int J=0;J<Queue.Num();++J)
        {
            const int Here=Queue[J],X=Here%Columns,Y=Here/Columns;
            if(X==0 || Y==0 || X==Columns-1 || Y==Columns-1)continue;
            for(int K=0;K<8;++K)
            {
                const int Next=Beyond(Here,K);
                if(Out[Next] || !(Leaving?Slides(Next,Here):Slides(Here,Next)))continue;
                Out[Next]=1;
                Queue.Add(Next);
            }
        }
        return Out;
    }
};

struct FSpot
{
    int Cell=0,Group=0,Region=0,Threats=0,Bare=0;
    int Seen[Bands]={},Stood[Bands]={};
    double Cover=0.,Longest=0.;
    double Sight(int Band) const {return Stood[Band]>0?100.*Seen[Band]/Stood[Band]:-1.;}
    bool Exposed() const {return Threats>=4 && Bare*4>=Threats*3;}
};

struct FRegion {double Hectares=0.,Landable=0.,Roofs=0.,Steep=0.,Loot=-1.,Cover=-1.,Exposed=0.;};

struct FRide
{
    double Seconds=0.,Length=0.,Lost=0.;
    int Falls=0;
    TArray<V> Snags;
};

// Replay the fixed viaduct plan independently of the spawned components.
// The track is an immutable world feature, outside the breakable building
// manifest. Downward probes must still hit its spans before the bedrock.
namespace Viaduct
{
#include "NightViaduct.inl"
static TArray<FNightBlock> Expected(const ANightIsland& Island)
{
    constexpr int N=UE_ARRAY_COUNT(Rail);
    auto Node=[](int I)
    {
        const int K=I%UE_ARRAY_COUNT(Rail);
        return V(Rail[K][0],Rail[K][1],Rail[K][2]);
    };
    TArray<FNightBlock> All=Island.Obstacles;
    All.Reserve(All.Num()+N/2+2);
    for(int I=0;I<N;I+=3)
    {
        const V A=Node(I),B=Node(FMath::Min(I+3,N));
        const V Sector=B-A;
        All.Add(FNightBlock{(A+B)*.5-V(0,0,45),V(.5*Sector.Size()+6,219,46),Sector.Rotation().Quaternion()});
        if(I%6 || NightReach::Trail(V2(A))<795. || NightReach::Clearance(V2(A))<970.)continue;
        const double Base=NightReach::Height(A.X,A.Y)-195.,Top=A.Z-100.;
        const auto Turn=FRotator(0,(Node(I+1)-A).Rotation().Yaw,0);
        All.Add(FNightBlock{V(A.X,A.Y,(Top+Base)*.5),V(84,102,(Top-Base)*.5),Turn.Quaternion()});
    }
    return All;
}
}

struct FSurvey
{
    UWorld* World;
    const ANightIsland& Land;
    const FCollisionQueryParams& Query;
    FReport& Report;
    const TArray<FNightBlock> ExpectedBlocks;
    const FSolids Solids;
    const FGround Ground;
    double EyeUp,Sky=0.;
    TArray<UProceduralMeshComponent*> Tiles;
    TArray<uint16> ToLoot,ToPlace;
    TArray<int> Beaches;
    FRegion Regions[8];

    FSurvey(UWorld* InWorld,const ANightIsland& Island,const ANightFighter& Runner,const FCollisionQueryParams& Filter,FReport& Out)
        :World(InWorld),Land(Island),Query(Filter),Report(Out),
         ExpectedBlocks(Viaduct::Expected(Island)),Solids(ExpectedBlocks),
         Ground(Solids,Runner.GetCharacterMovement()->GetWalkableFloorZ()),
         EyeUp(Runner.AimOrigin().Z-Runner.GetActorLocation().Z+Tall*.5)
    {
        for(float Height:Ground.Level)Sky=FMath::Max(Sky,double(Height));
        for(const auto& B:Solids.Boxes)Sky=FMath::Max(Sky,B.Centre.Z+B.Half.Size());
        Sky+=500.;
    }

    // The same question as a line trace, asked of the plan. It never touches the
    // physics scene, so it runs on every core. Cover() holds the two together.
    bool Blocked(V A,V B) const {return Ground.Cuts(A,B) || Solids.Cuts(A,B);}
    // How far the first thing below the sky is from where the plan has it.
    double Probe(V2 P) const
    {
        // Beside the first line, a second one settles a hit on the very edge.
        double Error=1e5;
        for(const V2 At:{P,P+V2(7.,3.)})
        {
            const V Foot=ANightIsland::At(At.X,At.Y);
            FHitResult Hit;
            if(World->LineTraceSingleByChannel(Hit,V(At,Sky),Foot-V(0,0,300),ECC_Pawn,Query))
                Error=FMath::Min(Error,FMath::Abs(Hit.ImpactPoint.Z-Solids.Top(Foot)));
            if(Error<5.)break;
        }
        return Error;
    }
    static V CellFoot(int I)
    {
        const V2 P=FGround::Node(I,.5,.5);
        return ANightIsland::At(P.X,P.Y);
    }
    template<class F> int List(const TCHAR* Kind,const TArray<FPatch>& Groups,int Least,double Area,F&& Place,const TCHAR* Why)
    {
        int Rank=0;
        for(const auto& Patch:Groups)
        {
            if(Patch.Cells.Num()<Least)break;
            if(++Rank<=20)Report.Find(Kind,Rank,Place(Patch.Middle),Patch.Cells.Num()*Area,Why);
        }
        return Rank;
    }

    // Each planned solid is really there, and besides the ground nothing else on
    // the island stops a fighter, a shot or the camera.
    void Colliders()
    {
        TInlineComponentArray<UPrimitiveComponent*> Parts;
        Land.GetComponents(Parts);
        TBitArray<> Matched(false,ExpectedBlocks.Num());
        int Strays=0,Partial=0,Missing=0,Merged=0,Batched=0;
        TOptional<V> Stray,Leak,Lost;
        for(auto* Part:Parts)
        {
            if(!Part->IsRegistered() || !Part->IsQueryCollisionEnabled())continue;
            const V Centre=Part->Bounds.Origin;
            int Stops=0;
            for(ECollisionChannel Channel:{ECC_Pawn,ECC_Visibility,ECC_Camera})
                if(Part->GetCollisionResponseToChannel(Channel)==ECR_Block)++Stops;
            if(Stops==0)continue;
            if(Stops<3){++Partial;Leak=Centre;}
            if(auto* Mesh=Cast<UProceduralMeshComponent>(Part)){Tiles.Add(Mesh);continue;}
            if(auto* Group=Cast<UInstancedStaticMeshComponent>(Part))
            {
                FHitResult Hit;
                Hit.Component=Group;
                for(int J=0;J<Group->GetInstanceCount();++J)
                {
                    Hit.Item=J;
                    int Match=INDEX_NONE;
                    FTransform At;
                    const auto* Body=Group->GetBodyInstance(NAME_None,false,J);
                    if(Body && Body->IsValidBodyInstance() && Body->GetCollisionEnabled()==ECollisionEnabled::QueryOnly &&
                        Group->GetInstanceTransform(J,At,true))
                    {
                        const int Panel=Land.Breakable(Hit);
                        Solids.Any(FSolids::Bucket(At.GetLocation()),[&](int I)
                        {
                            const auto& Plan=ExpectedBlocks[I];
                            if(Matched[I] || !Plan.Center.Equals(At.GetLocation(),.05) ||
                               !Plan.Extent.Equals(At.GetScale3D()*50.,.05) ||
                               Plan.Rotation.AngularDistance(At.GetRotation())>.003 ||
                               (Land.Architecture.IsLive(Plan.Panel)?Plan.Panel:INDEX_NONE)!=Panel)return false;
                            Match=I;
                            return true;
                        });
                    }
                    if(Match!=INDEX_NONE){++Batched;Matched[Match]=true;continue;}
                    if(++Strays<=5)UE_LOG(LogTemp,Warning,TEXT("Landscape batch %s instance %d differs from planned panel %d"),
                        *Group->GetName(),J,Land.Breakable(Hit));
                    Stray=At.GetLocation();
                }
                continue;
            }
            int Match=INDEX_NONE;
            if(const auto* Box=Cast<UBoxComponent>(Part))
                Solids.Any(FSolids::Bucket(Box->GetComponentLocation()),[&](int I)
                {
                    const auto& Plan=ExpectedBlocks[I];
                    if(Matched[I] || !Plan.Center.Equals(Box->GetComponentLocation(),.05) ||
                       !Plan.Extent.Equals(Box->GetScaledBoxExtent(),.05) ||
                       Plan.Rotation.AngularDistance(Box->GetComponentQuat())>.003)return false;
                    Match=I;
                    return true;
                });
            if(Match!=INDEX_NONE){Matched[Match]=true;continue;}
            if(++Strays<=5)UE_LOG(LogTemp,Warning,TEXT("Landscape collider %s at %.0f %.0f %.0f is not in the plan"),
                *Part->GetName(),Centre.X,Centre.Y,Centre.Z);
            Stray=Centre;
        }
        // A broad-phase match alone cannot stand in for a body with the wrong panel id.
        for(int I=0;I<Matched.Num();++I)
        {
            if(Matched[I])continue;
            const V Centre=ExpectedBlocks[I].Center;
            if(World->OverlapBlockingTestByChannel(Centre,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(2.f),Query)){++Merged;continue;}
            if(++Missing<=5)UE_LOG(LogTemp,Warning,TEXT("Landscape block %d of panel %d has no collider at %.0f %.0f %.0f"),
                I,ExpectedBlocks[I].Panel,Centre.X,Centre.Y,Centre.Z);
            Lost=Centre;
        }
        const FString Id=TEXT("island");
        Report.Expect(Missing==0,TEXT("solids"),Id,TEXT("missing"),Missing,TEXT("boxes"),TEXT("0"),Lost);
        Report.Expect(Strays==0,TEXT("solids"),Id,TEXT("unplanned"),Strays,TEXT("parts"),TEXT("0"),Stray);
        Report.Note(TEXT("solids"),Id,TEXT("batched"),Batched,TEXT("boxes"));
        Report.Expect(Merged==0,TEXT("solids"),Id,TEXT("unmatched"),Merged,TEXT("boxes"),TEXT("0"),Lost);
        Report.Note(TEXT("solids"),Id,TEXT("partial_blocking"),Partial,TEXT("parts"),Leak);
        Report.Note(TEXT("solids"),Id,TEXT("blocks"),ExpectedBlocks.Num(),TEXT("boxes"));
        Report.Note(TEXT("solids"),Id,TEXT("panels"),Land.Architecture.Panels.Num(),TEXT("panels"));
        Report.Note(TEXT("solids"),Id,TEXT("rooms"),Land.Architecture.Rooms.Num(),TEXT("chests"));
        Report.Note(TEXT("solids"),Id,TEXT("caches"),Land.Caches.Num(),TEXT("caches"));
        UE_LOG(LogTemp,Display,TEXT("Landscape solids. %d blocks, %d panels, %d rooms, %d caches, %d ground tiles. %d missing, %d unplanned"),
            ExpectedBlocks.Num(),Land.Architecture.Panels.Num(),Land.Architecture.Rooms.Num(),Land.Caches.Num(),Tiles.Num(),Missing,Strays);
    }

    // The ground the game cooked against the painted one, then every border
    // between two tiles, first in the mesh and then under a falling line.
    void Terrain()
    {
        struct FSheet
        {
            const FProcMeshSection* Mesh=nullptr;
            UProceduralMeshComponent* Tile=nullptr;
            TArray<V> Traces;
            int PowderFaces=0;
            FTransform Pose;
            FBox Box;
            V Where=V::ZeroVector;
            double Worst=0.;
            uint32 Points=0,Faces=0;
        };
        struct FBrim {V Normal; FColor Tint; double Z; int Count;};
        TArray<FSheet> Sheets;
        for(auto* Tile:Tiles)for(int K=0;K<Tile->GetNumSections();++K)
        {
            const FProcMeshSection* Mesh=Tile->GetProcMeshSection(K);
            if(!Mesh || !Mesh->bEnableCollision || Mesh->ProcVertexBuffer.IsEmpty())continue;
            FSheet& Sheet=Sheets.AddDefaulted_GetRef();
            Sheet.Mesh=Mesh;
            Sheet.Tile=Tile;
            Sheet.Pose=Tile->GetComponentTransform();
            Sheet.Box=Mesh->SectionLocalBox.TransformBy(Sheet.Pose);
        }
        Sheets.Sort([](const FSheet& A,const FSheet& B)
        {
            const V P=A.Box.GetCenter(),Q=B.Box.GetCenter();
            return FMath::Abs(P.Y-Q.Y)>1.?P.Y<Q.Y:P.X<Q.X;
        });
        ParallelFor(Sheets.Num(),[&](int K)
        {
            FSheet& Sheet=Sheets[K];
            for(const auto& Vertex:Sheet.Mesh->ProcVertexBuffer)
            {
                const V P=Sheet.Pose.TransformPosition(Vertex.Position);
                const double Error=FMath::Abs(P.Z-ANightIsland::Height(P.X,P.Y));
                if(Error>Sheet.Worst){Sheet.Worst=Error;Sheet.Where=P;}
                Sheet.Points=FCrc::MemCrc32(&Vertex.Position,sizeof(V),Sheet.Points);
            }
            const auto& Faces=Sheet.Mesh->ProcIndexBuffer;
            // At the vertices even the wrong diagonal can look perfect.
            // Check every raised triangle at a point strictly inside it.
            // Keep a spread of these for actual collision queries below.
            const auto& Points=Sheet.Mesh->ProcVertexBuffer;
            for(int I=0;I+2<Faces.Num();I+=3)
            {
                const auto& A=Points[Faces[I]];
                const auto& B=Points[Faces[I+1]];
                const auto& C=Points[Faces[I+2]];
                if(FMath::Max3(A.UV0.X,B.UV0.X,C.UV0.X)<=0.)continue;
                const V P=Sheet.Pose.TransformPosition((A.Position+B.Position+C.Position)/3.);
                const double Error=FMath::Abs(P.Z-ANightIsland::Height(P.X,P.Y));
                if(Error>Sheet.Worst){Sheet.Worst=Error;Sheet.Where=P;}
                if((Sheet.PowderFaces++%23)==0)Sheet.Traces.Add(P);
            }
            Sheet.Faces=FCrc::MemCrc32(Faces.GetData(),int32(Faces.Num()*sizeof(uint32)));
        });
        int PowderFaces=0,Checks=0,Misses=0;
        double Deviation=0.;
        V BankAt=V::ZeroVector;
        for(const FSheet& Sheet:Sheets)
        {
            PowderFaces+=Sheet.PowderFaces;
            // Probe this tile directly so a tree or bridge can't hide a gap.
            for(const V& P:Sheet.Traces)
            {
                ++Checks;
                FHitResult Hit;
                const V Up(0,0,120.);
                if(!Sheet.Tile->LineTraceComponent(Hit,P+Up,P-Up,Query)){++Misses;BankAt=P;continue;}
                const double Error=FMath::Abs(Hit.ImpactPoint.Z-P.Z);
                if(Error>Deviation){Deviation=Error;BankAt=P;}
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Landscape powder. %d faces, %d traces, %d missed, peak error %.4f cm"),
            PowderFaces,Checks,Misses,Deviation);
        Report.Expect(Checks>0,TEXT("terrain"),TEXT("snow"),TEXT("traces"),Checks,TEXT("lines"),TEXT(">0"));
        Report.Expect(Misses==0,TEXT("terrain"),TEXT("snow"),TEXT("missed"),Misses,TEXT("lines"),TEXT("0"),BankAt);
        Report.Expect(Deviation<1.,TEXT("terrain"),TEXT("snow"),TEXT("height_error"),Deviation,TEXT("cm"),TEXT("<1"),BankAt);
        TMap<FIntPoint,FBrim> Brims;
        TArray<int> Folds[2];
        double Off=0.,Gap=0.,Crease=0.;
        int Tint=0;
        V OffAt=V::ZeroVector,GapAt=V::ZeroVector,CreaseAt=V::ZeroVector;
        for(int K=0;K<Sheets.Num();++K)
        {
            const FSheet& Sheet=Sheets[K];
            const V Middle=Sheet.Box.GetCenter();
            Report.Solids.Appendf(TEXT("tile,%d,-1,%.3f,%.3f,0.000,%d,%u,%u,0,0,0,0\n"),K,Middle.X,Middle.Y,
                Sheet.Mesh->ProcVertexBuffer.Num(),Sheet.Points,Sheet.Faces);
            if(Sheet.Worst>Off){Off=Sheet.Worst;OffAt=Sheet.Where;}
            if(Sheet.Box.Min.X>1.-NightReach::Half)Folds[0].AddUnique(FMath::RoundToInt32(Sheet.Box.Min.X));
            if(Sheet.Box.Min.Y>1.-NightReach::Half)Folds[1].AddUnique(FMath::RoundToInt32(Sheet.Box.Min.Y));
            for(const auto& Vertex:Sheet.Mesh->ProcVertexBuffer)
            {
                const V P=Sheet.Pose.TransformPosition(Vertex.Position);
                if(P.X>Sheet.Box.Min.X+.5 && P.X<Sheet.Box.Max.X-.5 && P.Y>Sheet.Box.Min.Y+.5 && P.Y<Sheet.Box.Max.Y-.5)continue;
                const V Normal=Sheet.Pose.TransformVectorNoScale(Vertex.Normal);
                const FIntPoint Key(FMath::RoundToInt32(P.X),FMath::RoundToInt32(P.Y));
                FBrim* Brim=Brims.Find(Key);
                if(!Brim){Brims.Add(Key,FBrim{Normal,Vertex.Color,P.Z,1});continue;}
                ++Brim->Count;
                const double Step=FMath::Abs(Brim->Z-P.Z);
                const double Bend=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Brim->Normal|Normal,-1.,1.)));
                if(Step>Gap){Gap=Step;GapAt=P;}
                if(Bend>Crease){Crease=Bend;CreaseAt=P;}
                for(int Shade:{Brim->Tint.R-Vertex.Color.R,Brim->Tint.G-Vertex.Color.G,Brim->Tint.B-Vertex.Color.B,Brim->Tint.A-Vertex.Color.A})
                    Tint=FMath::Max(Tint,FMath::Abs(Shade));
            }
        }
        int Shared=0,Lonely=0;
        TOptional<V> Alone;
        for(const auto& Brim:Brims)
        {
            if(Brim.Value.Count>1){++Shared;continue;}
            if(FMath::Max(FMath::Abs(Brim.Key.X),FMath::Abs(Brim.Key.Y))>NightReach::Half-1.)continue;
            ++Lonely;
            Alone=V(Brim.Key.X,Brim.Key.Y,Brim.Value.Z);
        }
        const FString Id=TEXT("seams");
        if(!Sheets.IsEmpty())
        {
            Report.Expect(Off<1.,TEXT("terrain"),TEXT("mesh"),TEXT("height_error"),Off,TEXT("cm"),TEXT("<1"),OffAt);
            Report.Expect(Lonely==0,TEXT("terrain"),Id,TEXT("unmatched_vertices"),Lonely,TEXT("vertices"),TEXT("0"),Alone);
            Report.Expect(Gap<.5,TEXT("terrain"),Id,TEXT("gap"),Gap,TEXT("cm"),TEXT("<0.5"),GapAt);
            Report.Expect(Crease<2.,TEXT("terrain"),Id,TEXT("crease"),Crease,TEXT("degrees"),TEXT("<2"),CreaseAt);
        }
        Report.Note(TEXT("terrain"),TEXT("mesh"),TEXT("tiles"),Sheets.Num(),TEXT("tiles"));
        Report.Note(TEXT("terrain"),Id,TEXT("shared_vertices"),Shared,TEXT("vertices"));
        Report.Note(TEXT("terrain"),Id,TEXT("colour_step"),Tint,TEXT("of 255"));

        int Lines=0,Holes=0;
        double Worst=0.;
        V Where=V::ZeroVector;
        for(int Side=0;Side<2;++Side)for(int Fold:Folds[Side])for(int K=0;K<2*Columns;++K)for(double Away:{-1.5,1.5})
        {
            const double Along=(K+.37)*Gauge*.5-NightReach::Half;
            const V2 P=Side==0?V2(Fold+Away,Along):V2(Along,Fold+Away);
            if(ANightIsland::Height(P.X,P.Y)<-Wade)continue;
            const double Error=Probe(P);
            ++Lines;
            if(Error>=5.)++Holes;
            if(Error>Worst){Worst=Error;Where=ANightIsland::At(P.X,P.Y);}
        }
        Report.Expect(Worst<5.,TEXT("terrain"),Id,TEXT("probe_error"),Worst,TEXT("cm"),TEXT("<5"),Where);
        UE_LOG(LogTemp,Display,TEXT("Landscape terrain. %d tiles, worst vertex %.3f cm. Seams gap %.3f cm, crease %.2f degrees, colour %d of 255, %d unmatched. %d of %d lines along seams are off"),
            Sheets.Num(),Off,Gap,Crease,Tint,Lonely,Holes,Lines);
    }

    // Dropping anywhere. What lies under each point of a 30 m grid, whether
    // physics has it where the plan does, and whether feet can leave again.
    void Landing()
    {
        enum {Clear,Roof,Slope,Sea};
        TArray<int> Stores,Squares;
        auto Enter=[&](TArray<int>& Into,V2 P,double Far)
        {
            const int I=Ground.Nearest(P,Far);
            if(I!=INDEX_NONE)Into.Add(I);
        };
        for(const V& Cache:Land.Caches)Enter(Stores,V2(Cache),1500.);
        for(const auto& Chest:Land.Architecture.Rooms)Enter(Stores,V2(Chest.Foot),1500.);
        for(const auto& Place:ANightIsland::Places())Enter(Squares,Place.At,Place.Flatten+750.);
        ToLoot=Ground.Spread(Stores);
        ToPlace=Ground.Spread(Squares);

        int Count[8][4]={},Lines=0,Holes=0;
        double Worst=0.,Trek=0.;
        V Where=V::ZeroVector,Remote=V::ZeroVector;
        TArray<float> Loot[8],Walk[8];
        for(int Y=4;Y<Columns;Y+=8)for(int X=4;X<Columns;X+=8)
        {
            // Off the diagonal, on one triangle and then on the other.
            const int I=Y*Columns+X;
            const bool Upper=((X^Y)&8)!=0;
            const V2 P=FGround::Node(I,Upper?.41:.63,Upper?.63:.41);
            const V Foot=ANightIsland::At(P.X,P.Y);
            // The deep sea may well do without a collider.
            if(Foot.Z>=-Wade)
            {
                const double Error=Probe(P);
                ++Lines;
                if(Error>=5.)++Holes;
                if(Error>Worst){Worst=Error;Where=Foot;}
            }
            const int R=NightReach::Climate(P).Region();
            int Kind=Clear;
            if(Foot.Z<Dry)Kind=Sea;
            else if(Solids.Meets(Foot,Girth,StepUp,1e5))Kind=Roof;
            else if((Ground.Face(P)&FGround::Even)==0)Kind=Slope;
            ++Count[R][Kind];
            if(Ground.Zone[I]!=Ground.Home)continue;
            if(ToPlace[I]!=MAX_uint16)Walk[R].Add(float(FGround::Metres(ToPlace[I])));
            if(ToLoot[I]==MAX_uint16)continue;
            const double Far=FGround::Metres(ToLoot[I]);
            Loot[R].Add(float(Far));
            if(Far>Trek){Trek=Far;Remote=Foot;}
        }
        Report.Expect(Worst<5.,TEXT("terrain"),TEXT("drop"),TEXT("probe_error"),Worst,TEXT("cm"),TEXT("<5"),Where);
        for(int R=0;R<8;++R)
        {
            const FString Id=FString::Printf(TEXT("R%d"),R);
            const int Dryland=Count[R][Clear]+Count[R][Roof]+Count[R][Slope];
            const double Share=100./FMath::Max(1,Dryland);
            FRegion& Sum=Regions[R];
            Sum.Hectares=Dryland*64.*FMath::Square(Gauge)*1e-8;
            Sum.Landable=Share*Count[R][Clear];
            Sum.Roofs=Share*Count[R][Roof];
            Sum.Steep=Share*Count[R][Slope];
            Report.Note(TEXT("landing"),Id,TEXT("land"),Sum.Hectares,TEXT("ha"));
            Report.Note(TEXT("landing"),Id,TEXT("landable"),Sum.Landable,TEXT("percent"));
            Report.Note(TEXT("landing"),Id,TEXT("on_solids"),Sum.Roofs,TEXT("percent"));
            Report.Note(TEXT("landing"),Id,TEXT("too_steep"),Sum.Steep,TEXT("percent"));
            Sum.Loot=Report.Deciles(TEXT("landing"),Id,TEXT("walk_to_loot"),Loot[R],TEXT("m"));
            Report.Deciles(TEXT("landing"),Id,TEXT("walk_to_place"),Walk[R],TEXT("m"));
        }
        Report.Note(TEXT("landing"),TEXT("island"),TEXT("farthest_from_loot"),Trek,TEXT("m"),Remote);

        const TArray<uint8> Leaves=Ground.Roam(true),Arrives=Ground.Roam(false);
        TArray<int> Traps,Perches;
        int Stranded=0;
        for(int I=0;I<Total;++I)
        {
            const int Kind=Ground.Kind[I];
            if((Kind&FGround::Sound)!=FGround::Sound && ((Kind>>2)&FGround::Sound)!=FGround::Sound)
            {
                // Short of the beach, under a cliff and with nowhere to wade to.
                const double Depth=CellFoot(I).Z;
                if(!Leaves[I] && Depth>=-Wade && Depth<Dry)++Stranded;
                continue;
            }
            if(!Leaves[I])Traps.Add(I);
            else if(!Arrives[I] && Ground.Pick[I]!=FGround::Shut && (Kind&FGround::Busy)==0)Perches.Add(I);
        }
        const double Area=FMath::Square(Gauge*.01);
        const int Pits=List(TEXT("trap"),Patches(Traps,Columns),3,Area,&CellFoot,TEXT("feet cannot leave this pit or islet"));
        const int Tops=List(TEXT("perch"),Patches(Perches,Columns),20,Area,&CellFoot,TEXT("ground that only a glider reaches"));
        Report.Note(TEXT("landing"),TEXT("island"),TEXT("trap_area"),Traps.Num()*Area,TEXT("sq m"));
        Report.Note(TEXT("landing"),TEXT("island"),TEXT("perch_area"),Perches.Num()*Area,TEXT("sq m"));
        Report.Note(TEXT("landing"),TEXT("island"),TEXT("shallows_without_exit"),Stranded*Area,TEXT("sq m"));
        UE_LOG(LogTemp,Display,TEXT("Landscape landing. %d of %d drop lines are off, worst %.2f cm. %d traps, %d perches. Farthest from loot %.0f m at %.0f %.0f"),
            Holes,Lines,Worst,Pits,Tops,Trek,Remote.X,Remote.Y);
    }

    // The rim of the map under water, then the coast on every fifth degree.
    void Shore()
    {
        constexpr int Span=Columns+1,Bearings=72;
        float Rim=-1e9f;
        int RimAt=0;
        for(int K=0;K<Span;++K)for(int I:{K,K+Columns*Span,K*Span,K*Span+Columns})
            if(Ground.Level[I]>Rim){Rim=Ground.Level[I];RimAt=I;}
        Report.Expect(Rim<0.f,TEXT("shore"),TEXT("border"),TEXT("highest"),Rim,TEXT("cm"),TEXT("<0"),
            V((RimAt%Span)*Gauge-NightReach::Half,(RimAt/Span)*Gauge-NightReach::Half,Rim));
        double Closest=DBL_MAX,Farthest=0.,Trek=0.;
        V Bay=V::ZeroVector,Cape=V::ZeroVector,Remote=V::ZeroVector;
        int Cliffs=0;
        for(int K=0;K<Bearings;++K)
        {
            const double Turn=K*UE_DOUBLE_TWO_PI/Bearings;
            const V2 Out(FMath::Cos(Turn),FMath::Sin(Turn));
            double Outer=0.,R=NightReach::Half-Gauge;
            for(;R>0.;R-=125.)
            {
                const V2 P=Out*R;
                if(Outer==0. && ANightIsland::Height(P.X,P.Y)>=Dry)Outer=R;
                if(Ground.Zone[FGround::CellAt(P)]==Ground.Home)break;
            }
            Beaches.Add(R>0.?FGround::CellAt(Out*R):int(INDEX_NONE));
            if(R<=0.)continue;
            // Back out over whatever is too steep to stand on, to the water.
            double Coast=R;
            while(Coast<Outer && ANightIsland::Height(Out.X*(Coast+125.),Out.Y*(Coast+125.))>=Dry)Coast+=125.;
            const V Here=ANightIsland::At(Out.X*R,Out.Y*R);
            const FString Id=FString::Printf(TEXT("A%03d"),K*360/Bearings);
            const int Far=ToPlace[Beaches[K]];
            const double Walk=Far==MAX_uint16?-1.:FGround::Metres(Far);
            Report.Note(TEXT("shore"),Id,TEXT("coast"),Coast,TEXT("cm"),Here);
            Report.Note(TEXT("shore"),Id,TEXT("cliff"),Coast-R,TEXT("cm"),Here);
            Report.Note(TEXT("shore"),Id,TEXT("islet"),FMath::Max(0.,Outer-Coast),TEXT("cm"),Here);
            Report.Note(TEXT("shore"),Id,TEXT("walk_to_place"),Walk,TEXT("m"),Here);
            if(Coast-R>1500.)++Cliffs;
            if(Coast<Closest){Closest=Coast;Bay=Here;}
            if(Coast>Farthest){Farthest=Coast;Cape=Here;}
            if(Walk>Trek){Trek=Walk;Remote=Here;}
        }
        // The brief gives 142000 to 185000, and the map ends at 192000.
        Report.Expect(Farthest>0. && Closest>=134900.,TEXT("shore"),TEXT("coast"),TEXT("closest"),Closest,TEXT("cm"),TEXT(">=134900"),Bay);
        Report.Expect(Farthest>0. && Farthest<=190000.,TEXT("shore"),TEXT("coast"),TEXT("farthest"),Farthest,TEXT("cm"),TEXT("<=190000"),Cape);
        UE_LOG(LogTemp,Display,TEXT("Landscape shore. Coast %.2f to %.2f km from the plaza, with over 15 m of cliff on %d of %d bearings. Longest walk to a place %.0f m from %.0f %.0f"),
            Closest*1e-5,Farthest*1e-5,Cliffs,Bearings,Trek,Remote.X,Remote.Y);
    }

    // A fighter who never leaves the road. Four nodes across each cell carry the
    // width that is free, and places join up from the widest way to the tightest.
    void Roads()
    {
        constexpr int Fine=4,Block=Fine*Fine,Row=Columns*Fine;
        constexpr double Corridor=400.,Core=270.,Grain=Gauge/Fine;
        enum {Off,Wet,Steep,Closed,Narrow,Fair,Broad};
        const auto& Places=ANightIsland::Places();
        TArray<int> Slot,Cells;
        Slot.Init(INDEX_NONE,Total);
        for(int I=0;I<Total;++I)
            if(ANightIsland::RoadDistance(FGround::Node(I,.5,.5))<Corridor+Gauge){Slot[I]=Cells.Num();Cells.Add(I);}
        const int Count=Cells.Num()*Block;
        auto Where=[&](int N){return FGround::Node(Cells[N/Block],(N%Fine+.5)/Fine,(N/Fine%Fine+.5)/Fine);};
        auto Raster=[&](int N)
        {
            const int I=Cells[N/Block];
            return ((I/Columns)*Fine+N/Fine%Fine)*Row+(I%Columns)*Fine+N%Fine;
        };
        auto Index=[&](int X,int Y)
        {
            const int S=X<Row && Y<Row?Slot[(Y/Fine)*Columns+X/Fine]:int(INDEX_NONE);
            return S==INDEX_NONE?int(INDEX_NONE):S*Block+(Y%Fine)*Fine+X%Fine;
        };
        TArray<uint8> State;
        TArray<int8> Town;
        TArray<float> Floor;
        State.SetNumZeroed(Count);
        Town.Init(INDEX_NONE,Count);
        Floor.SetNumZeroed(Count);
        ParallelFor(Cells.Num(),[&](int Cell)
        {
            for(int N=Cell*Block;N<(Cell+1)*Block;++N)
            {
                const V2 P=Where(N);
                if(ANightIsland::RoadDistance(P)>=Corridor)continue;
                const V Earth=ANightIsland::At(P.X,P.Y);
                const bool Firm=Earth.Z>=Dry && (Ground.Face(P)&FGround::Even)!=0;
                // A deck may carry the road where the ground cannot.
                const V Foot(P,Firm?Earth.Z:Solids.Top(Earth));
                int Lane=Narrow;
                if(!Firm && (Foot.Z<Dry || Foot.Z<Earth.Z+1.))Lane=Earth.Z<Dry?Wet:Steep;
                else if(Solids.Meets(Foot,48.,StepUp,Tall+6.))Lane=Closed;
                else if(!Solids.Meets(Foot,135.,StepUp,Tall+6.))Lane=Broad;
                else if(!Solids.Meets(Foot,90.,StepUp,Tall+6.))Lane=Fair;
                State[N]=uint8(Lane);
                Town[N]=int8(PlaceAt(P));
                Floor[N]=float(Foot.Z);
            }
        });

        // Whatever a village puts on its own streets is not a matter of roads,
        // so each place counts as one node that every lane inside it touches.
        struct FJoin {int Node,Least;};
        TArray<FJoin> Joins;
        TArray<int> Parent;
        TArray<uint16> Held;
        Parent.SetNumUninitialized(Count+Named);
        Held.SetNumZeroed(Count+Named);
        for(int N=0;N<Count+Named;++N)Parent[N]=N;
        for(int T=0;T<Named;++T)Held[Count+T]=uint16(1<<T);
        auto Root=[&](int N)
        {
            for(;Parent[N]!=N;N=Parent[N])Parent[N]=Parent[Parent[N]];
            return N;
        };
        auto Join=[&](int A,int B,int Least)
        {
            const int Ours=Root(A),Theirs=Root(B);
            if(Ours==Theirs)return;
            if(Least<Broad && Held[Ours]!=0 && Held[Theirs]!=0)Joins.Add(FJoin{B<Count && State[B]<State[A]?B:A,Least});
            Parent[Theirs]=Ours;
            Held[Ours]|=Held[Theirs];
        };
        auto Weave=[&](int Least)
        {
            for(int N=0;N<Count;++N)
            {
                if(State[N]<Least)continue;
                const int At=Raster(N);
                for(int Next:{Index(At%Row+1,At/Row),Index(At%Row,At/Row+1)})
                    if(Next!=INDEX_NONE && State[Next]>=Least && (Least==Wet || FMath::Abs(Floor[N]-Floor[Next])<140.f))Join(N,Next,Least);
                if(Town[N]>=0)Join(N,Count+Town[N],Least);
            }
            TSet<int> Roots;
            for(int T=0;T<Named;++T)Roots.Add(Root(Count+T));
            return Roots.Num();
        };
        const int AtBroad=Weave(Broad),AtFair=Weave(Fair),Pieces=Weave(Narrow);
        TArray<int> Bad[Broad],Stray;
        TArray<float> Grades;
        int Decks=0,Paved=0;
        double Top=0.;
        V TopAt=V::ZeroVector;
        for(int N=0;N<Count;++N)
        {
            if(State[N]==Off)continue;
            const V2 P=Where(N);
            const double Away=ANightIsland::RoadDistance(P);
            if(State[N]>=Narrow && Held[Root(N)]==0)Stray.Add(Raster(N));
            if(Away>=Core)continue;
            ++Paved;
            // Lamps belong at the edge of a road, so solids get a tighter core.
            if(State[N]<Narrow && Town[N]<0 && (State[N]!=Closed || Away<200.))Bad[State[N]].Add(Raster(N));
            if(State[N]<Narrow)continue;
            if(Floor[N]>ANightIsland::Height(P.X,P.Y)+1.){++Decks;continue;}
            const double Grade=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(ANightIsland::Normal(P.X,P.Y).Z,0.,1.)));
            Grades.Add(float(Grade));
            if(Grade>Top){Top=Grade;TopAt=ANightIsland::At(P.X,P.Y);}
        }
        FString Apart;
        for(int T=1;T<Named;++T)if(Root(Count+T)!=Root(Count))Apart+=TEXT(" ")+Tag(TEXT("T"),T);
        // Going on through whatever is closed shows where each break lies.
        Weave(Wet);
        TOptional<V> Break;
        int Breaks=0,Pinches=0;
        for(const auto& J:Joins)
        {
            const V2 P=Where(J.Node);
            const V Here=ANightIsland::At(P.X,P.Y);
            if(J.Least!=Wet)
            {
                Report.Find(TEXT("road_pinch"),++Pinches,Here,0.,J.Least==Fair?TEXT("the only road is under 2.7 m wide"):TEXT("the only road is under 1.8 m wide"));
                continue;
            }
            if(!Break)Break=Here;
            const int Why=State[J.Node];
            Report.Find(TEXT("road_break"),++Breaks,Here,0.,Why==Closed?TEXT("a solid closes the road"):
                Why==Wet?TEXT("the road is under water"):Why==Steep?TEXT("the road is too steep to walk"):TEXT("a ledge breaks the road"));
        }
        const FString Id=TEXT("island");
        if(!Break && !Apart.IsEmpty())Break=V(Places[0].At,Places[0].Floor);
        Report.Expect(Pieces==1,TEXT("road"),Id,TEXT("pieces"),Pieces,TEXT("networks"),TEXT("1"),Break);
        Report.Note(TEXT("road"),Id,TEXT("pieces_1_8_m"),AtFair,TEXT("networks"));
        Report.Note(TEXT("road"),Id,TEXT("pieces_2_7_m"),AtBroad,TEXT("networks"));
        Report.Note(TEXT("road"),Id,TEXT("length"),Paved*FMath::Square(Grain)/(2.*Core)*1e-5,TEXT("km"));
        Report.Note(TEXT("road"),Id,TEXT("on_decks"),Decks*FMath::Square(Grain*.01),TEXT("sq m"));
        Report.Note(TEXT("road"),Id,TEXT("steepest"),Top,TEXT("degrees"),TopAt);
        const double Middle=Report.Deciles(TEXT("road"),Id,TEXT("slope"),Grades,TEXT("degrees"));
        auto Foot=[&](int I){return ANightIsland::At((I%Row+.5)*Grain-NightReach::Half,(I/Row+.5)*Grain-NightReach::Half);};
        const double Area=FMath::Square(Grain*.01);
        const int Flooded=List(TEXT("road_wet"),Patches(Bad[Wet],Row),4,Area,Foot,TEXT("road surface under water"));
        const int Sheer=List(TEXT("road_steep"),Patches(Bad[Steep],Row),4,Area,Foot,TEXT("road surface too steep to walk"));
        const int Blocks=List(TEXT("road_solid"),Patches(Bad[Closed],Row),1,Area,Foot,TEXT("a solid stands on the road"));
        const int Loose=List(TEXT("road_apart"),Patches(Stray,Row),200,Area,Foot,TEXT("a stretch of road that no place connects to"));
        Report.Note(TEXT("road"),Id,TEXT("wet_stretches"),Flooded,TEXT("places"));
        Report.Note(TEXT("road"),Id,TEXT("steep_stretches"),Sheer,TEXT("places"));
        Report.Note(TEXT("road"),Id,TEXT("solids_on_road"),Blocks,TEXT("places"));
        Report.Note(TEXT("road"),Id,TEXT("loose_stretches"),Loose,TEXT("places"));
        if(!Apart.IsEmpty())UE_LOG(LogTemp,Error,TEXT("Landscape roads do not lead from T00 to%s"),*Apart);
        UE_LOG(LogTemp,Display,TEXT("Landscape roads. %.1f km, middle slope %.1f and steepest %.1f degrees. Places form %d networks, %d at 1.8 m wide, %d at 2.7 m. %d wet, %d steep, %d with solids"),
            Paved*FMath::Square(Grain)/(2.*Core)*1e-5,Middle,Top,Pieces,AtFair,AtBroad,Flooded,Sheer,Blocks);
    }

    // Walks a real fighter along a plan, twenty steps a second.
    FRide Drive(ANightFighter& Runner,const TArray<V2>& Points) const
    {
        FRide Out;
        constexpr float Dt=.05f;
        auto* Legs=Runner.GetCharacterMovement();
        const double Pace=(Runner.Sprinting?NightRules::DistancePace:Runner.Speed())*Dt;
        auto Put=[&](V2 P)
        {
            // The round foot of the capsule needs more height on a slope.
            const double Lift=Tall*.5+Girth*(1./ANightIsland::Normal(P.X,P.Y).Z-1.)+3.;
            Runner.SetActorLocation(ANightIsland::At(P.X,P.Y,Lift),false,nullptr,ETeleportType::TeleportPhysics);
            Legs->StopMovementImmediately();
            Legs->SetMovementMode(MOVE_Walking);
        };
        auto Walk=[&](V2 Goal,V2 Ahead,double Length)
        {
            const int Limit=FMath::CeilToInt32(2.*Length/Pace)+60;
            double Left=(Goal-V2(Runner.GetActorLocation()))|Ahead,Stall=0.;
            int Ticks=0;
            // Passing the far end is arriving, however wide of the point itself.
            while(Left>.5*Pace)
            {
                if(Stall>=1.5 || Ticks>=Limit)return false;
                const V2 Want=(Goal-V2(Runner.GetActorLocation())).GetSafeNormal();
                Runner.AddMovementInput(V(Want,0.),1.f,true);
                Legs->TickComponent(Dt,LEVELTICK_All,&Legs->PrimaryComponentTick);
                ++Ticks;
                const V Here=Runner.GetActorLocation();
                const double Rest=(Goal-V2(Here))|Ahead;
                Stall=Left-Rest<.2*Pace?Stall+Dt:0.;
                Left=Rest;
                if(Here.Z-Tall*.5<ANightIsland::Height(Here.X,Here.Y)-150.){++Out.Falls;return false;}
            }
            Out.Seconds+=Ticks*Dt;
            Out.Length+=Length;
            return true;
        };
        Put(Points[0]);
        for(int K=1;K<Points.Num();++K)
        {
            // Pieces of a hundred metres, so that a snag costs no more than one.
            const V2 From=Points[K-1],Leg=Points[K]-From;
            const int Pieces=FMath::CeilToInt32(Leg.Size()/10000.);
            for(int J=1;J<=Pieces;++J)
            {
                const V2 Goal=From+Leg*(double(J)/Pieces);
                if(Walk(Goal,Leg.GetSafeNormal(),Leg.Size()/Pieces))continue;
                Out.Snags.Add(Runner.GetActorLocation());
                Out.Lost+=Leg.Size()/Pieces;
                Put(Goal);
            }
        }
        return Out;
    }

    // Coast to coast every fifteen degrees and between all named places, on dry
    // walkable ground around the solids. Then a fighter proves four of them.
    void Crossings(ANightFighter& Runner)
    {
        constexpr int Across=12;
        Runner.SetControls(false,false,false,false);
        const double Run=Runner.Speed();
        Runner.SetControls(false,true,false,false);
        // The button is intent. Sustained speed now includes the recovery
        // part of each cycle. The timed runs below use the actual stamina.
        const double Dash=NightRules::DistancePace;
        // The movement component decides whether a slope costs any time.
        const bool Carries=Runner.GetCharacterMovement()->bMaintainHorizontalGroundVelocity;
        auto Reach=[Carries](const FCourse& Course){return Carries?Course.Flat:Course.Sloped;};
        const auto& Places=ANightIsland::Places();
        TArray<int> Hubs;
        for(int T=0;T<Named;++T)
        {
            const double Most=Places[T].Flatten+750.;
            Hubs.Add(Ground.Nearest(Places[T].At,Most));
            const bool On=Hubs[T]!=INDEX_NONE;
            Report.Expect(On,TEXT("travel"),Tag(TEXT("T"),T),TEXT("gap_to_mainland"),On?(Ground.Spot(Hubs[T])-Places[T].At).Size():Most,
                TEXT("cm"),TEXT("<flat radius + 750"),V(Places[T].At,Places[T].Floor));
        }
        TArray<FCourse> Shores,Pairs;
        Shores.SetNum(Across);
        Pairs.SetNum(Named*Named);
        ParallelFor(Across+Named,[&](int K)
        {
            if(K<Across)
            {
                const int A=Beaches[K*3],B=Beaches[K*3+36];
                if(A!=INDEX_NONE && B!=INDEX_NONE)Shores[K]=Ground.Course(Ground.Spread({B},A),A,B);
                return;
            }
            const int T=K-Across;
            if(Hubs[T]==INDEX_NONE)return;
            const TArray<uint16> Far=Ground.Spread({Hubs[T]});
            for(int S=0;S<T;++S)if(Hubs[S]!=INDEX_NONE)Pairs[S*Named+T]=Ground.Course(Far,Hubs[S],Hubs[T]);
        });
        TArray<double> Times;
        for(int K=0;K<Across;++K)
        {
            const FCourse& Course=Shores[K];
            const FString Id=FString::Printf(TEXT("D%03d"),K*15);
            const bool Found=Course.Points.Num()>1;
            if(!Report.Expect(Found,TEXT("crossing"),Id,TEXT("dry_route"),Found?1.:0.,TEXT("route"),TEXT("1")))continue;
            const V2 From=Course.Points[0];
            const V Here=ANightIsland::At(From.X,From.Y);
            const double Crow=(Course.Points.Last()-From).Size(),Far=Reach(Course);
            Times.Add(Far/Run/60.);
            Report.Note(TEXT("crossing"),Id,TEXT("straight"),Crow*.01,TEXT("m"),Here);
            Report.Note(TEXT("crossing"),Id,TEXT("route"),Course.Flat*.01,TEXT("m"),Here);
            Report.Note(TEXT("crossing"),Id,TEXT("detour"),Course.Flat/FMath::Max(1.,Crow),TEXT("ratio"),Here);
            Report.Note(TEXT("crossing"),Id,TEXT("climb"),Course.Climb*.01,TEXT("m"),Here);
            Report.Note(TEXT("crossing"),Id,TEXT("run"),Far/Run/60.,TEXT("min"),Here);
            Report.Note(TEXT("crossing"),Id,TEXT("sprint"),Far/Dash/60.,TEXT("min"),Here);
            UE_LOG(LogTemp,Display,TEXT("Landscape crossing %s. %.0f m straight, %.0f m on foot, %.0f m climbed. Run %.1f min, sprint %.1f min"),
                *Id,Crow*.01,Course.Flat*.01,Course.Climb*.01,Far/Run/60.,Far/Dash/60.);
            double Gone=0.;
            for(int J=0;J<Course.Points.Num();++J)
            {
                const V2 P=Course.Points[J];
                if(J>0)Gone+=(P-Course.Points[J-1]).Size();
                Report.Courses.Appendf(TEXT("%s,%d,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f\n"),*Id,J,P.X,P.Y,ANightIsland::Height(P.X,P.Y),
                    Gone*.01,Gone/Run,Gone/Dash);
            }
        }
        Times.Sort();
        const double Median=Times.IsEmpty()?0.:Times[Times.Num()/2];
        int Inside=0,Quick=0;
        for(double Time:Times)
        {
            if(Time>=10. && Time<=15.)++Inside;
            if(Time*Run/Dash<10.)++Quick;
        }
        // Opposite shores should fit the target at either steady movement speed.
        // Do not let a good median conceal one narrow or excessively long route.
        Report.Expect(Median>=10. && Median<=15.,TEXT("crossing"),TEXT("island"),TEXT("run_median"),Median,TEXT("min"),TEXT("10 to 15"));
        Report.Expect(Dash>Run && Inside==Across && Quick==0,TEXT("crossing"),TEXT("island"),TEXT("courses_outside_budget"),
                      Across-Inside+Quick,TEXT("exceptions"),TEXT("0"));
        Report.Note(TEXT("crossing"),TEXT("island"),TEXT("sprint_median"),Median*Run/Dash,TEXT("min"));
        Report.Note(TEXT("crossing"),TEXT("island"),TEXT("run_in_10_to_15"),Inside,TEXT("of 12"));
        Report.Note(TEXT("crossing"),TEXT("island"),TEXT("sprint_under_10"),Quick,TEXT("of 12"));
        Report.Note(TEXT("crossing"),TEXT("island"),TEXT("run_speed"),Run,TEXT("cm/s"));
        Report.Note(TEXT("crossing"),TEXT("island"),TEXT("sprint_speed"),Dash,TEXT("cm/s"));
        for(int S=0;S<Named;++S)for(int T=S+1;T<Named;++T)
        {
            const FCourse& Course=Pairs[S*Named+T];
            if(Course.Points.Num()<2)continue;
            const FString Id=Tag(TEXT("T"),S)+Tag(TEXT("T"),T);
            const V There(Places[T].At,Places[T].Floor);
            const double Crow=(Course.Points.Last()-Course.Points[0]).Size();
            Report.Note(TEXT("travel"),Id,TEXT("route"),Course.Flat*.01,TEXT("m"),There);
            Report.Note(TEXT("travel"),Id,TEXT("detour"),Course.Flat/FMath::Max(1.,Crow),TEXT("ratio"),There);
            Report.Note(TEXT("travel"),Id,TEXT("run"),Reach(Course)/Run/60.,TEXT("min"),There);
            Report.Note(TEXT("travel"),Id,TEXT("sprint"),Reach(Course)/Dash/60.,TEXT("min"),There);
        }

        double Planned=0.,Covered=0.,Spent=0.,Due=0.;
        int Falls=0,Stops=0,Drives=0;
        const double Begin=FPlatformTime::Seconds();
        for(int K=0;K<Across;K+=3)for(bool Sprint:{false,true})
        {
            // A slow machine proves fewer of them instead of taking longer.
            if(Shores[K].Points.Num()<2 || FPlatformTime::Seconds()-Begin>12.)continue;
            TArray<V2> Points=Shores[K].Points;
            if(Sprint)for(int J=0;J<Points.Num()/2;++J)Points.Swap(J,Points.Num()-1-J);
            Runner.Travel()->ResetMotion();
            Runner.SetControls(false,Sprint,false,false);
            const FRide Ride=Drive(Runner,Points);
            const FString Id=FString::Printf(TEXT("D%03d%s"),K*15,Sprint?TEXT("S"):TEXT("R"));
            const double Share=Ride.Length/FMath::Max(1.,Ride.Length+Ride.Lost);
            const double Plan=Share*Reach(Shores[K])/(Sprint?Dash:Run);
            ++Drives;
            Planned+=Ride.Length+Ride.Lost;
            Covered+=Ride.Length;
            Spent+=Ride.Seconds;
            Due+=Plan;
            Falls+=Ride.Falls;
            Report.Note(TEXT("driven"),Id,TEXT("covered"),Ride.Length*.01,TEXT("m"));
            Report.Note(TEXT("driven"),Id,TEXT("time"),Ride.Seconds/60.,TEXT("min"));
            Report.Note(TEXT("driven"),Id,TEXT("against_plan"),Ride.Seconds/FMath::Max(1.,Plan),TEXT("ratio"));
            Report.Note(TEXT("driven"),Id,TEXT("snags"),Ride.Snags.Num(),TEXT("places"));
            for(const V& Snag:Ride.Snags)Report.Find(TEXT("snag"),++Stops,Snag,0.,TEXT("a fighter stopped on planned course ")+Id);
        }
        const double Ratio=Spent/FMath::Max(1.,Due),Share=100.*Covered/FMath::Max(1.,Planned);
        Report.Expect(Falls==0,TEXT("driven"),TEXT("island"),TEXT("falls"),Falls,TEXT("falls"),TEXT("0"));
        Report.Expect(Share>=80.,TEXT("driven"),TEXT("island"),TEXT("covered"),Share,TEXT("percent"),TEXT(">=80"));
        Report.Expect(Ratio>.9 && Ratio<1.2,TEXT("driven"),TEXT("island"),TEXT("against_plan"),Ratio,TEXT("ratio"),TEXT("0.9 to 1.2"));
        UE_LOG(LogTemp,Display,TEXT("Landscape crossings. Median %.1f min at a run, %.1f at a sprint. Of %d ways, %d run in 10 to 15 and %d sprint in under 10"),
            Median,Median*Run/Dash,Times.Num(),Inside,Quick);
        UE_LOG(LogTemp,Display,TEXT("Landscape driven. %d of 8 crossings, %.1f%% covered in %.3f of the planned time, %d snags, %d falls"),
            Drives,Share,Ratio,Stops,Falls);
    }

    // Distance to the nearest floor where crouching breaks this line of fire.
    double Shelter(V2 Here,V Barrel) const
    {
        for(double Run:{0.,150.,300.,500.,750.,1000.,1400.,2000.})
            for(int K=0;K<(Run>0.?12:1);++K)
            {
                const double Turn=K*UE_DOUBLE_TWO_PI/12.;
                const V2 P=Here+V2(FMath::Cos(Turn),FMath::Sin(Turn))*Run;
                if(Ground.Face(P)!=FGround::Sound)continue;
                const V Foot=ANightIsland::At(P.X,P.Y);
                if(Solids.Meets(Foot,Girth+4.,StepUp,Tall))continue;
                if(Blocked(Barrel,Foot+V(0,0,DuckHead)) && Blocked(Barrel,Foot+V(0,0,DuckChest)))return Run;
            }
        return Nowhere;
    }
    void Look(FSpot& S) const
    {
        const V2 Here=Ground.Spot(S.Cell);
        const V Foot=ANightIsland::At(Here.X,Here.Y),Eye=Foot+V(0,0,EyeUp);
        // Where a rival can stand, near enough to a point.
        auto Rival=[&](V2 P,V& Spot)
        {
            if(FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>NightReach::Half)return false;
            const int I=FGround::CellAt(P);
            if(Ground.Pick[I]==FGround::Shut)return false;
            const V2 Stand=Ground.Spot(I);
            Spot=ANightIsland::At(Stand.X,Stand.Y);
            return true;
        };
        auto Shows=[&](V From,V Spot){return !Blocked(From,Spot+V(0,0,HeadUp)) || !Blocked(From,Spot+V(0,0,ChestUp));};
        V There=V::ZeroVector;
        for(int A=0;A<16;++A)
        {
            const double Turn=(A+.5)*UE_DOUBLE_TWO_PI/16.;
            const V2 Out(FMath::Cos(Turn),FMath::Sin(Turn));
            for(int Band=0;Band<Bands;++Band)
            {
                if(!Rival(Here+Out*Ranges[Band],There))continue;
                ++S.Stood[Band];
                if(!Shows(Eye,There))continue;
                ++S.Seen[Band];
                S.Longest=FMath::Max(S.Longest,Ranges[Band]);
            }
        }
        // Eight rifles, one at a time. Streets are fought at a third of the range.
        for(int A=0;A<8;++A)
        {
            const double Turn=(A+.25)*UE_DOUBLE_TWO_PI/8.;
            if(!Rival(Here+V2(FMath::Cos(Turn),FMath::Sin(Turn))*(S.Group<Named?2500.:7500.),There))continue;
            ++S.Threats;
            const V Barrel=There+V(0,0,EyeUp);
            if(!Shows(Barrel,Foot))continue;
            const double Run=Shelter(Here,Barrel);
            S.Cover+=Run;
            if(Run>=Nowhere)++S.Bare;
        }
        if(S.Threats>0)S.Cover/=S.Threats;
    }

    // Sight and cover from standing eye height, every 60 m over the island and
    // every 7.5 m in the named places. All of it is for comparison, not a limit.
    void Cover()
    {
        TArray<FSpot> Spots;
        for(int I=0;I<Total;++I)
        {
            const int X=I%Columns,Y=I/Columns;
            const bool Coarse=X%16==8 && Y%16==8;
            if(Ground.Zone[I]!=Ground.Home || (!Coarse && (X%2!=0 || Y%2!=0)))continue;
            const V2 P=Ground.Spot(I);
            const int Group=PlaceAt(P);
            if(Group==INDEX_NONE && !Coarse)continue;
            FSpot& S=Spots.AddDefaulted_GetRef();
            S.Cell=I;
            S.Region=NightReach::Climate(P).Region();
            S.Group=Group==INDEX_NONE?Named+S.Region:Group;
        }
        ParallelFor(Spots.Num(),[&](int K){Look(Spots[K]);});

        // One line from every spot, once through the plan and once through the
        // physics scene. A line that only grazes something may go either way.
        int Differ=0;
        TOptional<V> Odd;
        for(int K=0;K<Spots.Num();++K)
        {
            const double Turn=K*2.399963;
            const V2 Here=Ground.Spot(Spots[K].Cell),There=Here+V2(FMath::Cos(Turn),FMath::Sin(Turn))*(K%3==0?2500.:7500.);
            const V A=ANightIsland::At(Here.X,Here.Y,EyeUp),B=ANightIsland::At(There.X,There.Y,ChestUp);
            if(Blocked(A,B)==World->LineTraceTestByChannel(A,B,ECC_Visibility,Query))continue;
            ++Differ;
            Odd=A;
        }
        const double Wrong=100.*Differ/FMath::Max(1,Spots.Num());
        Report.Expect(Wrong<=1.,TEXT("cover"),TEXT("rays"),TEXT("plan_against_physics"),Wrong,TEXT("percent"),TEXT("<=1"),Odd);

        Report.Spots=TEXT("grid_x,grid_y,x,y,z,group,region,clearance_cm,road_cm,loot_m,place_m,sight_20,sight_40,sight_75,sight_140,sight_250,"
            "longest_cm,threats,bare,cover_cm\n");
        TArray<int> Bare;
        for(int G=0;G<Named+8;++G)
        {
            const FString Id=G<Named?Tag(TEXT("T"),G):FString::Printf(TEXT("R%d"),G-Named);
            int Seen[Bands]={},Stood[Bands]={},Count=0,Exposed=0;
            TArray<float> Runs;
            for(const auto& S:Spots)
            {
                if(S.Group!=G)continue;
                ++Count;
                if(S.Threats>0)Runs.Add(float(S.Cover));
                for(int Band=0;Band<Bands;++Band){Seen[Band]+=S.Seen[Band];Stood[Band]+=S.Stood[Band];}
                if(S.Exposed()){++Exposed;if(G>=Named)Bare.Add(S.Cell);}
                const V2 P=Ground.Spot(S.Cell);
                const int Loot=ToLoot[S.Cell],Place=ToPlace[S.Cell];
                Report.Spots.Appendf(TEXT("%d,%d,%.0f,%.0f,%.0f,%s,%d,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%d,%d,%.0f\n"),
                    S.Cell%Columns,S.Cell/Columns,P.X,P.Y,ANightIsland::Height(P.X,P.Y),*Id,S.Region,NightReach::Clearance(P),
                    ANightIsland::RoadDistance(P),Loot==MAX_uint16?-1.:FGround::Metres(Loot),Place==MAX_uint16?-1.:FGround::Metres(Place),
                    S.Sight(0),S.Sight(1),S.Sight(2),S.Sight(3),S.Sight(4),S.Longest,S.Threats,S.Bare,S.Cover);
            }
            if(Count==0)continue;
            const double Middle=Report.Deciles(TEXT("cover"),Id,TEXT("run_to_cover"),Runs,TEXT("cm"));
            const double Share=100.*Exposed/Count;
            Report.Note(TEXT("cover"),Id,TEXT("observers"),Count,TEXT("spots"));
            Report.Note(TEXT("cover"),Id,TEXT("exposed"),Share,TEXT("percent"));
            for(int Band=0;Band<Bands;++Band)if(Stood[Band]>0)
                Report.Note(TEXT("cover"),Id,*FString::Printf(TEXT("sight_%d_m"),int(Ranges[Band]*.01)),100.*Seen[Band]/Stood[Band],TEXT("percent"));
            if(G<Named)continue;
            Regions[G-Named].Cover=Middle;
            Regions[G-Named].Exposed=Share;
        }
        const double Area=FMath::Square(16.*Gauge*.01);
        const int Open=List(TEXT("open_ground"),Patches(Bare,Columns,16),1,Area,&CellFoot,TEXT("no cover within 20 m from most rifles at 75 m"));
        UE_LOG(LogTemp,Display,TEXT("Landscape cover. %d observers, %d stretches of open ground. Plan and physics differ on %.2f%% of lines"),
            Spots.Num(),Open,Wrong);
        for(int R=0;R<8;++R)
        {
            const FRegion& Sum=Regions[R];
            UE_LOG(LogTemp,Display,TEXT("Landscape R%d %s. %.0f ha, %.0f%% landable, %.0f%% on solids, %.0f%% too steep. Loot %.0f m, cover %.1f m, %.0f%% exposed"),
                R,NightReach::Region(R),Sum.Hectares,Sum.Landable,Sum.Roofs,Sum.Steep,Sum.Loot,Sum.Cover*.01,Sum.Exposed);
        }
    }

    // The land under each reserved plot. What is built there is tested elsewhere.
    void Plots()
    {
        const auto& Lots=NightReach::Lots();
        Report.Plots=TEXT("lot,place,kind,edition,x,y,z,radius_cm,clearance_cm,level_error_cm,landable,solids,loot,road_cm,mainland_cm,place_m\n");
        int Alone=0,Uneven=0,Unmarked=0;
        for(int K=0;K<Lots.Num();++K)
        {
            const auto& Lot=Lots[K];
            const V2 P(Lot.Origin);
            double Error=0.;
            int Free=0,Loot=0;
            for(int J=0;J<64;++J)
            {
                const double Share=FMath::Sqrt((J+.5)/64.),Turn=J*2.399963;
                const V2 Out(FMath::Cos(Turn),FMath::Sin(Turn));
                const V2 Pad=P+Out*(Share*.8*Lot.Radius),Around=P+Out*(Share*(Lot.Radius+1500.));
                Error=FMath::Max(Error,FMath::Abs(ANightIsland::Height(Pad.X,Pad.Y)-Lot.Origin.Z));
                const V Foot=ANightIsland::At(Around.X,Around.Y);
                if(Foot.Z>=Dry && (Ground.Face(Around)&FGround::Even)!=0 && !Solids.Meets(Foot,Girth,StepUp,1e5))++Free;
            }
            const double Edge=FMath::Square(Lot.Radius+200.);
            for(const V& Cache:Land.Caches)if((V2(Cache)-P).SizeSquared()<Edge)++Loot;
            for(const auto& Chest:Land.Architecture.Rooms)if((V2(Chest.Foot)-P).SizeSquared()<Edge)++Loot;
            const int Way=Ground.Nearest(P,Lot.Radius+1500.),Far=Way==INDEX_NONE?MAX_uint16:ToPlace[Way];
            const double Gap=Way==INDEX_NONE?-1.:(Ground.Spot(Way)-P).Size();
            Report.Plots.Appendf(TEXT("L%04d,%s,%d,%d,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.3f,%d,%d,%.0f,%.0f,%.0f\n"),K,*ANightIsland::NameAt(Lot.Origin),
                Lot.Kind,Lot.Edition,P.X,P.Y,Lot.Origin.Z,Lot.Radius,NightReach::Clearance(P),Error,Free/64.,Solids.Within(P,Lot.Radius+200.),Loot,
                ANightIsland::RoadDistance(P),Gap,Far==MAX_uint16?-1.:FGround::Metres(Far));
            if(Way==INDEX_NONE)
                Report.Find(TEXT("plot_alone"),++Alone,Lot.Origin,0.,FString::Printf(TEXT("no dry way from the mainland to plot L%04d"),K));
            if(Error>150.)
                Report.Find(TEXT("plot_uneven"),++Uneven,Lot.Origin,0.,FString::Printf(TEXT("ground under plot L%04d is %.0f cm off its level"),K,Error));
            if(NightReach::Clearance(P)>0.f)
                Report.Find(TEXT("plot_unmarked"),++Unmarked,Lot.Origin,0.,FString::Printf(TEXT("clearance reads as open land inside plot L%04d"),K));
        }
        Report.Note(TEXT("plots"),TEXT("island"),TEXT("count"),Lots.Num(),TEXT("plots"));
        Report.Note(TEXT("plots"),TEXT("island"),TEXT("cut_off"),Alone,TEXT("plots"));
        Report.Note(TEXT("plots"),TEXT("island"),TEXT("uneven"),Uneven,TEXT("plots"));
        Report.Note(TEXT("plots"),TEXT("island"),TEXT("unmarked"),Unmarked,TEXT("plots"));
        UE_LOG(LogTemp,Display,TEXT("Landscape plots. %d reserved, %d cut off from the mainland, %d uneven, %d without clearance"),
            Lots.Num(),Alone,Uneven,Unmarked);
    }
};

// What the rest of the survey takes for granted.
static bool Contract(const ANightIsland& Land,FReport& Report)
{
    const auto& Places=ANightIsland::Places();
    if(!Report.Expect(Places.Num()>=Named,TEXT("contract"),TEXT("island"),TEXT("places"),Places.Num(),TEXT("places"),TEXT(">=10")))return false;
    if(!Report.Expect(Land.Ready(),TEXT("contract"),TEXT("island"),TEXT("ready"),Land.Ready()?1.:0.,TEXT("island"),TEXT("1")))return false;
    const auto* Model=GetDefault<ANightFighter>();
    const auto* Capsule=Model->GetCapsuleComponent();
    const double Differs=FMath::Max3(FMath::Abs(Capsule->GetUnscaledCapsuleRadius()-Girth),
        FMath::Abs(2.*Capsule->GetUnscaledCapsuleHalfHeight()-Tall),FMath::Abs(Model->GetCharacterMovement()->MaxStepHeight-StepUp));
    Report.Expect(Differs<.5,TEXT("contract"),TEXT("fighter"),TEXT("body_differs"),Differs,TEXT("cm"),TEXT("<0.5"));
    for(int T=0;T<Named;++T)
    {
        const auto& Place=Places[T];
        const FString Id=Tag(TEXT("T"),T);
        const V Here(Place.At,Place.Floor);
        const double Moved=(Place.At-V2(Anchors[T].X,Anchors[T].Y)).Size();
        Report.Expect(Moved<500.,TEXT("contract"),Id,TEXT("moved"),Moved,TEXT("cm"),TEXT("<500"),Here);
        if(T>=Villages)continue;
        Report.Expect(FMath::Abs(Place.Flatten-Anchors[T].Flatten)<1.,TEXT("contract"),Id,TEXT("flat_radius"),Place.Flatten,TEXT("cm"),TEXT("unchanged"),Here);
        const int Region=NightReach::Climate(Place.At).Region();
        Report.Expect(Region==T,TEXT("contract"),Id,TEXT("climate"),Region,TEXT("region"),TEXT("its own"),Here);
    }
    return true;
}

static void Match(FReport& Report,const TCHAR* Id,const FDrift& Drift)
{
    if(Drift.Found)UE_LOG(LogTemp,Error,TEXT("Landscape layout differs from the %s. %s"),Id,*Drift.Detail);
    Report.Expect(!Drift.Found,TEXT("layout"),Id,TEXT("differs"),Drift.Found?1.:0.,TEXT("tables"),TEXT("0"),Drift.At);
}

static bool Examine(UWorld* World)
{
    auto* State=World->GetGameState<ANightState>();
    const ANightIsland* Island=State?State->Prepare():nullptr;
    if(!Island)return false;
    const double Start=FPlatformTime::Seconds();
    const TCHAR* Command=FCommandLine::Get();
    const bool Rendered=FApp::CanEverRender();
    if(FParse::Param(Command,TEXT("NightProofWalls")) &&
       (!Rendered || Island->Architecture.VerifiedPanels==0 || Island->Architecture.WallErrors>0))
    {
        UE_LOG(LogTemp,Error,TEXT("Landscape did not pass the rendered panel comparison"));
        return false;
    }
    FString Label,Twin,Laps;
    if(!FParse::Value(Command,TEXT("NightOut="),Label) || !UWardrobe::IsKey(Label))Label=TEXT("landscape");
    FReport Report;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Runner=Contract(*Island,Report)?World->SpawnActor<ANightFighter>(V(0,0,40000),FRotator::ZeroRotator,Params):nullptr;
    if(!Runner)
    {
        UE_LOG(LogTemp,Error,TEXT("Landscape checks need the ten named places, a finished island and a fighter"));
        Report.Save(Label);
        return false;
    }
    Runner->Enter(TEXT("runner"),TEXT("Courier"),TEXT("sol"),true,432);
    Runner->Gliding=false;
    Runner->GetCharacterMovement()->GravityScale=1.31f;

    // The island in play was laid out on this thread. A match lays it out on a
    // worker, and both have to give the same place. Only without a renderer,
    // where a second copy carries no art. It runs beside the rest of the survey.
    TFuture<FString> Again;
    if(!Rendered)Again=Async(EAsyncExecution::ThreadPool,[]()
    {
        const TSharedPtr<FNightLandscape> Plans=FNightLandscape::Build();
        return Manifest(Plans->Obstacles,Plans->Architecture,Plans->Passages,Plans->Caches);
    });

    double Since=Start;
    auto Lap=[&](const TCHAR* Name)
    {
        const double Time=FPlatformTime::Seconds();
        Laps+=FString::Printf(TEXT(" %s %.2f"),Name,Time-Since);
        Since=Time;
    };
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightLandscape),false,Runner);
    FSurvey Survey(World,*Island,*Runner,Query,Report);
    const FGround& Ground=Survey.Ground;
    const int Mainland=Ground.Home==INDEX_NONE?0:Ground.Sizes[Ground.Home];
    Lap(TEXT("ground"));
    Report.Solids=Manifest(Island->Obstacles,Island->Architecture,Island->Passages,Island->Caches);
    const int Laid=Report.Solids.Len();
    Survey.Colliders();
    Lap(TEXT("solids"));
    Survey.Terrain();
    Lap(TEXT("terrain"));
    UE_LOG(LogTemp,Display,TEXT("Landscape layout digest %016llx, %s"),Digest(Report.Solids),Rendered?TEXT("rendered"):TEXT("headless"));
    if(FParse::Value(Command,TEXT("NightTwin="),Twin))
    {
        FString Theirs;
        FDrift Drift;
        if(UWardrobe::IsKey(Twin) && FFileHelper::LoadFileToString(Theirs,*(FPaths::ProjectSavedDir()/(Twin+TEXT("-solids.csv")))))
            Drift=Compare(Report.Solids,Theirs);
        else
        {
            Drift.Found=true;
            Drift.Detail=TEXT("Its solids table is missing");
        }
        Match(Report,TEXT("twin"),Drift);
        Lap(TEXT("twin"));
    }
    if(Report.Expect(Mainland>Total/8,TEXT("contract"),TEXT("island"),TEXT("mainland"),Mainland*FMath::Square(Gauge)*1e-10,TEXT("sq km"),TEXT(">1.8")))
    {
        Survey.Landing();
        Lap(TEXT("landing"));
        Survey.Shore();
        Lap(TEXT("shore"));
        Survey.Roads();
        Lap(TEXT("roads"));
        Survey.Crossings(*Runner);
        Lap(TEXT("crossings"));
        Survey.Cover();
        Lap(TEXT("cover"));
        Survey.Plots();
        Lap(TEXT("plots"));
    }
    if(Again.IsValid())
    {
        const FString Theirs=Again.Get();
        Match(Report,TEXT("rebuild"),Compare(FStringView(Report.Solids).Left(Laid),Theirs));
        Lap(TEXT("rebuild"));
    }
    Runner->Destroy();
    const bool Passed=Report.Save(Label) && Report.Failed==0;
    const TCHAR* Verdict=Passed?TEXT("passed"):TEXT("failed");
    UE_LOG(LogTemp,Display,TEXT("Landscape checks %s. %d passed, %d failed, %d places to look at, %.1f s (%s ). Tables %s-*.csv"),
        Verdict,Report.Passed,Report.Failed,Report.Found,FPlatformTime::Seconds()-Start,*Laps,*Label);
    return Passed;
}

// From here on it is -NightGradeAudit, which runs instead of the survey. Which
// ground could strand a player? Only what is there for good has a say. Whatever
// has a panel can be broken, so houses, decks, trees and boulders neither close
// a way nor open one. That leaves the terrain and the few solids without one.

// What a body can do, asked of a fighter who has just been launched. It is left
// on foot and at a sprint.
struct FGait
{
    // Once the fight is on, ANightMode::Tick takes Toll each second from a centre
    // lower than Surf or farther out than Outer. Shields are no help against it.
    static constexpr double Surf=19.,Outer=191500.,Toll=25.;
    double Glide,Sink,Pull,Run,Upright,Step,Hop,Radius,Half,Breath;

    explicit FGait(ANightFighter& Runner)
    {
        auto* Legs=Runner.GetCharacterMovement();
        Glide=Runner.Speed();
        Sink=-Legs->Velocity.Z;
        Pull=-Legs->GetGravityZ();
        Runner.Gliding=false;
        Legs->GravityScale=1.31f;
        Runner.SetControls(false,true,false,false);
        Run=Runner.Speed();
        Upright=Legs->GetWalkableFloorZ();
        Step=Legs->MaxStepHeight;
        // With the key held for as long as that helps.
        Hop=Legs->JumpZVelocity*(Runner.JumpMaxHoldTime-.5*Legs->JumpZVelocity/Legs->GetGravityZ());
        Radius=Runner.GetCapsuleComponent()->GetScaledCapsuleRadius();
        Half=Runner.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        // Seconds in deep water that nobody lives through, not even with full
        // health and by going in right after a toll.
        Breath=FMath::CeilToDouble(Runner.Health/Toll);
    }
    // Ground a glider covers while it comes down this far, as on the game's map.
    double Carry(double Drop) const
    {
        return Drop>0.?Glide*(FMath::Sqrt(Sink*Sink+2.*Pull*Drop)-Sink)/Pull:0.;
    }
};

// Bare ground as feet find it. A terrain triangle is flat, so either all of it
// can be stood on or none, and the depth where wading ends cuts it along a line.
// Triangles make a patch where they share an edge that is not all too deep, and
// each is in just one.
struct FGrade
{
    struct FRim {int Next; double Low,High;};
    struct FFord {double Wet=-1.; V2 From=V2::ZeroVector,Way=V2::ZeroVector;};
    enum : uint8 {Shut,Sheer,Firm};
    // Square metres in one triangle.
    static constexpr double Piece=Gauge*Gauge*.5e-4;
    const FGait& Body;
    const TArray<float> Level;
    const double Deep,Steepest;
    TArray<uint8> Kind;
    TArray<int> Patch,Order,First;
    TArray<double> Play,Land;
    int Home=INDEX_NONE;

    FGrade(TArray<float> Heights,const FSolids& Fixed,const FGait& Gait)
        :Body(Gait),Level(MoveTemp(Heights)),Deep(FGait::Surf-Gait.Half),
         Steepest((1./FMath::Square(Gait.Upright)-1.)*FMath::Square(Gauge))
    {
        Kind.SetNumUninitialized(2*Total);
        Patch.Init(INDEX_NONE,2*Total);
        ParallelFor(Columns,[&](int Y)
        {
            for(int T=2*Columns*Y;T<2*Columns*(Y+1);++T)
            {
                double Z[3];
                Corners(T,Z);
                const V2 Mid=Middle(T);
                // The outermost cells all lie beyond Outer, so whatever is not
                // shut has a neighbour on each side.
                const bool Gone=FMath::Max3(Z[0],Z[1],Z[2])<=Deep || Mid.SizeSquared()>FMath::Square(FGait::Outer) ||
                    Fixed.Meets(V(Mid,(Z[0]+Z[1]+Z[2])/3.),Body.Radius,Body.Step,2.*Body.Half);
                Kind[T]=Gone?Shut:Gentle(Z)?Firm:Sheer;
            }
        });
        Order.Reserve(Total);
        for(int Seed=0;Seed<2*Total;++Seed)
        {
            if(Kind[Seed]!=Firm || Patch[Seed]!=INDEX_NONE)continue;
            const int Id=First.Add(Order.Num());
            double Wading=0.,Above=0.;
            Patch[Seed]=Id;
            Order.Add(Seed);
            for(int J=First[Id];J<Order.Num();++J)
            {
                const int T=Order[J];
                double Z[3];
                Corners(T,Z);
                Wading+=Piece*Share(Z,Deep);
                Above+=Piece*Share(Z,Dry);
                for(int K=0;K<3;++K)
                {
                    // Only the centre of a body drowns, so any neck will do.
                    const FRim R=Rim(T,K);
                    if(R.High<=Deep || Kind[R.Next]!=Firm || Patch[R.Next]!=INDEX_NONE)continue;
                    Patch[R.Next]=Id;
                    Order.Add(R.Next);
                }
            }
            Play.Add(Wading);
            Land.Add(Above);
            if(Home==INDEX_NONE || Wading>Play[Home])Home=Id;
        }
        First.Add(Order.Num());
    }

    // Two triangles to a cell, split as the terrain is. The first and the last
    // corner are the ends of the diagonal.
    void Corners(int T,double (&Z)[3]) const
    {
        const int I=T/2,N=I/Columns*(Columns+1)+I%Columns;
        Z[0]=Level[N];
        Z[1]=Level[N+((T&1)!=0?Columns+1:1)];
        Z[2]=Level[N+Columns+2];
    }
    bool Gentle(const double (&Z)[3]) const {return FMath::Square(Z[1]-Z[0])+FMath::Square(Z[2]-Z[1])<=Steepest;}
    static V2 Middle(int T)
    {
        const bool Odd=(T&1)!=0;
        return FGround::Node(T/2,Odd?1./3.:2./3.,Odd?2./3.:1./3.);
    }
    static int Under(V2 P)
    {
        const int X=FGround::Line(P.X),Y=FGround::Line(P.Y);
        return 2*(Y*Columns+X)+((P.X+NightReach::Half)/Gauge-X>(P.Y+NightReach::Half)/Gauge-Y?0:1);
    }
    // The same as ANightIsland::Height, but of this ground and not the island.
    double Height(V2 P) const
    {
        const double U=(P.X+NightReach::Half)/Gauge-FGround::Line(P.X),W=(P.Y+NightReach::Half)/Gauge-FGround::Line(P.Y);
        double Z[3];
        Corners(Under(P),Z);
        return Z[0]+FMath::Max(U,W)*(Z[1]-Z[0])+FMath::Min(U,W)*(Z[2]-Z[1]);
    }
    // How much of a triangle is higher than a mark, from none to all.
    static double Share(const double (&Z)[3],double Mark)
    {
        const double A=FMath::Min3(Z[0],Z[1],Z[2]),C=FMath::Max3(Z[0],Z[1],Z[2]),B=Z[0]+Z[1]+Z[2]-A-C;
        if(A>=Mark)return 1.;
        if(C<=Mark)return 0.;
        return B>Mark?1.-FMath::Square(Mark-A)/((B-A)*(C-A)):FMath::Square(C-Mark)/((C-A)*(C-B));
    }
    // What lies over one edge, and the heights along it that are not too deep. The
    // diagonal comes first, then the legs on either side of the middle corner.
    FRim Rim(int T,int K) const
    {
        double Z[3];
        Corners(T,Z);
        const bool Odd=(T&1)!=0;
        const double A=Z[K==2?1:0],B=Z[K==1?1:2];
        const int Next=K==0?(T^1):K==1?(Odd?T-3:T+1-2*Columns):(Odd?T-1+2*Columns:T+3);
        return {Next,FMath::Max(Deep,FMath::Min(A,B)),FMath::Max(A,B)};
    }
    bool Rimmed(int T) const
    {
        for(int K=0;K<3;++K)if(Patch[Rim(T,K).Next]!=Patch[T])return true;
        return false;
    }

    // The patches that feet can leave for the mainland, or else reach from it.
    // On sheer ground a body rises by one jump at most, and from there it only
    // falls. The wary rules charge a step for each sheer triangle. The kind ones
    // let it edge along a cliff for ever, and its round foot catch a rim. That is
    // more than the game allows, except that a body can jump again where it is
    // wedged between two sheer sides. The real fighter has to settle those.
    TArray<uint8> Flow(bool Leaving,bool Wary) const
    {
        const double Leap=Wary?Body.Hop:Body.Hop+Body.Radius,Loss=Wary?Body.Step:0.;
        struct FFall
        {
            float Key;
            int At;
            bool operator<(const FFall& B) const {return Key<B.Key;}
        };
        // On the way out, the least height on a sheer triangle that still leads
        // home. On the way in, the greatest there is, with its sign turned. The
        // smaller the better in both, so one search will do.
        TArray<float> Best;
        TArray<uint8> Reached;
        TArray<int> Waiting;
        TArray<FFall> Falls;
        Best.Init(FLT_MAX,2*Total);
        Reached.SetNumZeroed(Play.Num());
        auto Admit=[&](int Id){if(Reached[Id]==0){Reached[Id]=1;Waiting.Add(Id);}};
        auto Spread=[&](int T)
        {
            const bool Stands=Kind[T]==Firm;
            for(int K=0;K<3;++K)
            {
                const FRim R=Rim(T,K);
                if(R.High<=Deep || Kind[R.Next]==Shut)continue;
                const double Low=Leaving?R.Low:-R.High,High=Leaving?R.High:-R.Low;
                if(Kind[R.Next]==Firm)
                {
                    if(Stands || High+(Leaving?Leap:0.)>=Best[T])Admit(Patch[R.Next]);
                    continue;
                }
                if(!Stands && High<Best[T])continue;
                const float Key=float(Loss+(Stands?Low-(Leaving?0.:Leap):FMath::Max(Low,double(Best[T]))));
                if(Key>=Best[R.Next])continue;
                Best[R.Next]=Key;
                Falls.HeapPush(FFall{Key,R.Next});
            }
        };
        Admit(Home);
        while(!Waiting.IsEmpty() || !Falls.IsEmpty())
        {
            if(!Waiting.IsEmpty())
            {
                const int Id=Waiting.Pop(EAllowShrinking::No);
                for(int J=First[Id];J<First[Id+1];++J)Spread(Order[J]);
                continue;
            }
            FFall Next;
            Falls.HeapPop(Next,EAllowShrinking::No);
            if(Next.Key<=Best[Next.At])Spread(Next.At);
        }
        return Reached;
    }

    // The triangles of a patch, from the middle outwards.
    TArray<int> Outwards(int Id) const
    {
        TArray<int> Out(Order.GetData()+First[Id],First[Id+1]-First[Id]);
        V2 Centre=V2::ZeroVector;
        for(int T:Out)Centre+=Middle(T);
        Centre/=double(Out.Num());
        Out.Sort([Centre](int A,int B)
        {
            const double P=(Middle(A)-Centre).SizeSquared(),Q=(Middle(B)-Centre).SizeSquared();
            return P!=Q?P<Q:A<B;
        });
        return Out;
    }
    // The closest triangle that will do, by their middles. Far is how close it
    // has to be, and becomes how close it is.
    template<class F> static int Nearest(V2 P,double& Far,F&& Test)
    {
        const int X=FGround::Line(P.X),Y=FGround::Line(P.Y);
        int Best=INDEX_NONE;
        for(int R=0;R<Columns && (R-1)*Gauge<Far;++R)
            for(int DY=-R;DY<=R;++DY)for(int DX=-R;DX<=R;DX+=FMath::Abs(DY)==R?1:2*R)
            {
                if(X+DX<0 || Y+DY<0 || X+DX>=Columns || Y+DY>=Columns)continue;
                const int I=(Y+DY)*Columns+X+DX;
                for(int T:{2*I,2*I+1})
                {
                    if(!Test(T))continue;
                    const double D=(Middle(T)-P).Size();
                    if(D<Far){Far=D;Best=T;}
                }
            }
        return Best;
    }
    // The straight course off a patch with the least deep water, out of those that
    // full health could survive at a sprint, to any patch with a mark. Wet is
    // negative if there is none. Nobody swims here, so the sea floor is ground
    // like any other, with the same kind rules for whatever is sheer.
    FFord Ford(int Id,const TArray<uint8>& Marks) const
    {
        constexpr double Pace=50.;
        constexpr int Bearings=24;
        FFord Out;
        double Least=Body.Run*Body.Breath;
        for(int J=First[Id];J<First[Id+1];++J)
        {
            if(!Rimmed(Order[J]))continue;
            const V2 From=Middle(Order[J]);
            for(int K=0;K<Bearings;++K)
            {
                const V2 Way=V2(1.,0.).GetRotated(360.*K/Bearings);
                double Wet=0.,Hold=Height(From);
                for(int N=1;N<=120 && Wet<Least;++N)
                {
                    const V2 P=From+Way*(N*Pace);
                    const int T=Under(P);
                    const double Here=Height(P);
                    double Z[3];
                    Corners(T,Z);
                    const bool Flat=Gentle(Z);
                    if(!Flat && Here>Hold+Body.Hop+Body.Radius)break;
                    Hold=Flat?Here:FMath::Min(Hold,Here);
                    if(Here<Deep || P.SizeSquared()>FMath::Square(FGait::Outer)){Wet+=Pace;continue;}
                    if(Kind[T]!=Firm || Patch[T]==Id || Marks[Patch[T]]==0)continue;
                    Least=Out.Wet=Wet;
                    Out.From=From;
                    Out.Way=Way;
                    break;
                }
            }
        }
        return Out;
    }
};

// Would it notice? On a copy of the island this raises an islet from deep water,
// too far out to swim, and sinks a pit into level ground. Each is 15 m across.
// Both have to come out as patches of 225 sq m that nobody can leave, and only
// the pit as one that feet can get into. Gives back how many of the two did.
static int Rehearse(const FGrade& Ground,const FSolids& Fixed)
{
    constexpr int Span=Columns+1;
    // Nodes from the middle of the islet that have to be under water.
    const int Moat=3+FMath::CeilToInt32(Ground.Body.Run*Ground.Body.Breath/Gauge);
    TArray<float> Level=Ground.Level;
    V2 Spots[2]={V2::ZeroVector,V2::ZeroVector};
    bool Found[2]={};
    for(int Y=Moat;Y<Columns-Moat && !(Found[0] && Found[1]);Y+=4)for(int X=Moat;X<Columns-Moat;X+=4)
    {
        const V2 P(X*Gauge-NightReach::Half,Y*Gauge-NightReach::Half);
        const int K=Ground.Level[Y*Span+X]<-300.f?0:1,Rows=K==0?Moat:5;
        if(Found[K] || P.Size()>FGait::Outer-5000.)continue;
        float Low=FLT_MAX,High=-FLT_MAX;
        for(int J=-Rows;J<=Rows;++J)for(int I=-Rows;I<=Rows;++I)
        {
            const float Z=Ground.Level[(Y+J)*Span+X+I];
            Low=FMath::Min(Low,Z);
            High=FMath::Max(High,Z);
        }
        const bool Fits=K==0?High<-300.f:
            Low>1000.f && High-Low<200.f && Ground.Patch[FGrade::Under(P)]==Ground.Home && Fixed.Within(P,3000.)==0;
        if(!Fits)continue;
        Found[K]=true;
        Spots[K]=P+V2(100.,50.);
        for(int J=-2;J<=2;++J)for(int I=-2;I<=2;++I)
        {
            float& Z=Level[(Y+J)*Span+X+I];
            Z=K==0?150.f:Z-900.f;
        }
    }
    const FGrade Copy(MoveTemp(Level),Fixed,Ground.Body);
    const TArray<uint8> Leaves=Copy.Flow(true,false),Enters=Copy.Flow(false,true);
    int Noticed=0;
    for(int K=0;K<2;++K)
    {
        const int Id=Found[K]?Copy.Patch[FGrade::Under(Spots[K])]:int(INDEX_NONE);
        if(Id==INDEX_NONE || Leaves[Id]!=0 || Copy.Ford(Id,Leaves).Wet>=0.)continue;
        if((Enters[Id]!=0)==(K==1) && FMath::IsNearlyEqual(Copy.Play[Id],225.,.01))++Noticed;
    }
    return Noticed;
}

// One real attempt to get away. The fighter sprints along one bearing and jumps
// at whatever stops it, until it stands on another patch that leads home, must
// have drowned, or has had twenty seconds. Houses and trees are all in place, so
// getting away proves more than failing to.
struct FEscape {double Seconds=0.,Wet=0.; bool Away=false;};
static FEscape Flee(ANightFighter& Runner,const FGrade& Ground,const TArray<uint8>& Safe,int From,V Start,V2 Way)
{
    constexpr float Dt=.05f;
    const FGait& Body=Ground.Body;
    auto* Legs=Runner.GetCharacterMovement();
    FEscape Out;
    Runner.SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
    Legs->StopMovementImmediately();
    Legs->SetMovementMode(MOVE_Walking);
    V Last=Start;
    int Stall=0;
    for(int Tick=1;Tick<=400 && !Out.Away && Out.Wet<Body.Breath;++Tick)
    {
        Runner.AddMovementInput(V(Way,0.),1.f,true);
        if(Stall>3 && Legs->IsMovingOnGround()){Runner.Jump();Stall=0;}
        Legs->TickComponent(Dt,LEVELTICK_All,&Legs->PrimaryComponentTick);
        const V Here=Runner.GetActorLocation();
        const double Over=Here.Z-Body.Half-ANightIsland::Height(Here.X,Here.Y);
        Stall=(V2(Here-Last)|Way)<.3*Body.Run*Dt?Stall+1:0;
        Last=Here;
        Out.Seconds=Tick*Dt;
        if(Here.Z<FGait::Surf || Here.SizeSquared2D()>FMath::Square(FGait::Outer))Out.Wet+=Dt;
        if(Over<-150.)break;
        const int T=FGrade::Under(V2(Here));
        Out.Away=Legs->IsMovingOnGround() && Over<60. && Ground.Kind[T]==FGrade::Firm &&
            Ground.Patch[T]!=From && Safe[Ground.Patch[T]]!=0;
    }
    Runner.StopJumping();
    return Out;
}

// Everything goes to Saved/GradeAudit.csv, in the columns of the survey metrics.
// The x, y and z of a gap are those of the ground on its far side, and those of a
// swim are where it starts.
static bool Audit(UWorld* World)
{
    // From the worst to the harmless. Nobody gets off a trap alive once the fight
    // is on. A doubt takes a long slide along a cliff, or a swim that costs health.
    // Nobody gets to what is remote. A perch is easy to leave but hard to climb,
    // and what is joined is a hop away.
    enum {Trap,Doubt,Remote,Perch,Joined,Classes};
    static const TCHAR* const Names[Classes]={TEXT("trap"),TEXT("doubt"),TEXT("remote"),TEXT("perch"),TEXT("joined")};
    // The largest of each that get rows, and that a real fighter tries to leave.
    constexpr int Listed=12;
    static constexpr int Driven[Classes]={12,4,0,2,2};
    // Anything smaller, in sq m, is listed but never fails the audit.
    constexpr double Material=50.;
    // FormUp launches from up to 115 m around a named place, and SafeAt may move
    // that by another 43 m.
    constexpr double Ring=15836.;
    struct FLaunch {V2 At; double Floor,Top;};
    struct FStray {int Id,Class,Leave,Feet,Air;};

    auto* State=World->GetGameState<ANightState>();
    const ANightIsland* Island=State?State->Prepare():nullptr;
    const double Start=FPlatformTime::Seconds();
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Runner=Island && Island->Ready()?World->SpawnActor<ANightFighter>(V(0,0,40000),FRotator::ZeroRotator,Params):nullptr;
    if(!Runner)
    {
        UE_LOG(LogTemp,Error,TEXT("Grade audit needs a finished island and a fighter"));
        return false;
    }
    Runner->Enter(TEXT("runner"),TEXT("Courier"),TEXT("sol"),true,432);
    const FGait Body(*Runner);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightGrade),false,Runner);

    TArray<FNightBlock> Lasting;
    for(const auto& B:Island->Obstacles)if(!Island->Architecture.Panels.IsValidIndex(B.Panel))Lasting.Add(B);
    const FSolids Fixed(Lasting);
    constexpr int Span=Columns+1;
    TArray<float> Heights;
    Heights.SetNumUninitialized(Span*Span);
    ParallelFor(Span,[&](int Y)
    {
        for(int X=0;X<Span;++X)Heights[Y*Span+X]=float(ANightIsland::Height(X*Gauge-NightReach::Half,Y*Gauge-NightReach::Half));
    });
    const FGrade Ground(MoveTemp(Heights),Fixed,Body);

    FReport Report;
    int Tries=0;
    Report.Note(TEXT("rule"),TEXT("island"),TEXT("stamp"),NightReach::IslandStamp(),TEXT("crc32"));
    Report.Note(TEXT("rule"),TEXT("island"),TEXT("lasting_solids"),Lasting.Num(),TEXT("boxes"));
    Report.Note(TEXT("rule"),TEXT("fighter"),TEXT("walkable"),Body.Upright,TEXT("normal z"));
    Report.Note(TEXT("rule"),TEXT("fighter"),TEXT("drowns_below"),Ground.Deep,TEXT("cm"));
    Report.Note(TEXT("rule"),TEXT("fighter"),TEXT("drowns_after"),Body.Breath,TEXT("s"));
    Report.Note(TEXT("rule"),TEXT("fighter"),TEXT("jump"),Body.Hop,TEXT("cm"));
    Report.Note(TEXT("rule"),TEXT("fighter"),TEXT("sprint"),Body.Run,TEXT("cm/s"));
    const double Mainland=Ground.Home==INDEX_NONE?0.:Ground.Play[Ground.Home];
    if(Report.Expect(Mainland>1.8e6,TEXT("grade"),TEXT("mainland"),TEXT("playable"),Mainland,TEXT("sq m"),TEXT(">1800000")))
    {
        const int Noticed=Rehearse(Ground,Fixed);
        Report.Expect(Noticed==2,TEXT("grade"),TEXT("control"),TEXT("planted_traps_found"),Noticed,TEXT("of 2"),TEXT("2"));

        // Leaving and then arriving, each by the kind rules and by the wary.
        TArray<uint8> Flows[4];
        ParallelFor(4,[&](int K){Flows[K]=Ground.Flow(K<2,(K&1)!=0);});
        const TArray<uint8>& Safe=Flows[1];

        // Where feet are stuck there may still be a swim, perhaps from one islet
        // to the next. So this goes round until no more patches join in.
        const int Num=Ground.Play.Num();
        TArray<uint8> Leaves=Flows[0];
        TArray<FGrade::FFord> Fords;
        Fords.SetNum(Num);
        for(bool More=true;More;)
        {
            More=false;
            ParallelFor(Num,[&](int Id){if(Leaves[Id]==0)Fords[Id]=Ground.Ford(Id,Leaves);});
            for(int Id=0;Id<Num;++Id)
            {
                if(Leaves[Id]!=0 || Fords[Id].Wet<0.)continue;
                Leaves[Id]=1;
                More=true;
            }
        }

        TArray<FLaunch> Launches;
        for(const auto& Place:ANightIsland::Places())
        {
            FLaunch& Launch=Launches.Add_GetRef(FLaunch{Place.At,Place.Floor,Place.Floor});
            for(double Y=-Ring;Y<=Ring;Y+=Gauge)for(double X=-Ring;X<=Ring;X+=Gauge)
                if(X*X+Y*Y<=Ring*Ring)Launch.Top=FMath::Max(Launch.Top,ANightIsland::Height(Place.At.X+X,Place.At.Y+Y));
        }
        // Whether a glider gets there. It is likely where about half of the
        // launches from some place would do, and doubtful if only the best would.
        auto Drop=[&](int Id)
        {
            int Odds=0;
            for(int J=Ground.First[Id];J<Ground.First[Id+1] && Odds<2;++J)
            {
                const V2 P=FGrade::Middle(Ground.Order[J]);
                const double Z=ANightIsland::Height(P.X,P.Y);
                for(const FLaunch& Launch:Launches)
                {
                    const double Far=(P-Launch.At).Size();
                    if(Far<=.9*Body.Carry(Launch.Floor+NightRules::DropHeight-Z))Odds=2;
                    else if(Far<=Ring+Body.Carry(Launch.Top+NightRules::DropHeight-Z))Odds=FMath::Max(Odds,1);
                }
            }
            return Odds;
        };

        // Whatever passes the wary rules also passes the kind, so each sum tells 0
        // for out of the question, 1 for doubtful and 2 for likely.
        TArray<FStray> Strays;
        int Count[Classes]={},Large[Classes]={};
        double Area[Classes]={},Above[Classes]={},Playable=0.;
        for(int Id=0;Id<Num;++Id)
        {
            Playable+=Ground.Play[Id];
            if(Id==Ground.Home)continue;
            const int Leave=Leaves[Id]+Flows[1][Id],Feet=Flows[2][Id]+Flows[3][Id],Air=Drop(Id);
            const int Class=Leave==2?(Feet==2?Joined:Perch):FMath::Max(Feet,Air)==0?Remote:Leave==1?Doubt:Trap;
            Strays.Add(FStray{Id,Class,Leave,Feet,Air});
            ++Count[Class];
            if(Ground.Play[Id]>=Material)++Large[Class];
            Area[Class]+=Ground.Play[Id];
            Above[Class]+=Ground.Land[Id];
        }
        Strays.Sort([&Ground](const FStray& A,const FStray& B)
        {
            if(A.Class!=B.Class)return A.Class<B.Class;
            const double P=Ground.Play[A.Id],Q=Ground.Play[B.Id];
            return P!=Q?P>Q:A.Id<B.Id;
        });
        Report.Note(TEXT("grade"),TEXT("mainland"),TEXT("dry"),Ground.Land[Ground.Home],TEXT("sq m"));
        Report.Note(TEXT("grade"),TEXT("mainland"),TEXT("share"),100.*Mainland/Playable,TEXT("percent"));
        for(int K=0;K<Classes;++K)
        {
            Report.Note(TEXT("grade"),Names[K],TEXT("patches"),Count[K],TEXT("patches"));
            Report.Note(TEXT("grade"),Names[K],TEXT("patches_of_50_sq_m"),Large[K],TEXT("patches"));
            Report.Note(TEXT("grade"),Names[K],TEXT("playable"),Area[K],TEXT("sq m"));
            Report.Note(TEXT("grade"),Names[K],TEXT("dry"),Above[K],TEXT("sq m"));
        }
        UE_LOG(LogTemp,Display,TEXT("Grade audit. %.4f sq km to walk or wade in %d patches, %.3f%% of it mainland. %d solids are there for good"),
            Playable*1e-6,Num,100.*Mainland/Playable,Lasting.Num());
        UE_LOG(LogTemp,Display,TEXT("Grade audit. %d traps with %.0f sq m, %d doubts with %.0f, %d remote with %.0f, %d perches with %.0f, %d joined with %.0f"),
            Count[Trap],Area[Trap],Count[Doubt],Area[Doubt],Count[Remote],Area[Remote],Count[Perch],Area[Perch],Count[Joined],Area[Joined]);

        int Stranding=0,Rank=0,Last=INDEX_NONE;
        TOptional<V> Worst;
        for(const FStray& S:Strays)
        {
            Rank=S.Class==Last?Rank+1:1;
            Last=S.Class;
            if(Rank>Listed)continue;
            const FString Id=Tag(Names[S.Class],Rank);
            const FGrade::FFord& Ford=Fords[S.Id];
            const TArray<int> Core=Ground.Outwards(S.Id);
            const V2 Mid=FGrade::Middle(Core[0]);
            const V Here=ANightIsland::At(Mid.X,Mid.Y);
            const double Size=Ground.Play[S.Id];

            // The closest other ground that is likely to lead home.
            double Gap=30000.;
            int To=INDEX_NONE;
            for(int T:Core)
            {
                if(!Ground.Rimmed(T))continue;
                const int Found=FGrade::Nearest(FGrade::Middle(T),Gap,[&](int N)
                {
                    const int P=Ground.Patch[N];
                    return P!=INDEX_NONE && P!=S.Id && Safe[P]!=0;
                });
                if(Found!=INDEX_NONE)To=Found;
            }

            // Then the real fighter. It tries the swim if there is one, and after
            // that sets out near the middle, first for the ground just found and
            // then on every eighth of a turn. It starts clear of any solid.
            int Tried=0;
            FEscape Best;
            V Spot=V::ZeroVector;
            auto Fits=[&](V2 P)
            {
                const double Lift=Body.Half+Body.Radius*(1./ANightIsland::Normal(P.X,P.Y).Z-1.)+3.;
                Spot=ANightIsland::At(P.X,P.Y,Lift);
                return Spot.Z-Lift>=Ground.Deep && !World->OverlapBlockingTestByChannel(Spot,FQuat::Identity,ECC_Pawn,
                    FCollisionShape::MakeCapsule(float(Body.Radius),float(Body.Half)),Query);
            };
            auto Try=[&](V2 Way)
            {
                const FEscape Go=Flee(*Runner,Ground,Safe,S.Id,Spot,Way);
                if(Go.Away)Best=Go;
                ++Tried;
            };
            if(Rank<=Driven[S.Class])
            {
                if(Ford.Wet>=0. && Fits(Ford.From))Try(Ford.Way);
                bool Room=false;
                for(int J=0;J<FMath::Min(64,Core.Num()) && !Room;++J)Room=Fits(FGrade::Middle(Core[J]));
                const V2 Ahead=To==INDEX_NONE?V2(1.,0.):(FGrade::Middle(To)-V2(Spot)).GetSafeNormal();
                for(int K=0;K<8 && Room && !Best.Away;++K)Try(Ahead.GetRotated(K*45.));
            }
            Tries+=Tried;

            // It takes all of this to be certain. No kind rule and no swim finds a
            // way out, players are likely to get there, and the fighter failed too.
            // Feet can slip into shallows just as well as into a pit, but from the
            // air only dry ground looks like somewhere to land.
            const double Lure=S.Feet==2?Size:S.Air==2?Ground.Land[S.Id]:0.;
            const bool Fails=S.Class==Trap && Lure>=Material && Tried>0 && !Best.Away;
            if(Fails)
            {
                ++Stranding;
                if(!Worst)Worst=Here;
            }
            const TCHAR* Status=Fails?TEXT("fail"):S.Class<=Doubt?TEXT("look"):TEXT("info");
            auto Put=[&](const TCHAR* Metric,double Value,const TCHAR* Unit)
            {
                Report.Row(TEXT("patch"),Id,Metric,Value,Unit,TEXT(""),Status,Here);
            };
            Put(TEXT("playable"),Size,TEXT("sq m"));
            Put(TEXT("dry"),Ground.Land[S.Id],TEXT("sq m"));
            Put(TEXT("leave"),S.Leave,TEXT("of 2"));
            Put(TEXT("reach_on_foot"),S.Feet,TEXT("of 2"));
            Put(TEXT("reach_by_glider"),S.Air,TEXT("of 2"));
            if(To!=INDEX_NONE)
            {
                const V2 There=FGrade::Middle(To);
                Report.Row(TEXT("patch"),Id,TEXT("gap"),Gap,TEXT("cm"),TEXT(""),Status,ANightIsland::At(There.X,There.Y));
            }
            if(Ford.Wet>=0.)
                Report.Row(TEXT("patch"),Id,TEXT("swim"),Ford.Wet,TEXT("cm"),TEXT(""),Status,ANightIsland::At(Ford.From.X,Ford.From.Y));
            if(Tried>0)
            {
                Put(TEXT("escapes_tried"),Tried,TEXT("tries"));
                Put(TEXT("escaped"),Best.Away?1.:0.,TEXT("fighter"));
            }
            if(Best.Away)
            {
                Put(TEXT("escape_time"),Best.Seconds,TEXT("s"));
                Put(TEXT("escape_in_deep_water"),Best.Wet,TEXT("s"));
            }
            const TCHAR* Ending=Tried==0?TEXT("not driven"):Best.Away?TEXT("got away"):TEXT("no way out");
            if(Tried>0 || S.Class<=Doubt)
                UE_LOG(LogTemp,Display,TEXT("Grade look %s, %s at %.0f %.0f %.0f. %.0f sq m, %.0f dry. Leave %d, feet %d, glider %d of 2. Gap %.0f cm, swim %.0f. %d tries, %s"),
                    *Id,*ANightIsland::NameAt(Here),Here.X,Here.Y,Here.Z,Size,Ground.Land[S.Id],S.Leave,S.Feet,S.Air,
                    To==INDEX_NONE?-1.:Gap,Ford.Wet,Tried,Ending);
        }
        Report.Expect(Stranding==0,TEXT("grade"),TEXT("island"),TEXT("certain_traps"),Stranding,TEXT("patches"),TEXT("0"),Worst);

        // Plots and loot that no feet could get to, or could never bring home.
        int Sites=0,Alone=0;
        TOptional<V> Lost;
        auto Visit=[&](V Site,double Far)
        {
            ++Sites;
            const int T=FGrade::Nearest(V2(Site),Far,[&](int N){return Ground.Kind[N]==FGrade::Firm;});
            if(T!=INDEX_NONE && Flows[0][Ground.Patch[T]]!=0 && Flows[2][Ground.Patch[T]]!=0)return;
            Report.Row(TEXT("site"),Tag(TEXT("S"),Sites),TEXT("cut_off"),1.,TEXT("site"),TEXT(""),TEXT("fail"),Site);
            ++Alone;
            Lost=Site;
        };
        for(const auto& Lot:NightReach::Lots())Visit(Lot.Origin,Lot.Radius);
        for(const V& Cache:Island->Caches)Visit(Cache,600.);
        Report.Note(TEXT("grade"),TEXT("sites"),TEXT("visited"),Sites,TEXT("sites"));
        Report.Expect(Alone==0,TEXT("grade"),TEXT("sites"),TEXT("cut_off"),Alone,TEXT("sites"),TEXT("0"),Lost);
    }
    Runner->Destroy();
    const bool Saved=FFileHelper::SaveStringToFile(Report.Rows,*(FPaths::ProjectSavedDir()/TEXT("GradeAudit.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    const bool Passed=Saved && Report.Failed==0;
    const TCHAR* Verdict=Passed?TEXT("passed"):TEXT("failed");
    UE_LOG(LogTemp,Display,TEXT("Grade audit %s. %d checks passed, %d failed, %d escapes driven, %.2f s. Table GradeAudit.csv"),
        Verdict,Report.Passed,Report.Failed,Tries,FPlatformTime::Seconds()-Start);
    return Passed;
}
}
#endif

namespace NightChecks
{
bool Landscape(UWorld* World)
{
#if UE_BUILD_SHIPPING
    return false;
#else
    if(!World)return false;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightGradeAudit")))return LandSurvey::Audit(World);
    return LandSurvey::Examine(World);
#endif
}
}
