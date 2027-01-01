#pragma once
#include "CoreMinimal.h"

class ANightFighter;
struct FNightHunt
{
    TArray<TSharedPtr<FNightHunt>> Sites;
    TSharedPtr<FNightHunt> Focus,Carrier;
    TWeakObjectPtr<class UProceduralMeshComponent> Exhaust,Wave;
    float Impact=-1;
    bool Paced=false,Mobile=false,Probe=false,Ordered=false;
    int Reached=0;
    TArray<TWeakObjectPtr<ANightFighter>> Crew;
    int Kind=0;
    bool Activated=false;
    float Flight=-1;
    bool Stealth() const {return Id==6 || Id==7;}
    TWeakObjectPtr<ANightFighter> Boss,Partner,Seeker;
    bool Squad=false,Audit=false;
    float Peak=0;
    int Id=0,Power=0,Frame=0,Shots=0;
    FString Name,Prize,Charm,Region,Action;
    float Age=0,Attack=2,MoveAt=2,Defeat=-1,Claim=-1,Still=0,Reveal=0,Pulse=0;
    FVector Home{},Drop{},Last{},Broadcast{};
    TArray<FVector> Echoes;
    bool Manual=false,Film=false;
};

#if !UE_BUILD_SHIPPING
void HuntStep(class ANightPilot& Pilot,ANightFighter& Player,class ANightMode& Mode,int Id,float Dt,
    TFunctionRef<void(const TCHAR*)> Capture,bool Field=false);
#endif
