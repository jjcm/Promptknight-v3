#include "NightHouseRoute.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace HousePaths
{
#if UE_BUILD_SHIPPING
    constexpr bool Detailed(int){return false;}
#else
    // Whether a room is one of those in -NightDetails=41+42.
    static bool Detailed(int Room)
    {
        static const TArray<int> Chosen=[]
        {
            FString List;
            TArray<FString> Names;
            TArray<int> Numbers;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightDetails="),List))List.ParseIntoArray(Names,TEXT("+"),true);
            for(const FString& Name:Names)Numbers.Add(FCString::Atoi(*Name));
            return Numbers;
        }();
        return Chosen.Contains(Room);
    }
#endif

    // A fighter's radius and height, and the tallest step it can take.
    constexpr double Girth=38.,Stature=178.,Riser=43.;
    // The construction check lets a floor be 26 cm off its walk. Past Storey it is some
    // other floor.
    constexpr double Tread=30.,Storey=45.;
    // Boards hold a round foot a little beyond their edge, and it rides over the gap that
    // is left.
    constexpr double Lip=10.,Gap=30.;
    // Less than a fighter's radius, so that nobody who leans on a wall is thought to be
    // inside it.
    constexpr double Berth=34.;
    // How far a fighter can be to the side of a walk, below it and above it, and still be
    // on it. They both keep 38 cm from any wall, so Adrift can't reach across one.
    constexpr double Adrift=70.,Fallen=50.,Leap=130.;
    // The furthest to go straight across a floor to join a walk.
    constexpr double Crossing=600.;
    // A box is cover when its top is this far above the feet.
    constexpr double Shade=150.,Zenith=2600.;
    // Changes of plan on one journey, before it is given up.
    constexpr int Attempts=12;

    static double Lift(FVector P){return P.Z-ANightIsland::Height(P.X,P.Y);}
    static double Bulk(const FNightBlock& B){return B.Extent.X+B.Extent.Y+B.Extent.Z;}

    // Whether the chart has open ground close by. It keeps 63 cm from cover, so anything
    // within a metre of a fighter or a walk is on the same side of every wall.
    static bool Charted(const ANightIsland& Land,FVector P,double Within)
    {
        const FVector2D Spot(P);
        return FVector2D::DistSquared(Land.Footpaths.Destination(Spot),Spot)<Within*Within;
    }
    static bool Stocked(const FNightArchitecture& A,int Room)
    {
        return A.Rooms.IsValidIndex(Room) && (A.Rooms[Room].Floor==INDEX_NONE || A.IsLive(A.Rooms[Room].Floor));
    }
    // The rule of the construction check. A walk belongs to the chest whose latch is the
    // closest to its end, and has to finish in front of it.
    static bool Serves(const FNightArchitecture& A,const TArray<FVector>& Walk,int Room)
    {
        if(!A.Rooms.IsValidIndex(Room))return false;
        const FNightChestSocket& Own=A.Rooms[Room];
        const FVector Offset=Walk.Last()-Own.Foot;
        const double Range=Offset.Size();
        if(Range<94. || Range>180. || (Own.Facing.GetAxisX()|Offset)<.6*Range)return false;
        auto Reach=[&Walk](const FNightChestSocket& Socket)
        {
            return FVector::DistSquared(Socket.Foot+Socket.Facing.GetAxisX()*136.,Walk.Last());
        };
        const double Least=Reach(Own);
        return !A.Rooms.ContainsByPredicate([&](const FNightChestSocket& Other){return Reach(Other)<Least;});
    }
    // Whether a walk comes past at this height, close enough to cross over to.
    static bool Beside(const TArray<FVector>& Walk,FVector Feet)
    {
        if(FVector::DistSquared2D(Walk.Last(),Feet)>FMath::Square(6000.))return false;
        for(int I=1;I<Walk.Num();++I)
        {
            const FVector From=Walk[I-1],To=Walk[I];
            if(Feet.Z<FMath::Min(From.Z,To.Z)-Storey || Feet.Z>FMath::Max(From.Z,To.Z)+Storey)continue;
            if(FMath::PointDistToSegment(FVector(Feet.X,Feet.Y,0),FVector(From.X,From.Y,0),FVector(To.X,To.Y,0))<Crossing)return true;
        }
        return false;
    }
    // The cosine of the turn at a point of a line, as seen from above. A hairpin is -1.
    static double Veer(TConstArrayView<FVector> Line,int I)
    {
        return (Line[I]-Line[I-1]).GetSafeNormal2D()|(Line[I+1]-Line[I]).GetSafeNormal2D();
    }
    // Whether a leg goes through a place, give or take 5 cm.
    static bool Through(FVector From,FVector To,FVector Place)
    {
        return FMath::PointDistToSegmentSquared(Place,From,To)<25.;
    }

    // Keep the part of a leg on which a value that runs from A to B is within bounds.
    static void Clip(double A,double B,double Low,double High,double& In,double& Out)
    {
        if(FMath::Abs(B-A)<1.e-6)
        {
            if(A<Low || A>High)Out=-1.;
            return;
        }
        const double U=(Low-A)/(B-A),W=(High-A)/(B-A);
        In=FMath::Max(In,FMath::Min(U,W));
        Out=FMath::Min(Out,FMath::Max(U,W));
    }
    // The axis of a box that is nearest to upright. Kits lay some of theirs on the side.
    static int Upright(FVector Sky)
    {
        Sky=Sky.GetAbs();
        return Sky.Z>=Sky.X && Sky.Z>=Sky.Y?2:Sky.X>Sky.Y?0:1;
    }
    // The part of a straight leg that passes over or under the top of a box, while that is
    // between Low and High above the feet. In and Out are fractions of the leg.
    static bool Tops(const FNightBlock& B,FVector From,FVector To,double Low,double High,double Pad,double& In,double& Out)
    {
        const FVector Sky=B.Rotation.UnrotateVector(FVector::UpVector);
        const int Up=Upright(Sky);
        From=B.Rotation.UnrotateVector(From-B.Center);
        To=B.Rotation.UnrotateVector(To-B.Center);
        const double Face=B.Extent[Up]*FMath::Sign(Sky[Up]);
        const double Before=(Face-From[Up])/Sky[Up],After=(Face-To[Up])/Sky[Up];
        In=0.;
        Out=1.;
        Clip(Before,After,Low,High,In,Out);
        From+=Sky*Before;
        To+=Sky*After;
        for(int K=1;K<3;++K)
        {
            const int Side=(Up+K)%3;
            const double Reach=B.Extent[Side]+Pad;
            Clip(From[Side],To[Side],-Reach,Reach,In,Out);
        }
        return In<Out;
    }
    // Whether a box stops a body on a straight leg. It can step onto one that is low.
    static bool Bars(const FNightBlock& B,FVector From,FVector To)
    {
        const FVector Sky=B.Rotation.UnrotateVector(FVector::UpVector);
        const int Up=Upright(Sky);
        From=B.Rotation.UnrotateVector(From-B.Center);
        To=B.Rotation.UnrotateVector(To-B.Center);
        const double Foot=(From[Up]+To[Up])*.5*FMath::Sign(Sky[Up]);
        if(Foot>B.Extent[Up]-Riser || Foot<-B.Extent[Up]-Stature)return false;
        double In=0.,Out=1.;
        for(int K=1;K<3;++K)
        {
            const int Side=(Up+K)%3;
            const double Reach=B.Extent[Side]+Berth;
            Clip(From[Side],To[Side],-Reach,Reach,In,Out);
        }
        return In<Out;
    }
    static bool Walled(const ANightIsland& Land,TConstArrayView<int> Boxes,FVector From,FVector To)
    {
        for(const int Id:Boxes)
            if(!Land.Obstacles[Id].Gone && Bars(Land.Obstacles[Id],From,To))return true;
        return false;
    }
    static bool Sheltered(const ANightIsland& Land,TConstArrayView<int> Boxes,FVector Feet)
    {
        double In,Out;
        for(const int Id:Boxes)
        {
            const FNightBlock& B=Land.Obstacles[Id];
            if(B.Gone || FVector::DistSquared2D(B.Center,Feet)>FMath::Square(Bulk(B)))continue;
            if(Tops(B,Feet,Feet,Shade,Zenith,0.,In,Out))return true;
        }
        return false;
    }
}

void FNightHouseRoute::FWay::Add(FVector Foot)
{
    const double Run=Feet.IsEmpty()?0.:FVector::Dist2D(Feet.Last(),Foot);
    // A step up on the spot belongs to the leg before it.
    if(Feet.Num() && Run<1.){Feet.Last()=Foot;return;}
    End+=Run;
    Mile.Add(End);
    Feet.Add(Foot);
}

FVector FNightHouseRoute::FWay::Spot(double At) const
{
    int I=1;
    while(I+1<Feet.Num() && Mile[I]<At)++I;
    return FMath::Lerp(Feet[I-1],Feet[I],FMath::Clamp((At-Mile[I-1])/(Mile[I]-Mile[I-1]),0.,1.));
}

// The closest place to a body on some of the legs. Leg I ends at point I.
FNightHouseRoute::FFix FNightHouseRoute::FWay::Fix(FVector Body,int First,int Final) const
{
    FFix Out={Body,0.,DBL_MAX,0.,1};
    double Least=DBL_MAX;
    for(int I=FMath::Max(First,1);I<=FMath::Min(Final,Feet.Num()-1);++I)
    {
        const FVector Run=Feet[I]-Feet[I-1],Gone=Body-Feet[I-1];
        const double U=FMath::Clamp((Gone.X*Run.X+Gone.Y*Run.Y)/Run.SizeSquared2D(),0.,1.);
        const FVector Foot=Feet[I-1]+Run*U;
        // Height counts here, to tell one flight of a stair from the next.
        const double Range=FVector::DistSquared(Foot,Body);
        if(Range>=Least)continue;
        Least=Range;
        Out={Foot,FMath::Lerp(Mile[I-1],Mile[I],U),FVector::Dist2D(Foot,Body),Body.Z-Foot.Z,I};
    }
    return Out;
}

bool FNightHouseRoute::FWay::Indoors(double At) const
{
    return Back?At<Mile.Last()-Street:At>Street;
}

// Find what carries each stretch of a line, and how far along it the street ends. That is
// where it first leaves the earth or goes under cover.
void FNightHouseRoute::Underpin(const ANightIsland& Land,TConstArrayView<int> Boxes,bool Proven,FWay& Line)
{
    using namespace HousePaths;
    const double Length=Line.Mile.Last();
    Line.Street=Length;
    auto Enter=[&](double At){Line.Street=FMath::Min(Line.Street,Line.Back?Length-At:At);};
    for(int I=1;I<Line.Feet.Num();++I)
    {
        const FVector From=Line.Feet[I-1],To=Line.Feet[I],Mid=(From+To)*.5;
        const double Start=Line.Mile[I-1],Run=Line.Mile[I]-Start;
        for(const int Id:Boxes)
        {
            // Broken boxes are listed too. It is their panels that tell if they still hold.
            const FNightBlock& B=Land.Obstacles[Id];
            if(FVector::DistSquared2D(B.Center,Mid)>FMath::Square(Run*.5+Bulk(B)+Lip))continue;
            double In,Out;
            if(Tops(B,From,To,-Tread,Tread,Lip,In,Out))Line.Rungs.Add({Start+In*Run,Start+Out*Run,B.Panel});
            if(Tops(B,From,To,Shade,Zenith,0.,In,Out))
            {
                Enter(Start+In*Run);
                Enter(Start+Out*Run);
            }
        }
    }
    const int Count=FMath::Max(1,FMath::CeilToInt(Length/40.));
    const double Every=Length/Count;
    bool Firm=false;
    for(int I=0;I<=Count;++I)
    {
        const double At=I*Every;
        const bool Earth=Lift(Line.Spot(At))<Riser;
        if(!Earth)Enter(At);
        else if(Firm)Line.Rungs.Last().To=At+Every*.5;
        else Line.Rungs.Add({At-Every*.5,At+Every*.5,INDEX_NONE});
        Firm=Earth;
    }
    auto Order=[&]{Line.Rungs.Sort([](const FRung& X,const FRung& Y){return X.From<Y.From;});};
    Order();
    if(!Proven)return;
    // The construction check has been all the way along a walk. If nothing is known to
    // carry part of it, then that part can't be broken either.
    double Held=0.;
    for(int I=0,Known=Line.Rungs.Num();I<=Known;++I)
    {
        const double Next=I<Known?Line.Rungs[I].From:Length;
        if(Next>Held+Gap)Line.Rungs.Add({Held,Next,INDEX_NONE});
        if(I<Known)Held=FMath::Max(Held,Line.Rungs[I].To);
    }
    Order();
}

// Add the ways that a walk holds, in either direction. Most walks go from the street to a
// chest, and hold one. Some are a tour for the construction check. The Tea Mill's goes up
// the stair and down the roof to the yard, then turns round and goes back up the roof. That
// turn is where a second way starts. A tour can't be followed as it stands. Where it covers
// the same ground twice, the closest place to a fighter is on the way down and on the way
// back at once.
void FNightHouseRoute::Lay(const ANightIsland& Land,TConstArrayView<int> Boxes,int Walk,bool Back,FWays& Lines)
{
    using namespace HousePaths;
    const TArray<FVector>& Source=Land.Architecture.Walks[Walk];
    for(int Turn=0;Turn+1<Source.Num();++Turn)
    {
        if(Turn && (Lift(Source[Turn])>Riser || Veer(Source,Turn)>-.98))continue;
        // Where the walk comes back to a place, leave out all that it did in between. What
        // is left is still made of its own legs, so the construction check holds for it.
        TArray<FVector,TInlineAllocator<24>> Path;
        for(int I=Turn;I<Source.Num();++I)
        {
            const FVector P=Source[I];
            int K=0;
            while(K+1<Path.Num() && !Through(Path[K],Path[K+1],P) && !Through(Path.Last(),P,Path[K]))++K;
            if(K+1<Path.Num())Path.SetNum(K+1);
            Path.Add(P);
        }
        FWay Line;
        Line.Walk=Walk;
        Line.Turn=Turn;
        Line.Back=Back;
        for(int I=0;I<Path.Num();++I)Line.Add(Path[Back?Path.Num()-1-I:I]);
        if(Line.Feet.Num()<2)continue;
        Underpin(Land,Boxes,true,Line);
        // A turn under a roof is no way in from the street.
        if(Turn && Line.Street<Girth)continue;
        if(Back)
        {
            // End just clear of the door, as soon as the chart can take over.
            const double Length=Line.End;
            Line.End=FMath::Min(Length,Length-Line.Street+60.);
            while(Line.End<Length && !Charted(Land,Line.Spot(Line.End),70.))Line.End=FMath::Min(Length,Line.End+60.);
        }
        Lines.Add(MoveTemp(Line));
    }
}

// Where the last unbroken floor before the end of a way begins, or DBL_MAX if there is a
// hole at the end itself.
double FNightHouseRoute::Sound(const FNightArchitecture& A,const FWay& Line)
{
    using namespace HousePaths;
    double Start=0.,Held=0.;
    for(const FRung& R:Line.Rungs)
    {
        if(Held>=Line.End)break;
        if(R.Panel!=INDEX_NONE && !A.IsLive(R.Panel))continue;
        if(R.From>Held+Gap)Start=R.From;
        Held=FMath::Max(Held,R.To);
    }
    return Held+Gap<Line.End?DBL_MAX:Start;
}

// Whether a body can go straight from one spot to another on the same floor.
bool FNightHouseRoute::Straight(const ANightIsland& Land,TConstArrayView<int> Boxes,FVector From,FVector To)
{
    using namespace HousePaths;
    if(Walled(Land,Boxes,From,To))return false;
    // Any socket might hold a chest. It's fine to step away from one.
    for(const FNightChestSocket& Socket:Land.Architecture.Rooms)
    {
        if(FMath::Abs(Socket.Foot.Z-From.Z)>Storey)continue;
        const FVector Near(From.X,From.Y,Socket.Foot.Z),Far(To.X,To.Y,Socket.Foot.Z);
        const double Range=FMath::PointDistToSegment(Socket.Foot,Near,Far);
        if(Range<86. && Range<FVector::Dist(Socket.Foot,Near)-1.)return false;
    }
    FWay Line;
    Line.Add(From);
    Line.Add(To);
    if(Line.Feet.Num()<2)return true;
    Underpin(Land,Boxes,false,Line);
    return Sound(Land.Architecture,Line)<=0.;
}

// The cheapest place to join a way with sound floor from there on. By chart it can be any
// spot at ground level. Without the chart it has to be straight across this floor.
bool FNightHouseRoute::Meet(const ANightIsland& Land,TConstArrayView<int> Boxes,const FWay& Line,FVector Feet,bool ByChart,FJoin& Join) const
{
    using namespace HousePaths;
    const double Firm=Drop?0.:Sound(Land.Architecture,Line);
    const FFix On=Line.Fix(Feet);
    const bool Ahead=On.At>=Firm && On.At<=Line.End;
    if(Ahead && On.Off<Girth && FMath::Abs(On.Rise)<Storey)
    {
        Join={On.At,Line.End-On.At};
        return true;
    }
    TArray<FJoin,TInlineAllocator<32>> Spots;
    auto Consider=[&](double At)
    {
        const FVector P=Line.Spot(At);
        const double Range=FVector::Dist2D(P,Feet);
        const bool Fits=ByChart?Lift(P)<Riser && !(Shy && At>Line.Street):FMath::Abs(P.Z-Feet.Z)<Storey && Range<Crossing;
        // Going to a walk counts for more than going along it, so that a fighter merges
        // with it instead of cutting straight to the end.
        if(Fits)Spots.Add({At,Range*1.2+Line.End-At});
    };
    if(Ahead)Consider(On.At);
    for(double At=Firm;At<Line.End;At+=80.)Consider(At);
    Spots.Sort([](const FJoin& X,const FJoin& Y){return X.Cost<Y.Cost;});
    for(const FJoin& Spot:Spots)
    {
        const FVector P=Line.Spot(Spot.At);
        if(ByChart?!Charted(Land,P,100.):!Straight(Land,Boxes,Feet,P))continue;
        Join=Spot;
        return true;
    }
    return false;
}

// Choose a way, and where to join it. This is for a new journey, or for when something has
// changed. The steps in between only look at the panels that the way depends on.
bool FNightHouseRoute::Plan(const ANightIsland& Land,FVector Feet)
{
    using namespace HousePaths;
    const FNightArchitecture& A=Land.Architecture;
    Trail.Clear();
    Rested=Feet;
    Idle=Astray=Calls=0;
    Walking=Direct=Bridge=Drop=false;
    if(!Outbound && !Stocked(A,Goal))return false;
    const bool Low=Lift(Feet)<60.;
    const bool Afield=Low && Charted(Land,Feet,100.);

    // The walks that lead to the chest, and the ones that come past on this floor.
    TArray<int,TInlineAllocator<8>> Ours,Close;
    FBox Area(ForceInit);
    for(int I=0;I<A.Walks.Num();++I)
    {
        const TArray<FVector>& Walk=A.Walks[I];
        if(Walk.Num()<2)continue;
        const bool Leads=!Outbound && Serves(A,Walk,Goal);
        const bool Passes=(Outbound || !Afield) && Beside(Walk,Feet);
        if(Leads)Ours.Add(I);
        if(Passes)Close.Add(I);
        if(!Leads && !Passes)continue;
        for(const FVector& P:Walk)Area+=P;
    }
    if(Outbound?Close.IsEmpty():Ours.IsEmpty())return false;
    if(Close.Num())Area+=Feet;

    // One pass over the island. All that follows only looks at what is around these walks.
    TArray<int,TInlineAllocator<256>> Boxes;
    const FVector Mid=Area.GetCenter(),Half=Area.GetExtent();
    for(int I=0;I<Land.Obstacles.Num();++I)
    {
        const FNightBlock& B=Land.Obstacles[I];
        const double Reach=Bulk(B)+Berth;
        if(FMath::Abs(B.Center.X-Mid.X)<Half.X+Reach && FMath::Abs(B.Center.Y-Mid.Y)<Half.Y+Reach)Boxes.Add(I);
    }

    // Every way along some walks, less the ones that have failed.
    auto Ways=[&](TConstArrayView<int> Walks,bool Back)
    {
        FWays Found;
        for(const int I:Walks)Lay(Land,Boxes,I,Back,Found);
        Found.RemoveAll([this](const FWay& Line){return Barred.Contains(Line.Key());});
        return Found;
    };
    double Least=DBL_MAX;
    // Find where to join a way, and take it if it is the cheapest so far.
    auto Weigh=[&](const FWay& Line,bool ByChart,double Extra)
    {
        FJoin Join={0.,0.};
        const bool Met=Meet(Land,Boxes,Line,Feet,ByChart,Join);
        Note(A,Line,Met?&Join:nullptr);
        if(!Met)return false;
        // The chart would have to go round anything in between.
        const FVector Gate=Line.Spot(Join.At);
        if(ByChart && Walled(Land,Boxes,Gate,FVector(Feet.X,Feet.Y,Gate.Z)))Extra+=500.;
        if(Join.Cost+Extra>=Least)return false;
        Least=Join.Cost+Extra;
        Along=Join.At;
        Way=Line;
        return true;
    };
    if(Outbound)
    {
        if(Afield && !Sheltered(Land,Boxes,Feet))return false;
        Direct=true;
        const FWays Exits=Ways(Close,true);
        for(int Round=0;Round<2 && Least==DBL_MAX;++Round)
        {
            Drop=Round>0;
            for(const FWay& Line:Exits)
            {
                // Rather use the chest's own walk, and above all one that the chart can go
                // on from.
                const double Other=Goal==INDEX_NONE || Serves(A,A.Walks[Line.Walk],Goal)?0.:250.;
                Weigh(Line,false,Other+(Charted(Land,Line.Spot(Line.End),100.)?0.:2000.));
            }
        }
        if(Least==DBL_MAX)return false;
        for(int I=0;Goal==INDEX_NONE && I<A.Rooms.Num();++I)
            if(Serves(A,A.Walks[Way.Walk],I))Goal=I;
        return Goal!=INDEX_NONE;
    }

    FWays Lines=Ways(Ours,false);
    // With a hole right at its end, a way doesn't reach the chest.
    Lines.RemoveAll([&](const FWay& Line)
    {
        if(Sound(A,Line)<Line.End)return false;
        Note(A,Line,nullptr);
        return true;
    });
    Direct=!Afield;
    for(const FWay& Line:Lines)Weigh(Line,Afield,0.);
    if(Least<DBL_MAX || Lines.IsEmpty() || Afield)return Least<DBL_MAX;

    // The chest is on another floor or in another building. Go back along a walk that comes
    // past here, until it meets one that leads there or reaches ground that is charted.
    auto Onward=[&](FVector P)
    {
        if(Lift(P)<20. && Charted(Land,P,70.))return true;
        return Lines.ContainsByPredicate([&](const FWay& Other)
        {
            const FFix On=Other.Fix(P);
            return On.Off<20. && FMath::Abs(On.Rise)<Tread && On.At>=Sound(A,Other);
        });
    };
    FWays Exits=Ways(Close,true);
    for(FWay& Line:Exits)
    {
        const double Length=Line.Mile.Last();
        Line.End=Line.Fix(Feet).At+20.;
        while(Line.End<Length && !Onward(Line.Spot(Line.End)))Line.End+=40.;
        Line.End=FMath::Min(Line.End,Length);
        if(Weigh(Line,false,FVector::Dist2D(Line.Spot(Line.End),A.Rooms[Goal].Foot)))Bridge=true;
    }
    if(Bridge || !Low)return Bridge;
    // Boxed in at ground level, with no walk in reach. Leave it to the chart.
    Direct=false;
    for(const FWay& Line:Lines)Weigh(Line,true,0.);
    return Least<DBL_MAX;
}

// Set out in or out, without using the ways in Shut.
bool FNightHouseRoute::Depart(const ANightIsland& Land,FVector Feet,int Room,bool Out,TConstArrayView<int> Shut)
{
    Clear();
    Goal=Room;
    Outbound=Out;
    Last=Feet;
    Barred.Append(Shut.GetData(),Shut.Num());
    if(HousePaths::Detailed(Goal))UE_LOG(LogTemp,Display,TEXT("House route detail. Room %d, %s from %.0f %.0f %.0f"),
        Goal,Out?TEXT("out"):TEXT("in"),Feet.X,Feet.Y,Feet.Z);
    const bool Found=Plan(Land,Feet);
    if(!Found)Clear();
    return Found;
}

bool FNightHouseRoute::Pick(const ANightIsland& Land,FVector Feet,int Room)
{
    return Depart(Land,Feet,Room,false);
}

bool FNightHouseRoute::Leave(const ANightIsland& Land,FVector Feet)
{
    return Depart(Land,Feet,Goal,true);
}

// What a plan made of one way, with the floors that carry it. Join is null if it is no use.
void FNightHouseRoute::Note(const FNightArchitecture& A,const FWay& Line,const FJoin* Join) const
{
#if !UE_BUILD_SHIPPING
    if(!HousePaths::Detailed(Goal))return;
    FString Floors;
    for(const FRung& R:Line.Rungs)
        Floors+=FString::Printf(TEXT(" %.0f-%.0f %s%d"),R.From,R.To,R.Panel==INDEX_NONE || A.IsLive(R.Panel)?TEXT(""):TEXT("broken "),R.Panel);
    const FString Found=Join?FString::Printf(TEXT("joined at %.0f for %.0f"),Join->At,Join->Cost):FString(TEXT("no use from here"));
    UE_LOG(LogTemp,Display,TEXT("House route detail. Room %d, walk %d.%d %s, %.0f cm with %.0f outdoors, up to %.0f, %s. Floors%s"),
        Goal,Line.Walk,Line.Turn,Line.Back?TEXT("out"):TEXT("in"),Line.Mile.Last(),Line.Street,Line.End,*Found,*Floors);
#endif
}

FNightHouseRoute::ENext FNightHouseRoute::Rethink(const TCHAR* Why,FVector Feet) const
{
    if(HousePaths::Detailed(Goal))UE_LOG(LogTemp,Display,TEXT("House route detail. Room %d, %s on walk %d.%d %s, at %.0f of %.0f. Feet at %.0f %.0f %.0f"),
        Goal,Why,Way.Walk,Way.Turn,Way.Back?TEXT("out"):TEXT("in"),Along,Way.End,Feet.X,Feet.Y,Feet.Z);
    return ENext::Again;
}

void FNightHouseRoute::Clear()
{
    *this=FNightHouseRoute();
}

FNightHouseRoute::ENext FNightHouseRoute::Approach(ANightIsland& Land,FVector Feet,bool Steady,FVector& Heading)
{
    using namespace HousePaths;
    const double Firm=Drop?0.:Sound(Land.Architecture,Way);
    if(Along<Firm)return Rethink(TEXT("lost a floor before the gate"),Feet);
    // A walk is clear for the width of a fighter. Nothing can come between them this close.
    const FFix On=Way.Fix(Feet);
    if(On.Off<Girth && FMath::Abs(On.Rise)<Storey && On.At>=Firm)
    {
        Walking=true;
        Leg=On.Leg;
        Best=On.At;
        Idle=0;
        return Follow(Land,Feet,Steady,Heading);
    }
    const FVector Gate=Way.Spot(Along);
    const double Range=FVector::Dist2D(Feet,Gate);
    if(!Direct || FMath::Abs(Feet.Z-Gate.Z)<Fallen)Astray=0;
    else if(++Astray>(Steady?1:10))return Rethink(TEXT("on another floor"),Feet);

    if(FVector::Dist2D(Feet,Rested)>60.){Rested=Feet;Idle=0;}
    else if(++Idle==9)Trail.Clear();
    else if(Idle>20)
    {
        // The chart knows nothing of chests or of other fighters. Come in from the street
        // next time, and after that by another walk.
        if(Shy || Direct)Barred.AddUnique(Way.Key());
        else Shy=true;
        return Rethink(TEXT("held up before the gate"),Feet);
    }
    const FVector Across=(Gate-Feet).GetSafeNormal2D();
    if(Direct)
    {
        Heading=Across;
        Pace=.5f;
        return ENext::Go;
    }
    Heading=Land.Footpaths.Course(Trail,Feet,Gate);
    // The chart stops a little short of a gate that is close to cover.
    if(Heading.IsZero() && Range<140.)Heading=Across;
    const bool Near=FVector::DistSquared2D(Feet,Way.Feet.Last())<FMath::Square(1400.);
    Pace=Range<250.?.72f:Near?.85f:1.f;
    return ENext::Go;
}

FNightHouseRoute::ENext FNightHouseRoute::Follow(const ANightIsland& Land,FVector Feet,bool Steady,FVector& Heading)
{
    using namespace HousePaths;
    const FFix On=Way.Fix(Feet,Leg-1,Leg+2);
    if(On.Off>Adrift || On.Rise<-Fallen || On.Rise>Leap)
    {
        // Thrown, fallen or back from a fight. Look again from where the feet come to rest.
        if(++Astray>(Steady?1:10))return Rethink(TEXT("astray"),Feet);
        Heading=(On.Foot-Feet).GetSafeNormal2D();
        Pace=.5f;
        return ENext::Go;
    }
    Astray=0;
    Leg=On.Leg;
    Along=On.At;
    if(Along>Way.End-12.)return Bridge?Rethink(TEXT("at the end of a bridge"),Feet):ENext::Finish;
    if(!Drop && Sound(Land.Architecture,Way)>Along+1.)return Rethink(TEXT("lost a floor ahead"),Feet);

    // A setback lowers the mark, so that the next step forward counts again. The limit on
    // calls is for a fighter that keeps moving but never arrives.
    Best=FMath::Min(Best,Along+40.);
    if(Along>Best+8.){Best=Along;Idle=0;}
    else ++Idle;
    if(Idle>24 || ++Calls>100+Way.End*.2)
    {
        Barred.AddUnique(Way.Key());
        return Rethink(TEXT("held up"),Feet);
    }

    // Look past the ground that will be covered by the next call. Turning takes a fighter
    // another tenth of a second. On paper that keeps it within about 10 cm of the walk at a
    // square corner. Rehearse logs how far a simulated one strays.
    const double Look=FMath::Clamp(Stride*1.5+14.,30.,90.);
    double Mark=FMath::Min(Along+Look,Way.End);
    // Slow down in time for whatever is ahead, even if the next call comes late.
    const double Reach=Along+Look+Stride*1.5+20.;
    double Brisk=Way.Indoors(Along) || Way.Indoors(Reach)?.76:1.;
    for(int I=FMath::Max(1,Leg-1);I+1<Way.Feet.Num() && Way.Mile[I]<Reach;++I)
    {
        if(Way.Mile[I]<Along-25.)continue;
        const double Bend=Veer(Way.Feet,I);
        Brisk=FMath::Min(Brisk,Bend<.5?.5:Bend<.87?.64:1.);
        // Go right up to a hairpin before looking past it. From halfway there, the view
        // ahead is back at the feet and gives no heading.
        if(Bend<-.7 && Along<Way.Mile[I]-10.)Mark=FMath::Min(Mark,Way.Mile[I]);
    }
    const FVector Next=Way.Spot(Mark);
    const FVector Onward=(Next-On.Foot).GetSafeNormal2D();
    FVector Aim=Next-Feet;
    // Held up. Lean to one side and then the other, but never far enough to leave a landing.
    if(Idle>7)Aim+=FVector(-Onward.Y,Onward.X,0)*(Idle/6%2?26.:-26.);
    Heading=Aim.GetSafeNormal2D();
    if(Heading.IsZero())Heading=Onward;

    const FVector Stair=Way.Feet[Leg]-Way.Feet[Leg-1];
    if(FMath::Abs(Stair.Z)>Stair.Size2D()*.3)Brisk=FMath::Min(Brisk,.64);
    if(On.Off>24. || Idle>7)Brisk=FMath::Min(Brisk,.5);
    if(!Outbound && !Bridge && Way.End-Along<100.)Brisk=FMath::Min(Brisk,.45);
    Pace=float(Brisk);
    if(Idle>7 && Detailed(Goal))UE_LOG(LogTemp,Display,TEXT("House route detail. Room %d, no progress for %d calls at %.0f of %.0f, %.0f to the side. Heading %.2f %.2f to %.0f"),
        Goal,Idle,Along,Way.End,On.Off,Heading.X,Heading.Y,Mark);
    return ENext::Go;
}

bool FNightHouseRoute::Step(ANightIsland& Land,FVector Feet,FVector& OutHeading)
{
    using namespace HousePaths;
    OutHeading=FVector::ZeroVector;
    if(Goal==INDEX_NONE || Done)return false;
    // The ground covered since the last call is the best guess at what the next will bring.
    const FVector Moved=Feet-Last;
    const bool Steady=FMath::Abs(Moved.Z)<12.;
    Stride=FMath::Clamp(FMath::Lerp(Stride,Moved.Size2D(),.6),8.,70.);
    Last=Feet;
    // When its floor goes, a chest falls to somewhere that no walk leads to.
    bool Sure=Outbound || Stocked(Land.Architecture,Goal);
    for(int Try=0;Sure && Try<3;++Try)
    {
        const ENext Next=Walking?Follow(Land,Feet,Steady,OutHeading):Approach(Land,Feet,Steady,OutHeading);
        if(Next==ENext::Go)return true;
        if(Next==ENext::Finish)
        {
            Done=true;
            Pace=0;
            return false;
        }
        Sure=++Plans<=Attempts && Plan(Land,Feet);
    }
    if(Detailed(Goal))UE_LOG(LogTemp,Display,TEXT("House route detail. Room %d, no way on after %d plans. Feet at %.0f %.0f %.0f"),
        Goal,Plans,Feet.X,Feet.Y,Feet.Z);
    // Once a fighter that is leaving is down on the ground, the chart can do the rest.
    if(Outbound && Lift(Feet)<60.)
    {
        Done=true;
        Pace=0;
    }
    else Clear();
    return false;
}

#if !UE_BUILD_SHIPPING
namespace HousePaths
{
    // The ground half of UCharacterMovementComponent::CalcVelocity, with a fighter's settings.
    static void Drive(FVector& Motion,FVector Push,double Throttle,double Dt)
    {
        const double Top=NightRules::RunSpeed*Throttle,Quick=Motion.Size();
        if(Push.IsZero() || Quick>Top*1.005)
        {
            const double Slower=FMath::Max(Quick-(15.2*Quick+1930.)*Dt,Push.IsZero()?0.:Top);
            Motion=Motion.GetSafeNormal()*Slower;
        }
        else Motion-=(Motion-Push*Quick)*(7.6*Dt);
        const double Limit=FMath::Max(Top,Motion.Size());
        Motion=(Motion+Push*(2690.*Throttle*Dt)).GetClampedToMaxSize(Limit);
    }
}

int FNightHouseRoute::Rehearse(ANightIsland& Land)
{
    using namespace HousePaths;
    const double Began=FPlatformTime::Seconds();
    FNightArchitecture& A=Land.Architecture;
    TArray<int> All;
    for(int I=0;I<Land.Obstacles.Num();++I)All.Add(I);
    int Faults=0,Journeys=0,Asked=0,Entries=0,Exits=0,Blocked=0;
    double Widest=0.,Longest=0.;
    int LongRoom=INDEX_NONE,LongSide=0,LongAct=0;
    const bool Timings=FParse::Param(FCommandLine::Get(),TEXT("NightRouteTimes"));
    int Room=0,Side=0,Act=0;
    FVector Start=FVector::ZeroVector,Feet=FVector::ZeroVector,Motion=FVector::ZeroVector;
    auto Fault=[&](const TCHAR* What)
    {
        if(++Faults<=1024)UE_LOG(LogTemp,Display,TEXT("House route %s. Room %d, side %d, act %d at %.0f %.0f %.0f"),
            What,Room,Side,Act,Feet.X,Feet.Y,Feet.Z);
    };
    // There is nothing to leave when a chest stands in the open.
    auto Lost=[&]
    {
        if(Act<2 || Lift(Feet)>60. || Sheltered(Land,All,Feet))Fault(TEXT("not found"));
    };
    // See a journey through. False if nothing should follow from there.
    auto Travel=[&](FNightHouseRoute& Route)
    {
        const double Every=Side%2?.125:.075;
        const int Target=Route.Goal,Known=Route.Barred.Num();
        double Time=0.;
        bool Merged=false;
        int Broken=INDEX_NONE,Health=0;
        ++Journeys;
        for(FVector Heading;Time<150. && Route.Step(Land,Feet,Heading);Time+=Every)
        {
            ++Asked;
            const int Frames=FMath::Max(1,FMath::CeilToInt(Every*60.));
            for(int K=0;K<Frames;++K)
            {
                Drive(Motion,Heading,Route.Pace,Every/Frames);
                Feet+=Motion*(Every/Frames);
            }
            if(!Route.Walking)
            {
                Merged=false;
                if(!Route.Direct)Feet.Z=ANightIsland::Height(Feet.X,Feet.Y);
                continue;
            }
            const FFix On=Route.Way.Fix(Feet,Route.Leg-1,Route.Leg+2);
            Feet.Z=On.Foot.Z;
            Merged|=On.Off<6.;
            if(Merged)Widest=FMath::Max(Widest,On.Off);
            // With no sound way down, stepping off the edge is what it should do.
            bool Held=Route.Drop;
            for(const FRung& R:Route.Way.Rungs)
                Held|=R.From<On.At+Gap && R.To>On.At-Gap && (R.Panel==INDEX_NONE || A.IsLive(R.Panel));
            if(!Held)
            {
                Fault(TEXT("over a drop"));
                Route.Clear();
            }
            // Take away the next floor but keep it to this one journey.
            if(Side==3 && Act!=1 && Broken==INDEX_NONE)
                for(const FRung& R:Route.Way.Rungs)
                {
                    if(R.From<Route.Along+200. || !A.IsLive(R.Panel))continue;
                    Broken=R.Panel;
                    Health=A.Panels[Broken].Remaining;
                    A.Panels[Broken].Remaining=0;
                    break;
                }
        }
        // It is right to give up a room when the only way in has been broken, but not when
        // a fresh start from the street would still find one. Going out always works.
        const bool Cut=Act==0 && Broken!=INDEX_NONE && Time<150. && !Route.Arrived() && !FNightHouseRoute().Pick(Land,Start,Room);
        if(Broken!=INDEX_NONE)A.Panels[Broken].Remaining=Health;
        if(Detailed(Target))UE_LOG(LogTemp,Display,TEXT("House route detail. Room %d %s after %.1f s. That was room %d, side %d, act %d"),
            Target,Route.Arrived()?TEXT("done"):TEXT("given up"),Time,Room,Side,Act);
        if(!Route.Arrived())
        {
            if(!Cut)Fault(Time<150.?TEXT("given up"):TEXT("endless"));
            return false;
        }
        // Another way may have saved the journey, but no way should fail with its floors
        // intact. And on the way out, the chart has to be able to go on from the end.
        if(Route.Barred.Num()>Known)Fault(TEXT("stalled"));
        if(Act==2 && !Charted(Land,Feet,100.))Fault(TEXT("off the chart"));
        if(Route.Shy)++Blocked;
        if(Timings && Time>60.)UE_LOG(LogTemp,Display,TEXT("House timing. Room %d from %d, side %d, act %d, %.1f s, walk %d"),
            Target,Room,Side,Act,Time,Route.Way.Walk);
        if(Time>Longest){Longest=Time;LongRoom=Room;LongSide=Side;LongAct=Act;}
        return true;
    };
    for(Room=0;Room<A.Rooms.Num();++Room)
    {
        if(!A.Entrances.IsValidIndex(Room) || A.Entrances[Room].IsEmpty())Fault(TEXT("no landing approach"));
        else for(int I=0;I<A.Walks.Num();++I)
        {
            const auto& Walk=A.Walks[I];
            if((Walk.Num()>1 && Serves(A,Walk,Room))!=A.Entrances[Room].Contains(I))Fault(TEXT("landing approach mismatch"));
        }
        for(Side=0;Side<4;++Side)
        {
            const double Angle=Side*UE_DOUBLE_HALF_PI+Room;
            const FVector2D Near=Land.Footpaths.Destination(FVector2D(A.Rooms[Room].Foot)+FVector2D(cos(Angle),sin(Angle))*2600.);
            Start=ANightIsland::At(Near.X,Near.Y);
            Feet=Start;
            Motion=FVector::ZeroVector;
            FNightHouseRoute Route;
            // In to the chest, straight on to the next room if that is close by, and out.
            for(Act=0;Act<3;++Act)
            {
                const int Next=(Room+1)%A.Rooms.Num();
                if(Act==1 && FVector::DistSquared(A.Rooms[Next].Foot,Feet)>FMath::Square(4000.))continue;
                if(!(Act==2?Route.Leave(Land,Feet):Route.Pick(Land,Feet,Act?Next:Room)))
                {
                    Lost();
                    break;
                }
                if(!Travel(Route))break;
            }
        }
        // All of those took whichever way was closest. Each of the others has to work too.
        const TArray<FVector>* Own=A.Walks.FindByPredicate([&](const TArray<FVector>& Walk){return Walk.Num()>1 && Serves(A,Walk,Room);});
        if(!Own)continue;
        for(Act=0;Act<3;Act+=2)
        {
            TArray<int> Used;
            for(Side=4;;++Side)
            {
                Feet=Act?Own->Last():Start;
                Motion=FVector::ZeroVector;
                FNightHouseRoute Route;
                if(!Route.Depart(Land,Feet,Room,Act>0,Used))break;
                Used.Add(Route.Way.Key());
                Travel(Route);
            }
            if(Used.IsEmpty())Lost();
            (Act?Exits:Entries)+=Used.Num();
            // Every walk to a chest should be of use from the street.
            for(int I=0;Act==0 && I<A.Walks.Num();++I)
                if(A.Walks[I].Num()>1 && Serves(A,A.Walks[I],Room) && !Used.ContainsByPredicate([I](int Key){return Key/256==I;}))Fault(TEXT("not joined"));
        }
        // Nobody may be left up there, even if a floor goes while they are on the way out.
        Side=3;
        Act=2;
        Feet=Own->Last();
        Motion=FVector::ZeroVector;
        if(Lift(Feet)<60.)continue;
        FNightHouseRoute Escape;
        if(Escape.Depart(Land,Feet,Room,true))Travel(Escape);
        else Lost();
    }
    const double Spent=FPlatformTime::Seconds()-Began;
    UE_LOG(LogTemp,Display,TEXT("House routes. %d rooms, %d journeys, %d faults. At most %.1f cm off a walk and %.0f s long. %d steps in %.0f ms"),
        A.Rooms.Num(),Journeys,Faults,Widest,Longest,Asked,Spent*1000.);
    UE_LOG(LogTemp,Display,TEXT("House routes. Longest from room %d, side %d, act %d in %.1f s"),LongRoom,LongSide,LongAct,Longest);
    UE_LOG(LogTemp,Display,TEXT("House routes. %d walks hold %d ways in, and there are %d ways out. The chart held up %d journeys"),
        A.Walks.Num(),Entries,Exits,Blocked);
    return Faults;
}
#endif
