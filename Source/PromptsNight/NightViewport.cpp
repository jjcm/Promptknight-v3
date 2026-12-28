#include "NightViewport.h"
#include "NightPilot.h"
#include "Engine/World.h"
#if PLATFORM_LINUX
#include "UnrealClient.h"

bool UNightViewport::GetMousePosition(FVector2D& MousePosition) const
{
    if(Super::GetMousePosition(MousePosition))return true;
    // Linux can deliver SDL pointer events without a physical mouse in sysfs.
    // Slate already converted those coordinates to local viewport pixels.
    if(!Viewport || !Viewport->IsForegroundWindow() || !Viewport->IsCursorVisible())return false;
    const auto* Player=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    if(!Player || !Player->ShouldShowMouseCursor())return false;
    FIntPoint Position;
    Viewport->GetMousePos(Position);
    const FIntPoint Size=Viewport->GetSizeXY();
    if(Position.X<0 || Position.Y<0 || Position.X>=Size.X || Position.Y>=Size.Y)return false;
    MousePosition=FVector2D(Position);
    return true;
}
#endif

bool UNightViewport::InputChar(FViewport* V,int32 ControllerId,TCHAR Ch)
{
    if(auto* W=GetWorld())
        if(auto* P=Cast<ANightPilot>(W->GetFirstPlayerController()))
            if(P->Text(Ch))return true;
    return Super::InputChar(V,ControllerId,Ch);
}
void UNightViewport::LostFocus(FViewport* V)
{
    Super::LostFocus(V);
    if(auto* W=GetWorld())
        if(auto* P=Cast<ANightPilot>(W->GetFirstPlayerController()))
            P->Blur();
}
