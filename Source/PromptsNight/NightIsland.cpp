#include "NightIsland.h"
#include "NightBeds.h"
#include "NightPilot.h"
#include "NightRoomLoot.h"
#include "Engine/Engine.h"
#include "NightProfiling.h"
#if !UE_BUILD_SHIPPING
#include "ProfilingDebugging/CpuProfilerTrace.h"
#endif
#include "NightEvents.h"
#include "NightTile.h"
#include "Hash/Blake3.h"
#include "NightAtlas.h"
#include "NightSkyDrive.h"
#include "Async/ParallelFor.h"
#include "Async/Async.h"
#include "ProceduralMeshComponent.h"
#include "NightLandscape.h"
#include "NightRules.h"
#include "NightOnline.h"
#include "Engine/GameInstance.h"
#include "Wardrobe.h"
#include "PhysicsEngine/BodySetup.h"
#include "GameFramework/PlayerController.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#include "AssetCompilingManager.h"
#endif
#include "ReefGeometry.h"
#include "NightDrifts.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace Reef;


ANightIsland::ANightIsland()
{
    // Publish fragments after every fighter has resolved hits, including
    // when a panel broke *after* the game-state tick in this frame.
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    PrimaryActorTick.bAllowTickOnDedicatedServer=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    RootComponent->SetMobility(EComponentMobility::Static);
    Landscape=CreateDefaultSubobject<USceneComponent>(TEXT("Island"));
    Landscape->SetMobility(EComponentMobility::Static);
    Landscape->SetupAttachment(RootComponent);
    Daylight=CreateDefaultSubobject<USceneComponent>(TEXT("IslandLight"));
    Daylight->SetMobility(EComponentMobility::Static);
    Daylight->SetupAttachment(RootComponent);
    SetActorEnableCollision(true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BoxAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    UnitSolid=BoxAsset.Object;
}

const TArray<FNightPlace>& ANightIsland::Places()
{
    static const TArray<FNightPlace> List=[]()
    {
        static const TCHAR* Names[]={
            TEXT("Lantern Plaza"),TEXT("Beacon Hill"),TEXT("Koi Gardens"),TEXT("Night Market"),
            TEXT("Sunwash"),TEXT("Windward"),TEXT("Saltglass"),TEXT("Moon Steps"),
            TEXT("Pearl Keep"),TEXT("Sun Citadel")};
        static constexpr float Floors[]={1250,1190,1240,1450,1270,1280,1300,870,1820,1630};
        TArray<FNightPlace> Landmarks;
        for(int I=0;I<UE_ARRAY_COUNT(Names);++I)
        {
            const FVector P=NightReach::Lots()[I].Origin;
            Landmarks.Add({FVector2D(P),Floors[I],float(P.Z),Names[I]});
        }
        return Landmarks;
    }();
    return List;
}
FString ANightIsland::NameAt(FVector Here,int* MapLabel)
{
    const FVector2D XY(Here);
    // Only an individual player's moving map carries a label between
    // frames. Pings and island reports always query the exact location.
    const auto& Sites=Places();
    constexpr int Regions=8;
    const int Previous=MapLabel?*MapLabel:INDEX_NONE;
    for(int I=0;I<Sites.Num();++I)
    {
        const auto& Site=Sites[I];
        const double Hold=Previous==Regions+I?400.:0.;
        if(FVector2D::DistSquared(XY,Site.At)<FMath::Square(8500.+Site.Flatten+Hold))
        {
            if(MapLabel)*MapLabel=Regions+I;
            return Site.Name;
        }
    }
    const auto Air=NightReach::Climate(XY);
    int Top=Air.Region();
    if(Previous>=0 && Previous<Regions && Air.Weight[Top]-Air.Weight[Previous]<=.03f)Top=Previous;
    if(MapLabel)*MapLabel=Top;
    return NightReach::Region(Top);
}
float ANightIsland::RoadDistance(FVector2D XY){return NightReach::Trail(XY);}
double ANightIsland::Height(double X,double Y){return NightReach::Height(X,Y)+NightDrifts::Depth(X,Y);}
double ANightIsland::TerrainHorizon(FVector Eye,FVector2D Spot)
{
    using namespace NightReach;
    const FVector2D Start(Eye),D=Spot-Start;
    double Top=FMath::Max(0.,Height(Spot.X,Spot.Y));
    // Project every intervening crest onto the beacon, not onto the screen.
    // On a planar triangle (height - eye Z) / t is monotone, so only edges
    // can set the horizon. This also catches narrow ridges at long range.
    auto Sample=[&](double T)
    {
        if(T<=1.e-8)return;
        const FVector2D At=Start+D*T;
        const double Z=FMath::Max(0.,Height(At.X,At.Y));
        Top=FMath::Max(Top,Eye.Z+(Z-Eye.Z)/T);
    };
    // The origin is a lattice point. Work in the direction of travel so
    // the first crossing is strictly ahead, even if starting on a boundary.
    auto First=[](double Origin,double Travel,double Spacing)
    {
        if(FMath::Abs(Travel)<1.e-8)return 2.;
        const double U=(Travel<0.?-Origin:Origin)/Spacing;
        return (FMath::FloorToDouble(U)+1.-U)*Spacing/FMath::Abs(Travel);
    };
    const double StepX=Pitch/FMath::Max(1.e-8,FMath::Abs(D.X));
    const double StepY=Pitch/FMath::Max(1.e-8,FMath::Abs(D.Y));
    double TX=First(Start.X,D.X,Pitch),TY=First(Start.Y,D.Y,Pitch);
    for(double In=0.;In<1.;)
    {
        const double Out=FMath::Min(1.,FMath::Min(TX,TY));
        const FVector2D Mid=Start+D*((In+Out)*.5);
        const int I=FMath::FloorToInt((Mid.X+Half)/Pitch);
        const int J=FMath::FloorToInt((Mid.Y+Half)/Pitch);
        auto Cuts=[&](double Origin,double Travel,double Spacing)
        {
            if(FMath::Abs(Travel)<1.e-8)return;
            const double Step=Spacing/FMath::Abs(Travel);
            for(double T=In+First(Origin+In*Travel,Travel,Spacing);T<Out;T+=Step)Sample(T);
        };
        if(NightDrifts::Refined(I,J))
        {
            // Adaptive bisections can introduce either diagonal and both
            // axial edges. Extra samples on an unsplit face are harmless.
            constexpr double Fine=Pitch/NightDrifts::Subdivisions;
            Cuts(Start.X,D.X,Fine);
            Cuts(Start.Y,D.Y,Fine);
            Cuts(Start.X+Start.Y,D.X+D.Y,Fine);
            Cuts(Start.X-Start.Y,D.X-D.Y,Fine);
        }
        else if(AcrossGrade(I,J))Cuts(Start.X+Start.Y,D.X+D.Y,Pitch);
        else Cuts(Start.X-Start.Y,D.X-D.Y,Pitch);
        if(Out>=1.)break;
        Sample(Out);
        if(TX<=Out)TX+=StepX;
        if(TY<=Out)TY+=StepY;
        In=Out;
    }
    return Top;
}
FVector ANightIsland::At(double X,double Y,double Above){return V(X,Y,Height(X,Y)+Above);}
FVector ANightIsland::Normal(double X,double Y)
{
    return V(Height(X-36,Y)-Height(X+36,Y),Height(X,Y-36)-Height(X,Y+36),72.).GetSafeNormal();
}
bool FNightBlock::Stops(FVector Spot,float Pad) const
{
    if(Gone)return false;
    // Most boxes in a street are nowhere near the spot. Turning an arm never changes
    // its length, so one longer than the farthest corner is settled without the turn.
    // The odd thousandth leaves room for rounding.
    const V Arm=Spot-Center;
    const double Corner=FMath::Square(Extent.X+Pad)+FMath::Square(Extent.Y+Pad)+FMath::Square(Extent.Z+178.);
    if(Arm.SizeSquared()>1.001*Corner+1.)return false;
    const V Local=Rotation.UnrotateVector(Arm);
    return FMath::Abs(Local.X)<Extent.X+Pad && FMath::Abs(Local.Y)<Extent.Y+Pad &&
           Local.Z<Extent.Z+4 && Local.Z>-Extent.Z-178;
}
static bool ClearFloor(const TArray<FNightBlock>& Obstacles,FVector Floor,float Pad)
{
    if(Floor.Z<32 || ANightIsland::Normal(Floor.X,Floor.Y).Z<.85)return false;
    for(const auto& B:Obstacles)if(B.Stops(Floor,Pad))return false;
    return true;
}
// A widening search around one point. Every try spends the same draws from the
// caller's stream, so a test may be made faster but never more or less strict.
static bool FloorNear(FVector2D Target,FRandomStream& Random,FVector& Spot,TFunctionRef<bool(const FVector&)> Clear)
{
    for(int I=0;I<96;++I)
    {
        const double R=I==0?0.:FMath::Min(4710.,76.+I*36.)*Random.FRandRange(.61,1.24);
        const double A=Random.FRandRange(-PI,PI);
        Spot=ANightIsland::At(Target.X+R*cos(A),Target.Y+R*sin(A));
        if(Clear(Spot))return true;
    }
    return false;
}
static FIntPoint StreetAt(FVector Point)
{
    return FIntPoint(FMath::FloorToInt(Point.X/1680.),FMath::FloorToInt(Point.Y/1680.));
}

void ANightIsland::Rustle(FVector Report)
{
    const double Now=GetWorld()->GetTimeSeconds();
    if(!Open || Now<QuietUntil)return;
    QuietUntil=Now+.45;
    double Best=FMath::Square(2480.);
    FVector Branch=FVector::ZeroVector;
    const FIntPoint Lo=StreetAt(Report-FVector(2480,2480,0)),Hi=StreetAt(Report+FVector(2480,2480,0));
    for(int Y=Lo.Y;Y<=Hi.Y;++Y)for(int X=Lo.X;X<=Hi.X;++X)
        if(const auto* Cell=Nearby.Find(FIntPoint(X,Y)))for(int I:*Cell)
        {
            const auto& B=Obstacles[I];
            if(B.Gone || !Architecture.IsLive(B.Panel))continue;
            const auto& Panel=Architecture.Panels[B.Panel];
            if(!Panel.Wild || Panel.Type!=ENightPart::Timber)continue;
            const double Range=FVector::DistSquared(B.Center,Report);
            if(Range>=Best)continue;
            Best=Range;
            Branch=B.Center+FVector::UpVector*(B.Extent.Z+370.);
        }
    if(!Branch.IsZero())
    {
        QuietUntil=Now+9.;
        AirborneLeaves.Scatter(Branch,Now);
    }
}

void ANightIsland::BinScenery()
{
    // This runs in the one frame that adopts the whole draft. Counting first gives each
    // street a single allocation of the right size, and touches the map once per street
    // instead of once for every box in it.
    const double Began=FPlatformTime::Seconds();
    const int Boxed=Obstacles.Num();
    Nearby.Empty();
    if(!Boxed)return;
    constexpr int Slice=1024;
    TArray<FIntRect> Reach;
    Reach.SetNumUninitialized(Boxed);
    ParallelFor(FMath::DivideAndRoundUp(Boxed,Slice),[&](int Part)
    {
        const int End=FMath::Min(Boxed,(Part+1)*Slice);
        for(int I=Part*Slice;I<End;++I)
        {
            const auto& Shape=Obstacles[I];
            FBox Bounds(-Shape.Extent-FVector(256,256,178),Shape.Extent+FVector(256,256,4));
            Bounds=Bounds.TransformBy(FTransform(Shape.Rotation,Shape.Center));
            Reach[I]=FIntRect(StreetAt(Bounds.Min),StreetAt(Bounds.Max));
        }
    });
    FIntRect Whole=Reach[0];
    for(const FIntRect& Area:Reach)Whole.Union(Area);
    const int Wide=Whole.Width()+1,Streets=Wide*(Whole.Height()+1);
    const auto Each=[&](const FIntRect& Area,auto&& Visit)
    {
        for(int Y=Area.Min.Y;Y<=Area.Max.Y;++Y)for(int X=Area.Min.X;X<=Area.Max.X;++X)
            Visit((Y-Whole.Min.Y)*Wide+X-Whole.Min.X);
    };
    // One flat list holds all the streets end to end. The counts start two places along,
    // so once their running sum has served as the write cursors, street K is left
    // between First[K] and First[K+1].
    TArray<int> First,Ids;
    First.SetNumZeroed(Streets+2);
    for(const FIntRect& Area:Reach)Each(Area,[&](int K){++First[K+2];});
    int Lots=0;
    for(int K=2;K<First.Num();++K)
    {
        Lots+=First[K]>0;
        First[K]+=First[K-1];
    }
    Ids.SetNumUninitialized(First.Last());
    for(int I=0;I<Boxed;++I)Each(Reach[I],[&](int K){Ids[First[K+1]++]=I;});
    Nearby.Reserve(Lots);
    for(int K=0;K<Streets;++K)
        if(const int Count=First[K+1]-First[K])
            Nearby.Emplace(FIntPoint(Whole.Min.X+K%Wide,Whole.Min.Y+K/Wide),TArray<int>(Ids.GetData()+First[K],Count));
    UE_LOG(LogTemp,Display,TEXT("Island streets %d. Boxes %d, entries %d, %.2f ms"),
        Lots,Boxed,Ids.Num(),1000.*(FPlatformTime::Seconds()-Began));
}

// This clearance is independent of view yaw. The camera can turn at a
// doorway without jumping between two completely different boom lengths.
// Normal orchard trees don't force a change of framing on an open hillside.
double ANightIsland::CameraSpace(FVector Subject,FVector Right,double Shoulder,double Back,double& Brush,double& Ledge,double Skid) const
{
    // Spreading the transition over roughly half a second gives the
    // shoulder room to move even at full downhill speed. Carry it
    // across a sudden stop while the player still looks downhill.
    const double Ease=313.*Skid;
    const double Limit=FMath::Max(810.,Skid*(Back+619.));
    const FIntPoint Lo=StreetAt(Subject-FVector(Limit,Limit,0));
    const FIntPoint Hi=StreetAt(Subject+FVector(Limit,Limit,0));
    double Best=Limit*Limit;
    for(int Y=Lo.Y;Y<=Hi.Y;++Y)for(int X=Lo.X;X<=Hi.X;++X)
        if(auto* Lot=Nearby.Find(FIntPoint(X,Y)))for(int Id:*Lot)
        {
            const auto& Shape=Obstacles[Id];
            if(Shape.Gone)continue;
            // Only the closest box counts. One that is out of reach even corner first can't
            // be it, and most of the others are settled before anyone reads their panel.
            // Twice the sum of two squares is never less than the square of the sum.
            const FVector Arm=Subject-Shape.Center;
            const double Radius=Skid>0.?Limit*Limit:Best;
            if(Arm.SizeSquared()>2.002*(Radius+Shape.Extent.SizeSquared())+1.)continue;
            FVector Gap=(Shape.Rotation.UnrotateVector(Arm).GetAbs()-Shape.Extent).ComponentMax(FVector::ZeroVector);
            Gap.Z*=3.8;
            const double Near=Gap.SizeSquared();
            if((Near>=Best && !Skid) || !Architecture.Panels.IsValidIndex(Shape.Panel))continue;
            const auto& Panel=Architecture.Panels[Shape.Panel];
            if(Panel.Wild && Panel.Type==ENightPart::Masonry)
            {
                // A low outcrop catches an offset shoulder just as the
                // wearer clears it. A tilted box has different spans on
                // all three axes, unlike a trunk. Project the whole box
                // onto the path before deciding to pull the shoulder in.
                const V Ahead(Right.Y,-Right.X,0.);
                auto Reach=[&](V Axis){return Shape.Rotation.UnrotateVector(Axis).GetAbs()|Shape.Extent;};
                const double Side=-(Arm|Right);
                const double Front=(Arm|Ahead);
                const double Span=Reach(Ahead);
                const double NearSide=Side-Reach(Right);
                const double Height=Reach(V::UpVector);
                const double Lower=Arm.Z-Height;
                const double Upper=-Arm.Z-Height;
                const double Edge=FMath::SmoothStep(-55.,38.,Side)*(1.-FMath::SmoothStep(22.,138.,NearSide-Shoulder));
                const double Pass=(1.-FMath::SmoothStep(28.,305.+Ease,-Front-Span))*
                    (1.-FMath::SmoothStep(Back+15.,Back+240.+Ease,Front-Span));
                const double Rise=FMath::SmoothStep(-8.,87.+.55*Ease,Lower);
                const double Above=1.-FMath::SmoothStep(48.,275.+128.*Skid,Upper);
                Brush=FMath::Max(Brush,Edge*Pass*(1.-Rise)*Above);
                // Running over a tilted rock can put its crest directly
                // between the shoulder and the camera on the next drop.
                // Give back the extra outdoor distance over the whole
                // approach, before the first physical sweep touches it.
                const double Behind=Front-Span;
                const double Inline=1.-FMath::SmoothStep(23.,134.,FMath::Abs(Side)-Reach(Right));
                const double Level=1.-FMath::SmoothStep(-47.,117.,Lower);
                Ledge=FMath::Max(Ledge,Inline*Level*Above*
                    FMath::SmoothStep(-42.,175.,Behind)*(1.-FMath::SmoothStep(277.,510.,Behind)));
                continue;
            }
            if(Panel.Wild && Panel.Type==ENightPart::Timber)
            {
                // A trunk on the shoulder can pass between the character
                // and the pivot long before it reaches the lens. Project
                // the trunk onto the horizontal path of the camera, and
                // duck towards the centre in advance of a close pass.
                const double Side=-(Arm|Right);
                const double Size=FMath::Sqrt(FMath::Square(Shape.Extent.X)+FMath::Square(Shape.Extent.Y));
                if(Side<-Size-28. || Gap.Z>88.+950.*Skid)continue;
                const double Along=Arm.X*Right.Y-Arm.Y*Right.X;
                const double Front=1.-FMath::SmoothStep(47.,263.+Ease,-Along-Size);
                const double Rear=1.-FMath::SmoothStep(Back+17.,Back+202.+Ease,Along-Size);
                // The face of a thick trunk can be directly ahead of
                // the player with the centre slightly off to the left.
                // Start folding before the shoulder crosses that face.
                const double Body=FMath::SmoothStep(-Size-28.,Size*.24,Side);
                const double Edge=1.-FMath::SmoothStep(39.,154.,Side-Size-Shoulder);
                // On the downhill side of a trunk the player can already
                // be below its base while the raised arm passes right by
                // it. Measure vertical clearance over a wider interval
                // behind the shoulder, without changing the wall query.
                // Crossing the top of a tree on a bank moves the eye
                // through its vertical extent as fast as the horizontal
                // pass. Feather both ends, with more room on the rear.
                const double RearRoom=Skid*FMath::Lerp(.43,1.,FMath::SmoothStep(-91.,205.,Along));
                const double Height=1.-FMath::SmoothStep(21.+76.*RearRoom,88.+950.*RearRoom,Gap.Z);
                Brush=FMath::Max(Brush,Body*Edge*Front*Rear*Height);
                continue;
            }
            if(Near>=Best || Panel.Paving || Panel.Type==ENightPart::Prop || Panel.Wild)continue;
            if(Near<3600.)return 60.;
            Best=Near;
        }
    return FMath::Sqrt(Best);
}

bool ANightIsland::Obstructed(FVector Floor,float Pad) const
{
    if(Pad>256 || Nearby.IsEmpty())
    {
        for(const auto& B:Obstacles)if(B.Stops(Floor,Pad))return true;
    }
    else if(const auto* Lot=Nearby.Find(StreetAt(Floor)))
        for(int Id:*Lot)if(Obstacles[Id].Stops(Floor,Pad))return true;
    return false;
}
bool ANightIsland::Room(FVector Floor,float Pad) const
{
    return Floor.Z>=32 && Normal(Floor.X,Floor.Y).Z>=.85 && !Obstructed(Floor,Pad);
}
bool FNightLandscape::Room(FVector Floor,float Pad) const {return ClearFloor(Obstacles,Floor,Pad);}
FVector ANightIsland::SafeAt(FVector2D Target,float Pad,FRandomStream& Random) const
{
    const auto Clear=[&](const FVector& Floor){return Room(Floor,Pad);};
    // A crowded target gets a second round with fresh draws before the plaza has to do.
    FVector Spot;
    if(FloorNear(Target,Random,Spot,Clear) || FloorNear(Target,Random,Spot,Clear))return Spot;
    return At(0,0);
}
FVector FNightLandscape::SafeAt(FVector2D Target,float Pad,FRandomStream& Random) const
{
    // A draft has no streets yet. No try lands farther out than 4336 cm, so one pass
    // over the island picks out every box that could refuse any of them.
    const double Far=4336.+1.5*Pad+180.;
    TArray<FNightBlock> Close;
    for(const auto& B:Obstacles)
        if(FVector2D::DistSquared(Target,FVector2D(B.Center))<FMath::Square(Far+B.Extent.X+B.Extent.Y+B.Extent.Z))
            Close.Add(B);
    FVector Spot;
    return FloorNear(Target,Random,Spot,[&](const FVector& Floor){return ClearFloor(Close,Floor,Pad);})?Spot:At(0,0);
}
FVector ANightIsland::Steering(FVector Foot,FVector Want,float Sign) const
{
    // Sweep candidate headings on both sides of the desired velocity. Longer
    // clear passages score higher, with a small persistent bias to avoid jitter.
    const float Angles[]={0,22,-22,44,-44,71,-71,96,-96,128,-128,166,-166};
    float Best=-BIG_NUMBER;
    FVector Good=Want;
    for(float Angle:Angles)
    {
        FVector Dir=Want.RotateAngleAxis(Sign*Angle,V::UpVector);
        float Clear=0;
        for(float D:{66.f,125.f,199.f,283.f,387.f})
        {
            V End=Foot+Dir*D;
            End.Z=Height(End.X,End.Y);
            if(End.Z<1.5 && End.Z<Foot.Z)break;
            if(Obstructed(End,52))break;
            Clear=D;
        }
        float Score=Clear+float(Dir|Want)*174.f+FMath::Sign(Angle)*4.5f;
        if(Score>Best){Best=Score;Good=Dir;}
        if(Angle==0 && Clear>=380)break;
    }
    return Good;
}

// A batch shares the physics setup, never the hit points. Body index
// n still identifies the nth oriented box in this exact run of the plan.
// Bodies stay at their indices when broken, so queued hits and a rematch
// refer to the same panel on every machine.
void ANightIsland::BlockGroup(int Start)
{
    if(Start==0)
    {
        auto* Setup=UnitSolid?UnitSolid->GetBodySetup():nullptr;
        const bool Suitable=Setup && Setup->AggGeom.BoxElems.Num()==1 &&
            FMath::IsNearlyEqual(Setup->AggGeom.BoxElems[0].X,100.f,.01f) &&
            FMath::IsNearlyEqual(Setup->AggGeom.BoxElems[0].Y,100.f,.01f) &&
            FMath::IsNearlyEqual(Setup->AggGeom.BoxElems[0].Z,100.f,.01f);
        UE_LOG(LogTemp,Display,TEXT("Island box batches %d. Simple shapes %d, unit boxes %d"),Suitable,
               Setup?Setup->AggGeom.GetElementCount():0,Setup?Setup->AggGeom.BoxElems.Num():0);
        if(!Suitable)UnitSolid=nullptr;
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightSingleBoxes")))UnitSolid=nullptr;
#endif
        // Batches find a panel from the body index. Only single boxes are looked up by component.
        if(!UnitSolid)PanelByShape.Reserve(Obstacles.Num());
    }
    if(!UnitSolid){Block(Start);++Draft->BlockIndex;return;}
    const int Count=FMath::Min(GroupSize,Obstacles.Num()-Start);
    TArray<FTransform> Bodies;
    Bodies.Reserve(Count);
    for(int N=Start;N<Start+Count;N++)
    {
        const auto& Shape=Obstacles[N];
        Bodies.Emplace(Shape.Rotation,Shape.Center,Shape.Extent*.02);
    }
    auto* Group=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
    Group->SetupAttachment(RootComponent);
    Group->SetMobility(EComponentMobility::Static);
    Group->SetCanEverAffectNavigation(false);
    Group->SetGenerateOverlapEvents(false);
    Group->SetCastShadow(false);
    Group->SetVisibility(false);
    Group->SetHiddenInGame(true);
    Group->SetStaticMesh(UnitSolid);
    Group->SetCollisionProfileName(TEXT("BlockAll"));
    Group->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Group->AddInstances(Bodies,false,false,false);
    Group->RegisterComponent();
    BodyGroups.Add(Group);
    FirstByGroup.Add(Group,Start);
    Draft->BlockIndex+=Count;
}

void ANightIsland::Block(int Index)
{
    const auto& Data=Obstacles[Index];
    const V Center=Data.Center,Extent=Data.Extent;
    const FQuat Rotation=Data.Rotation;
    // Keep the attachment lists short. Attaching every obstacle to the
    // same component makes the last one search all the previous siblings.
    USceneComponent* Cluster=Draft->ShapeGroup.Get();
    if(!Cluster || (Index&127)==0)
    {
        Cluster=NewObject<USceneComponent>(this,NAME_None,RF_Transient);
        Cluster->SetMobility(EComponentMobility::Static);
        Cluster->SetupAttachment(RootComponent);
        Cluster->RegisterComponent();
        Draft->ShapeGroup=Cluster;
    }
    auto* Cmp=NewObject<UBoxComponent>(this,NAME_None,RF_Transient);
    Cmp->SetupAttachment(Cluster);
    Cmp->SetMobility(EComponentMobility::Static);
    Cmp->SetRelativeLocationAndRotation(Center,Rotation);
    Cmp->SetBoxExtent(Extent);
    Cmp->SetCanEverAffectNavigation(false);
    Cmp->SetGenerateOverlapEvents(false);
    Cmp->SetCollisionProfileName(TEXT("BlockAll"));
    Cmp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Cmp->RegisterComponent();
    if(Data.Panel!=INDEX_NONE)
    {
        Boxes[Index]=Cmp;
        PanelByShape.Add(Cmp,Data.Panel);
    }
}

void FNightLandscape::Surface()
{
    // Independently culled terrain tiles use the exact same boundary samples
    // for position, derivative and albedo. They have no duplicated skirts.
    constexpr int Side=128;
    constexpr int Across=NightReach::Grid/Side;
    constexpr double Cell=NightReach::Pitch;
    // The heights of a tile, with one more row all round for the slopes along its edge.
    constexpr int Row=Side+3;
    NightReach::Preload();
    Land.SetNum(Across*Across);
    TerrainKeys.SetNum(Land.Num());
    StoneBeds.SetNum(Land.Num());
    ParallelFor(Land.Num(),[&](int Tile)
    {
        FReefMesh& M=Land[Tile];
        const int FirstX=Side*(Tile%Across),FirstY=Side*(Tile/Across);
        const int Count=(Side+1)*(Side+1);
        M.P.Reserve(Count);M.N.Reserve(Count);M.Colors.Reserve(Count);M.UV.Reserve(Count);
        M.I.Reserve(Side*Side*6);
        TArray<double> Lift;
        Lift.SetNumUninitialized(Row*Row);
        for(int J=0;J<Row;++J)for(int I=0;I<Row;++I)
            Lift[I+J*Row]=NightReach::Height((FirstX+I-1)*Cell-NightReach::Half,(FirstY+J-1)*Cell-NightReach::Half);
        for(int J=0;J<=Side;++J)for(int I=0;I<=Side;++I)
        {
            double X=(FirstX+I)*Cell-NightReach::Half,Y=(FirstY+J)*Cell-NightReach::Half;
            const double* Z=&Lift[I+1+(J+1)*Row];
            const V Spot(X,Y,*Z);
            const V Norm=V(Z[-1]-Z[1],Z[-Row]-Z[Row],2.*Cell).GetSafeNormal();
            auto Climate=NightReach::Climate(FVector2D(X,Y));
            const auto& W=Climate.Weight;
            float Plants=(W[0]+W[2]+W[3]*.84f+W[5]+W[7]*.64f+W[1]*.26f+W[4]*.038f+W[6]*.124f);
            float Rock=1.-FMath::SmoothStep(.787,.981,Norm.Z);
            const float Band=.5f+.5f*NightBeds::Band(Climate);
            float Road=1.f-FMath::SmoothStep(154.f,530.f,RoadDistance({X,Y}));
            M.Vertex(Spot,Norm,FPaint(C(Plants,Band,Rock,Road)));
        }
        NightDrifts::Surface(M,FirstX,FirstY,Side);
        if(FApp::CanEverRender())
        {
            const FVector2D Base(NightSkyDrive::Hotel().Origin);
            const FVector2D Corner=FVector2D(M.P[0])-Base;
            // Only the two tiles touched by the approach need a brush.
            if(Corner.X<=11600. && Corner.X+Side*Cell>=2400. && Corner.Y<=3100. && Corner.Y+Side*Cell>=-3100.)
            {
                auto& Stroke=StoneBeds[Tile].Drive;
                Stroke.Reserve(M.P.Num());
                for(const auto& P:M.P)Stroke.Add(NightSkyDrive::Brush(FVector2D(P)-Base));
            }
        }
        // Sample once on the same continuous mesh as the snow cap. Near the
        // seams the blend weights are the atlas' painted climate mix. No
        // change to walkable triangles, collision hashes or footstep tests.
        if(FApp::CanEverRender() && M.N.ContainsByPredicate([](const V& N){return N.Z<.82;}))
        {
            auto& Beds=StoneBeds[Tile];
            Beds.RedGreen.SetNumZeroed(M.P.Num());
            Beds.BlueSlope.SetNumZeroed(M.P.Num());
            for(int K=0;K<M.P.Num();++K)
            {
                // Even a flat corner contributes to the steep triangles
                // next to it. Zero pigment here paints a dark triangle right
                // across an otherwise continuous grass/stone transition.
                const C Tint=NightBeds::Stone(NightReach::Climate(FVector2D(M.P[K])));
                // Match the convex lip on the streamed cliff. Snow can
                // gather over the lip and trail down across a steep face.
                double Lip=0.;
                if(K<Count)
                {
                    const double* Z=&Lift[K%(Side+1)+1+(K/(Side+1)+1)*Row];
                    Lip=NightBeds::Shelf(Z,Row);
                }
                Beds.RedGreen[K]=FVector2D(Tint.R,Tint.G);
                Beds.BlueSlope[K]=FVector2D(Tint.B,Lip);
            }
        }
        FBlake3 Stamp;
        Stamp.Update(M.P.GetData(),sizeof(FVector)*M.P.Num());
        Stamp.Update(M.I.GetData(),sizeof(int32)*M.I.Num());
        TerrainKeys[Tile]=TEXT("Lantern_")+LexToString(Stamp.Finalize());
    });
}

void ANightIsland::Surface(const FReefMesh& M,bool Immediate)
{
    auto* Ground=NewObject<UNightTile>(this,NAME_None,RF_Transient);
    const int TileID=int(&M-Draft->Land.GetData());
    Ground->TerrainKey=Draft->TerrainKeys[TileID];
    Ground->SetupAttachment(Landscape);
    Ground->SetMobility(EComponentMobility::Static);
    Ground->SetCanEverAffectNavigation(false);
    Ground->SetGenerateOverlapEvents(false);
    Ground->bUseComplexAsSimpleCollision=true;
    Ground->SetCollisionProfileName(TEXT("BlockAll"));
    Ground->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    if(!Immediate && GetWorld()->IsGameWorld())
    {
        Ground->bUseAsyncCooking=true;
        Cooking.Add(Ground);
        PreviousSetup.Add(Ground->GetBodySetup());
        CookingSince.Add(FPlatformTime::Seconds());
    }
    Ground->RegisterComponent();
    auto& Beds=Draft->StoneBeds[TileID];
    Ground->CreateMeshSection_LinearColor(0,M.P,M.I,M.N,M.UV,Beds.RedGreen,Beds.BlueSlope,Beds.Drive,M.Colors,{},true,false);
    Beds={};
    if(FApp::CanEverRender())Ground->SetMaterial(0,Material(TEXT("Lawn")));
}

void ANightIsland::WaitForGround()
{
    // A successful cook installs a NEW body setup on the game thread.
    for(int I=Cooking.Num()-1;I>=0;--I)
    {
        auto* Tile=Cooking[I].Get();
        bool Installed=Tile->GetBodySetup()!=PreviousSetup[I];
#if !UE_BUILD_SHIPPING
        // Rehearse a missed completion once, after a real worker has finished.
        static const bool Rehearse=FParse::Param(FCommandLine::Get(),TEXT("NightMissTerrain"));
        const bool Miss=Rehearse && Draft && !Draft->SynchronousTerrain && Installed;
        if(Miss)Installed=false;
#endif
        if(!Installed)
        {
            bool TimedOut=FPlatformTime::Seconds()-CookingSince[I]>=9.;
#if !UE_BUILD_SHIPPING
            TimedOut|=Miss;
#endif
            if(!TimedOut)continue;
            // Stop submitting new jobs if this machine isn't completing them.
            // With only two outstanding, another timeout per pair could exhaust
            // the party's launch window. Remaining tiles use the frame budget.
            if(Draft)Draft->SynchronousTerrain=true;
            UE_LOG(LogTemp,Warning,TEXT("Retrying island terrain collision on the main thread"));
            const auto Section=*Tile->GetProcMeshSection(0);
            Tile->bUseAsyncCooking=false;
            Tile->SetProcMeshSection(0,Section);
        }
        PreviousSetup.RemoveAtSwap(I,1,EAllowShrinking::No);
        CookingSince.RemoveAtSwap(I,1,EAllowShrinking::No);
        Cooking.RemoveAtSwap(I,1,EAllowShrinking::No);
    }
}
TSharedPtr<FNightLandscape> FNightLandscape::Build()
{
    const double Start=FPlatformTime::Seconds();
    auto Plans=MakeShared<FNightLandscape>();
    Plans->Surface();
    if(FApp::CanEverRender())ShoalArt::Ocean(Plans->Sea,-2.f);
    const double Terrain=FPlatformTime::Seconds();
    Plans->Populate();
    Plans->Architecture.Seal();
    const double Towns=FPlatformTime::Seconds();
    Plans->Chart.Survey(Plans->Obstacles);
    UE_LOG(LogTemp,Display,TEXT("Night island survey terrain %.2f ms, towns %.2f ms, chart %.2f ms on %s"),
        1000*(Terrain-Start),1000*(Towns-Terrain),1000*(FPlatformTime::Seconds()-Towns),IsInGameThread()?TEXT("main"):TEXT("worker"));
    return Plans;
}

void ANightIsland::BeginPlay()
{
    Super::BeginPlay();
    const bool Direct=!Draft;
    if(Direct)Draft=FNightLandscape::Build();
    BladePanel=Draft->BladePanel;
    Footpaths=MoveTemp(Draft->Chart);
    Obstacles=MoveTemp(Draft->Obstacles);
    Boxes.SetNum(Obstacles.Num());
    BinScenery();
    Architecture=MoveTemp(Draft->Architecture);
    if(GetNetMode()!=NM_Client)RoomLoot=FNightRoomLoot::Load(Architecture.Rooms);
    Orchard=MoveTemp(Draft->Orchard);
    Passages=MoveTemp(Draft->Passages);
    Caches=MoveTemp(Draft->Caches);
    if(Direct)Assemble(true);
    Show(Direct);
}

float ANightIsland::Progress() const
{
    if(!Draft)return Ready()?1.f:.995f;
    const auto& B=*Draft;
    switch(B.Step)
    {
        case 0:return .069f*B.TileIndex/FMath::Max(1,B.Land.Num())+
                      .47f*B.BlockIndex/FMath::Max(1,Obstacles.Num());
        case 1:return .07f+.47f*B.BlockIndex/FMath::Max(1,Obstacles.Num());
        case 2:return .54f;
        case 3:return .55f+.30f*B.PanelCursor/FMath::Max(1,Architecture.Panels.Num());
        case 7:return .91f+.02f*B.TuftIndex/FMath::Max(1,B.Grass.Num());
        case 8:return .93f+.04f*B.SpeciesIndex/FMath::Max(1,B.Ecology.Groups.Num());
        case 9:return .97f;
        case 10:return .98f;
        case 11:return .99f;
        default:return FMath::Min(.99f,.77f+.02f*B.Step);
    }
}

void ANightIsland::Assemble(bool All,double Seconds)
{
    if(All && Retired)PrepareTravel(false,true);
    if(!Draft)return;
    NIGHT_TIMED_SCOPE(Assemble);
    const double Frame=FPlatformTime::Seconds();
    const bool Draw=FApp::CanEverRender();
    auto& Batch=*Draft;
    const int StartAt=Batch.Step;
    // Each tile schedules CPU collision work on the same workers the renderer
    // needs. Keep spare workers for rendering, even when the frame cap would
    // otherwise allow a large burst. Box IDs depend only on BlockIndex, so
    // their registration can overlap the tile cooks without reordering them.
    int TileLimit=2;
#if !UE_BUILD_SHIPPING
    static const int MaxCooks=[]()
    {
        int Value=2;
        FParse::Value(FCommandLine::Get(),TEXT("NightTerrainJobs="),Value);
        return FMath::Clamp(Value,1,64);
    }();
    TileLimit=MaxCooks;
#endif
    bool Done=false,WaitingForWork=false;
    do
    {
        switch(Batch.Step)
        {
            case 0:
                if(Batch.Land.IsValidIndex(Batch.TileIndex))
                {
                    if(!All && Cooking.Num()>=TileLimit)
                    {
                        if(Batch.BlockIndex<Obstacles.Num())BlockGroup(Batch.BlockIndex);
                        else WaitingForWork=true;
                        continue;
                    }
                    auto& Patch=Batch.Land[Batch.TileIndex++];
                    Surface(Patch,All || Batch.SynchronousTerrain);
                    Patch={};
                    continue;
                }
                break;
            case 1:
            {
                if(Batch.BlockIndex<Obstacles.Num())BlockGroup(Batch.BlockIndex);
                if(Batch.BlockIndex<Obstacles.Num())continue;
                if(!Draw)
                {
                    if(!NightEvents::Rails(*this,Batch.NextRail))continue;
                    Done=true;
                }
                break;
            }
            case 2:
                Mill=Batch.Blades.Render(Landscape,TEXT("Lacquer"));
                Mill->SetRelativeTransform(Batch.Rotor);
                Batch.Blades={};
                break;
            case 3:
                if(Batch.PanelCursor<Architecture.Panels.Num())
                {
                    WaitingForWork=!Architecture.Dress(Landscape,Batch.PanelCursor,All);
                    continue;
                }
#if !UE_BUILD_SHIPPING
                // Count intact per-material ranges before visibility culling.
                // No attempt to infer frame time or dynamic draws from this.
                {
                    int Batches=0,Sections=0,Runs=0;
                    for(const FNightPanel& Panel:Architecture.Panels)
                    {
                        if(Panel.Section!=0 || !Panel.Model.IsValid())continue;
                        auto* Mesh=Panel.Model.Get();
                        const int Slots=Mesh->GetNumSections();
                        ++Batches;
                        Sections+=Slots;
                        TArray<UMaterialInterface*,TInlineAllocator<4>> Surfaces;
                        for(int I=0;I<Slots;++I)Surfaces.AddUnique(Mesh->GetMaterial(I));
                        Runs+=Surfaces.Num();
                    }
                    UE_LOG(LogTemp,Display,TEXT("Night walls. %d components, %d sections, %d material ranges before culling. Split switch %d"),
                        Batches,Sections,Runs,FParse::Param(FCommandLine::Get(),TEXT("NightSplitWalls")));
                }
#endif
                Batch.Shops.Render(Landscape,TEXT("Lacquer"));
                Batch.Shops={};
                if(!Batch.SteamerFire.P.IsEmpty())
                {
                    Batch.SteamerFire.Render(Landscape,TEXT("Fire"),false);
                    Batch.SteamerFire={};
                }
                break;
            case 4:
                // One slab of paved road at a time, like the ground it lies on.
                if(Batch.Paving.IsValidIndex(Batch.PavingIndex))
                {
                    auto& Slab=Batch.Paving[Batch.PavingIndex++];
                    Slab.Render(Landscape);
                    Slab={};
                    continue;
                }
                Batch.Street.Render(Landscape,TEXT("Lacquer"));
                Batch.Street={};
                break;
            case 5:
                Batch.Port.Render(Landscape);
                Batch.Port={};
                break;
            case 6:
                Batch.Canopy.Finish(Landscape);
                Batch.Canopy={};
                break;
            case 7:
                if(Batch.Grass.IsValidIndex(Batch.TuftIndex))
                {
                    auto& Patch=Batch.Grass[Batch.TuftIndex++];
                    auto* Tufts=Patch.Render(Landscape,TEXT("Wind"),false);
                    Tufts->SetCullDistance(6640);
                    Tufts->bUseAsOccluder=false;
                    Patch={};
                    continue;
                }
                break;
            case 8:
                if(Batch.Ecology.Groups.IsValidIndex(Batch.SpeciesIndex))
                {
                    Batch.Ecology.Render(*this,Batch.SpeciesIndex++);
                    continue;
                }
                Batch.Ecology.Groups.Reset();
                if(!Background())continue;
                break;
            case 9:
            {
                NIGHT_TIMED_SCOPE(Railroad);
                if(!NightEvents::Rails(*this,Batch.NextRail))continue;
                break;
            }
            case 10:Atmosphere();Storm();break;
            case 11:
#if WITH_EDITOR
                // Offscreen views skip the lobby's async preload.
                // Complete the grass shaders before capturing the first view.
                if(All)FNightEcology::Prewarm();
                LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Cornea.M_Cornea"));
                LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Lid.M_Lid"));
                LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Display.M_Display"));
                FAssetCompilingManager::Get().FinishAllCompilation();
                FlushRenderingCommands();
                if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                GetWorld()->GetSubsystem<UWardrobe>()->LoadArsenal();
                Done=true;
                break;
        }
        const double Spent=Batch.Total+(FPlatformTime::Seconds()-Frame)*1000.;
        UE_LOG(LogTemp,Display,TEXT("Island assembly step %d in %.2f ms"),Batch.Step,Spent-Batch.LastStepTime);
        Batch.LastStepTime=Spent;
        ++Batch.Step;
    } while(!Done && !WaitingForWork && (All || FPlatformTime::Seconds()-Frame<Seconds));
    if(!Open)Show(false);
    const double Duration=(FPlatformTime::Seconds()-Frame)*1000.;
    if(Duration>8.)UE_LOG(LogTemp,Display,TEXT("Night scenery %d through %d costs %.2f ms"),StartAt,Batch.Step,Duration);
    Batch.Total+=Duration;
    Batch.Peak=FMath::Max(Batch.Peak,Duration);
    if(Done)
    {
        UE_LOG(LogTemp,Display,TEXT("Lantern Shoals ready. %d colliders, %d caches. Assembly %.2f ms, peak %.2f ms."),
            Obstacles.Num(),Caches.Num(),Batch.Total,Batch.Peak);
        Draft.Reset();
    }
}
void ANightIsland::Show(bool Visible)
{
    if(Open!=Visible)
    {
        // Clear any rain or dusk tint before the locker appears. Force
        // a weather sample on re-entry even if the old timer was positive.
        LightRig.Next=0;
        if(auto* Sky=LightRig.Skylight.Get())
        {
            Sky->SetLightColor(FLinearColor::White);
            Sky->SetIntensity(Visible?.8f:NightWeather::LobbyIntensity);
        }
    }
    Open=Visible;
    if(!Open)Douse();
    // Hiding the actor tears down its render proxies, then makes every
    // building and bush upload again in the first frame of the countdown.
    // Keep the geometry resident and exclude it from the menu camera.
    if(auto* PC=GetWorld()->GetFirstPlayerController())
    {
        if(Visible)PC->HiddenActors.RemoveSingleSwap(this);
        else PC->HiddenActors.AddUnique(this);
    }
    Daylight->SetVisibility(Visible,true);
    if(Boundary)Boundary->SetVisibility(false);
}
void ANightIsland::Tick(float DeltaSeconds)
{
    NIGHT_TIMED_SCOPE(Island);
    Super::Tick(DeltaSeconds);
    Rubble.Tick(DeltaSeconds);
    if(Open)Flocks.Tick(DeltaSeconds);
}
// Guests visit a new world. Retire the hidden lobby's query bodies while
// waiting for that connection, before Chaos has to flush them all in LoadMap.
// Keep the instance arrays: if the join fails we can recreate the very same
// bodies without remapping a single destructible panel or building a second map.
bool ANightIsland::LeavingLobby(const ANightState& State) const
{
    if(Open || State.Phase!=ENightPhase::Lobby || State.Field || State.Practice || State.BattleStart!=0 ||
       !State.Match.IsEmpty() || !ChangedPanels.IsEmpty() || !State.HasAuthority())return false;
#if !UE_BUILD_SHIPPING
    static const bool Keep=FParse::Param(FCommandLine::Get(),TEXT("NightKeepLobbyBodies"));
    if(Keep)return false;
#endif
    // A pending network URL makes the old world report NM_Client between
    // ClientTravel and welcome. Only the new world owns the game net driver.
    if(GetWorld()->GetNetDriver() || !GetWorld()->GetAuthGameMode())return false;
    auto* Game=GetWorld()->GetGameInstance();
    auto* Service=Game?Game->GetSubsystem<UNightOnline>():nullptr;
    if(!Service)return false;
    if(Service->Matched())return Service->Slot>0;
    // Each party stays together, in order, with its leader first. A queued
    // teammate can never be the listen server. The leader and solo players
    // keep their island intact until a non-host seat is actually reserved.
    const bool Joining=Service->Queued && Service->InParty() && Service->SignedIn() &&
        !Service->Captain() && Service->Party[0].Id==Service->Leader && Service->Self();
#if !UE_BUILD_SHIPPING
    if(Joining && !Retired)UE_LOG(LogTemp,Display,TEXT("Night travel queued teammate"));
#endif
    return Joining;
}

void ANightIsland::EndPlay(const EEndPlayReason::Type Reason)
{
    // LevelTransition is irreversible. A pending connection or cancelled join
    // alone never touches the old world's geometry.
    RetiringMap=Retired && Reason==EEndPlayReason::LevelTransition && !Draft && Cooking.IsEmpty();
    Super::EndPlay(Reason);
}

void ANightIsland::PostUnregisterAllComponents()
{
    Super::PostUnregisterAllComponents();
    if(!RetiringMap)return;
    RetiringMap=false;
    // Unregistered mesh components normally free several million vertices
    // synchronously in GC. Only transfer the plain CPU buffers. All engine
    // objects, physics cooks, and render proxies stay on their usual threads.
    TInlineComponentArray<UProceduralMeshComponent*> Meshes(this);
    struct FBuffers
    {
        TArray<FProcMeshVertex> Vertices;
        TArray<uint32> Indices;
    };
    TArray<FBuffers> Discard;
    Discard.Reserve(Meshes.Num());
    for(auto* Mesh:Meshes)
    {
        if(!IsValid(Mesh) || Mesh->IsRegistered())continue;
        for(int I=0;I<Mesh->GetNumSections();++I)
        {
            auto* Section=Mesh->GetProcMeshSection(I);
            if(!Section || Section->ProcVertexBuffer.IsEmpty())continue;
            auto& Free=Discard.AddDefaulted_GetRef();
            Free.Vertices=MoveTemp(Section->ProcVertexBuffer);
            Free.Indices=MoveTemp(Section->ProcIndexBuffer);
        }
    }
    if(Discard.IsEmpty())return;
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Night travel sent %d mesh sections for disposal"),Discard.Num());
#endif
    Async(EAsyncExecution::ThreadPool,[Buffers=MoveTemp(Discard)]() mutable {Buffers.Empty();});
}

// The menu camera already excludes this island. Drop its static draw resources
// in batches as well, so the render thread can drain them before LoadMap.
// Never modify children, weather visibility or the underlying geometry.
void ANightIsland::RetireScenery(int Before)
{
    if(!FApp::CanEverRender())return;
    if(!Before)
    {
        TInlineComponentArray<UMeshComponent*> Meshes(this);
        LobbyMeshes.Reserve(Meshes.Num());
        for(UMeshComponent* Mesh:Meshes)
            if(IsValid(Mesh) && Mesh->IsRegistered() && Mesh->Mobility==EComponentMobility::Static &&
               Mesh->IsVisible() && (Mesh->IsA<UProceduralMeshComponent>() || Mesh->IsA<UInstancedStaticMeshComponent>()))
                LobbyMeshes.Add(Mesh);
    }
    // Map the same interval in either direction so a cancelled join, or a
    // second connection while recovering, restores exactly the right pieces.
    auto Edge=[this](int N){return int(int64(N)*LobbyMeshes.Num()/BodyGroups.Num());};
    const int From=Edge(FMath::Min(Before,Retired));
    const int To=Edge(FMath::Max(Before,Retired));
    for(int I=From;I<To;++I)
        if(auto* Mesh=LobbyMeshes[I].Get())Mesh->SetVisibility(Retired<Before,false);
#if !UE_BUILD_SHIPPING
    if(!Before || !Retired || Retired==BodyGroups.Num())
        UE_LOG(LogTemp,Display,TEXT("Night travel hidden meshes %d of %d"),Edge(Retired),LobbyMeshes.Num());
#endif
    if(!Retired)LobbyMeshes.Reset();
}

void ANightIsland::PrepareTravel(bool Release,bool Finish,float Dt)
{
    const int Target=Release?BodyGroups.Num():0;
    if(Retired==Target)return;
    const double Start=FPlatformTime::Seconds();
    const int Before=Retired;
#if !UE_BUILD_SHIPPING
    TRACE_CPUPROFILER_EVENT_SCOPE(NightGuestCleanup);
#endif
    // Removal also costs time on the solver thread. Never let a slow frame
    // increase the next batch beyond the player's chosen frame interval.
    const float Cap=GEngine?GEngine->GetMaxFPS():0.f;
    const float Frame=FMath::Clamp(Dt,1.f/120,1.f/FMath::Clamp(Cap>0.f?Cap:90.f,30.f,120.f));
    const double Seconds=Release?FMath::Clamp(Frame*.095,.00075,.00165):.0025;
    const int Limit=Release?FMath::Clamp(FMath::CeilToInt(BodyGroups.Num()*Frame/.32f),4,24):4;
    do
    {
        // Remove the most recently inserted groups first. They have no visuals,
        // overlap events or navigation state. No gameplay object is touched.
        const int Index=BodyGroups.Num()-(Release?Retired+1:Retired);
        auto* Group=BodyGroups[Index].Get();
        if(Group)
        {
            if(Release)Group->DestroyPhysicsState();
            else Group->CreatePhysicsState();
        }
        Retired+=Release?1:-1;
    }
    while(Retired!=Target && (Finish ||
          (FMath::Abs(Retired-Before)<Limit && FPlatformTime::Seconds()-Start<Seconds)));
    RetireScenery(Before);
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Night travel bodies %d to %d target %d in %.3f ms"),
        Before,Retired,Target,(FPlatformTime::Seconds()-Start)*1000.);
#endif
}

void ANightIsland::Update(const ANightState& State,float Dt)
{
    WaitForGround();
    if(Draft)
    {
        // Each body registered here also schedules work on the physics
        // workers before the next frame. Don't let their slowest wait buy
        // a larger batch. A selected 30 Hz cap still has more spare time.
        const bool Waiting=State.Phase==ENightPhase::Countdown || State.OnIsland();
        const float Limit=Waiting && GEngine?GEngine->GetMaxFPS():0.f;
        const double Frame=Limit>0.f?1./FMath::Clamp(double(Limit),30.,90.):1./90.;
        double Budget=.0033;
        if(Waiting)
        {
            Budget=Draft->Step<=1?Frame*.21:FMath::Min(.014,Frame*.60);
#if !UE_BUILD_SHIPPING
            static const bool Rush=FParse::Param(FCommandLine::Get(),TEXT("NightRushIsland"));
            if(Rush)Budget=FMath::Clamp(double(Dt)*.62,.006,.017);
#endif
        }
        Assemble(false,Budget);
        if(Draft)return;
    }
    if(Retired || (!Open && State.Phase==ENightPhase::Lobby && !BodyGroups.IsEmpty()))
    {
        bool Release=LeavingLobby(State);
#if !UE_BUILD_SHIPPING
        static const bool Audit=FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
            FParse::Param(FCommandLine::Get(),TEXT("NightRetireProof"));
        if(Audit && Cooking.IsEmpty())Release=CheckGuestReturn();
#endif
        if(Release || Retired)
        {
            PrepareTravel(Release,State.OnIsland(),Dt);
            if(Retired)return;
        }
    }
    ApplyEdits(State);
    if(!Breaches.IsEmpty())Rechart();
    // The squad podium uses the harbour camera while the match (and even
    // surviving players on the host) can still be running. Only change this
    // viewer's presentation. Keep actors, simulation and collision intact.
    const auto* Viewer=Cast<ANightPilot>(GetWorld()->GetFirstPlayerController());
    const bool Podium=Viewer && Viewer->IsLocalController() && Viewer->SquadResults();
    const bool Visible=(State.OnIsland() && !Podium) || State.Phase==ENightPhase::Countdown;
    if(Open!=Visible)Show(Visible);
    if(Open)LightRig.Tick(State,Dt);
    if(State.Phase!=ENightPhase::Countdown)PracticeGrass.Reset();
    Garden(Dt);
    if(Mill && Open)
        Mill->SetRelativeRotation(FQuat(V::UpVector,-.63)*FQuat(V::ForwardVector,.32*GetWorld()->GetTimeSeconds()));
    if(!Boundary)return;
    bool Active=State.Phase==ENightPhase::Battle;
    Boundary->SetVisibility(Active);
    if(Active)
    {
        const auto Circle=State.Circle();
        Boundary->SetRelativeLocation(V(Circle.Center,0));
        const double Radius=FMath::Max(double(Circle.Radius),5.);
        Boundary->SetRelativeScale3D(V(Radius*.001,Radius*.001,1));
        TraceTide(Circle.Center,Radius);
    }
}

void ANightIsland::TraceTide(FVector2D Center,double Radius)
{
    if(!Spray)return;
    NIGHT_TIMED_SCOPE(Tide);
    static const FName Perimeter(TEXT("Perimeter"));
    Spray->SetScalarParameterValue(Perimeter,Radius*UE_DOUBLE_TWO_PI);
    if(FMath::Abs(Radius-LastRadius)<6. && FVector2D::DistSquared(Center,LastCenter)<36.)return;
    LastCenter=Center;
    LastRadius=Radius;
    auto* Band=Boundary->GetProcMeshSection(0);
    if(!Band)return;
    // The wall moves and grows by its transform. Only the ground beneath it is new, so
    // the normals stay as they are and an empty list leaves them alone.
    TArray<FVector> P;
    TArray<FVector2D> Chart;
    const int Count=Band->ProcVertexBuffer.Num();
    P.Reserve(Count);Chart.Reserve(Count);
    for(int J=0;J<Count;J+=2)
    {
        const V D=Band->ProcVertexBuffer[J].Normal;
        FVector2D U=Center+FVector2D(D)*Radius;
        double H=Height(U.X,U.Y);
        FVector2D UV(double(J)/(Count-2),H);
        P.Add(Band->ProcVertexBuffer[J].Position);
        P.Add(Band->ProcVertexBuffer[J+1].Position);
        Chart.Add(UV);Chart.Add(UV);
    }
    Boundary->UpdateMeshSection_LinearColor(0,P,{},Chart,{},{},false);
}
