#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NightForge.generated.h"

class UNightBook;
UCLASS()
class UNightForge : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    static bool Local();
    bool Begin(UNightBook& Book,const FString& Text);
    void Update(UNightBook& Book,float Dt);
    void Dismiss(UNightBook& Book);
    bool Busy() const { return !Key.IsEmpty() && Error.IsEmpty(); }
    FString Key,Line,Error,Delivered,Stage,Art,PreviewVersion,Title;
    FString Estimate() const;
    void ReadProgress(const TSharedPtr<class FJsonObject>& Info,const FString& Directory);
#if !UE_BUILD_SHIPPING
    void Review(const FString& Directory);
#endif
    float Progress=0.f;
    float TimeLeft=0;
    int Done=0;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Preview;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Take;
    FString TakeName;
    int Camera=2;
    float TakeTime=0.f,SplitAt=.5f;
    bool TakePaused=false, Screening=false;
    int TakeRate=12;
    float Playback=1.f;
    int Frames() const { return TakeRate*5; }
    int Frame() const { return FMath::Clamp(int(TakeTime*TakeRate+.00001f),0,Frames()-1); }
    void Seek(int Index) { TakeTime=float(FMath::Clamp(Index,0,Frames()-1))/TakeRate; TakePaused=true; }
    bool Newer() const { return !Wanted.IsEmpty() && Current!=Wanted; }
    void RefreshTake() { Advance=true; NextClipCheck=0; }
    bool Pinned() const { return Take && (Screening || TakePaused) && !Advance; }
    void ShowTake(bool IsOpen,float Dt);

    // The studio can expose a rig before its clips are ready. Keep its
    // lifetime separate from the wardrobe and every selectable match skin.
    UPROPERTY(Transient) TObjectPtr<class USkeletalMesh> SampleMesh;
    TSharedPtr<struct FNightRig> SampleRig;
    bool Studying=false, Orbiting=false;
    int StudyStyle=0;
    float Turn=23.f,Elevation=8.f,Zoom=1.f;
    FBox Envelope=FBox(ForceInit);
    void ResetView();
    void LoadFitting();
private:
    void ClearProgress();
    FString SampleId,SampleFile,SampleStamp,AttemptedStamp,Current,Waiting,Wanted,RequestedPath,ShotLabel;
    float ShotSplit=.5f;
    bool Advance=false;
    double NextClipCheck=0;
    FProcHandle Handle;
    double NextPoll=0;
    double LastChange=0;
    int Attempt=0;
};
