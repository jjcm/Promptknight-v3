#pragma once
#include "NightVictory.h"

#include "CoreMinimal.h"
#include "NightSurface.h"
#include "NightView.h"
#include "NightBalance.h"
#include "NightHarness.h"
#include "NightSeatFit.h"
#include "NightStock.h"
#include "NightSwingHull.h"
#include "NightWing.h"
#include "NightGround.h"
#include "Subsystems/WorldSubsystem.h"
#include "Wardrobe.generated.h"

class UProceduralMeshComponent;
class USkeletalMesh;
class UMaterialInterface;

struct FNightFrame
{
    FVector3f Root = FVector3f::ZeroVector;
    TArray<FQuat4f> Rotations;
    FVector3f Prop = FVector3f::ZeroVector;
    FQuat4f PropRotation = FQuat4f::Identity;
    float PropScale = 1;
    // Normalized travel of the captive power cell and the slide.
    // For the hammer, X is displacement of the head along the shaft in cm.
    FVector2f Mechanism=FVector2f::ZeroVector;
    // Weighted lid closure and its contribution to facial performance.
    // Clips with no verified expression leave the close camera in control.
    FVector2f Shutter=FVector2f::ZeroVector;

    void Blend(const FNightFrame& Other, float Weight);
};

inline constexpr int32 NightMaxFeet=10;

struct FNightTrack
{
    float Duration = 1.f;
    float Stride = 0.f;
    int Weapon = -1;
    bool Loop = false;
    float MidStance[NightMaxFeet]={}, Duty[NightMaxFeet]={};
    TArray<FNightFrame> Frames;
    void Sample(float Phase, FNightFrame& Out) const;
};

// The solver keeps its own joint mask. Cosmetic bones added during
// finishing (fingers, sleeve roll, braids) remain part of the running rig.
struct FNightSwing
{
    static constexpr int VisualId=5;
    static constexpr float Seconds=.79f;
    static constexpr float Impact=26.f/60.f;
    struct FLink { int Bone; float Carry,Drive; };
    int Anchor=INDEX_NONE;
    TArray<FLink> Mask;
    struct FTake : FNightTrack
    {
        float Beat[61]={};
        void Pace();
        void Sample(float Phase,FNightFrame& Out) const;
    };
    TArray<FTake> Takes;
};

struct FNightSole
{
    int Bone=-1;
    TArray<FVector3f> Support;
};

/** Bind-space samples of the eye and the path shared by its two lids. */
struct FNightSocket
{
    static constexpr int Columns=49, Rows=25;
    float Width=0.f;
    FVector3f Forward=FVector3f::ForwardVector;
    struct FEdge
    {
        float Top=0,Bottom=0;
        FLinearColor Upper,Lower;
    };
    TArray<FEdge> Edges;
    TArray<FVector3f> Surface;
    TArray<uint8> Bones,Weight;
};
struct FNightEyes
{
    FLinearColor Iris,Sclera,Pattern;
    FNightSocket Socket[2];
    // Captured at 60 Hz. Closure, horizontal gaze and vertical gaze.
    TArray<FVector3f> Track;
    int Head=INDEX_NONE;
    bool Flexible=false;
    FVector3f Read(float Seconds) const;
};

struct FNightRig
{
    FString Id, Title, Kind, Source;
    FVector3f Dimensions;
    TArray<FName> Names;
    TArray<int32> Parents;
    TArray<FVector3f> Rest;
    float Dorsal=0;
    float GripSpan=0; // half the hand separation at a ledge, in cm
    int Arms[2]={0,7};
    TArray<FNightSole> Feet;
    FNightSurface Surface;
    // One original skinned vertex per plate, independent of the render remap.
    TArray<uint32> PlateAnchors;
    FNightBalance Balance;
    FNightSwing Swing;
    // Body-local departures from this actor's neutral plate, in film order.
    FNightTrack SkidTake,ClimbTake,SteerTake;
    FNightFraming Framing;
    FNightVictory Victory;
    FNightHarness Harness;
    FNightSeatFit Seat;
    FNightBelly Belly;
    FNightStock Stock;
    FNightSwingHull SwingHull;
    FNightRiser Riser;
    FNightWingRest WingRest;
    // Sparse skin samples relative to the head, for stock and optic clearance.
    TArray<FVector3f> Face;
    TSharedPtr<FNightEyes> Eyes;
    TArray<FVector3f> Equipment[5];
    TMap<FName, FNightTrack> Tracks;
    TWeakObjectPtr<USkeletalMesh> Skin;
    int Bone(FName Name) const { return Names.IndexOfByKey(Name); }
    TArray<int> HandLinks(int Side,int Palm) const
    {
        // A closed cuff has up to four direct bends. An open hand has
        // three local links per digit, with a root attached to the palm.
        TArray<int> Result;
        if(Palm<1)return Result;
        const TCHAR Mark=Side?'L':'R';
        auto Child=[&](const TCHAR* Prefix,int Index,int Parent)
        {
            const int J=Bone(FName(*FString::Printf(TEXT("%s%c%d"),Prefix,Mark,Index)));
            return Parent>0 && J>Parent && Parents.IsValidIndex(J) && Parents[J]==Parent?J:INDEX_NONE;
        };
        for(int I=0;I<5;++I)
        {
            const int Base=Child(TEXT("finger"),3*I,Palm);
            const int Mid=Child(TEXT("finger"),3*I+1,Base);
            const int End=Child(TEXT("finger"),3*I+2,Mid);
            if(End>0)Result.Append({Base,Mid,End});
        }
        if(Result.IsEmpty())for(int I=0;I<4;++I)
        {
            const int J=Child(TEXT("digit"),I,Palm);
            if(J>0)Result.Add(J);
        }
        return Result;
    }
    int Sleeve(int Side,int Station,int Elbow) const
    {
        const int J=Bone(FName(*FString::Printf(TEXT("roll%c%d"),Side?'L':'R',Station)));
        return Elbow>0 && J>Elbow && Parents.IsValidIndex(J) && Parents[J]==Elbow?J:INDEX_NONE;
    }
    const FNightTrack* Find(FName Key) const { return Tracks.Find(Key); }
    bool IsHuman() const { return Kind == TEXT("biped"); }
    bool IsRay() const { return Kind == TEXT("ray"); }
    bool IsHover() const { return Kind == TEXT("hover"); }
    bool IsSerpent() const { return Kind == TEXT("serpent"); }
    bool IsRigid() const { return IsHover() && Bone("motor")>0; }
    bool SideMount() const { return IsHover() || IsSerpent(); }
    float NaturalLift() const { return IsHover()?FMath::Clamp(38.f+(112.f-Dimensions.Z)*.25f,26.f,63.f):0.f; }
    bool IsCrawler() const { return Kind == TEXT("crawler"); }
    bool IsHound() const { return Kind == TEXT("quadruped"); }
    bool IsOctopus() const { return Kind == TEXT("radial"); }
    float FlightRoom() const
    {
        return IsRay()?7.f:Dimensions.Z*(IsOctopus()?.429f:IsHound()?.279f:IsCrawler()?.315f:.186f);
    }
};

struct FPropGeometry
{
    TArray<FVector> Positions, Normals;
    TArray<FVector3f> Hull;
    TArray<FVector2D> Surface,Plane,Height;
    TArray<FLinearColor> Colors;
    TArray<int32> Triangles;
    FVector Muzzle = FVector::ZeroVector;
};

struct FNightSample
{
    FString Id,Title,Form,Prompt;
};

/** Transient skin and gear cache shared by the rehearsal, lobby and match. */
UCLASS()
class UWardrobe : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    static const TArray<FNightSample>& Samples();
    static const TArray<FString>& Starters();
    static const TArray<FString>& HouseSkins();
    static bool HasPair(const FString& Id);
    static bool IsKey(const FString& Id);
    static FString PathFor(const FString& Id);
    static FString CustomRoot();
    static bool IsHouse(const FString& Id);
    static bool CheckPackage(const FString& Id, const TArray<uint8>& Data);
    TSharedPtr<FNightRig> Load(const FString& Id);
    int Prime(const TArray<FString>& Ids);
    TSharedPtr<FNightRig> Receive(const FString& Id,const FString& Package,bool& Waiting);
    bool Rejected(const FString& Id) const;
    void RefreshCustom(const FString& Id);
    bool Loaded(const FString& Id) const {return Rigs.Contains(Id);}
    void DressProp(UProceduralMeshComponent* Component,int Index,int Tier=0,int Model=0);
    UMaterialInterface* FinishFor(int Tier);
    FVector Muzzle(int Index) const;
    static FRotator CellRotation(int Family,int Model,double Lift);
    bool Articulated() const {return Arsenal.Num()==21;}
    void LoadArsenal();
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    bool Queue(class ANightFighter& Fighter,const struct FNightDrive& Pose,float Delta);

private:
    void FinishCast(UWorld* World,ELevelTick TickType,float Delta);
    TSharedPtr<struct FNightEnsemble> Ensemble;
    TMap<FString,TSharedPtr<FNightRig>> Rigs;
    TSharedPtr<struct FNightPreparation> Pending;
    UPROPERTY(Transient)
    TMap<FString,TObjectPtr<USkeletalMesh>> Skins;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInterface>> Coats;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Finishes;
    TConstArrayView<FPropGeometry> Arsenal;
};
