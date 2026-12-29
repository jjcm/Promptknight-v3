#pragma once
#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "NightViewport.generated.h"

UCLASS(Transient,Config=Engine)
class UNightViewport : public UGameViewportClient
{
    GENERATED_BODY()
public:
#if PLATFORM_LINUX
    virtual bool GetMousePosition(FVector2D& MousePosition) const override;
#endif
    virtual bool InputChar(FViewport* V,int32 ControllerId,TCHAR Ch) override;
    virtual void LostFocus(FViewport* V) override;
    virtual void ReceivedFocus(FViewport* V) override;
    virtual void Tick(float DeltaTime) override;
    virtual void DetachViewportClient() override;

private:
    void UpdateLobbyRate(bool Idle);
    TOptional<float> ForegroundRate;
};
