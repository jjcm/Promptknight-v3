#pragma once
#include "CoreMinimal.h"
class UWorld;
namespace NightChecks
{
    bool Enabled();
    bool Hammers(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates);
    bool Construction(UWorld* World);
    bool Garage(UWorld* World);
    bool Stunts(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates);
    bool Terraces(UWorld* World,const FString& Name);
    bool Traversal(UWorld* World);
    bool Chutes(UWorld* World,const FString& Report,TConstArrayView<float> Rates);
    bool Routes(UWorld* World);
    bool Escape(UWorld* World);
    bool Cloth(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates);
    bool Wings(UWorld* World,const TArray<FString>& Keys,const FString& Report);
    bool Trails(UWorld* World,const TArray<FString>& Keys,const FString& Report);
    bool Victory(UWorld* World,const TArray<FString>& Keys,const FString& Report);
    bool Views(UWorld* World,const TArray<FString>& Keys,const FString& Report);
    bool FireTest(UWorld* World,const TArray<FString>& Keys,const FString& Report);
    bool Surfaces(UWorld* World,const TArray<FString>& Keys);
    bool Balance(UWorld* World,const TArray<FString>& Keys,const FString& Report);
    bool Wardrobe(UWorld* World);
}
