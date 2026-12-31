#pragma once
#include "CoreMinimal.h"

class ANightMode;

// The lower eight cable IDs share a number with a train station. Higher
// IDs identify fixed ledge-to-ledge rides. Both are replicated as cables.
namespace NightLines
{
    inline constexpr int Stations=8;
    inline constexpr double Jib=165.;
    inline const FName MastTag(TEXT("NightCableMast"));
    struct FRoute { int32 AX,AY,BX,BY,Deck; };
    inline constexpr FRoute Routes[]={
#include "NightMountainLines.inl"
    };
    inline constexpr int Count=UE_ARRAY_COUNT(Routes);
    inline constexpr int Total=Stations+Count;
    void Place(ANightMode& Host,int First=0,int Amount=Count);
}
