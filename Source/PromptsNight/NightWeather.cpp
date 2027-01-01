#include "NightWeather.h"
#include "NightVideo.h"
#include "ReefGeometry.h"
#include "NightAtlas.h"
#include "NightRules.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"
#include "Engine/Scene.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"

namespace NightWeather
{
// The lobby and island use the same environment map. Keep its filtered
// reflection and diffuse lighting in this world when the menu hides. A
// second SetCubemap would repeat the entire GPU filter and readback.
USkyLightComponent* SharedSkylight(UWorld* World)
{
    static const FName Tag(TEXT("ShoalsSkylight"));
    for(TActorIterator<ASkyLight> It(World);It;++It)
        if(It->ActorHasTag(Tag))return It->GetLightComponent();

    FActorSpawnParameters Params;
    Params.ObjectFlags|=RF_Transient;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Actor=World->SpawnActor<ASkyLight>(Params);
    if(!Actor)return nullptr;
    Actor->Tags.Add(Tag);
    auto* Sky=Actor->GetLightComponent();
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SourceType=SLS_SpecifiedCubemap;
    Sky->SetCubemap(LoadObject<UTextureCube>(nullptr,TEXT("/Game/Sky.Sky")));
    Sky->SetIntensity(LobbyIntensity);
    return Sky;
}

// Work in the existing tonemapper. Keep exposure and neutral whites close
// across the island. The atlas blends each region into its neighbours.
void Grade(FPostProcessSettings& FX,FVector Where,bool Enabled)
{
    FX.bOverride_ColorGain=FX.bOverride_ColorGamma=Enabled;
    FX.ColorGain=FX.ColorGamma=FVector4(1,1,1,1);
    if(!Enabled)return;
    const double Rise=Where.Z-NightReach::Height(Where.X,Where.Y);
    const double Amount=1.-FMath::SmoothStep(3400.,11500.,Rise);
    if(Amount<=0.)return;
    const auto Zone=NightReach::Climate(FVector2D(Where));
    struct FGrade {FVector Gain,Gamma;};
    static const FGrade Palette[]={
        {{ .028, .010,-.025},{-.009, .012, .002}}, // tea and jade
        {{-.039, .006, .061},{-.026, .006, .042}}, // blue snow shadows
        {{ .042,-.009, .032},{-.012, .023, .007}}, // rose over green
        {{ .062,-.013,-.034},{ .015,-.009,-.012}}, // red maple
        {{ .072, .012,-.070},{ .009, .001,-.018}}, // sun-baked sandstone
        {{ .050, .025,-.058},{ .007, .011,-.018}}, // wheat
        {{-.036, .043, .049},{-.020, .017, .021}}, // turquoise salt
        {{-.025,-.019, .068},{ .011,-.009, .048}}, // violet marsh
    };
    static_assert(UE_ARRAY_COUNT(Palette)==UE_ARRAY_COUNT(Zone.Weight));
    for(int I=0;I<UE_ARRAY_COUNT(Palette);++I)
    {
        const double W=Amount*Zone.Weight[I];
        FX.ColorGain+=FVector4(Palette[I].Gain*W,0.);
        FX.ColorGamma+=FVector4(Palette[I].Gamma*W,0.);
    }
}

FNightSky Sample(int32 Seed,float Seconds,FVector Where)
{
    FNightSky R;
    const auto Area=NightReach::Climate(FVector2D(Where));
    const double T=FMath::Max(double(Seconds),0.);
    const uint32 Key=uint32(Seed)*2654435761u;
    const double Start=(Key>>15)%11;
    // Most matches start in broad daylight. Keep colourful skies for the last duel
    // and soft moonlight bright enough to read a distant player without a name tag.
    const double Time=Start+T/1350.;
    const double Noon=FMath::Clamp(1.-FMath::Abs(Time-4.)*.20,0.,1.);
    R.Daylight=float(FMath::SmoothStep(-.7,1.2,Time)*(1.-FMath::SmoothStep(7.6,9.27,Time)));
    R.Gold=float(FMath::Clamp(1.-1.25*Noon,0.,1.))*R.Daylight;
    R.Elevation=FMath::Lerp(27.f,12.f+float(32.*Noon),R.Daylight);
    const FVector2D Axis=FVector2D(1.,.42).GetRotated(double(Key%360));
    const FVector2D Cross(-Axis.Y,Axis.X);
    const double U=(FVector2D(Where)|Axis)/50400.;
    const double V=(FVector2D(Where)|Cross)/49300.;
    const double Phase=(Key%29677)*.002;
    const double Front=.51*cos(2.38*U-.023*T+Phase+.77*sin(V+T*.012))+.32*sin(V*2.73+.015*T)+
                        .17*cos(4.*U+2.5*V+Phase-.012*T);
    const float Wet=float(FMath::SmoothStep(.22,.79,Front));
    R.Gust=float(FMath::Clamp(.22+.65*Wet+.12*sin(.99*U+.38*V+T*.49),0.,1.));
    R.Dust=(Area.Weight[4]+.72f*Area.Weight[6])*Wet;
    R.Snow=Area.Weight[1]*(.21f+.79f*Wet);
    R.Rain=Wet*FMath::Clamp(1.f-Area.Weight[4]-Area.Weight[6]-Area.Weight[1],0.f,1.f);
    R.Fog=FMath::Clamp(float(FMath::SmoothStep(.13,.85,cos(U*.7-V*.89+T*.013)))*(.27f+Area.Weight[7]*.46f)+
              float(FMath::SmoothStep(.0,1.6,2.1-Time))*.53f,0.f,1.f);
#if !UE_BUILD_SHIPPING
    // Reproduce the extremes in the island survey without touching gameplay.
    static const int32 Preview=[](){ int32 Code=0; FParse::Value(FCommandLine::Get(),TEXT("NightFront="),Code);return Code;}();
    if(Preview)
    {
        R=FNightSky{};
        if(Preview==2){R.Gold=1;R.Elevation=12;}
        if(Preview==3){R.Daylight=0;R.Elevation=27;}
        if(Preview==4)R.Rain=1;
        if(Preview==5)R.Snow=1;
        if(Preview==6)R.Dust=1;
        if(Preview==7)R.Fog=1;
        if(Preview==8 && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")))
        {
            R.Gold=float(FMath::SmoothStep(1.45,4.05,double(T)));
            R.Elevation=27.f-15.f*R.Gold;
        }
        R.Gust=.8f;
    }
#endif
    R.Thunder=FMath::SmoothStep(.47f,.94f,R.Rain);
    R.Mist=FMath::Clamp(R.Fog*.64f+R.Rain*.47f+R.Snow*.63f+R.Dust*.8f,0.f,1.f);
    // Each 680 m cell has a shared thunder source. Only brighten the local cloud deck.
    const int32 Beat=FMath::FloorToInt32(T/16.);
    FRandomStream Bolts(int32(Key+uint32(Beat)*36523u));
    const FVector2D Origin(FMath::GridSnap(Where.X,68000.),FMath::GridSnap(Where.Y,68000.));
    const double East=Bolts.FRandRange(-23500.f,23500.f);
    const FVector2D XY=Origin+FVector2D(East,Bolts.FRandRange(-23500.f,23500.f));
    R.Strike=FVector(XY,NightReach::Height(XY.X,XY.Y)+2100.);
    const double Age=T-16.*Beat-Bolts.FRandRange(2.5f,12.6f);
    R.Lightning=Age<0.?0.f:R.Thunder*float(FMath::Exp(-Age*4.1)*FMath::SmoothStep(0.,.12,Age));
    return R;
}

FNightSky At(const UWorld* World,FVector Where)
{
    const auto* State=World?World->GetGameState<ANightState>():nullptr;
    if(!State || (!State->OnIsland() && State->Phase!=ENightPhase::Countdown))return FNightSky{};
    return Sample(State->Seed,State->Phase==ENightPhase::Battle || State->Phase==ENightPhase::Results?
                  State->BattleSeconds():0.f,Where);
}
}

void FNightLightRig::SetCurrent(bool Enabled)
{
    if(Flowing==Enabled)return;
    Flowing=Enabled;
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Brook flow %d surfaces %d"),int(Enabled),Channels.Num());
#endif
    auto* Surface=Reef::Material(Flowing?TEXT("Brook"):TEXT("Lacquer"));
    for(auto& Mesh:Channels)
        if(Mesh.IsValid())Mesh->SetMaterial(0,Surface);
}

void FNightLightRig::Tick(const ANightState& State,float Dt)
{
    Next-=Dt;
    if(Next>0 || !Sun.IsValid() || !Skylight.IsValid() || !Fill.IsValid() || !Mist.IsValid())return;
    auto* PC=State.GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return;
    const auto& Video=FNightVideo::ForController(PC);
    SetCurrent(Video.Scenery);
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    const auto R=NightWeather::At(State.GetWorld(),Eye);
    Next=R.Thunder>.01f?.04f:.18f;
    using C=FLinearColor;
    const auto Fade=[](C A,C B,float W){return A+(B-A)*W;};
    const float Dark=1-R.Daylight;
    const float Veil=R.Cloud();
    LanternGain=1.f+.22f*R.Gold+.15f*Dark;
    Wind=R.Gust;
    Evening=FMath::Clamp(Dark+R.Gold,0.f,1.f);
    C Tint=Fade(C(1,.86,.70),C(1,.56,.27),R.Gold);
    Tint=Fade(Tint,C(.48,.63,1.),Dark);
    Tint=Fade(Tint,C(.70,.82,1.),R.Rain*.68f);
    Sun->SetWorldRotation(FRotator(-R.Elevation,141,0));
    Sun->SetLightColor(Tint,false);
    Sun->SetIntensity((5.6f-3.24f*Dark-1.06f*R.Gold)*(1.f-.56f*Veil)+R.Lightning*2.4f);
    Fill->SetIntensity(1.35f-.28f*Dark);
    Skylight->SetIntensity(.81f-.30f*Dark-.09f*Veil);
    Skylight->SetLightColor(Fade(C::White,C(.61,.75,1.),Dark));
    C Air=Fade(C(.355,.35,.62),C(.84,.43,.28),R.Gold);
    Air=Fade(Air,C(.077,.117,.31),Dark);
    Air=Fade(Air,C(.87,.448,.147),R.Dust*.69f);
    Air=Fade(Air,C(.58,.72,.88),R.Snow*.71f);
    Air=Fade(Air,C(.245,.334,.475),R.Rain*.63f);
    // Sample the painted climate and the terrain below the camera. A high
    // glider over the beach should never acquire a mountain's cloud bank.
    const auto Area=NightReach::Climate(FVector2D(Eye));
    const double Ground=NightReach::Height(Eye.X,Eye.Y);
    float Local=float(1.-FMath::SmoothStep(3300.,11500.,Eye.Z-Ground));
#if !UE_BUILD_SHIPPING
    static const bool Clear=FParse::Param(FCommandLine::Get(),TEXT("NightClearAir"));
    if(Clear)Local=0;
#endif
    const float Peak=float(FMath::SmoothStep(7900.,14000.,Ground));
    const float Ice=FMath::Max(Area.Weight[int(ENightRegion::Beacon)],Peak)*Local;
    const float Grove=Area.Weight[int(ENightRegion::Koi)]*(Local-Ice);
    const float Fen=Area.Weight[int(ENightRegion::Moon)]*(Local-Ice);
    const float Depth=Ice+.76f*Grove+.93f*Fen;
    const float Sunlight=R.Daylight*(1.f-.86f*Veil);
    const float Airlight=Depth*(1.f-.72f*R.Mist);
    const C Region=C(.59,.78,.97)*Ice+C(.47,.72,.61)*Grove+C(.55,.44,.76)*Fen;
    Air+=((Region-Air*(Ice+Grove+Fen))*(.75f-.43f*R.Gold)*Sunlight);
    Mist->SetFogInscatteringColor(Air*(1.+.68*R.Lightning));
    // Move some of the marsh and grove haze down to the waterline. Keep
    // the distant silhouette and weather cues even without the 3D pass.
    const float Low=(.0035f*Fen+.0012f*Grove)*(1.f-.72f*R.Mist)*(1.f+.25f*Dark);
    Mist->SetSecondFogDensity(Low);
    Mist->SetFogDensity(.0065f+.0125f*R.Mist+.012f*Airlight-.60f*Low);
    Mist->SetFogMaxOpacity(.48f+.29f*R.Mist+.20f*Airlight);
    Mist->SetStartDistance((5270.f-4060.f*R.Mist)*(1.f-.71f*Airlight));
    const bool Volume=Video.VolumeEnabled() && Depth>.025f;
    Mist->SetVolumetricFog(Volume);
    if(Volume)Mist->SetVolumetricFogExtinctionScale(1.2f*Depth);
    const float Rays=Video.Shafts?Sunlight*(.16f*Ice+.29f*Grove+.20f*Fen+.08f*Local*R.Gold):0.f;
    Sun->SetEnableLightShaftBloom(Rays>.01f);
    if(Rays>.01f)
    {
        Sun->SetBloomScale(Rays);
        Sun->SetBloomTint(Fade(C(1,.88,.65),C(1,.55,.25),R.Gold).ToFColor(true));
    }
    if(Sky.IsValid())
    {
        Sky->SetVectorParameterValue(TEXT("SunPath"),C(R.Daylight,R.Gold,Veil,R.Lightning));
        Sky->SetScalarParameterValue(TEXT("Orbit"),R.Elevation);
        Sky->SetVectorParameterValue(TEXT("Aerosol"),C(R.Dust,R.Snow,R.Fog,0.));
    }
    for(auto* Surface:{Water.Get(),Basins.Get()})if(Surface)
    {
        Surface->SetScalarParameterValue(TEXT("Gain"),1.025f-.57f*Dark-.20f*Veil+.3f*R.Lightning);
        Surface->SetVectorParameterValue(TEXT("SunPath"),C(R.Daylight,R.Gold,Veil,R.Lightning));
        Surface->SetScalarParameterValue(TEXT("Orbit"),R.Elevation);
    }
}
