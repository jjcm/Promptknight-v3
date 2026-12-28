#include "NightCourse.h"
#include "NightIsland.h"
#include "NightAtlas.h"
#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"

namespace ShorePaths
{
    constexpr int Cell=40,Side=32;
    constexpr int Stretch=Cell*Side;
    constexpr int Across=int(2.*NightReach::Half)/Stretch;
    constexpr int Width=Across*Side;
    static_assert(Side==32 && Width*Cell==int(2.*NightReach::Half));
    // Tiles that are all shut, or all open, share a patch.
    constexpr int Shut=0,Meadow=1,Broken=2;
    // Distance from cover to the centre of a cell. A fighter's radius is 38. Allow
    // extra space to turn, while retaining two cells through a shop's 222 cm opening.
    constexpr float Snug=63.f,Easy=85.f,Verge=114.f;
    // Gradients that no route will climb, and that it would sooner avoid. The
    // movement component gives up at 1.03.
    constexpr float Cliff=.76f,Bank=.62f;
    // A leg threads the next few tiles of the route, and is renewed long
    // before its end is reached.
    constexpr int Stride=4,Window=2*Stride+1,Breadth=Window*Side;
    constexpr double Renew=2.25*Stretch;
    // Calls to wait between looks at a leg, and after a search finds nothing.
    constexpr int Pause=20,Tired=45;
    constexpr int Lamps=8,Unlit=MAX_int32/4;
    constexpr int StepX[]={1,0,-1,0,1,-1,-1,1};
    constexpr int StepY[]={0,1,0,-1,1,1,-1,-1};
    constexpr int Beside[]={1,Across,-1,-Across};

    // Off the game thread there is no hurry. Leave the workers a frame needs alone.
    static EParallelForFlags Crew()
    {
        return EParallelForFlags::Unbalanced|(IsInGameThread()?EParallelForFlags::None:EParallelForFlags::BackgroundPriority);
    }
    // Position along an axis in cells. Anywhere off the map counts as the middle
    // of the outermost tiles, which are always shut.
    static double Lane(double A)
    {
        return FMath::Clamp((A+NightReach::Half)/Cell,Side*.5,Width-Side*.5-1.);
    }
    static int Index(FVector2D P){return int(Lane(P.X))+Width*int(Lane(P.Y));}
    static FVector2D Middle(int I)
    {
        return FVector2D((I%Width+.5)*Cell-NightReach::Half,(I/Width+.5)*Cell-NightReach::Half);
    }
    static int TileOf(int I){return I/Width/Side*Across+I%Width/Side;}
    static FVector2D Hub(int Plot)
    {
        return FVector2D((Plot%Across+.5)*Stretch-NightReach::Half,(Plot/Across+.5)*Stretch-NightReach::Half);
    }
    // Straight distance between two cells, at 10 a cell.
    static int Haul(int A,int B)
    {
        const double DX=A%Width-B%Width,DY=A/Width-B/Width;
        return int(10.*FMath::Sqrt(DX*DX+DY*DY)+.5);
    }
    // Squared distance from a point to a straight leg.
    static double Stray(FVector2D P,FVector2D A,FVector2D B)
    {
        const FVector2D AB=B-A;
        const double U=FMath::Clamp(((P-A)|AB)/FMath::Max(1.,AB.SizeSquared()),0.,1.);
        return (A+AB*U-P).SizeSquared();
    }
    static double Remaining(const FNightCourse& Trip,FVector2D Here)
    {
        double Total=0;
        for(int I=Trip.Next;I<Trip.Points.Num();++I)
        {
            Total+=(Trip.Points[I]-Here).Size();
            Here=Trip.Points[I];
        }
        return Total;
    }

    // Spread set bits along a row, through each unbroken run of free cells.
    static uint32 Run(uint32 Seeds,uint32 Free)
    {
        uint32 Up=Seeds&Free,Down=Up,A=Free,B=Free;
        for(int K=1;K<Side;K*=2)
        {
            Up|=A&(Up<<K);
            A&=A<<K;
            Down|=B&(Down>>K);
            B&=B>>K;
        }
        return Up|Down;
    }
    // Grow a mask into all the free cells it can walk to. A diagonal step needs
    // both of its sides open, so rows and columns are enough.
    static void Flood(const uint32 (&Free)[Side],uint32 (&Mask)[Side])
    {
        for(bool Grew=true;Grew;)
        {
            Grew=false;
            for(int Y=0;Y<Side;++Y)
            {
                const uint32 Row=Run(Mask[Y]|(Y>0?Mask[Y-1]:0u),Free[Y]);
                Grew|=Row!=Mask[Y];
                Mask[Y]=Row;
            }
            for(int Y=Side-2;Y>=0;--Y)
            {
                const uint32 Row=Run(Mask[Y]|Mask[Y+1],Free[Y]);
                Grew|=Row!=Mask[Y];
                Mask[Y]=Row;
            }
        }
    }

    // Every square along a straight line, in order. The line runs from A to
    // A+D as its parameter goes from 0 to 1.
    struct FStroll
    {
        int X,Y,EndX,EndY,TurnX,TurnY;
        double NextX,NextY,PaceX,PaceY;
        FStroll(double AX,double AY,double DX,double DY,double Size,int X0,int Y0,int X1,int Y1)
            :X(X0),Y(Y0),EndX(X1),EndY(Y1),TurnX(X1<X0?-1:1),TurnY(Y1<Y0?-1:1)
        {
            const double RunX=FMath::Max(FMath::Abs(DX),1.e-9),RunY=FMath::Max(FMath::Abs(DY),1.e-9);
            NextX=FMath::Abs((X0+(X1<X0?0:1))*Size-AX)/RunX;
            NextY=FMath::Abs((Y0+(Y1<Y0?0:1))*Size-AY)/RunY;
            PaceX=Size/RunX;
            PaceY=Size/RunY;
        }
        bool Done() const {return X==EndX && Y==EndY;}
        bool Sideways() const {return X!=EndX && (Y==EndY || NextX<NextY);}
        double Exit() const {return Done()?1.:Sideways()?NextX:NextY;}
        void Step()
        {
            if(Sideways()){X+=TurnX;NextX+=PaceX;}
            else {Y+=TurnY;NextY+=PaceY;}
        }
    };
}

// All the ground a box bears on. The heights are those of FNightBlock::Stops.
FBox3f FNightChart::FStone::Shade() const
{
    using namespace ShorePaths;
    const FVector3f East=Turn.GetAxisX(),South=Turn.GetAxisY(),Up=Turn.GetAxisZ();
    const FVector3f Size=East.GetAbs()*(Half.X+Verge)+South.GetAbs()*(Half.Y+Verge)+Up.GetAbs()*(Half.Z+91.f);
    const FVector3f Mid=At-Up*87.f;
    return FBox3f(Mid-Size,Mid+Size);
}

FIntRect FNightChart::FStone::Plots() const
{
    using namespace ShorePaths;
    const FBox3f Box=Shade();
    return FIntRect(int(Lane(Box.Min.X))/Side,int(Lane(Box.Min.Y))/Side,int(Lane(Box.Max.X))/Side,int(Lane(Box.Max.Y))/Side);
}

// Whether a box stands between two spots on the ground. Its margin is less than
// a fighter's radius, so that nobody who leans on a wall is thought to be in it.
bool FNightChart::FStone::Bars(FVector3f From,FVector3f To) const
{
    const FVector3f A=Turn.UnrotateVector(From-At),D=Turn.UnrotateVector(To-From);
    const float Over=A.Z+D.Z*.5f;
    if(Over>=Half.Z+4 || Over<=-Half.Z-178)return false;
    float Enter=0,Leave=1;
    for(int K=0;K<2;++K)
    {
        const float Pad=Half[K]+24.f;
        if(FMath::Abs(D[K])<1.e-3f)
        {
            if(FMath::Abs(A[K])>=Pad)return false;
            continue;
        }
        const float U=(-Pad-A[K])/D[K],W=(Pad-A[K])/D[K];
        Enter=FMath::Max(Enter,FMath::Min(U,W));
        Leave=FMath::Min(Leave,FMath::Max(U,W));
    }
    return Enter<Leave;
}

// Grade the cells of one tile, and say whether it needs a patch of its own.
int FNightChart::Rate(int Id,TConstArrayView<int> Boxes,FPatch& Out,TArray<int>* Used) const
{
    using namespace ShorePaths;
    const int TX=Id%Across,TY=Id/Across;
    // The rim stays shut, so that nothing beside a room is ever off the map.
    if(TX==0 || TY==0 || TX==Across-1 || TY==Across-1)return Shut;
    const double X0=TX*double(Stretch)-NightReach::Half,Y0=TY*double(Stretch)-NightReach::Half;
    // Posts stand 80 cm apart, with a spare row beyond every border.
    constexpr int Posts=Side/2+3;
    float Rise[Posts][Posts];
    auto Sample=[&](int I,int J)
    {
        const float H=ANightIsland::Height(X0+(I-1)*2*Cell,Y0+(J-1)*2*Cell);
        Rise[J][I]=H;
        return H;
    };
    // Every other post is enough to recognise open sea, or country that is well
    // above the shore and has nothing near half the slope of a bank.
    float Lowest=BIG_NUMBER,Highest=-BIG_NUMBER,Steep=0;
    for(int J=1;J<Posts;J+=2)for(int I=1;I<Posts;I+=2)
    {
        const float H=Sample(I,J);
        Lowest=FMath::Min(Lowest,H);
        Highest=FMath::Max(Highest,H);
        if(I>1)Steep=FMath::Max(Steep,FMath::Abs(H-Rise[J][I-2]));
        if(J>1)Steep=FMath::Max(Steep,FMath::Abs(H-Rise[J-2][I]));
    }
    if(Highest<0)return Shut;
    if(Boxes.IsEmpty() && Lowest>95 && Steep<48)return Meadow;
    for(int J=0;J<Posts;++J)for(int I=0;I<Posts;++I)if(!(I&J&1))Sample(I,J);

    uint8 Firm[Posts-1][Posts-1];
    for(int J=0;J<Posts-1;++J)for(int I=0;I<Posts-1;++I)
    {
        const float East=Rise[J][I+1]-Rise[J][I]+Rise[J+1][I+1]-Rise[J+1][I];
        const float South=Rise[J+1][I]-Rise[J][I]+Rise[J+1][I+1]-Rise[J][I+1];
        const float Slope=(East*East+South*South)/FMath::Square(4.f*Cell);
        Firm[J][I]=Slope>Cliff*Cliff?0:Slope>Bank*Bank?2:3;
    }
    uint8 Rank[Side][Side];
    float Ground[Side][Side];
    uint32 Dry[Side]={};
    for(int J=1;J<=Side/2;++J)for(int I=1;I<=Side/2;++I)
    {
        // Give the lip of a steep drop a wide berth.
        int Hold=Firm[J][I];
        for(int K=0;K<8 && Hold>1;++K)if(!Firm[J+StepY[K]][I+StepX[K]])Hold=1;
        for(int K=0;K<4;++K)
        {
            const int X=2*I-2+(K&1),Y=2*J-2+(K>>1);
            const float U=K&1?.75f:.25f,W=K&2?.75f:.25f;
            const float H=FMath::Lerp(FMath::Lerp(Rise[J][I],Rise[J][I+1],U),FMath::Lerp(Rise[J+1][I],Rise[J+1][I+1],U),W);
            const int Shore=H<20?0:H<50?1:H<80?2:3;
            Rank[Y][X]=uint8(FMath::Min(Hold,Shore));
            Ground[Y][X]=H;
            if(Rank[Y][X])Dry[Y]|=1u<<X;
            Lowest=FMath::Min(Lowest,H);
            Highest=FMath::Max(Highest,H);
        }
    }

    auto Bound=[](double A){return int(FMath::Clamp(A/Cell+.5,0.,double(Side)));};
    for(const int Box:Boxes)
    {
        const FStone& B=Stones[Box];
        if(B.Gone)continue;
        const FBox3f Area=B.Shade();
        if(Area.Min.Z>Highest || Area.Max.Z<Lowest)continue;
        const int Left=Bound(Area.Min.X-X0),Right=Bound(Area.Max.X-X0);
        const int Top=Bound(Area.Min.Y-Y0),Bottom=Bound(Area.Max.Y-Y0);
        const FVector3f East=B.Turn.GetAxisX(),South=B.Turn.GetAxisY(),Up=B.Turn.GetAxisZ();
        bool Felt=false;
        for(int Y=Top;Y<Bottom;++Y)for(int X=Left;X<Right;++X)
        {
            if(!(Dry[Y]>>X&1))continue;
            const FVector3f D(float(X0+(X+.5)*Cell-B.At.X),float(Y0+(Y+.5)*Cell-B.At.Y),Ground[Y][X]-B.At.Z);
            const float Over=D|Up;
            if(Over>=B.Half.Z+4 || Over<=-B.Half.Z-178)continue;
            // Round the corners off, as a capsule does.
            const float GapX=FMath::Max(0.f,FMath::Abs(D|East)-B.Half.X);
            const float GapY=FMath::Max(0.f,FMath::Abs(D|South)-B.Half.Y);
            const float Gap=GapX*GapX+GapY*GapY;
            if(Gap>=Verge*Verge)continue;
            Felt=true;
            Rank[Y][X]=FMath::Min<uint8>(Rank[Y][X],Gap<Snug*Snug?0:Gap<Easy*Easy?1:2);
        }
        // Roofs and upper floors are never listed.
        if(Felt && Used)Used->Add(Box);
    }

    uint32 Any=0,All=~0u;
    for(int Y=0;Y<Side;++Y)
    {
        uint32 Low=0,High=0;
        for(int X=0;X<Side;++X)
        {
            Low|=uint32(Rank[Y][X]&1)<<X;
            High|=uint32(Rank[Y][X]>>1)<<X;
        }
        Out.Low[Y]=Low;
        Out.High[Y]=High;
        Any|=Low|High;
        All&=Low&High;
    }
    return !Any?Shut:All==~0u?Meadow:Broken;
}

// Split a patch into rooms, and close any pocket that nobody can walk into.
void FNightChart::Divide(int Corner,FPatch& Patch,TArray<FFloor>& Rooms)
{
    using namespace ShorePaths;
    uint32 Free[Side],Kept[Side]={};
    for(int Y=0;Y<Side;++Y)Free[Y]=Patch.Low[Y]|Patch.High[Y];
    for(int Y=0;Y<Side;++Y)
    {
        const uint32 Border=Y==0 || Y==Side-1?~0u:0x80000001u;
        while(const uint32 Seeds=Free[Y]&Border&~Kept[Y])
        {
            uint32 Mask[Side]={};
            Mask[Y]=Seeds&(~Seeds+1u);
            Flood(Free,Mask);
            FFloor Room={};
            int Area=0,Tight=0,Close=0,SumX=0,SumY=0;
            for(int V=0;V<Side;++V)
            {
                const uint32 Row=Mask[V];
                const int Cells=FMath::CountBits(Row);
                Kept[V]|=Row;
                Area+=Cells;
                SumY+=Cells*V;
                for(uint32 Left=Row;Left;Left&=Left-1)SumX+=int(FMath::CountTrailingZeros(Left));
                Tight+=FMath::CountBits(Row&~Patch.High[V]);
                Close+=FMath::CountBits(Row&Patch.High[V]&~Patch.Low[V]);
                Room.Edge[0]|=(Row>>31)<<V;
                Room.Edge[2]|=(Row&1u)<<V;
            }
            Room.Edge[1]=Mask[Side-1];
            Room.Edge[3]=Mask[0];
            // Travel is reckoned from a spot near the centre with space around it.
            const float MidX=float(SumX)/Area,MidY=float(SumY)/Area;
            float Best=BIG_NUMBER;
            for(int V=0;V<Side;++V)
                for(uint32 Left=Mask[V];Left;Left&=Left-1)
                {
                    const int U=int(FMath::CountTrailingZeros(Left));
                    const float Bias=!(Patch.High[V]>>U&1)?90.f:!(Patch.Low[V]>>U&1)?9.f:0.f;
                    const float Score=FMath::Square(U-MidX)+FMath::Square(V-MidY)+Bias;
                    if(Score<Best){Best=Score;Room.Anchor=Corner+U+V*Width;}
                }
            Room.Area=uint16(Area);
            // 16 is open ground. Crowded and cramped rooms are slower to cross.
            Room.Toll=uint8(16+(12*Tight+4*Close)/Area+8*(Side*Side-Area)/(Side*Side));
            Rooms.Add(Room);
        }
    }
    for(int Y=0;Y<Side;++Y)
    {
        Patch.Low[Y]&=Kept[Y];
        Patch.High[Y]&=Kept[Y];
    }
}

int FNightChart::Bake(int Id,TConstArrayView<int> Boxes,FPatch& Patch,TArray<FFloor>& Rooms,TArray<int>* Used) const
{
    using namespace ShorePaths;
    const int Corner=(Id/Across*Width+Id%Across)*Side;
    const int Kind=Rate(Id,Boxes,Patch,Used);
    if(Kind==Meadow)
    {
        Rooms.Add({{~0u,~0u,~0u,~0u},Corner+(Width+1)*(Side/2),Side*Side,16,false});
        return Meadow;
    }
    const int Before=Rooms.Num();
    if(Kind==Broken)Divide(Corner,Patch,Rooms);
    return Rooms.Num()==Before?Shut:Broken;
}

TConstArrayView<int> FNightChart::Cover(const FTile& T) const
{
    return MakeArrayView(Nearby.GetData()+T.Box,int(T.Boxes));
}

template<typename FVisitor> void FNightChart::Links(int Id,FVisitor&& Visit) const
{
    using namespace ShorePaths;
    const FFloor& Room=Floors[Id];
    const int Plot=TileOf(Room.Anchor);
    for(int S=0;S<4;++S)
    {
        if(!Room.Edge[S])continue;
        const FTile& T=Tiles[Plot+Beside[S]];
        for(int K=T.First;K<T.First+T.Rooms;++K)
            if(Floors[K].Edge[S^2]&Room.Edge[S])Visit(K);
    }
    // Cut the corner where four open tiles meet.
    if(Tiles[Plot].Patch!=Meadow)return;
    for(int S=0;S<4;++S)
    {
        const int A=Plot+Beside[S],B=Plot+Beside[(S+1)&3],Far=A+Beside[(S+1)&3];
        if(Tiles[A].Patch==Meadow && Tiles[B].Patch==Meadow && Tiles[Far].Patch==Meadow)Visit(Tiles[Far].First);
    }
}

int FNightChart::Fare(int A,int B,int From,int To) const
{
    return ShorePaths::Haul(From,To)*(Floors[A].Toll+Floors[B].Toll)/32;
}

void FNightChart::Survey(const TArray<FNightBlock>& Boxes)
{
    using namespace ShorePaths;
    const double Began=FPlatformTime::Seconds();
    constexpr int Plots=Across*Across;
    Stones.Empty(Boxes.Num());
    for(const FNightBlock& B:Boxes)Stones.Add({FQuat4f(B.Rotation),FVector3f(B.Center),FVector3f(B.Extent),B.Gone});

    // Sort the boxes into every tile that they might affect.
    auto Spread=[&](auto&& Visit)
    {
        for(int I=0;I<Stones.Num();++I)
        {
            if(Stones[I].Gone)continue;
            const FIntRect Area=Stones[I].Plots();
            for(int Y=Area.Min.Y;Y<=Area.Max.Y;++Y)
                for(int X=Area.Min.X;X<=Area.Max.X;++X)Visit(I,X+Y*Across);
        }
    };
    TArray<int> Starts,Listed;
    Starts.SetNumZeroed(Plots+1);
    Spread([&](int,int Plot){++Starts[Plot+1];});
    for(int I=0;I<Plots;++I)Starts[I+1]+=Starts[I];
    Listed.SetNumUninitialized(Starts.Last());
    TArray<int> Cursor=Starts;
    Spread([&](int Box,int Plot){Listed[Cursor[Plot]++]=Box;});

    // Each row of tiles fills its own arrays. They are joined in order, so the
    // chart is the same however the work was shared out.
    struct FRow {TArray<FPatch> Ground; TArray<FFloor> Rooms; TArray<int> Used;};
    TArray<FRow> Rows;
    Rows.SetNum(Across);
    Tiles.SetNum(Plots);
    ParallelFor(Across,[&](int Y)
    {
        FRow& Row=Rows[Y];
        for(int X=0;X<Across;++X)
        {
            const int Plot=X+Y*Across;
            FTile T;
            T.First=Row.Rooms.Num();
            T.Box=Row.Used.Num();
            FPatch Patch;
            const auto Around=MakeArrayView(Listed.GetData()+Starts[Plot],Starts[Plot+1]-Starts[Plot]);
            T.Patch=Bake(Plot,Around,Patch,Row.Rooms,&Row.Used);
            if(T.Patch==Broken)T.Patch+=Row.Ground.Add(Patch);
            T.Rooms=uint16(Row.Rooms.Num()-T.First);
            T.Boxes=uint16(Row.Used.Num()-T.Box);
            Tiles[Plot]=T;
        }
    },Crew());
    int Grounds=Broken,Rooms=0,Used=0;
    for(const FRow& Row:Rows)
    {
        Grounds+=Row.Ground.Num();
        Rooms+=Row.Rooms.Num();
        Used+=Row.Used.Num();
    }
    // Leave a little space for breaches, so that they needn't move an array.
    constexpr int Spares=512;
    Patches.Empty(Grounds+Spares/4);
    Floors.Empty(Rooms+Spares);
    Nearby.Empty(Used);
    Patches.SetNumUninitialized(Broken);
    FMemory::Memzero(&Patches[Shut],sizeof(FPatch));
    FMemory::Memset(&Patches[Meadow],0xff,sizeof(FPatch));
    for(int Y=0;Y<Across;++Y)
    {
        FRow& Row=Rows[Y];
        for(int X=0;X<Across;++X)
        {
            FTile& T=Tiles[X+Y*Across];
            if(T.Patch>=Broken)T.Patch+=Patches.Num()-Broken;
            T.First+=Floors.Num();
            T.Box+=Nearby.Num();
        }
        Patches.Append(Row.Ground);
        Floors.Append(Row.Rooms);
        Nearby.Append(Row.Used);
        Row={};
    }
    Connect();
    Beacons.Empty((Rooms+Spares)*Lamps);
    Light();
    Visits.Init({},FMath::Max(Breadth*Breadth,Rooms+Spares));
    Current=0;
    // A course from before this survey has to look again.
    Scars.Init(0,32);
    Breaches+=Scars.Num()+1;

    int Joined=0;
    for(const FFloor& Room:Floors)Joined+=Room.Joined;
    const SIZE_T Bytes=Tiles.GetAllocatedSize()+Patches.GetAllocatedSize()+Floors.GetAllocatedSize()+Stones.GetAllocatedSize()
        +Nearby.GetAllocatedSize()+Beacons.GetAllocatedSize()+Visits.GetAllocatedSize();
    UE_LOG(LogTemp,Display,TEXT("Night chart of %d boxes has %d broken tiles, %d rooms, %d joined. %.2f MB in %.2f ms"),
        Stones.Num(),Grounds-Broken,Rooms,Joined,double(Bytes)/1048576.,1000.*(FPlatformTime::Seconds()-Began));
}

// Keep to the largest stretch of land. Skerries, ledges and sealed rooms are
// left off until something opens the way to them.
void FNightChart::Connect()
{
    TArray<int> Group,Queue;
    Group.Init(INDEX_NONE,Floors.Num());
    int Main=INDEX_NONE;
    int64 Most=0;
    for(int I=0;I<Floors.Num();++I)
    {
        if(Group[I]!=INDEX_NONE)continue;
        Queue.Reset();
        Queue.Add(I);
        Group[I]=I;
        int64 Size=0;
        for(int K=0;K<Queue.Num();++K)
        {
            Size+=Floors[Queue[K]].Area;
            Links(Queue[K],[&](int N)
            {
                if(Group[N]!=INDEX_NONE)return;
                Group[N]=I;
                Queue.Add(N);
            });
        }
        if(Size>Most){Most=Size;Main=I;}
    }
    for(int I=0;I<Floors.Num();++I)Floors[I].Joined=Group[I]==Main;
}

// Measure the way to every room from the furthest one in each of eight directions.
// The differences steer a long search around bays and ridges.
void FNightChart::Light()
{
    using namespace ShorePaths;
    Beacons.SetNumUninitialized(Floors.Num()*Lamps);
    int Head[Lamps],Most[Lamps];
    for(int K=0;K<Lamps;++K)
    {
        Head[K]=INDEX_NONE;
        Most[K]=MIN_int32;
    }
    for(int I=0;I<Floors.Num();++I)
    {
        if(!Floors[I].Joined)continue;
        const int X=Floors[I].Anchor%Width-Width/2,Y=Floors[I].Anchor/Width-Width/2;
        for(int K=0;K<Lamps;++K)
        {
            const int Along=X*StepX[K]+Y*StepY[K];
            if(Along>Most[K]){Most[K]=Along;Head[K]=I;}
        }
    }
    if(Head[0]==INDEX_NONE)return;
    ParallelFor(Lamps,[&](int K)
    {
        TArray<int> Cost;
        TArray<FCandidate> Queue;
        Cost.Init(Unlit,Floors.Num());
        Cost[Head[K]]=0;
        Queue.HeapPush({Head[K],0,0});
        while(!Queue.IsEmpty())
        {
            FCandidate Pick;
            Queue.HeapPop(Pick,EAllowShrinking::No);
            if(Pick.Distance!=Cost[Pick.Id])continue;
            Links(Pick.Id,[&](int N)
            {
                const int D=Pick.Distance+Fare(Pick.Id,N,Floors[Pick.Id].Anchor,Floors[N].Anchor);
                if(D>=Cost[N])return;
                Cost[N]=D;
                Queue.HeapPush({N,D,D});
            });
        }
        for(int I=0;I<Cost.Num();++I)Beacons[I*Lamps+K]=Cost[I];
    },Crew());
}

// Repair a tile, and add it to the scars if its ground has changed. It may not have. The
// merlons on a curtain wall, or the load on a sled, stand over ground that stays covered
// without them. Its rooms then keep their bearings, and travellers their routes.
void FNightChart::Rebuild(int Id)
{
    using namespace ShorePaths;
    FTile& T=Tiles[Id];
    FPatch Patch;
    TArray<FFloor> Rooms;
    const int Kind=Bake(Id,Cover(T),Patch,Rooms,nullptr);
    // Rooms follow from the patch alone, so there is no need to compare them too.
    const bool Same=Kind==Broken?T.Patch>=Broken && !FMemory::Memcmp(&Patches[T.Patch],&Patch,sizeof(FPatch)):T.Patch==Kind;
    if(Same)return;
    Scars[Breaches++%uint32(Scars.Num())]=Id;
    if(Kind!=Broken)T.Patch=Kind;
    else if(T.Patch<Broken)T.Patch=Patches.Add(Patch);
    else Patches[T.Patch]=Patch;
    if(Rooms.Num()>T.Rooms)
    {
        T.First=Floors.AddUninitialized(Rooms.Num());
        Beacons.SetNumUninitialized(Floors.Num()*Lamps);
    }
    T.Rooms=uint16(Rooms.Num());
    for(int K=0;K<Rooms.Num();++K)
    {
        Floors[T.First+K]=Rooms[K];
        for(int L=0;L<Lamps;++L)Beacons[(T.First+K)*Lamps+L]=Unlit;
    }
}

void FNightChart::Breach(TConstArrayView<int> DestroyedBoxes)
{
    using namespace ShorePaths;
    check(IsInGameThread());
    const double Began=FPlatformTime::Seconds();
    TArray<int,TInlineAllocator<32>> Dirty;
    TBitArray<> Marked(false,DestroyedBoxes.Num()>8?Across*Across:0);
    for(const int Id:DestroyedBoxes)
    {
        if(!Stones.IsValidIndex(Id) || Stones[Id].Gone)continue;
        Stones[Id].Gone=true;
        const FIntRect Area=Stones[Id].Plots();
        for(int Y=Area.Min.Y;Y<=Area.Max.Y;++Y)
            for(int X=Area.Min.X;X<=Area.Max.X;++X)
            {
                const int Plot=X+Y*Across;
                if(Marked.Num()?Marked[Plot]:Dirty.Contains(Plot))continue;
                // The survey lists them in order. Upper floors and roofs are never there.
                const TConstArrayView<int> Listed=Cover(Tiles[Plot]);
                if(Algo::BinarySearch(Listed,Id)==INDEX_NONE)continue;
                if(Marked.Num())Marked[Plot]=true;
                Dirty.Add(Plot);
            }
    }
    // Keep only the tiles where the ground has changed.
    const int Read=Dirty.Num();
    int Opened=0;
    for(int I=0;I<Read;++I)
    {
        const uint32 Known=Breaches;
        Rebuild(Dirty[I]);
        if(Breaches!=Known)Dirty[Opened++]=Dirty[I];
    }
    Dirty.SetNum(Opened,EAllowShrinking::No);

    // The new rooms take their bearings from the ground around them, and all that is
    // now within reach joins the island. A shorter way is passed on for as long as it
    // saves a few metres. That only sharpens later searches, so it can stop part way.
    constexpr int Worth=160;
    TArray<int,TInlineAllocator<128>> Queue;
    for(const int Plot:Dirty)
        for(int K=0;K<Tiles[Plot].Rooms;++K)Queue.Add(Tiles[Plot].First+K);
    // Every new room sends its neighbours to look again. When a whole town goes at once,
    // a fixed allowance would run out before the bearings had crossed it.
    int Spare=FMath::Max(2048,32*Queue.Num());
    for(int I=0;I<Queue.Num();++I)
    {
        const int Id=Queue[I];
        int Cost[Lamps];
        for(int K=0;K<Lamps;++K)Cost[K]=Unlit;
        Links(Id,[&](int N)
        {
            if(!Floors[N].Joined)return;
            const int Step=Fare(Id,N,Floors[Id].Anchor,Floors[N].Anchor);
            for(int K=0;K<Lamps;++K)Cost[K]=FMath::Min(Cost[K],Beacons[N*Lamps+K]+Step);
        });
        bool Better=false;
        for(int K=0;K<Lamps;++K)
        {
            int& Own=Beacons[Id*Lamps+K];
            if(Cost[K]+Worth<Own){Own=Cost[K];Better=true;}
        }
        if(!Better)continue;
        Floors[Id].Joined=true;
        Links(Id,[&](int N){if(!Floors[N].Joined || Spare-->0)Queue.Add(N);});
    }
    UE_LOG(LogTemp,Verbose,TEXT("Night chart breach of %d boxes read %d tiles and changed %d, with %d looks for bearings. %.3f ms"),
        DestroyedBoxes.Num(),Read,Opened,Queue.Num(),1000.*(FPlatformTime::Seconds()-Began));
}

int FNightChart::Grade(int Id) const
{
    using namespace ShorePaths;
    const FPatch& Patch=Patches[Tiles[TileOf(Id)].Patch];
    const int X=Id%Width%Side,Y=Id/Width%Side;
    return int((Patch.Low[Y]>>X&1)+2*(Patch.High[Y]>>X&1));
}

// All the cells of a tile that can be walked to from this one.
void FNightChart::Fill(int Id,uint32 (&Mask)[32]) const
{
    using namespace ShorePaths;
    const FPatch& Patch=Patches[Tiles[TileOf(Id)].Patch];
    uint32 Free[Side];
    for(int Y=0;Y<Side;++Y)
    {
        Free[Y]=Patch.Low[Y]|Patch.High[Y];
        Mask[Y]=0;
    }
    Mask[Id/Width%Side]=1u<<(Id%Width%Side);
    Flood(Free,Mask);
}

// The room that holds a cell, so long as it is joined to the island.
int FNightChart::Home(int Id) const
{
    using namespace ShorePaths;
    if(Floors.IsEmpty() || !Grade(Id))return INDEX_NONE;
    const FTile& T=Tiles[TileOf(Id)];
    int Room=T.First;
    if(T.Rooms>1)
    {
        uint32 Mask[Side];
        Fill(Id,Mask);
        auto Holds=[&](int Spot){return (Mask[Spot/Width%Side]>>(Spot%Width%Side)&1)!=0;};
        while(Room<T.First+T.Rooms && !Holds(Floors[Room].Anchor))++Room;
    }
    return Room<T.First+T.Rooms && Floors[Room].Joined?Room:INDEX_NONE;
}

int FNightChart::Nearest(FVector2D At) const
{
    using namespace ShorePaths;
    if(Floors.IsEmpty())return INDEX_NONE;
    const int Own=Index(At);
    if(Home(Own)!=INDEX_NONE)return Own;
    int Best=INDEX_NONE;
    double Dist=DBL_MAX;
    auto Look=[&](int TX,int TY)
    {
        if(TX<0 || TY<0 || TX>=Across || TY>=Across)return;
        const int Plot=TX+TY*Across;
        const FTile& T=Tiles[Plot];
        const FVector2D Off=At-Hub(Plot);
        const double GapX=FMath::Max(0.,FMath::Abs(Off.X)-Stretch*.5);
        const double GapY=FMath::Max(0.,FMath::Abs(Off.Y)-Stretch*.5);
        if(!T.Rooms || GapX*GapX+GapY*GapY>=Dist)return;
        const int Corner=(TY*Width+TX)*Side;
        for(int K=T.First;K<T.First+T.Rooms;++K)
        {
            if(!Floors[K].Joined)continue;
            uint32 Mask[Side];
            Fill(Floors[K].Anchor,Mask);
            for(int V=0;V<Side;++V)
                for(uint32 Left=Mask[V];Left;Left&=Left-1)
                {
                    const int I=Corner+V*Width+int(FMath::CountTrailingZeros(Left));
                    const double D=(Middle(I)-At).SizeSquared();
                    if(D<Dist){Dist=D;Best=I;}
                }
        }
    };
    const int TX0=Own%Width/Side,TY0=Own/Width/Side;
    Look(TX0,TY0);
    for(int R=1;R<Across && FMath::Square((R-1.)*Stretch)<Dist;++R)
        for(int Y=-R;Y<=R;++Y)
            for(int X=-R;X<=R;X+=FMath::Abs(Y)==R?1:2*R)Look(TX0+X,TY0+Y);
    return Best;
}

// Where a traveller sets out from. Pressed against cover, the closest cell can be
// across a wall. Step out on this side of it.
int FNightChart::Footing(FVector2D Here) const
{
    using namespace ShorePaths;
    if(Floors.IsEmpty())return INDEX_NONE;
    const int Own=Index(Here);
    if(Home(Own)!=INDEX_NONE)return Own;
    int Best=INDEX_NONE;
    double Dist=DBL_MAX;
    for(int R=1;R<10 && FMath::Square((R-.5)*Cell)<Dist;++R)
        for(int Y=-R;Y<=R;++Y)
            for(int X=-R;X<=R;X+=FMath::Abs(Y)==R?1:2*R)
            {
                const int I=Own+X+Y*Width;
                const double D=(Middle(I)-Here).SizeSquared();
                if(D<Dist && Home(I)!=INDEX_NONE && !Walled(Here,Middle(I))){Dist=D;Best=I;}
            }
    return Best==INDEX_NONE?Nearest(Here):Best;
}

bool FNightChart::Walled(FVector2D A,FVector2D B) const
{
    using namespace ShorePaths;
    const FVector3f From(FVector(A,ANightIsland::Height(A.X,A.Y))),To(FVector(B,ANightIsland::Height(B.X,B.Y)));
    const int First=TileOf(Index(A)),Last=TileOf(Index(B));
    const int X0=FMath::Min(First%Across,Last%Across),X1=FMath::Max(First%Across,Last%Across);
    const int Y0=FMath::Min(First/Across,Last/Across),Y1=FMath::Max(First/Across,Last/Across);
    for(int Y=Y0;Y<=Y1;++Y)for(int X=X0;X<=X1;++X)
        for(const int Id:Cover(Tiles[X+Y*Across]))
            if(!Stones[Id].Gone && Stones[Id].Bars(From,To))return true;
    return false;
}

// Walk a straight line tile by tile, and look at the cells of the broken ones.
bool FNightChart::Clear(FVector2D From,FVector2D To,bool Roomy) const
{
    using namespace ShorePaths;
    const double AX=Lane(From.X),AY=Lane(From.Y),BX=Lane(To.X),BY=Lane(To.Y),DX=BX-AX,DY=BY-AY;
    auto Within=[](double A){return int(FMath::Clamp(A,0.,Side-1.));};
    double Enter=0;
    for(FStroll Walk(AX,AY,DX,DY,Side,int(AX)/Side,int(AY)/Side,int(BX)/Side,int(BY)/Side);;Walk.Step())
    {
        const double Leave=Walk.Exit();
        const int Kind=Tiles[Walk.X+Walk.Y*Across].Patch;
        if(Kind==Shut)return false;
        if(Kind!=Meadow)
        {
            const FPatch& Patch=Patches[Kind];
            const double OX=AX-Walk.X*Side,OY=AY-Walk.Y*Side;
            for(FStroll Foot(OX,OY,DX,DY,1,Within(OX+DX*Enter),Within(OY+DY*Enter),Within(OX+DX*Leave),Within(OY+DY*Leave));;Foot.Step())
            {
                const uint32 Row=Roomy?Patch.High[Foot.Y]:Patch.Low[Foot.Y]|Patch.High[Foot.Y];
                if(!(Row>>Foot.X&1))return false;
                if(Foot.Done())break;
            }
        }
        if(Walk.Done())return true;
        Enter=Leave;
    }
}

// The best cell in which to leave the room at one mark of a route for the next.
int FNightChart::Gate(int Here,const TArray<int>& Route,int Mark) const
{
    using namespace ShorePaths;
    const int From=Route[Mark],To=Route[Mark+1];
    const int DX=To%Width/Side-From%Width/Side,DY=To/Width/Side-From/Width/Side;
    const int Corner=From-From%Width%Side-From/Width%Side*Width;
    constexpr int Rim=Side-1;
    if(DX && DY)return Corner+(DX>0?Rim:0)+(DY>0?Rim*Width:0);
    const int A=Home(From),B=Home(To);
    if(DX==DY || A==INDEX_NONE || B==INDEX_NONE)return From;
    // Look some way past the gate, for a line that suits the rest of the journey.
    const int Beyond=Route[FMath::Min(Mark+1+Stride,Route.Num()-1)];
    const int S=DX?1-DX:2-DY;
    int Best=From,Least=MAX_int32;
    for(uint32 Left=Floors[A].Edge[S]&Floors[B].Edge[S^2];Left;Left&=Left-1)
    {
        const int K=int(FMath::CountTrailingZeros(Left));
        const int Id=Corner+(S&1?K+(S==1?Rim*Width:0):K*Width+(S==0?Rim:0));
        const int Cost=Haul(Here,Id)+Haul(Id,Beyond)+(Grade(Id)==1?60:0);
        if(Cost<Least){Least=Cost;Best=Id;}
    }
    return Best;
}

void FNightChart::Begin()
{
    using namespace ShorePaths;
    if(Visits.Num()<Floors.Num() || ++Current==0)
    {
        Visits.Init({},FMath::Max(Breadth*Breadth,Floors.Num()+Floors.Num()/8));
        Current=1;
    }
    Open.Reset();
}

// Upper tier. Searches back from the goal, so that the links read forwards.
bool FNightChart::Chain(int From,int To,TArray<int>& Route)
{
    using namespace ShorePaths;
    Route.Reset();
    const int Start=Home(From),Finish=Home(To);
    if(Start==INDEX_NONE || Finish==INDEX_NONE)return false;
    auto Spot=[&](int Id){return Id==Start?From:Id==Finish?To:Floors[Id].Anchor;};
    const FVector2D Line=(Middle(To)-Middle(From)).GetSafeNormal();
    const int* Lit=Beacons.GetData()+Start*Lamps;
    const int Slack=Fare(Start,Start,From,Floors[Start].Anchor);
    auto Left=[&](int Id)
    {
        const int At=Spot(Id);
        const int* Own=Beacons.GetData()+Id*Lamps;
        int Most=0;
        for(int K=0;K<Lamps;++K)Most=FMath::Max(Most,FMath::Abs(Own[K]-Lit[K]));
        const int Least=FMath::Max(Haul(At,From),Most-Slack);
        // Of many routes as good as each other, prefer those near the straight line.
        const int Aside=int(FMath::Abs((Middle(At)-Middle(From))^Line)/Cell);
        return Least+Least/16+Aside;
    };
    Begin();
    Visits[Finish]={Current,0,INDEX_NONE};
    Open.HeapPush({Finish,Left(Finish),0});
    while(!Open.IsEmpty())
    {
        FCandidate Pick;
        Open.HeapPop(Pick,EAllowShrinking::No);
        if(Pick.Id==Start)break;
        if(Pick.Distance!=Visits[Pick.Id].Distance)continue;
        Links(Pick.Id,[&](int N)
        {
            const int D=Pick.Distance+Fare(Pick.Id,N,Spot(Pick.Id),Spot(N));
            FVisit& Entry=Visits[N];
            if(Entry.Stamp==Current && Entry.Distance<=D)return;
            Entry={Current,D,Pick.Id};
            Open.HeapPush({N,D+Left(N),D});
        });
    }
    if(Visits[Start].Stamp!=Current)return false;
    Route.Add(From);
    for(int I=Visits[Start].From;I!=INDEX_NONE;I=Visits[I].From)Route.Add(Spot(I));
    if(Start==Finish)Route.Add(To);
    return true;
}

// Lower tier. The search sees a window of tiles around the traveller, and of
// those only the ones on either side of the route.
bool FNightChart::Thread(int From,int To,TConstArrayView<int> Marks,TArray<FVector2D>& Way)
{
    using namespace ShorePaths;
    const int West=From%Width/Side-Stride,North=From/Width/Side-Stride;
    const FPatch* Field[Window*Window];
    for(const FPatch*& Patch:Field)Patch=&Patches[Shut];
    auto Allow=[&](int Mark)
    {
        const int TX=Mark%Width/Side-West,TY=Mark/Width/Side-North;
        for(int V=FMath::Max(0,TY-1);V<=FMath::Min(Window-1,TY+1);++V)
            for(int U=FMath::Max(0,TX-1);U<=FMath::Min(Window-1,TX+1);++U)
                Field[U+V*Window]=&Patches[Tiles[West+U+(North+V)*Across].Patch];
    };
    Allow(From);
    for(const int Mark:Marks)Allow(Mark);
    const int X0=West*Side,Y0=North*Side;
    const int AX=From%Width-X0,AY=From/Width-Y0,BX=To%Width-X0,BY=To/Width-Y0;
    if(BX<0 || BY<0 || BX>=Breadth || BY>=Breadth)return false;
    auto Look=[&](int X,int Y)
    {
        if(X<0 || Y<0 || X>=Breadth || Y>=Breadth)return 0;
        const FPatch& Patch=*Field[X/Side+Y/Side*Window];
        const int U=X%Side,V=Y%Side;
        return int((Patch.Low[V]>>U&1)+2*(Patch.High[V]>>U&1));
    };
    // Extra cost of a step onto each grade.
    constexpr int Price[]={0,9,3,0};
    const int Start=AX+AY*Breadth;
    Begin();
    Visits[BX+BY*Breadth]={Current,0,INDEX_NONE};
    Open.HeapPush({BX+BY*Breadth,0,0});
    while(!Open.IsEmpty())
    {
        FCandidate Pick;
        Open.HeapPop(Pick,EAllowShrinking::No);
        if(Pick.Id==Start)break;
        if(Pick.Distance!=Visits[Pick.Id].Distance)continue;
        const int X=Pick.Id%Breadth,Y=Pick.Id/Breadth;
        int Around[8];
        for(int K=0;K<8;++K)
        {
            const int U=X+StepX[K],V=Y+StepY[K];
            Around[K]=Look(U,V);
            if(!Around[K])continue;
            if(K>=4 && (!Around[K-4] || !Around[(K-3)&3]))continue;
            const int D=Pick.Distance+(K<4?10:14)+Price[Around[K]];
            const int N=U+V*Breadth;
            FVisit& Entry=Visits[N];
            if(Entry.Stamp==Current && Entry.Distance<=D)continue;
            Entry={Current,D,Pick.Id};
            // A modest preference for the goal bounds the cost of a maze.
            const int DX=FMath::Abs(U-AX),DY=FMath::Abs(V-AY);
            const int Left=10*FMath::Max(DX,DY)+4*FMath::Min(DX,DY);
            Open.HeapPush({N,D+Left+Left/7,D});
        }
    }
    if(Visits[Start].Stamp!=Current)return false;
    for(int I=Start;I!=INDEX_NONE;I=Visits[I].From)Way.Add(Middle(X0+I%Breadth+(Y0+I/Breadth)*Width));
    return true;
}

// Pull a way straight where there is room. Preserve the centre of a doorway even
// if a tighter diagonal is possible. Each point must be in reach of the last.
void FNightChart::Pull(FVector2D Here,TConstArrayView<FVector2D> Way,TArray<FVector2D>& Points) const
{
    using namespace ShorePaths;
    if(Way.Num()==1)Points.Add(Way[0]);
    for(int At=0;At+1<Way.Num();)
    {
        const bool Roomy=Grade(Index(Here))!=1;
        int Good=At+1,Bad=Way.Num();
        for(int Hop=2;Good+1<Way.Num();Hop*=2)
        {
            const int K=FMath::Min(At+Hop,Way.Num()-1);
            if(!Clear(Here,Way[K],Roomy)){Bad=K;break;}
            Good=K;
        }
        while(Good+1<Bad)
        {
            const int K=(Good+Bad)/2;
            if(Clear(Here,Way[K],Roomy))Good=K;
            else Bad=K;
        }
        Here=Way[Good];
        Points.Add(Here);
        At=Good;
    }
}

// Lay the next leg, from wherever the traveller is now.
bool FNightChart::Advance(FNightCourse& Trip,FVector2D Here)
{
    using namespace ShorePaths;
    const TArray<int>& Route=Trip.Route;
    const int Start=Footing(Here),Last=Route.Num()-1;
    if(Start==INDEX_NONE || Last<0)return false;
    // Rejoin the route at the closest mark. To look back further could undo a
    // leg, where the route doubles back along the other side of a wall.
    int From=FMath::Max(0,Trip.Ahead+1-Stride);
    double Dist=DBL_MAX;
    for(int I=From;I<=FMath::Min(Trip.Ahead+1,Last);++I)
    {
        const double D=(Middle(Route[I])-Here).SizeSquared();
        if(D<=Dist){Dist=D;From=I;}
    }
    Trip.Points.Reset();
    Trip.Leg=Here;
    Trip.Next=0;
    Trip.Rest=Pause;
    FVector2D Foot=Here;
    if(Start!=Index(Here))
    {
        Foot=Middle(Start);
        Trip.Points.Add(Foot);
    }
    if(Clear(Foot,Trip.End,true))
    {
        Trip.Points.Add(Trip.End);
        Trip.Ahead=Last;
        return true;
    }
    // Stride out over open country, as far along the route as can be seen.
    int Far=INDEX_NONE,Sight=INDEX_NONE;
    for(int Hop=Stride;From+Hop<Last;Hop*=2)
    {
        const int Exit=Gate(Start,Route,From+Hop);
        if(!Clear(Foot,Middle(Exit),true))break;
        Far=From+Hop;
        Sight=Exit;
    }
    if(Far!=INDEX_NONE)
    {
        Trip.Points.Add(Middle(Sight));
        Trip.Ahead=Far;
        return true;
    }
    // Among cover, thread through the next few tiles.
    auto Outside=[&](int Mark)
    {
        return FMath::Abs(Mark%Width/Side-Start%Width/Side)>Stride || FMath::Abs(Mark/Width/Side-Start/Width/Side)>Stride;
    };
    int J=FMath::Min(From+Stride,Last);
    while(J>From && Outside(Route[J]))--J;
    TArray<FVector2D> Way;
    if(!Thread(Start,J==Last?Route[J]:Gate(Start,Route,J),MakeArrayView(Route.GetData()+From,J-From+1),Way))return false;
    if(J==Last)Way.Last()=Trip.End;
    Pull(Foot,Way,Trip.Points);
    Trip.Ahead=J;
    return true;
}

bool FNightChart::Embark(FNightCourse& Trip,FVector2D Here,FVector2D Target)
{
    using namespace ShorePaths;
    check(IsInGameThread());
    Trip.Clear();
    Trip.Goal=Target;
    Trip.Seen=Breaches;
    const int A=Footing(Here),B=Nearest(Target);
    if(A==INDEX_NONE || B==INDEX_NONE)return false;
    Trip.End=B==Index(Target)?Target:Middle(B);
    Trip.Route.Add(B);
    // There's no need of the upper tier when the goal is in plain view.
    if(!Clear(A==Index(Here)?Here:Middle(A),Trip.End,true) && !Chain(A,B,Trip.Route))return false;
    return Advance(Trip,Here);
}

// Whether ground has opened up close to what is left of this leg, or to the goal.
bool FNightChart::Stirred(FNightCourse& Trip,FVector2D Here) const
{
    using namespace ShorePaths;
    const uint32 News=Breaches-Trip.Seen,Room=uint32(Scars.Num());
    Trip.Seen=Breaches;
    if(News>Room)return true;
    for(uint32 I=1;I<=News;++I)
    {
        const FVector2D Scar=Hub(Scars[(Breaches-I)%Room]);
        const double Range=FMath::Square(1.5*Stretch);
        if((Trip.Goal-Scar).SizeSquared()<Range)return true;
        FVector2D From=Here;
        for(int K=Trip.Next;K<Trip.Points.Num();++K)
        {
            if(Stray(Scar,From,Trip.Points[K])<Range)return true;
            From=Trip.Points[K];
        }
    }
    return false;
}

FVector2D FNightChart::Destination(FVector2D Goal) const
{
    const int Id=Nearest(Goal);
    return Id==INDEX_NONE || Id==ShorePaths::Index(Goal)?Goal:ShorePaths::Middle(Id);
}

// The whole way at once. A traveller should use Course, which only ever looks
// a few tiles ahead.
bool FNightChart::Plan(FVector2D From,FVector2D Goal,TArray<FVector2D>& Points)
{
    using namespace ShorePaths;
    Points.Reset();
    FNightCourse Trip;
    if(!Embark(Trip,From,Goal))return false;
    TArray<FVector2D> Way={From};
    for(int Legs=2*Across;Trip.Ahead+1<Trip.Route.Num();--Legs)
    {
        // Leave each leg before its end, where it would be renewed on foot.
        const double Length=Remaining(Trip,Way.Last());
        double Walk=FMath::Max(Length-Renew,Length*.5);
        for(const FVector2D Turn:Trip.Points)
        {
            const FVector2D Step=Turn-Way.Last();
            const double Size=Step.Size();
            if(Size>Walk)
            {
                const FVector2D Stop=Way.Last()+Step*(Walk/Size);
                Way.Add(Stop);
                break;
            }
            Walk-=Size;
            Way.Add(Turn);
        }
        const FVector2D Here=Way.Last();
        if(Legs<=0 || (!Advance(Trip,Here) && !Embark(Trip,Here,Goal)))return false;
    }
    Way.Append(Trip.Points);
    Pull(From,Way,Points);
    return true;
}

FVector FNightChart::Course(FNightCourse& Trip,FVector Foot,FVector Goal)
{
    using namespace ShorePaths;
    if(Floors.IsEmpty())return FVector::ZeroVector;
    const FVector2D Here(Foot),Target(Goal);
    Trip.Rest=FMath::Max(0,Trip.Rest-1);
    // A distant goal may wander a little. The allowance closes in with the range.
    const double Slack=FMath::Max(49.,(Target-Here).Size()*.06);
    const bool Moved=(Trip.Goal-Target).SizeSquared()>Slack*Slack;
    const bool Lost=!Trip.Points.IsValidIndex(Trip.Next);
    if(Lost && !Moved && Trip.Rest>0)return FVector::ZeroVector;
    bool Again=Moved || Lost || Stray(Here,Trip.Leg,Trip.Points[Trip.Next])>FMath::Square(77.);
    // Look up from the leg now and then, but not while squeezed against a corner.
    if(!Again && Trip.Rest==0 && Grade(Index(Here)))
    {
        Again=Trip.Seen!=Breaches && Stirred(Trip,Here);
        if(!Again && Trip.Ahead+1<Trip.Route.Num() && Remaining(Trip,Here)<Renew)Again=!Advance(Trip,Here);
    }
    if(Again && !Embark(Trip,Here,Target))
    {
        Trip.Clear();
        Trip.Rest=Tired;
        return FVector::ZeroVector;
    }
    // Round a corner as soon as there is room to. Beside it, any clear line will do.
    while(Trip.Next+1<Trip.Points.Num())
    {
        const double Range=(Trip.Points[Trip.Next]-Here).SizeSquared();
        if(Range>FMath::Square(32.) && !Clear(Here,Trip.Points[Trip.Next+1],Range>FMath::Square(147.)))break;
        Trip.Leg=Here;
        ++Trip.Next;
    }
    const FVector2D Aim=Trip.Points[Trip.Next]-Here;
    const bool Final=Trip.Next+1==Trip.Points.Num() && Trip.Ahead+1>=Trip.Route.Num();
    if(Final && Aim.SizeSquared()<FMath::Square(30.))return FVector::ZeroVector;
    return FVector(Aim.GetSafeNormal(),0);
}
