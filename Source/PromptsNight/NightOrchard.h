#pragma once
#include "CoreMinimal.h"

class ANightBuggy;
class ANightFighter;
class ANightIsland;
class ANightState;
class UProceduralMeshComponent;
struct FNightLandscape;
namespace Reef { struct FReefMesh; }

struct FNightFruit
{
    int32 Id=INDEX_NONE;
    uint8 Region=0;
    bool Blue=false;
    bool Full=false,Bounce=false;
    int Available=1;
    const TCHAR* Name() const;
    static constexpr int Gain=25,Bunch=3;
    // The sixteen kinds after armour identify the eight plants in both colours.
    static constexpr int FirstKind=8,Varieties=16;
    static constexpr int BounceKind=FirstKind+Varieties;
    // Keep existing four-bit receipts stable. The extra flag is outside the serial.
    static constexpr int BounceFlag=1<<30;
    int Part() const {return Bounce?3:Blue?2:1;}
    int Kind() const {return Bounce?BounceKind:FirstKind+Region*2+int(Blue);}
    static bool IsFruit(int Kind){return Kind>=FirstKind && Kind<=BounceKind;}
    static FNightFruit FromKind(int Kind);
    static FNightFruit FromToken(int32 Token){return FromKind(Token&BounceFlag?BounceKind:FirstKind+Token%Varieties);}
    static constexpr float Regrow=75.f;
    static FNightFruit Near(const ANightFighter& Fighter);
    static bool Eat(ANightFighter& Fighter,int32 Expected);
    static bool Stow(ANightFighter& Fighter,int32 Expected);
private:
    friend class ANightFighter;
    bool Restore(ANightFighter& Fighter) const;
    static bool Pick(ANightFighter& Fighter,int32 Expected,bool Save);
};

// One entry per planted cell. The server and clients build the same grid,
// then only fruit that's been picked needs to cross the network.
struct FNightOrchard
{
    static constexpr int Side=64;
    static constexpr double Spacing=6000.;
    struct FRoot
    {
        FTransform At=FTransform::Identity;
        int32 Id=INDEX_NONE;
        uint8 Region=0;
        bool Blue=false,Bounce=false;
        FVector Reach() const {return At.TransformPosition(FVector(0,0,84));}
    };
    TArray<FRoot> Beds;
    TArray<int32> Pots;
    void Sow(FNightLandscape& Site);
    void Tend(ANightIsland& Island,const ANightState& State,FVector Camera,float Dt);
    void Splash(ANightIsland& Island,int Panel) const;
    void DriveThrough(ANightState& State,ANightBuggy& Car,const FTransform& From,const FTransform& To,FVector Extent) const;
    static void Shine(UWorld& World,FVector Point,bool Blue,bool Pot,bool Bounce=false);
    static int Index(int X,int Y){return X<0 || Y<0 || X>=Side || Y>=Side?INDEX_NONE:X+Side*Y;}
    static int Bin(double X){return FMath::FloorToInt(X/Spacing)+Side/2;}
    int Remaining(const ANightState& State,int Index) const;
    bool Ripe(const ANightState& State,int Index) const {return Remaining(State,Index)>0;}
private:
    struct FDisplay
    {
        TWeakObjectPtr<UProceduralMeshComponent> Stem,Fruit;
        int Root=INDEX_NONE,Species=INDEX_NONE;
        bool Visible=false;
    };
    TArray<FDisplay> Pool;
    TSharedPtr<Reef::FReefMesh> Stock[8][4];
    FVector LastEye=FVector(0,0,-100000);
    float NextPass=0;
    int LastPicked=-1;
    int LastPulse=INDEX_NONE;
};
