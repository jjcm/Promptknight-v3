#include "NightHunt.h"
#include "NightFighter.h"

FNightGun ANightFighter::Profile(const FNightSlot& Slot) const
{
    auto G=NightRules::RankedGun(Slot.Type,Slot.Tier,Slot.Variant);
    switch(Slot.Signature)
    {
        case 1:G.Name=TEXT("Longleaf");G.Interval=.56f;G.Damage=56;G.Magazine=7;G.Tip=TEXT("Quick follow-up shots from a seven-round box.");break;
        case 2:G.Name=TEXT("Spur");G.Interval=.048f;G.Damage=12;G.Reload=1.2f;G.Tip=TEXT("High cadence with a fast reload.");break;
        case 3:G.Name=TEXT("Gatehouse");G.Pellets=12;G.Damage=11;G.Interval=1.25f;G.Spread*=.76f;G.Tip=TEXT("Tight twelve-pellet load. Slow action.");break;
        case 4:G.Name=TEXT("Broadside");G.Role=TEXT("Rocket launcher");G.Damage=88;G.Magazine=1;G.Reload=2.4f;G.Spread=.12f;G.Tip=TEXT("One rocket. Blast reaches 4.4 metres.");break;
        case 6:G.Name=TEXT("Sideband");G.Spread*=.64f;G.Reload=1.05f;G.Tip=TEXT("A tight pattern and short reload for tower defense.");break;
        case 7:G.Name=TEXT("Downlink");G.Kick*=.6f;G.Interval=.14f;G.Tip=TEXT("Low recoil for sustained fire across open ground.");break;
        case 5:G.Name=TEXT("Zenith");G.Spread*=.4f;G.Kick*=.5f;G.Interval=.145f;G.Tip=TEXT("Precision rifle with low recoil.");break;
    }
    return G;
}
