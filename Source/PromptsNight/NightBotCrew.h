#pragma once

#include "CoreMinimal.h"

class ANightMode;

namespace NightBots
{
    // Bot squads never occupy the human roster or borrow an account ID.
    // This runs once after every fighter has been staged, before the drop.
    void Form(ANightMode& Host);
    void IndexSignals(ANightMode& Host);

    // One event per match. Staging assigns the escort. Later calls only move
    // their posts. No replacements spawn when a guard is lost.
    void Escort(ANightMode& Host,FVector Wagon,FVector Forward,bool Active);
    void Disband(ANightMode& Host);
}
