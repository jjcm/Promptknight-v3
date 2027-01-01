#pragma once
#include "CoreMinimal.h"

class UWorld;
namespace Reef { struct FReefMesh; }
enum class ENightStrike : uint8;

// Local to the view. A launch and its unreliable landing can both arrive
// before the very first draw. Keep the fading end of the arc in that case.
struct FNightTracerFX
{
    void Launch(int Gun,int Tier,int Variant,FVector Start,FVector Aim,int Seed,float Cone=0.f,int Pellets=1);
    void Impact(FVector Point,FVector Normal,int Seed,ENightStrike Kind,bool Pellet=false);
    void Draw(UWorld& World,float Dt,Reef::FReefMesh& Film,Reef::FReefMesh& Fire);
    bool Live() const {return !Rounds.IsEmpty() || !Hits.IsEmpty();}
    void Reset(){Rounds.Reset();Hits.Reset();}
#if !UE_BUILD_SHIPPING
    static bool Check(UWorld& World);
#endif

private:
    struct FRound
    {
        FVector Start,End;
        double Duration,Trail,Weight,Age=0.,Fade=-1.;
        FLinearColor Edge;
        int Seed;
        bool Pellet=false;
        FVector Point(double Time) const;
    };
    struct FHit
    {
        FVector At,Normal;
        FLinearColor Dust;
        ENightStrike Kind;
        int Seed;
        double Age=0.,NextCheck=0.;
        bool Mark=true,Pellet=false;
    };
    static constexpr int Capacity=96;
    TArray<FRound> Rounds;
    TArray<FHit> Hits;
};
