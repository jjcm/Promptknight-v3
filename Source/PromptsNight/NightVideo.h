#pragma once
#include "CoreMinimal.h"

class APlayerController;
class UWorld;

// Pending choices live on the local controller. Only a confirmed picture
// changes GameUserSettings.ini, independently of the locker or network seat.
struct FNightDisplay
{
    int Mode=1,Rate=120,Scale=100,Quality=0;
    bool Sync=false,Counter=false;
    bool Volume=true,Shafts=true,LampGlow=true,Flecks=true;
    bool SpeedTrails=true,BiomeColor=true,Scenery=true,Tracks=true;
    bool VolumeEnabled() const {return Volume && Quality==0;}
    FIntPoint Size{1600,900};
    bool operator==(const FNightDisplay&)const=default;
};

struct FNightVideo
{
    FNightDisplay Current,Draft;
    FIntPoint Desktop;
    TArray<FIntPoint> Sizes;
    double Deadline=0.;
    bool Test=false;
    static const FNightDisplay& ForController(const APlayerController* Controller);
    void LoadCounter();
    int SampleRate(uint64 Frame,double Now);
    void Open(UWorld* World);
    void Pick(const FString& Tag);
    bool Try();
    void Keep();
    void Restore();
    int Seconds() const;
    bool Waiting() const {return Deadline>0.;}
    bool Changed() const {return Draft!=Current;}
    FString SizeLabel() const;
    static const TCHAR* ModeName(int Index);
    static const TCHAR* QualityName(int Index);
private:
    double SampleStart=-1.,LastTime=0.;
    uint64 SampleFirst=0,LastFrame=0;
    int Rate=0;
    static void ApplyQuality(int Quality);
    void Enumerate(bool Preserve);
    void Resize(const FNightDisplay& Value);
};
