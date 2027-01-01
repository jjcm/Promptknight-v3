#include "NightEcology.h"
#include "NightVideo.h"
#include "NightWind.h"
#include "NightScarps.h"
#include "NightProfiling.h"
#include "NightFighter.h"
#include "NightBuggy.h"
#include "NightEvents.h"
#include "NightMountainLines.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/CapsuleComponent.h"
#include "NightLandscape.h"
#include "NightAtlas.h"
#include "NightBrooks.h"
#include "NightSkyDrive.h"
#include "NightDrifts.h"
#include "NightFelling.h"
#include "NightUnderstory.h"
#include "NightWildwood.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace NightNature
{
using V=FVector;
// Copse and Briar predate the new survey. Leave the original draws in
// place and clear only the courtyard, roof edges and the two driveways.
// Consume all variation choices before culling so other trees keep theirs.
static bool InSunspireCourt(FVector2D Foot)
{
    const auto Local=Foot-FVector2D(NightSkyDrive::Hotel().Origin);
    if(Local.X>3100. && Local.X<11400. && FMath::Abs(Local.Y)<2050. && NightReach::Trail(Foot)<656.)return true;
    const double X=FMath::Abs(Local.X);
    if((X<1110. && FMath::Abs(Local.Y)<3480.) || (X<2080. && FMath::Abs(Local.Y)<2990.))return true;
    if(X<3280. && Local.Y>-1840. && Local.Y<0.)return true;
    return (X<3080. && FMath::Abs(Local.Y)<1960.) || (X<3540. && FMath::Abs(Local.Y-780.)<610.);
}

static UStaticMesh* Read(const FString& Label)
{
    const FString Path=Package(Label);
    return LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+Label));
}

static void Settings(UInstancedStaticMeshComponent& Grove,USceneComponent& Root,UStaticMesh* Mesh,int End)
{
    Grove.SetupAttachment(&Root);
    Grove.SetMobility(EComponentMobility::Static);
    Grove.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Grove.SetCanEverAffectNavigation(false);
    Grove.SetGenerateOverlapEvents(false);
    Grove.bUseAsOccluder=false;
    Grove.SetStaticMesh(Mesh);
    Grove.SetCullDistances(FMath::RoundToInt(.77*End),End);
}

// Who holds a spot where climates meet. Trees, boulders, shrubs and grass all
// ask this one field, so a border is a mosaic of stands: a maple keeps its own
// litter and a snow-capped stone its own drift. Over a few stands the shares
// are still those of the painted climate, but a bare trace of one sends nobody.
// Purely cosmetic. No position, size or collider depends on the answer.
static int Stand(const NightReach::FClimate& Air,FVector2D P,double Whim)
{
    const int Host=Air.Region();
    if(Air.Weight[Host]>.97f)return Host;
    // Groves of some forty metres, copses of fifteen and a ragged hem, each
    // drawn out along the mean bearing of the sea wind.
    const FVector2D Flow((.909*P.X+.417*P.Y)/1.5,.909*P.Y-.417*P.X);
    int Kin=Host;
    double Best=-1.e9;
    for(int K=0;K<8;++K)
    {
        const double Share=Air.Weight[K];
        if(Share<.025)continue;
        const FVector2D Seat(36.9+37.73*K,12.23-61.37*K);
        const double Grove=FMath::PerlinNoise2D(Seat+Flow/4600.)+.6*FMath::PerlinNoise2D(Seat+Flow/1530.)
            +.36*FMath::PerlinNoise2D(Seat+Flow/540.);
        // Log odds against noise of this spread give back the share itself. The
        // whim, one number shuffled eight ways, lets a few strangers settle in.
        const double Claim=FMath::Loge(Share*FMath::SmoothStep(.02,.16,Share))+3.7*Grove
            +1.5*FMath::Frac(Whim*(97.+61.*K));
        if(Claim>Best){Best=Claim;Kin=K;}
    }
    return Kin;
}

// Windward's plants and the ridge's storm pine are sculpted with their lee on
// +X. Comb them along the brushwork of Lawn.ush. A sixth of the random bearing
// is left, so a hillside leans together without repeating itself.
double Lee(FVector2D P)
{
    return .43+.52*FMath::Sin(P.X*.00031+1.6*FMath::Sin(P.Y*.00021))+.31*FMath::Sin(P.Y*.00083-P.X*.00047);
}
static double Leeward(FVector2D P,double Yaw,double Spread=1./6.)
{
    const double Way=Lee(P);
    return Way+FMath::UnwindRadians(Yaw-Way)*Spread;
}
double TreeYaw(int Region,int Choice,FVector2D Foot,double Yaw)
{
    if(Region==5 || (Region==1 && Choice==1))return Leeward(Foot,Yaw,Choice==0?.5:1./6.);
    return Yaw;
}

// Brush is soft cover. Keep it out of the obstacle table and the replicated
// panel index, even when the art is re-painted. Load only on rendering peers.
static void Hedgerows(FNightLandscape& Land,TArray<FNightEcology::FGroup>& Groups)
{
    const FString File=FPaths::ProjectContentDir()/TEXT("Archipelago/Briar.pnf");
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<12)
    {
        UE_LOG(LogTemp,Error,TEXT("Missing Briar.pnf"));
        return;
    }
    FMemoryReader In(Bytes);
    uint32 Magic=0,Stamp=0,N=0;
    In<<Magic<<Stamp<<N;
    if(Magic!=0x31425253u || Stamp!=NightReach::IslandStamp() || N>30000 || 12+24*int(N)!=Bytes.Num())
    {
        UE_LOG(LogTemp,Error,TEXT("Stale Briar.pnf"));
        return;
    }
    int Beds[8][3]{};
    FRandomStream Whim(0x6d0b5c1);
    const int Start=Groups.Num();
    int Planted=0;
    for(uint32 I=0;I<N;++I)
    {
        float X,Y,Yaw,Height,Width;
        uint8 Region,Form;
        uint16 Padding;
        In<<X<<Y<<Yaw<<Height<<Width<<Region<<Form<<Padding;
        if(Region>=8 || Form>=3 || Padding || !(FMath::Abs(X)<192000 && FMath::Abs(Y)<192000 &&
            Height>.15f && Height<2 && Width>.4f && Width<2 && FMath::IsFinite(Yaw)))
        {
            UE_LOG(LogTemp,Error,TEXT("Bad shrub %d in Briar.pnf"),I);
            Groups.SetNum(Start);
            return;
        }
        const FVector2D Foot(X,Y);
        Region=uint8(Stand(NightReach::Climate(Foot),Foot,Whim.FRand()));
        if(InSunspireCourt(Foot) || NightBrooks::BankDistance(Foot,60.,true)<27.*Height*Width)continue;
        const double Bearing=Region==5?Leeward(Foot,Yaw):double(Yaw);
        ++Planted;
        int& Bed=Beds[Region][Form];
        if(!Bed)
        {
            Bed=Groups.AddDefaulted()+1;
            auto& G=Groups[Bed-1];
            G.Species=Asset(EFamily::Shrub,Region,Form);
            G.Range=34100;
        }
        const FQuat Tilt=FQuat::FindBetweenNormals(V::UpVector,FMath::Lerp(V::UpVector,Land.Normal(X,Y),.69).GetSafeNormal());
        Groups[Bed-1].Points.Emplace(Tilt*FQuat(V::UpVector,Bearing),Land.At(X,Y)-V(0,0,3.5),
            V(Height*Width,Height,Height));
    }
    UE_LOG(LogTemp,Display,TEXT("Hedgerows. %d shrubs in %d varieties."),Planted,Groups.Num()-Start);
}
}

void FNightEcology::Prewarm()
{
    for(int R=0;R<8;++R)for(int I=0;I<ShoalArt::PatchCount(R);++I)
        NightNature::Read(NightNature::Asset(NightNature::EFamily::Groundcover,R,I));
}

void FNightEcology::Plant(FNightLandscape& Land)
{
    using namespace NightNature;
    TArray<uint8> Buffer;
    const FString File=FPaths::ProjectContentDir()/TEXT("Archipelago/Copse.pnf");
    if(!FFileHelper::LoadFileToArray(Buffer,*File))
    {
        UE_LOG(LogTemp,Fatal,TEXT("Missing Copse.pnf"));
        return;
    }
    FMemoryReader In(Buffer);
    uint32 Magic=0,Key=0,N=0;
    In<<Magic<<Key<<N;
    if(Magic!=0x314f5247u || Key!=NightReach::IslandStamp() || N>40000 || Buffer.Num()!=12+int(N)*24)
    {
        UE_LOG(LogTemp,Fatal,TEXT("Copse.pnf is not for this island (%08x vs %08x)"),Key,NightReach::IslandStamp());
        return;
    }
    const bool Draw=FApp::CanEverRender();
    FRandomStream Whim(0x2f9a4e7);
    // When a stand crosses into its neighbour, sample that forest's actual mix
    // (woodland.py VARIETY). Recycling the old ordinal starves fourth species.
    FRandomStream Variety(0x148be7);
    constexpr int End[8][3]={{55,83,100},{52,78,100},{32,54,86},{41,73,100},
                             {26,74,100},{47,67,100},{24,57,100},{33,51,69}};
    int KeyFor[8][8]{},Rubble[8][2]{};
    // Reserve the two boarding areas and enough headroom for a rider.
    // Keep the forest underneath long spans across a gorge.
    struct FPassage
    {
        V A,B;
        FVector2D Along;
        double LengthSq;
        bool Intersects(V Foot,double Radius,double Tall) const
        {
            if(FMath::Abs(Foot.X-A.X)>FMath::Abs(Along.X)+Radius ||
               FMath::Abs(Foot.Y-A.Y)>FMath::Abs(Along.Y)+Radius)return false;
            const double T=FMath::Clamp((FVector2D(Foot-A)|Along)/LengthSq,0.,1.);
            const V Near=FMath::Lerp(A,B,T);
            if(V::DistSquared2D(Foot,Near)>Radius*Radius)return false;
            // The curved approach always sits above the straight grade.
            // Allow for the uphill side of a crown brushing the carriage.
            return Foot.Z+Tall+Radius*(B.Z-A.Z)/FMath::Sqrt(LengthSq)>Near.Z;
        }
    };
    FPassage Lines[NightLines::Count];
    for(int I=0;I<NightLines::Count;++I)
    {
        const auto& Line=NightLines::Routes[I];
        auto& Path=Lines[I];
        Path.A=Land.At(Line.AX,Line.AY);
        Path.B=Land.At(Line.BX,Line.BY);
        Path.Along=FVector2D(Path.B-Path.A);
        Path.LengthSq=Path.Along.SizeSquared();
    }
    int Trunks=0,Stones=0;
    auto& Parts=Land.Architecture.Panels;
    Parts.Reserve(Parts.Num()+N);
    Land.Obstacles.Reserve(Land.Obstacles.Num()+N);
    // The old forest was planted on the gentle slopes of the original
    // island. Group new cover on individual benches. Keep the same damage,
    // felling, wind, collision and replication path as a native tree.
    struct FPlanting { int16 X,Y; uint8 Size,Species; };
    static constexpr FPlanting Heights[]={
#include "NightMountainGrove.inl"
    };
    FRandomStream Conifer(24831);
    for(uint32 I=0;I<N+UE_ARRAY_COUNT(Heights);++I)
    {
        float X,Y,Yaw,Height,Width;
        uint8 Region,Choice,Rock,Pad;
        if(I<N)In<<X<<Y<<Yaw<<Height<<Width<<Region<<Choice<<Rock<<Pad;
        else
        {
            const auto& Fir=Heights[I-N];
            X=Fir.X*100.f;Y=Fir.Y*100.f;
            Yaw=Conifer.FRandRange(-PI,PI);
            Height=Fir.Size*.01f;
            Width=Conifer.FRandRange(.79f,1.04f);
            Region=uint8(ENightRegion::Beacon);
            Rock=Fir.Species>=3;
            Choice=Rock?Fir.Species-3:Fir.Species;
        }
        if(Region>=8 || Choice>=(Rock?2:ShoalArt::WildCount(Region)))
        {
            UE_LOG(LogTemp,Fatal,TEXT("Bad plant record %d in Copse.pnf"),I);
            return;
        }
        // Simulate the same stand on dedicated servers and clients.
        // The tree's species determines how far its solid stem reaches.
        const FVector2D Foot(X,Y);
        const uint8 Origin=Region;
        if(I<N)Region=uint8(Stand(NightReach::Climate(Foot),Foot,Whim.FRand()));
        if(!Rock)
        {
            if(Origin!=Region)
            {
                const int Pick=Variety.RandRange(0,99);
                Choice=0;
                while(Choice<3 && Pick>=End[Region][Choice])++Choice;
                check(Choice<ShoalArt::WildCount(Region));
            }
        }
        const V Up=V::UpVector;
        const V Base=Land.At(X,Y);
        // A trunk needs a level root plate. Bare, nearly vertical faces have
        // their own stone details instead of sideways trees or floating cover.
        if(InSunspireCourt(Foot) || Land.Normal(X,Y).Z<(Rock?.68:.795))continue;
        const double Radius=FMath::Max(340.,(Rock?168.:335.)*Height*Width);
        const double Tall=(Rock?158.:1090.)*Height;
        bool InWay=false;
        for(const FPassage& Path:Lines)
            if(Path.Intersects(Base,Radius,Tall)){InWay=true;break;}
        if(InWay)continue;
        FQuat Turn(Up,double(Yaw));
        V Half,Center;
        FTransform Pose;
        if(Rock)
        {
            const auto Lean=FQuat::FindBetweenNormals(Up,FMath::Lerp(Up,Land.Normal(X,Y),.53).GetSafeNormal());
            Turn=Lean*Turn;
            // The visual and solid share the same anchor on the slope.
            const V Scale(Height,Height,Height*Width);
            Pose=FTransform(Turn,Base,Scale);
            Center=Pose.TransformPosition(V(0,0,26));
            Half=V(100,85,71)*Scale;
        }
        else
        {
            const double Breadth=Height*Width;
            Pose=FTransform(Turn,Base,V(Breadth,Breadth,Height));
            const double Stem=StemHalf(Region,Choice);
            Center=Base+V(0,0,(Stem-StemRoot)*Height);
            Half=V(31.*Breadth,31.*Breadth,Stem*Height);
        }
        const double PadRadius=Half.Size2D();
        // Keep trunk solids out of the channel on both host and client.
        // Do this after the species draw so downstream plants keep their identities.
        if(!Rock && NightBrooks::BankDistance(Foot,PadRadius+40.,true)<PadRadius+20.)continue;
        if(Land.Architecture.InRunUp(Foot,PadRadius))continue;
        // Clear a chassis-width landing strip through trunks only. A short
        // run puts the wheels down near 40 m, a full boost closer to 75 m.
        // Keep the terrain, rocks and all authored cover on the far side.
        if(!Rock && Land.Architecture.Pavilions.ContainsByPredicate([&](const FNightPavilion& Ramp)
        {
            const auto Delta=Ramp.Toe-Foot;
            const double Range=Delta|Ramp.Out;
            return Range>=3000.-PadRadius && Range<=7800.+PadRadius &&
                   FMath::Abs(Delta^Ramp.Out)<160.+PadRadius;
        }))continue;
        if(Rock)++Stones;else ++Trunks;
        // Trunks and outcrops share the same log and collapse rules as
        // buildings. Geometry is instanced, one collider per object.
        const int Id=Parts.AddDefaulted();
        auto& Part=Parts[Id];
        Part.Type=Rock?ENightPart::Masonry:ENightPart::Timber;
        Part.Wild=true;
        Part.Strength=Rock?255:Height>1.2?225:155;
        Part.Boxes.Add(Land.Obstacles.Num());
        Land.Obstacles.Add({Center,Half,Turn,Id});
        if(!Draw)continue;
        if(!Rock)Pose.SetRotation(FQuat(Up,TreeYaw(Region,Choice,Foot,Yaw)));
        int& K=Rock?Rubble[Region][Choice]:KeyFor[Region][Choice];
        if(!K)
        {
            K=Groups.AddDefaulted()+1;
            auto& G=Groups[K-1];
            G.Tall=!Rock;
            G.Species=Asset(Rock?EFamily::Crag:EFamily::Canopy,Region,Choice);
            G.Range=Rock?47500:145000;
        }
        Groups[K-1].Points.Add(Pose);
        Groups[K-1].Panels.Add(Id);
    }
    UE_LOG(LogTemp,Display,TEXT("Wildwood. %d trees, %d boulders, %d species."),Trunks,Stones,Groups.Num());
    // Work out how each kind comes apart while there is still a loading screen.
    if(Draw)for(int R=0;R<8;++R)for(int J=0;J<ShoalArt::WildCount(R);++J)
        if(KeyFor[R][J])ShoalArt::FFelling::Study(R,J);
    if(Draw)Hedgerows(Land,Groups);
}

void FNightEcology::Render(ANightIsland& Island,int Index) const
{
    const auto& Group=Groups[Index];
    if(Group.Points.IsEmpty())return;
    auto* Mesh=NightNature::Read(Group.Species);
    if(!Mesh){UE_LOG(LogTemp,Error,TEXT("No mesh for %s"),*Group.Species);return;}
    auto* Forest=NewObject<UHierarchicalInstancedStaticMeshComponent>(&Island,NAME_None,RF_Transient);
    NightNature::Settings(*Forest,*Island.Landscape,Mesh,Group.Range);
    Forest->SetCastFarShadow(Group.Tall);
    if(Group.Tall)
    {
        // Wildwood's breeze has already faded completely at 94 m. Give
        // instance culling the same bound, padded by the largest scaled
        // crown in this grove. Keep the full mesh and its far shadows.
        bool BoundWind=true;
#if !UE_BUILD_SHIPPING
        static const bool Full=FParse::Param(FCommandLine::Get(),TEXT("NightFullWind"));
        BoundWind=!Full;
#endif
        if(BoundWind)
        {
            const auto Bounds=Mesh->GetBounds();
            double Scale=1.;
            for(const auto& Tree:Group.Points)
                Scale=FMath::Max(Scale,Tree.GetScale3D().GetAbsMax());
            const double Margin=(Bounds.SphereRadius+Bounds.Origin.Size())*Scale;
            Forest->SetWorldPositionOffsetDisableDistance(FMath::CeilToInt(9450.+Margin));
        }
    }
    // Only decorative hedges lack damage panels. Never remove a solid
    // tree or boulder from its replication-indexed instance group.
    if(Group.Panels.IsEmpty() && !Group.Tall)Forest->ComponentTags.Add(TEXT("NightHedge"));
    Forest->bAutoRebuildTreeOnInstanceChanges=false;
    // Every tree keeps its own time in the breeze, the same in every run.
    if(Group.Tall)Forest->InstancingRandomSeed=4111+Index;
    Forest->AddInstances(Group.Points,false,false,false);
    Forest->RegisterComponent();
    Forest->BuildTreeIfOutdated(false,true);
    Forest->bAutoRebuildTreeOnInstanceChanges=true;
    for(int I=0;I<Group.Panels.Num();++I)
    {
        auto& Part=Island.Architecture.Panels[Group.Panels[I]];
        Part.Group=Forest;
        Part.Instance=I;
    }
}

// A small ring follows the camera. Individual plants are world-anchored and
// deterministic, a new row is born completely outside the shader's fade.
// No 3 km grass mesh and no per-blade work on the authority.
struct FNightMeadow
{
    using V=FVector;
    using XY=FVector2D;
    using Instance=UInstancedStaticMeshComponent;
    static constexpr int Side=5;
    static constexpr int Span=3380;
    struct FBed
    {
        FIntPoint Location=FIntPoint(MAX_int32,MAX_int32);
        TArray<TWeakObjectPtr<Instance>> Sprigs;
    };
    FBed Beds[Side*Side];
    TSharedPtr<FNightScarps> Faces;
    TWeakObjectPtr<UMaterialInstanceDynamic> Breeze;
    FVector Apart=FVector::ZeroVector;
    // All streamed species share one wind instance. No per-tuft collision or replication.
    void Brush(const APlayerController* PC,float Dt)
    {
        auto* Wind=Breeze.Get();
        if(!Wind || !PC)return;
        auto* Hero=Cast<ANightFighter>(PC->GetViewTarget());
        if(!Hero)Hero=Cast<ANightFighter>(PC->GetPawn());
        FVector Tip(0,0,-99999.);
        float Radius=69.f;
        if(Hero && Hero->Alive())
        {
            Tip=Hero->GetActorLocation()-FVector(0,0,Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
            if(Hero->Ride)
            {
                Tip=Hero->Ride->GetActorLocation();
                Radius=Hero->Ride->Seats()==1?152.f:216.f;
            }
        }
        if(FVector::DistSquared(Apart,Tip)>FMath::Square(1250.))Apart=Tip;
        Apart=FMath::Lerp(Apart,Tip,1.-FMath::Exp(-5.*FMath::Clamp(double(Dt),0.,.1)));
        Wind->SetVectorParameterValue(TEXT("Foot"),FLinearColor(Tip.X,Tip.Y,Tip.Z));
        Wind->SetVectorParameterValue(TEXT("Trail"),FLinearColor(Apart.X,Apart.Y,Apart.Z));
        Wind->SetScalarParameterValue(TEXT("Radius"),Radius);
        const float Local=float(NightWind::At(*PC->GetWorld(),FVector2D(Tip)).Strength);
        const float Ambient=NightWeather::At(PC->GetWorld(),Tip).Gust;
        Wind->SetScalarParameterValue(TEXT("Gust"),FMath::Lerp(Ambient,1.35f,Local));
    }
    FIntPoint Center=FIntPoint(MAX_int32,MAX_int32);
    struct FFootprint
    {
        FVector Center;
        FVector Axis;
        FVector2D Half;
        bool Covers(FVector At)const
        {
            const FVector D=At-Center;
            const double Along=FMath::Abs(D|Axis),Across=FMath::Abs(D.Y*Axis.X-D.X*Axis.Y);
            return Along<Half.X && Across<Half.Y;
        }
    };
    TArray<FFootprint> Paving;
    double LastSurvey=-1.;
    void Survey(ANightIsland& Island)
    {
        const double Clock=Island.GetWorld()->GetTimeSeconds();
        if(LastSurvey>=0. && Clock-LastSurvey<1.)return;
        LastSurvey=Clock;
        TArray<FFootprint> Now;
        for(TActorIterator<ANightEvent> It(Island.GetWorld());It;++It)
        {
            if(It->Kind!=ENightEvent::Pad && It->Kind!=ENightEvent::Garage && It->Kind!=ENightEvent::Cable)continue;
            const bool Bay=It->Kind==ENightEvent::Garage;
            const double Radius=It->Kind==ENightEvent::Pad?161.:105.;
            Now.Add({It->Origin,It->GetActorForwardVector().GetSafeNormal2D(),Bay?XY(851,412):XY(Radius,Radius)});
        }
        // A remote player may receive a garage or its pad after the first
        // grass bed. Only invalidate the tiles under a changed footprint.
        auto Same=[](const FFootprint& A,const TArray<FFootprint>& List)
        {
            return List.ContainsByPredicate([&](const auto& B){return A.Center.Equals(B.Center,1.) && A.Half==B.Half;});
        };
        const auto Reset=[&](const FFootprint& Area)
        {
            for(FBed& Bed:Beds)
            {
                if(Bed.Location.X==MAX_int32)continue;
                const XY Offset=(XY(Bed.Location)+XY(.5))*Span-XY(Area.Center);
                if(Offset.SizeSquared()<FMath::Square(Span*.72+1020.))
                {
                    Bed.Location=FIntPoint(MAX_int32,MAX_int32);
                    Center=Bed.Location;
                }
            }
        };
        for(const auto& Area:Paving)if(!Same(Area,Now))Reset(Area);
        TArray<FFootprint,TInlineAllocator<8>> Workshops;
        for(const auto& Area:Now)if(!Same(Area,Paving))
        {
            Reset(Area);
            if(Area.Half.X>800.)Workshops.Add(Area);
        }
        // A fixed shrub can extend through the slab even though the
        // camera's grass patches already respect its footprint. Run once
        // per new, stationary workshop. Batch removals within each hedge.
        if(!Workshops.IsEmpty())
        {
            TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Fields(&Island);
            for(auto* Group:Fields)
            {
                if(!Group->ComponentHasTag(TEXT("NightHedge")))continue;
                TArray<int32> Trimmed;
                for(const auto& Area:Workshops)
                {
                    const auto Candidates=Group->GetInstancesOverlappingSphere(Area.Center,1190.f,true);
                    for(int32 Index:Candidates)
                    {
                        FTransform Item;
                        if(!Group->GetInstanceTransform(Index,Item,true))continue;
                        FFootprint Slab=Area;
                        Slab.Half+=FVector2D(72.,64.)*Item.GetMaximumAxisScale();
                        if(Slab.Covers(Item.GetTranslation()))Trimmed.AddUnique(Index);
                    }
                }
                if(!Trimmed.IsEmpty())Group->RemoveInstances(Trimmed);
            }
        }
        Paving=MoveTemp(Now);
    }
    TWeakObjectPtr<UStaticMesh> Meshes[8][5];
    TArray<FTransform> Shapes[8][5];
    static int Wrap(int Axis){return (Axis%Side+Side)%Side;}
    float Dapple(XY P,float Period) const
    {
        return FMath::PerlinNoise2D(FVector2D(36.9,12.23)+P/Period);
    }
    void Scatter(ANightIsland& Island,FIntPoint Left)
    {
        auto& Bed=Beds[Wrap(Left.X)+Side*Wrap(Left.Y)];
        if(Bed.Location==Left)return;
        Bed.Location=Left;
        for(auto& Petal:Bed.Sprigs)if(auto* Grass=Petal.Get())Grass->ClearInstances();
        FRandomStream Draw(int(uint32(Left.X)*0x01817741u ^ uint32(Left.Y)*0x60ee092du ^ 32189u));
        const XY Start(double(Span)*Left.X,double(Span)*Left.Y);
        const XY Mid=Start+XY(Span/2.);
        if(NightReach::Height(Mid.X,Mid.Y)<-740.)return;
        TArray<FFootprint,TInlineAllocator<3>> Floors;
        for(const auto& Area:Paving)if((XY(Area.Center)-Mid).SizeSquared()<FMath::Square(Span*.72+1020.))Floors.Add(Area);
        constexpr double Volume[]={.87,.39,.96,.99,.26,1.06,.4,.8};
        int J=0;
        for(int I=0;I<2048;++I)
        {
            // Evaluate the climate at every root. The sward thins with the
            // blend and not with the species, so where two forests share a
            // verge no step in density draws an outline around a stand.
            const double X=Start.X+Draw.FRand()*Span;
            const double Y=Start.Y+Draw.FRand()*Span;
            const XY P(X,Y);
            const V Base=Island.At(X,Y);
            if(Base.Z<13.)continue;
            const float Trail=NightReach::Trail(P);
            const float Distance=NightReach::Clearance(P);
            if(Trail<264. || Distance<-260.)continue;
            const auto Palette=NightReach::Climate(P);
            double Lush=0.;
            for(int K=0;K<8;++K)Lush+=Volume[K]*Palette.Weight[K];
            const double Whim=Draw.FRand();
            const double Slender=FMath::SmoothStep(268.,553.,double(Trail));
            const double Open=FMath::SmoothStep(-260.,124.,double(Distance));
            // Long banks run with the surface brushwork, then break into
            // shorter drifts. Keeping both fields continuous across cell
            // edges avoids a visible seam when a neighbouring bed loads.
            const double Lean=.52*FMath::Sin(P.X*.00031+1.6*FMath::Sin(P.Y*.00021))+.43;
            const XY Bow=P+XY(-FMath::Sin(Lean),FMath::Cos(Lean))*(248.*Dapple(P,876.));
            const double Wind=Dapple(Bow,1250.)+.65*Dapple(Bow,482.)+.30*Dapple(Bow,194.);
            const double Bank=FMath::SmoothStep(-.45,.32,Wind);
            const double Pocket=FMath::SmoothStep(-.31,.44,double(Dapple(Bow+XY(832.,-91.),152.)));
            if(Draw.FRand()>Slender*Open*Lush*(.11+.78*Bank+.36*Pocket))continue;
            if(NightBrooks::BankDistance(P,0.,true)<-18.)continue;
            const V Up=Island.Normal(X,Y);
            if(Up.Z<.79)continue;
            const int Zone=NightNature::Stand(Palette,P,Whim);
            const double Roll=Draw.FRand();
            const double Bright=FMath::SmoothStep(.06,.43,double(Dapple(P,671.)));
            const double Cluster=FMath::SmoothStep(-.32,.41,double(Dapple(P+XY(1843.,-1566.),446.)));
            // Broad wisps follow the wind. A patch of flowers bends through
            // several wisps rather than repeating the whole cluster.
            int Species;
            if(Zone==3 && Roll<.29+.16*Pocket)Species=0; // loose maple leaves and sedge
            else if(Roll<.036+.153*Bright+(Zone==3?.30:0.))Species=Draw.FRand()<.26+.47*Cluster?3:2;
            else if(Roll>.43+.19*Bank && ShoalArt::PatchCount(Zone)>4)Species=4;
            else Species=Draw.FRand()>.89-.57*Cluster?1:0;
            if(Species>=ShoalArt::PatchCount(Zone))continue;
            const double Spin=Draw.FRand()*UE_DOUBLE_TWO_PI;
            FQuat Turn(V::UpVector,Zone==5?NightNature::Leeward(P,Spin):Spin);
            const double Size=Draw.FRandRange(.59f,1.4f)*(.79+.29*Bank+.18*Pocket)*(.64+.36*Slender);
            const V Scale(Size,Size*(.77+.51*Draw.FRand()),Size*(.68+.51*Draw.FRand()+.14*Bank));
            Turn=FQuat::FindBetweenNormals(V::UpVector,Up)*Turn;
            // The painted road field is coarse enough to let a tuft through the asphalt. This
            // comes after every draw, so no other tuft in the bed moves.
            if(NightDrifts::Depth(X,Y)>5. || NightReach::Paved(P)>.5f || Floors.ContainsByPredicate([&](const auto& T){return T.Covers(Base);}))continue;
            Shapes[Zone][Species].Emplace(Turn,Base-V(0,0,.52),Scale);
        }
        for(int R=0;R<8;++R)for(int K=0;K<5;++K)
        {
            auto& Group=Shapes[R][K];
            if(Group.IsEmpty())continue;
            UStaticMesh* Plant=Meshes[R][K].Get();
            if(!Plant)
            {
                Plant=NightNature::Read(NightNature::Asset(NightNature::EFamily::Groundcover,R,K));
                Meshes[R][K]=Plant;
            }
            if(!Plant){Group.Reset();continue;}
            if(J>=Bed.Sprigs.Num())Bed.Sprigs.AddDefaulted();
            auto& Old=Bed.Sprigs[J++];
            Instance* Batch=Old.Get();
            if(!Batch)
            {
                Batch=NewObject<Instance>(&Island,NAME_None,RF_Transient);
                NightNature::Settings(*Batch,*Island.Landscape,Plant,6710);
                Batch->SetCastShadow(false);
                Batch->SetMobility(EComponentMobility::Movable);
                Batch->RegisterComponent();
                Old=Batch;
            }
            else if(Batch->GetStaticMesh()!=Plant)Batch->SetStaticMesh(Plant);
            if(!Breeze.IsValid())Breeze=Batch->CreateDynamicMaterialInstance(0);
            if(Breeze.IsValid() && Batch->GetMaterial(0)!=Breeze.Get())Batch->SetMaterial(0,Breeze.Get());
            Batch->AddInstances(Group,false,false,false);
            Group.Reset();
        }
    }

    TArray<FIntPoint,TInlineAllocator<Side*Side>> Pending;
    void Tick(ANightIsland& Island,V Camera,bool Stream)
    {
        NIGHT_TIMED_SCOPE(Grass);
#if !UE_BUILD_SHIPPING
        static const bool Serial=FParse::Param(FCommandLine::Get(),TEXT("NightSerialGrass"));
        if(Serial)Stream=false;
#endif
        // Drop height leaves enough lead time to fill the ring before
        // the first visible blade. On foot the new outer row is also
        // beyond the fade distance, even with boost held on pavement.
        if(Camera.Z-Island.Height(Camera.X,Camera.Y)>(Stream?11100.:7710.))return;
        const FIntPoint Tile(FMath::FloorToInt(Camera.X/Span),FMath::FloorToInt(Camera.Y/Span));
        Survey(Island);
        if(Tile!=Center)
        {
            Center=Tile;
            Pending.Reset();
            for(int J=-Side/2;J<=Side/2;++J)for(int I=-Side/2;I<=Side/2;++I)
            {
                const FIntPoint At=Tile+FIntPoint(I,J);
                if(Beds[Wrap(At.X)+Side*Wrap(At.Y)].Location!=At)Pending.Add(At);
            }
            const XY Eye=XY(Camera)/Span-XY(.5);
            Pending.Sort([Eye](FIntPoint A,FIntPoint B)
            {
                return (XY(A)-Eye).SizeSquared()>(XY(B)-Eye).SizeSquared();
            });
        }
        if(Pending.IsEmpty())return;
        // Explicit art surveys need every tile in the requested frame.
        // Live cameras can spread the same deterministic work over time.
        const double End=FPlatformTime::Seconds()+.00115;
        int Count=0;
        while(!Pending.IsEmpty())
        {
            Scatter(Island,Pending.Pop(EAllowShrinking::No));
            if(Stream && (++Count>=3 || FPlatformTime::Seconds()>=End))break;
        }
    }

    // Debris is all that ever wears the bark of a tree without being an instance.
    // An invisible speck of it stays ahead of the camera for the first frames of
    // the open island, or the first tree to come down would wait for its shaders
    // in the middle of a fight.
    static constexpr int Overture=90;
    int Frame=0;
    TWeakObjectPtr<UProceduralMeshComponent> Speck;
    void Rehearse(ANightIsland& Island,V Spot)
    {
        if(Frame>Overture || !FApp::CanEverRender())return;
        if(Frame++==0)
        {
            const UStaticMesh* Tree=NightNature::Read(NightNature::Asset(NightNature::EFamily::Canopy,0,0));
            if(Tree)Speck=ShoalArt::FFelling::Rehearse(*Island.Landscape,*Tree,Spot);
        }
        auto* Drawn=Speck.Get();
        if(!Drawn)return;
        if(Frame>Overture)Drawn->DestroyComponent();
        else Drawn->SetWorldLocation(Spot);
    }
};

void ANightIsland::PreparePractice(int Fort)
{
    PracticeGrass.Reset();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSerialGrass")))return;
#endif
    // Practice begins at ground level. Prepare the first candidate used
    // by Visit during the countdown. The real camera still owns the ring
    // as soon as the player spawns, including alternate safe starts.
    for(const auto& Site:NightReach::Lots())if(Site.Kind==40+Fort)
    {
        const FVector2D Foot=FVector2D(Site.Origin)+FVector2D(FMath::Cos(Site.Yaw),FMath::Sin(Site.Yaw))*(Site.Radius+445.);
        PracticeGrass=At(Foot.X,Foot.Y);
        break;
    }
}

void ANightIsland::Garden(float Dt)
{
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer)return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return;
    const auto* Camera=PC->PlayerCameraManager.Get();
    const FVector Eye=Camera->GetCameraLocation();
    if(Open)
    {
        PlantNear(Eye,Camera->GetCameraRotation().Vector(),Dt,true);
        if(const auto* State=GetWorld()->GetGameState<ANightState>())Orchard.Tend(*this,*State,Eye,Dt);
    }
    else AirborneLeaves.Step(GetRootComponent(),Eye,FVector::ForwardVector,GetWorld()->GetTimeSeconds(),Dt,false);
}

void ANightIsland::PlantNear(FVector Camera,FVector Look,float Dt,bool Stream)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    const auto& Video=FNightVideo::ForController(PC);
    if(Video.LampGlow)LightNear(Camera,Look,Dt);
    else if(!Spill.IsEmpty())Douse();
    const auto* Rider=PC && Video.SpeedTrails?Cast<ANightFighter>(PC->GetViewTarget()):nullptr;
    const FVector Travel=Rider?NightWind::Travel(*Rider):FVector::ZeroVector;
    AirborneLeaves.Step(GetRootComponent(),Camera,Look,GetWorld()->GetTimeSeconds(),Dt,true,Video.Flecks,Travel);
    if(!Meadow)Meadow=MakeShared<FNightMeadow>();
    Meadow->Tick(*this,Stream && PracticeGrass.IsSet()?PracticeGrass.GetValue():Camera,Stream);
    NightUpdateScarps(Meadow->Faces,*this,Camera,Stream);
    Meadow->Brush(PC,Dt);
    Meadow->Rehearse(*this,Camera+Look*300.);
}
