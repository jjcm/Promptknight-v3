#include "NightSquall.h"
#include "NightWeather.h"
#include "NightPilot.h"
#include "NightFighter.h"
#include "NightBook.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "ReefGeometry.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/HitResult.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "TextureResource.h"

namespace SquallArt
{
    // The trade wind that already carries the leaves and petals. Rain leans this far along it for
    // each centimetre it falls. The lean never changes, because the map of roofs is drawn along
    // it. Gusts change how much rain there is and how fast the air moves instead.
    static const FVector2D Trade(.909,.417);
    static const FVector2D Slant=Trade*.34;
    // Rain repeats beyond this volume, which follows the camera. With the lean it stays just
    // inside the window of roofs.
    static const FVector Volume(2500.,2500.,1800.);
    // The volume sits ahead of the camera, where most of it can be seen.
    constexpr double Lead=480.;
    constexpr double FallSpeed=2400.;
    // Marks rest this far apart so that a vertex position survives the camera's own offset with
    // its digits intact. Squall.ush divides by the same number.
    constexpr double Rest=16384.;
    constexpr int Threads=5200,Splashes=420,Hits=36,Strokes=12,Joints=16;

    /** Strips of corners that all rest at one point. The material reads the point as three random numbers. */
    struct FSheaf
    {
        TArray<FVector> Seat,Up;
        TArray<FVector2D> Corner,Chart,Dice;
        TArray<int32> Faces;

        void Add(int Kind,double Lot,FVector Spot,FVector2D Roll,int Rows=1)
        {
            const int K=Seat.Num();
            for(int J=0;J<=Rows;++J)for(double Hand:{-1.,1.})
            {
                Seat.Add(Spot*Rest);
                Up.Add(FVector::UpVector);
                Corner.Emplace(Hand,double(J)/Rows);
                Chart.Emplace(double(Kind),Lot);
                Dice.Add(Roll);
            }
            for(int J=0;J<Rows;++J)
            {
                const int A=K+2*J;
                Faces.Append({A,A+1,A+2,A+2,A+1,A+3});
            }
        }
    };

    static void Sow(FSheaf& Sheaf)
    {
        FRandomStream Rng(51749);
        auto Roll=[&]
        {
            const double A=Rng.FRand(),B=Rng.FRand();
            return FVector2D(A,B);
        };
        auto Spot=[&]
        {
            const double A=Rng.FRand(),B=Rng.FRand(),D=Rng.FRand();
            return FVector(A,B,D);
        };
        for(int I=0;I<Threads;++I)
        {
            // Evenly spread however many are showing, then shaken so that no rows line up.
            const FVector Shake=(Spot()-FVector(.5))*.05;
            const FVector At(FMath::Frac(.5+.819172513*I+Shake.X),FMath::Frac(.5+.671043607*I+Shake.Y),
                             FMath::Frac(.5+.549700478*I+Shake.Z));
            Sheaf.Add(0,(I+.5)/Threads,At,Roll());
        }
        for(int I=0;I<Splashes;++I)
        {
            // A ripple and the crown over it share a place and a clock.
            const FVector At=Spot();
            const FVector2D Pair=Roll();
            Sheaf.Add(1,(I+.5)/Splashes,At,Pair);
            Sheaf.Add(2,(I+.5)/Splashes,At,Pair);
        }
        for(int I=0;I<Hits;++I)Sheaf.Add(3,(I+.5)/Hits,Spot(),Roll());
        for(int I=0;I<Strokes;++I)Sheaf.Add(4,(I+.5)/Strokes,Spot(),Roll(),Joints);
    }

    static void Tell(UMaterialInstanceDynamic& Style,const TCHAR* Name,double X,double Y,double Z,double W)
    {
        Style.SetVectorParameterValue(Name,FLinearColor(float(X),float(Y),float(Z),float(W)));
    }
}

/**
 * Where rain first lands, in a 32 m window that follows the camera. Everything on one line of falling
 * rain shares a key: its place plus the lean times its height. One height for each key is then
 * enough to say what is wet, what is sheltered and where a splash belongs. A texel holds the
 * height in 16 bits and the tilt of the surface. The window wraps, so moving costs only new cells.
 */
struct UNightSquall::FCanopy
{
    static constexpr int Side=64;
    static constexpr double Cell=50.;
    // From under the lagoon to over the tallest spire. The last step is kept for cells not yet read.
    static constexpr double Low=-400.,Step=24400./65535.;
    static constexpr double Water=-2.;
    static constexpr double Headroom=5200.;
    // Traces in one frame for new cells, and for a second look at the near ones.
    static constexpr int Fill=72,Again=24,Close=2048;

    FCanopy()
    {
        Ways.Reserve(Side*Side);
        for(int X=-Side/2;X<Side/2;++X)
            for(int Y=-Side/2;Y<Side/2;++Y)Ways.Emplace(X,Y);
        // Nearest first, measured to the middle of a cell.
        Ways.Sort([](const FIntPoint& A,const FIntPoint& B)
        {
            const int First=A.X*(A.X+1)+A.Y*(A.Y+1),Second=B.X*(B.X+1)+B.Y*(B.Y+1);
            if(First!=Second)return First<Second;
            return A.X!=B.X?A.X<B.X:A.Y<B.Y;
        });
        Held.Init(Nowhere,Side*Side);
        Texels.Init(Unread,Side*Side);
    }

    /** Reads cells that have come into the window, then goes over known ones so a broken roof lets the rain in. */
    void Survey(const UWorld& World,FVector Centre)
    {
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightSquall),false);
        const FIntPoint Home=Locate(Centre);
        const double Top=Centre.Z+Headroom;
        int Rays=Fill;
        for(const FIntPoint& Way:Ways)
        {
            const FIntPoint Where=Home+Way;
            const int K=Slot(Where);
            if(Held[K]==Where)continue;
            // Never leave the height of some other place here. Dry is the safe answer.
            const bool Now=Rays>0;
            Held[K]=Now?Where:Nowhere;
            Write(K,Now?Probe(World,Query,Where,Top):Unread);
            if(Now)--Rays;
        }
        for(int J=FMath::Min(Rays,int(Again));J>0;--J)
        {
            Sweep=(Sweep+1)%Close;
            const FIntPoint Where=Home+Ways[Sweep];
            Write(Slot(Where),Probe(World,Query,Where,Top));
        }
    }

    /** How much of the sky over a point lets rain through, from none to one. Unread cells count as covered. */
    float Open(FVector Spot) const
    {
        const FIntPoint Home=Locate(Spot);
        int Clear=0;
        for(int X=-1;X<=1;++X)
            for(int Y=-1;Y<=1;++Y)
            {
                const FIntPoint Where=Home+FIntPoint(X,Y);
                const int K=Slot(Where);
                const FColor& Found=Texels[K];
                if(Held[K]==Where && Spot.Z>Low+Step*(256*int(Found.R)+int(Found.G))-30.)++Clear;
            }
        return Clear/9.f;
    }

    UTexture2D* Print() const
    {
        constexpr int64 Bytes=int64(Side)*Side*4;
        auto* Plate=new FTexturePlatformData();
        Plate->SizeX=Side;
        Plate->SizeY=Side;
        Plate->SetNumSlices(1);
        Plate->PixelFormat=PF_B8G8R8A8;
        auto* Mip=new FTexture2DMipMap(Side,Side,1);
        Plate->Mips.Add(Mip);
        Mip->BulkData.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(Mip->BulkData.Realloc(Bytes),Texels.GetData(),Bytes);
        Mip->BulkData.Unlock();
        auto* Image=NewObject<UTexture2D>(GetTransientPackage(),NAME_None,RF_Transient);
        Image->SetPlatformData(Plate);
        Image->bNotOfflineProcessed=true;
        Image->SRGB=false;
        Image->NeverStream=true;
        Image->Filter=TF_Nearest;
        Image->AddressX=TA_Wrap;
        Image->AddressY=TA_Wrap;
        Image->UpdateResource();
        return Image;
    }

    void Upload(UTexture2D& Image)
    {
        if(!Dirty || !Image.GetResource())return;
        Dirty=false;
        // The render thread reads this copy later, then frees it.
        auto* Copy=new TArray<FColor>(Texels);
        auto* Region=new FUpdateTextureRegion2D(0,0,0,0,Side,Side);
        Image.UpdateTextureRegions(0,1,Region,uint32(Side*4),4u,reinterpret_cast<uint8*>(Copy->GetData()),
            [Copy](uint8*,const FUpdateTextureRegion2D* Done)
            {
                delete Done;
                delete Copy;
            });
    }

private:
    const FIntPoint Nowhere=FIntPoint(MIN_int32,MIN_int32);
    const FColor Unread=FColor(255,255,128,128);
    TArray<FIntPoint> Ways,Held;
    TArray<FColor> Texels;
    int Sweep=0;
    bool Dirty=false;

    static FIntPoint Locate(FVector Spot)
    {
        return FIntPoint(FMath::FloorToInt32((Spot.X+SquallArt::Slant.X*Spot.Z)/Cell),
                         FMath::FloorToInt32((Spot.Y+SquallArt::Slant.Y*Spot.Z)/Cell));
    }
    static int Slot(FIntPoint Where){return (Where.Y&(Side-1))*Side+(Where.X&(Side-1));}

    void Write(int K,FColor Found)
    {
        if(Texels[K]==Found)return;
        Texels[K]=Found;
        Dirty=true;
    }

    /** Follows one line of rain down to the first solid thing or the surface of the lagoon. */
    static FColor Probe(const UWorld& World,const FCollisionQueryParams& Query,FIntPoint Where,double Top)
    {
        const FVector2D Key((Where.X+.5)*Cell,(Where.Y+.5)*Cell);
        auto Along=[&](double Z){return FVector(Key-SquallArt::Slant*Z,Z);};
        double Height=Water;
        FVector Face=FVector::UpVector;
        FHitResult Hit;
        if(World.LineTraceSingleByObjectType(Hit,Along(Top),Along(Water-8.),FCollisionObjectQueryParams(ECC_WorldStatic),Query) &&
           Hit.ImpactPoint.Z>Water)
        {
            Height=Hit.ImpactPoint.Z;
            Face=Hit.ImpactNormal;
        }
        const int Rise=FMath::Clamp(FMath::RoundToInt32((Height-Low)/Step),0,65534);
        auto Pack=[](double Value){return uint8(FMath::Clamp(FMath::RoundToInt32(127.5*Value+127.5),0,255));};
        return FColor(uint8(Rise>>8),uint8(Rise&255),Pack(Face.X),Pack(Face.Y));
    }
};

/** Brings the three materials in while the player is still in the lobby. */
bool UNightSquall::Fetch()
{
    if(Absent)return false;
    if(!Warmup)
    {
#if !UE_BUILD_SHIPPING
        // The same match without weather, for comparison.
        if(FParse::Param(FCommandLine::Get(),TEXT("NightNoSquall")))
        {
            Absent=true;
            return false;
        }
#endif
        TArray<FSoftObjectPath> Paths;
        for(const TCHAR* Key:{TEXT("SquallRain"),TEXT("SquallVeil"),TEXT("SquallLens")})
        {
            const FString Package=FString::Printf(TEXT("/Game/Reef/M_%s"),Key);
            if(!FPackageName::DoesPackageExist(Package))
            {
                UE_LOG(LogTemp,Display,TEXT("Night squall is off until %s is baked"),*Package);
                Absent=true;
                return false;
            }
            Paths.Emplace(FString::Printf(TEXT("%s.M_%s"),*Package,Key));
        }
        Warmup=UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
    }
    return Warmup && Warmup->HasLoadCompleted();
}

bool UNightSquall::Raise()
{
    auto* Holder=GetWorld()->SpawnActor<AActor>();
    if(!Holder)return false;
    auto* Root=NewObject<USceneComponent>(Holder,NAME_None,RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    auto Sheet=[Root](int Order)
    {
        auto* Mesh=Reef::Make<UProceduralMeshComponent>(Root);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCastShadow(false);
        Mesh->bUseAsOccluder=false;
        Mesh->SetTranslucentSortPriority(Order);
        Mesh->SetVisibility(false);
        // The materials carry these meshes to the camera, so the bounds they are built with mean
        // nothing. A hidden triangle across the whole map keeps them from being culled.
        Reef::FReefMesh Shoal;
        for(FVector Edge:{FVector(-200000.,-200000.,-2000.),FVector(200000.,200000.,60000.),FVector(-200000.,200000.,-2000.)})
            Shoal.Vertex(Edge,FVector::UpVector,Reef::FPaint(0xffffff));
        Shoal.Tri(0,1,2);
        Shoal.Section(Mesh,1,TEXT("Glass"));
        Mesh->SetMeshSectionVisible(1,false);
        return Mesh;
    };

    // The tide wall sorts at -2. Air goes under it, so the wall is as bright from out here as from inside.
    Mist=Sheet(-3);
    Reef::FReefMesh Shell;
    Shell.Box(FVector::ZeroVector,FVector(300.),Reef::FPaint(0xffffff));
    Shell.Section(Mist,0,TEXT("SquallVeil"));
    AirStyle=Mist->CreateDynamicMaterialInstance(0);

    Marks=Sheet(2);
    SquallArt::FSheaf Sheaf;
    SquallArt::Sow(Sheaf);
    Marks->CreateMeshSection_LinearColor(0,Sheaf.Seat,Sheaf.Faces,Sheaf.Up,Sheaf.Corner,Sheaf.Chart,Sheaf.Dice,{},{},{},false,false);
    Marks->SetMaterial(0,Reef::Material(TEXT("SquallRain")));
    RainStyle=Marks->CreateDynamicMaterialInstance(0);

    if(auto* Base=Reef::Material(TEXT("SquallLens")))LensStyle=UMaterialInstanceDynamic::Create(Base,this);
    if(!AirStyle || !RainStyle || !LensStyle)
    {
        UE_LOG(LogTemp,Warning,TEXT("Night squall could not open its materials"));
        Absent=true;
        Holder->Destroy();
        return false;
    }
    Glass=Reef::Make<UPostProcessComponent>(Root);
    Glass->bUnbound=true;
    Glass->bEnabled=false;
    Glass->AddOrUpdateBlendable(LensStyle.Get(),1.f);

    Canopy=MakePimpl<FCanopy>();
    Roofs=Canopy->Print();
    RainStyle->SetTextureParameterValue(TEXT("Cover"),Roofs);
    SquallArt::Tell(*RainStyle,TEXT("Box"),SquallArt::Volume.X,SquallArt::Volume.Y,SquallArt::Volume.Z,0.);
    SquallArt::Tell(*RainStyle,TEXT("Grid"),FCanopy::Cell,FCanopy::Side,FCanopy::Low,FCanopy::Step);
    Weather=Holder;
    return true;
}

void UNightSquall::Show(bool Raining,bool Hazy,bool Wet)
{
    if(!IsValid(Weather))return;
#if !UE_BUILD_SHIPPING
    // Isolate the three passes when comparing a cut across the safe radius.
    const auto* Cmd=FCommandLine::Get();
    Raining=Raining && !FParse::Param(Cmd,TEXT("NightDrySky"));
    Hazy=Hazy && !FParse::Param(Cmd,TEXT("NightDryAir"));
    Wet=Wet && !FParse::Param(Cmd,TEXT("NightDryLens"));
#endif
    Marks->SetVisibility(Raining);
    Mist->SetVisibility(Hazy);
    Glass->bEnabled=Wet;
}

void UNightSquall::Mix(const ANightPilot& Pilot,const ANightState& Match,float Dt)
{
    Rain=0.f;
    UWorld* World=GetWorld();
    if(!Pilot.Book || !FApp::CanEverRender() || World->GetNetMode()==NM_DedicatedServer || !Fetch())return;
    const bool Boarding=Match.Phase==ENightPhase::Countdown;
    const bool Fighting=Match.Phase==ENightPhase::Battle;
    const bool Built=Match.Island && Match.Island->Ready();
    if(!IsValid(Weather) && (!Built || !(Boarding || Fighting) || !Raise()))return;
    if(Boarding)
    {
        // The first draw of a new material can stall a frame. Spend it behind the fly-in, where
        // every strength is still zero and nothing shows.
        const bool Opening=Rehearsals>0 && Built && Match.Island->Open;
        if(Opening)--Rehearsals;
        Show(Opening,Opening,Opening);
        Running=false;
        return;
    }
    const ANightFighter* Who=Pilot.Viewing();
    const APlayerCameraManager* Manager=Pilot.PlayerCameraManager;
    const bool Closing=Running && Match.Phase==ENightPhase::Results;
    if(!(Fighting || Closing) || !Built || !IsValid(Who) || !Manager)
    {
        Show(false,false,false);
        Running=false;
        return;
    }

    FNightCircle Zone=Match.Circle();
#if !UE_BUILD_SHIPPING
    // -NightSquall=12 opens the battle 12 m past the edge of a calm that stays put, so the storm can be
    // looked at without waiting for the tide. The wall and its damage still follow the real one.
    static const TOptional<float> Preview=[]
    {
        float Metres=0.f;
        return FParse::Value(FCommandLine::Get(),TEXT("NightSquall="),Metres)?TOptional<float>(Metres):TOptional<float>();
    }();
    if(Preview.IsSet())
    {
        if(!Running)Rehearsed=FVector2D(Who->GetActorLocation())-FVector2D(20000.+100.*Preview.GetValue(),0.);
        Zone.Center=Rehearsed;
        Zone.Radius=20000.f;
    }
#endif
    const FVector Eye=Manager->GetCameraLocation();
    const FRotator Look=Manager->GetCameraRotation();
    const bool Cut=!Running || FVector::DistSquared(Eye,LastEye)>FMath::Square(1200.);
    const double Span=FMath::Clamp(double(Dt),.0001,.1);
    auto Ease=[&](float& Value,double Goal,double Rate)
    {
        Value=Cut?float(Goal):FMath::Lerp(Value,float(Goal),float(1.-FMath::Exp(-Rate*Span)));
    };
    // Distance past the wall. Rain and air are fixed to the ground, so walking through it needs no
    // blend. Only the glass and the colour of the picture follow the camera, and they wait for
    // the player to be out there too.
    auto Past=[&](FVector Spot){return (FVector2D(Spot)-Zone.Center).Size()-double(Zone.Radius);};
    const double EyePast=Past(Eye),BodyPast=Past(Who->GetActorLocation());
    Ease(Presence,Fighting?1.:0.,4.);
    Ease(Grade,Presence*FMath::SmoothStep(-60.,620.,FMath::Min(EyePast,BodyPast+220.)),5.);
    // Regional squalls use their own palette. Keep the purple tide window,
    // lens distortion and damage grade exclusive to the storm boundary.
    const auto WeatherNow=NightWeather::At(World,Eye);
    const double Local=.75*Presence*WeatherNow.Cloud()*(1.-FMath::SmoothStep(-2300.,-500.,EyePast));
    const double Wall=Presence*FMath::SmoothStep(-2600.,-1300.,EyePast);
    const double Falling=FMath::Max(Wall,Local);
    const double Haze=Presence*FMath::SmoothStep(-5200.,-900.,EyePast)*FMath::Lerp(.6,1.,FMath::SmoothStep(-500.,500.,EyePast));
    Rush=Cut?FVector::ZeroVector:FMath::Lerp(Rush,((Eye-LastEye)/Span).GetClampedToMaxSize(1400.),1.-FMath::Exp(-9.*Span));
    LastEye=Eye;
    Running=true;
    // Keep the post-process inactive on the dry approach. Establish a
    // clear band at the boundary before any water reaches the lens.
    const float Lens=FMath::SmoothStep(.205f,.992f,Grade);
    const bool Hazy=Haze>.004,Wet=Lens>.004f;
#if !UE_BUILD_SHIPPING
    if(Preview.IsSet() && FParse::Param(FCommandLine::Get(),TEXT("NightWeatherLog")))
        UE_LOG(LogTemp,Display,TEXT("Weather %.3f %.3f %.4f %.4f %.4f %.4f"),
            EyePast,BodyPast,Grade,Lens,Sky,Soaked);
#endif
    Show(Falling>.004,Hazy,Wet);
    if(!Hazy && !Wet && Falling<=.004)return;

    const FVector Centre=Eye+FRotator(0.,Look.Yaw,0.).Vector()*SquallArt::Lead;
    if(EyePast>-3200. || Local>.001)
    {
        // Start before the wall is reached, so the roofs are known by the time rain needs them.
        Canopy->Survey(*World,Centre);
        Canopy->Upload(*Roofs);
    }
    const FVector Crown=Who->GetActorLocation()+FVector(0.,0.,Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const double Exposed=Canopy->Open(Eye);
    Ease(Sky,Exposed,Exposed>Sky?2.4:1.2);
    Ease(Soaked,BodyPast>60.?double(Canopy->Open(Crown)):0.,6.);
    Rain=Presence*float(FMath::SmoothStep(-210.,520.,BodyPast))*(.32f+.68f*Soaked);
    const FVector Right=Look.RotateVector(FVector::RightVector);
    Ease(Gale,FVector2D(Right)|SquallArt::Trade,1.6);

    int32 Wide=0,High=0;
    Pilot.GetViewportSize(Wide,High);
    if(Wide<=0 || High<=0)
    {
        Wide=1920;
        High=1080;
    }
    const double Aspect=double(Wide)/High;
    // Fighters keep the height of their view at any window shape. The angle is for a 16:9 frame.
    const double PixelAngle=2.*FMath::Tan(FMath::DegreesToRadians(.5*Manager->GetFOVAngle()))*9./(16.*High);
    const double Aim=FMath::Clamp(double(Who->LocalZoom),0.,1.);
    const bool Scoped=Who->Gun==NightRules::Sniper && Aim>.85;
    const double Calm=Scoped?.10:FMath::Lerp(.46,.26,Aim);
    const double Nearest=Scoped?420.:FMath::Lerp(70.,130.,Aim);
    // Later circles bring heavier weather.
    const double Thick=(.84+.03*Zone.Stage)*(.65+.35*Sky);

    using SquallArt::Tell;
    const bool Inside=Local>Wall;
    const float Powder=Inside?WeatherNow.Snow:0.f, Sand=Inside?WeatherNow.Dust:0.f;
    Tell(*RainStyle,TEXT("Ring"),Zone.Center.X,Zone.Center.Y,Inside?-5000.:Zone.Radius,Falling*FMath::Min(1.,.86+.02*Zone.Stage));
    Tell(*RainStyle,TEXT("Front"),Powder,Sand,Inside?.6:0.,WeatherNow.Gust);
    Tell(*AirStyle,TEXT("Ring"),Zone.Center.X,Zone.Center.Y,Zone.Radius,Haze);
    for(auto* Style:{RainStyle.Get(),AirStyle.Get()})
    {
        Tell(*Style,TEXT("Wind"),SquallArt::Slant.X,SquallArt::Slant.Y,SquallArt::FallSpeed,Thick);
        Tell(*Style,TEXT("Eye"),Aspect,PixelAngle,Calm,Nearest);
    }
    AirStyle->SetScalarParameterValue(TEXT("Open"),Sky);
    Tell(*RainStyle,TEXT("Heart"),Centre.X,Centre.Y,Centre.Z,0.);
    Tell(*RainStyle,TEXT("Rush"),.6*Rush.X,.6*Rush.Y,.6*Rush.Z,0.);
    // Too close to the lens, drops on the shoulders would only be in the way of the sights.
    Tell(*RainStyle,TEXT("Hero"),Crown.X,Crown.Y,Crown.Z,Soaked*(1.-FMath::SmoothStep(.4,.8,Aim)));
    for(int J=0;J<2;++J)
    {
        // Two speeds of rain. Wrap each axis here, in double, so that hours of falling lose nothing.
        Fallen[J]+=SquallArt::FallSpeed*(J?1.13:.9)*Span;
        const FVector2D Blown=SquallArt::Slant*Fallen[J];
        Tell(*RainStyle,J?TEXT("DriftB"):TEXT("DriftA"),FMath::Frac(Blown.X/SquallArt::Volume.X),
             FMath::Frac(Blown.Y/SquallArt::Volume.Y),FMath::Frac(-Fallen[J]/SquallArt::Volume.Z),0.);
    }
    // Aiming clears most of the water from the glass and a scope clears all of it. Players who
    // turned off camera shake get less of it as well, because it moves the picture.
    const double Drops=Scoped?0.:Sky*(1.-.65*Aim)*(Pilot.Book->Shake?1.:.4);
    Tell(*LensStyle,TEXT("Storm"),Lens*(.9+.014*Zone.Stage),Drops,Gale,Aspect);
}

void UNightSquall::Deinitialize()
{
    Warmup.Reset();
    Canopy.Reset();
    Weather=nullptr;
    Marks=nullptr;
    Mist=nullptr;
    Glass=nullptr;
    RainStyle=nullptr;
    AirStyle=nullptr;
    LensStyle=nullptr;
    Roofs=nullptr;
    Running=false;
    Super::Deinitialize();
}
