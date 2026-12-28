#pragma once
#include "CoreMinimal.h"

struct FNightLandscape;
class ANightIsland;
class USceneComponent;

namespace NightNature
{
    // Spruces have a long straight leader. The three stems of a birch
    // enclose a similar volume through their first fork. Leave bent pines
    // and broad spreading crowns clear above their lower trunk.
    constexpr double StemHalf(int Region,int Choice)
    {
        return Region==1 && Choice!=1 ? 313. : 194.;
    }
    constexpr double StemRoot=69.;

    enum class EFamily : uint8 {Canopy, Groundcover, Crag, Shrub};
    inline FString Asset(EFamily Family,int Region,int Choice)
    {
        const TCHAR* Label=Family==EFamily::Canopy?TEXT("Canopy"):Family==EFamily::Crag?TEXT("Crag"):
            Family==EFamily::Shrub?TEXT("Shrub"):TEXT("Groundcover");
        return FString::Printf(TEXT("SM_%s_%d_%d"),Label,Region,Choice);
    }
    inline FString Package(const FString& Name)
    {
        return TEXT("/Game/Archipelago/Copse/")+Name;
    }
    // Where the sea wind blows over a place, in radians. The brushwork of
    // Lawn.ush and the breeze in M_Wildwood follow the same field.
    double Lee(FVector2D P);
    // The heading a tree is drawn at, from its foot and the yaw of its proxy.
    // Most stand as the archive has them. Those the wind has shaped are combed
    // to leeward, and whatever takes the place of one must turn with it.
    double TreeYaw(int Region,int Choice,FVector2D Foot,double Yaw);
}

struct FNightEcology
{
    struct FGroup
    {
        FString Species;
        TArray<FTransform> Points;
        TArray<int> Panels;
        int Range=0;
        bool Tall=false;
    };
    TArray<FGroup> Groups;
    static void Prewarm();
    void Plant(FNightLandscape& Land);
    void Render(ANightIsland& Island,int Index) const;
};
