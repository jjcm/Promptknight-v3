#include "Performer.h"
#include "ReefGeometry.h"
#include "NightGround.h"
#include "Components/DecalComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

// Local occlusion for shaded ground and diffuse light. The sun shadow is
// separate. A decal projects onto real geometry, including the sloping lawn,
// so a foot at a ledge never leaves a floating patch over empty space.
void UPerformer::Shade(const FNightGround* Ground,float Altitude)
{
    if(!Skin || !Rig || !GetWorld() || !FApp::CanEverRender() || Space.IsEmpty())return;
#if !UE_BUILD_SHIPPING
    static const bool Off=FParse::Param(FCommandLine::Get(),TEXT("NightNoShade"));
    if(Off)return;
#endif
    using V=FVector;
    int Index=0;
    auto Hide=[&]()
    {
        for(;Index<Dabs.Num();++Index)
            if(auto* L=Dabs[Index].Get();L && L->IsVisible())L->SetVisibility(false);
    };
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const auto* View=PC?PC->PlayerCameraManager.Get():nullptr;
    const double Distance=View?V::Distance(GetComponentLocation(),View->GetCameraLocation()):0.;
    const double Gain=(1.-FMath::SmoothStep(2160.,3700.,Distance))*(1.-FMath::SmoothStep(6.f,162.f,Altitude));
    if(Gain<.015 || GetComponentScale().GetAbsMin()<.05f)
    {
        Hide();
        return;
    }
    auto Place=[&](V P,double Width,double Length,double Weight,V Axis,double FadeHeight)
    {
        FNightGround::FPatch Floor;
        if(Ground && !Ground->Sample(FVector3f(P),Floor))return;
        if(!Ground)Floor.Z=-Altitude;
        const double Gap=FMath::Max(0.,P.Z-Floor.Z);
        if(FadeHeight>0.)Weight*=1.-FMath::SmoothStep(.5,FadeHeight,Gap);
        Weight*=Gain;
        if(Weight<.015)return;
        if(Index>=Dabs.Num())Dabs.AddDefaulted();
        auto* Mark=Dabs[Index].Get();
        if(!Mark)
        {
            auto* Material=Reef::Material(TEXT("Contact"));
            if(!Material)return;
            Mark=NewObject<UDecalComponent>(GetOwner(),NAME_None,RF_Transient);
            Mark->SetupAttachment(this);
            Mark->SetMobility(EComponentMobility::Movable);
            Mark->DecalSize=V::OneVector;
            Mark->SetFadeScreenSize(.001f);
            Mark->SetDecalMaterial(UMaterialInstanceDynamic::Create(Material,Mark));
            Mark->RegisterComponent();
            Dabs[Index]=Mark;
        }
        ++Index;
        if(auto* Instance=Cast<UMaterialInstanceDynamic>(Mark->GetDecalMaterial()))
            Instance->SetScalarParameterValue(TEXT("Weight"),float(Weight));
        const double Feather=FadeHeight>0.?Gap*.27:Altitude*.137;
        P.Z=Floor.Z;
        const FQuat Q=FRotationMatrix::MakeFromXZ(-V(Floor.Up),Axis).ToQuat();
        const double Depth=FMath::Clamp(Length*.21,8.,26.);
        Mark->SetRelativeTransform(FTransform(Q,P,V(Depth,Width+Feather,Length+Feather)));
        if(!Mark->IsVisible())Mark->SetVisibility(true);
    };
    const auto& R=*Rig;
    const V Base=Space[0].GetLocation();
    const double Rise=FMath::Max(0.,Base.Z-double(R.Rest[0].Z));
    const double Factor=1.-FMath::SmoothStep(8.,149.,Rise);
    const double Span=FMath::Clamp((R.IsHuman()?R.Dimensions.Z*.29:R.Dimensions.Y*.38),24.,104.);
    const double Reach=FMath::Clamp((R.IsHuman()?R.Dimensions.Z*.253:R.Dimensions.X*.416),28.,107.);
    const float Dim=R.IsHover() || R.IsRay()?.273f:.347f;
    if(!R.IsSerpent())Place(Base,Span,Reach,Dim*Factor,V::ForwardVector,0.);
    if(Distance>1840. || Altitude>36.)
    {
        Hide();
        return;
    }
    // Evaluate the same support samples as the foot solver. A lifted
    // hind paw and a boot rolling onto its toe should cast different marks.
    for(auto& Sole:R.Feet)
    {
        const auto& T=Space[Sole.Bone];
        V Low(0,0,BIG_NUMBER);
        FBox Box(ForceInit);
        for(auto& Local:Sole.Support)
        {
            const V Sample=T.TransformPosition(V(Local));
            if(Sample.Z<Low.Z)Low=Sample;
            Box+=Sample;
        }
        if(!Box.IsValid)continue;
        V P=FMath::Lerp(Box.GetCenter(),Low,.27);
        P.Z=Low.Z;
        const double Radius=FMath::Clamp(Box.GetExtent().Size2D()*1.25+6.,11.,37.);
        Place(P,Radius*.77,Radius*1.29,.63,T.GetRotation().GetForwardVector(),17.);
    }
    if(!R.Belly.Probes.IsEmpty())
    {
        // Each tentacle has five stations. For each, find the lowest
        // skinned surface point with all four bone weights applied.
        V Contact[FNightBelly::Zones];
        for(auto& P:Contact)P=V(0,0,1.e5);
        for(auto& S:R.Belly.Probes)
        {
            if(S.Zone<=0 || S.Zone>=FNightBelly::Zones)continue;
            auto& W=R.Surface.Vertices[S.Vertex];
            V P=V::ZeroVector;
            for(int K=0;K<4;++K)if(W.Weight[K])
            {
                const int J=W.Joint[K];
                P+=Space[J].TransformPosition(V(W.Bind-R.Rest[J]))*W.Weight[K];
            }
            P/=255.;
            if(P.Z<Contact[S.Zone].Z)Contact[S.Zone]=P;
        }
        const bool Coil=R.IsSerpent();
        const double Size=FMath::Clamp(double(R.Dimensions.Z)/135.,.69,1.27);
        const int Count=Coil?13:40;
        for(int J=1;J<=Count;++J)
        {
            V P=Contact[J];
            if(P.Z>=80.)continue;
            V Dir=Coil?V::ForwardVector:P-Base;
            if(J<Count && (Coil || J%5) && Contact[J+1].Z<93.)Dir=Contact[J+1]-P;
            Dir.Z=0;
            if(Dir.SizeSquared()<1.)Dir=V::ForwardVector;
            const double Width=(Coil?FMath::Lerp(34.,17.,J/13.):20.)*Size;
            Place(P,Width,Width*1.5,Coil?.385:.408,Dir.GetSafeNormal(),17.);
        }
    }
    Hide();
}
