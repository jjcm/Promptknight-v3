#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NightTransit.generated.h"

class USkeletalMesh;
struct FNightRig;

/** The network map is another copy of the same island. Only immutable art
 * survives the handoff. Actors, player skins, seats and results stay local
 * to their respective owners. Nothing here holds a reference to a world. */
UCLASS()
class UNightTransit final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static UNightTransit* For(UWorld* World);
    virtual void Deinitialize() override;

    TSharedPtr<struct FStreamableHandle> Environment;

    TMap<FString,TSharedPtr<FNightRig>> Rigs;
    UPROPERTY(Transient) TMap<FString,TObjectPtr<USkeletalMesh>> Skins;
};
