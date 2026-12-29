#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "NightHUD.generated.h"

class ANightPilot;
class ANightFighter;
struct FNightBox
{
    FVector2D Lo,Hi;
    FString Name;
    bool Contains(FVector2D Point) const { return Point.X>=Lo.X && Point.Y>=Lo.Y && Point.X<Hi.X && Point.Y<Hi.Y; }
};
UCLASS()
class ANightHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    FString Target(FVector2D ScreenPosition,FVector2D* Normalized=nullptr) const;
    FVector2D Size=FVector2D(1600,900);
    TArray<FNightBox> Buttons;
    int MapLabel=INDEX_NONE;
    FVector2D Mouse=FVector2D::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<ANightPilot> Pilot;
    UPROPERTY(Transient) TMap<FString,TObjectPtr<UTexture2D>> Textures;
    UTexture2D* Icon(const FString& Name);
    UTexture2D* Atlas();
    TSharedPtr<class FRenderCommandFence> FirstScene;
    uint64 LastDraw=MAX_uint64;
    int Presented=0;
    int ReadySlots=0;
    float Reveal=-1.f;
    float NextReading=-1.f;
    int RangeMetres=-1;
    TMap<int,TSharedPtr<const struct FCompositeFont>> Fonts;
    UPROPERTY(Transient) TObjectPtr<UFont> FontBridge;
};
