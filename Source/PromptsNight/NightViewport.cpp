#include "NightViewport.h"
#include "NightPilot.h"
#include "Engine/World.h"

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
