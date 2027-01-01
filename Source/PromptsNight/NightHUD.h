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
// Retain exactly the projection the player saw. A moving player, a moving
// circle or several wheel ticks between frames must not offset the next ping.
struct FNightChartView
{
    FNightBox Frame{};
    FVector2D Eye=FVector2D::ZeroVector,PinnedEye=FVector2D::ZeroVector;
    double Span=0.,Pinned=0.;
    int Steps=0;
    bool Visible=false,Big=false,Planning=false;

    void Place(FVector2D Lo,FVector2D Hi,bool Large,bool Selecting,bool FreeMini,FVector2D& Center,double& Width);
    void Zoom(FVector2D At,int Wheel);
    bool CanPan() const;
    void Pan(FVector2D Delta);
    FVector2D Spot(FVector2D UV) const {return Eye+FVector2D(.5-UV.Y,UV.X-.5)*Span;}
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
    FNightChartView ChartView;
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
    TMap<int,TSharedPtr<const struct FCompositeFont>> Fonts;
    UPROPERTY(Transient) TObjectPtr<UFont> FontBridge;
};
