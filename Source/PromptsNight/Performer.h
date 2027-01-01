#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Wardrobe.h"
#include "NightAnimator.h"
#include "Performer.generated.h"

class ANightEvent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPoseableMeshComponent;
class UProceduralMeshComponent;

/** One physical skeleton serving both the turntable and the on-island actor.
 *  Coordinates are in cm from the floor, +X forward. */
UCLASS()
class UPerformer final : public USceneComponent
{
    GENERATED_BODY()
public:
    TSharedPtr<FNightRig> Rig;
    bool Dress(const FString& Id);
    void FrameForScope(bool Active);
#if !UE_BUILD_SHIPPING
    bool CheckScopeParts(bool Active) const;
#endif
    void ShowZones(bool Enabled);
    void Ward(FVector Point,float Progress,bool Broken,FVector Axis=FVector::UpVector,float Heat=0);
    void Shade(const FNightGround* Ground,float Altitude=0.f);
    void ShowGlider(bool Active,double Time,FVector Air,double Fold=0.);
    bool GliderVisible() const;
    void ShowTrolley(const ANightEvent* Line);
    void Pose(FName Clip,float Phase);
    void Rehearse(int Weapon,float Time,int Profile=0);
    void Drive(const FNightDrive& Driver,float Delta);
    FNightAnimator Motion;
    void Present(const FNightFrame& Frame,int Weapon,float Exchange=-1.f,const FNightDrive* Action=nullptr);
    FVector Muzzle() const;
    // Returns the center in actor space and vertical field size in cm.
    FVector Study(int Lens,double& Span) const;
    double FrameFill(FVector Eye,FRotator Look,double HalfWidth);
    float ScopeFov(FVector Eye,FRotator RotationOfView,float Scene,float Wide,float Progress);
    bool BelowLens(FVector Eye,FRotator RotationOfView);
    bool TraceBody(FVector Origin,FVector Direction,FNightContact& Hit);
    FVector CenterMass() const;
    FVector Center(FName Bone) const;
    TConstArrayView<FTransform> Skeleton() const { return Space; }
    bool JointTrail(int Joint,FName Take,float Seconds,float Cycle,TArray<FVector>& Path) const;
    int PropId() const { return Equipped; }
    int PropTier() const { return AppliedRank; }
    uint8 Ranks[5]={},Models[5]={};
    int PropModel() const {return AppliedModel;}
    const FNightFrame& CurrentPose() const { return Display; }

private:
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
    void FramePart(class UPrimitiveComponent* Piece) const;
    bool FramingScope=false;
    friend class UWardrobe;
    friend struct FNightBurst;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Barrier;
    void ApplyDrive(const FNightDrive& Driver,float Delta,int Weapon);
    UPROPERTY(Transient) TObjectPtr<UPoseableMeshComponent> Skin;
    UPROPERTY(Transient) TObjectPtr<class USkeletalMeshComponent> ScopeShadow;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RifleShadow;
    int ShadowModel=-1,ShadowRank=-1;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Prop;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Enamel;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Sweep;
    bool Projecting=false;
    void Unfold(float Phase,bool Changed);
    bool SmallMount=false;
    bool DistantMount() const;
    void Cradle(const FTransform& Held,bool Changed);
    void Yoke(const FTransform& Held,bool Changed);
    void Saddle(const FTransform& Held,bool Changed);
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Cell;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Slide;
    FVector CellRail=FVector::ZeroVector,SlideRail=FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Connector;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Assist;
    int AssistCount=0;
    bool WasDriving=false;
    void Grippers(const FNightDrive* Action);
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Trolley;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Slings;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Canopy;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Rigging;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Thruster;
    void FitThruster();
    void PerformThrust();
    FVector Nozzle=FVector::ZeroVector;
    float NozzleWidth=0,Thrust=0,Beat=0,Power=1;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Cornea;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Lids;
    void FitEyes();
    void PerformEyes();
    float LookTime=0.f,LastClose=-1.f;
    FVector3f Look=FVector3f::ZeroVector;
    TArray<FTransform> Space;
    bool PrepareSurface();
    FNightShape SurfacePose;
    bool RefreshSurface=true;
    FNightFrame Display;
    int AppliedRank=0,AppliedModel=0,AppliedUtility=INDEX_NONE;
    int PrimedWeapon=-1,PrimedRank=0,PrimedModel=0;
    void AssembleWeapon(int Weapon,int Rank,int Model);
    void SetWeaponSectionsVisible(bool Show);
    int Equipped=-1,RehearsalGun=-1,RehearsalProfile=-1;
    TArray<int8> RecordedEquipment;
    bool Zones=false;
    TArray<FNightFrame> Recorded;
    FNightAnimator Playback;
    TArray<TWeakObjectPtr<class UDecalComponent>> Dabs;
    FVector Barrel;
};
