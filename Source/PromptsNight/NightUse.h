#pragma once

#include "NightBuggy.h"
#include "NightEvents.h"
#include "NightAmbulance.h"
#include "NightChest.h"
#include "NightFighter.h"
#include "NightSupply.h"
#include "NightOrchard.h"

// The prompt and the authority resolve the same verb. Keep "open" on an
// unopened chest, but let the player collect loot at their feet without
// moving a parked car or shuffling through all four seats.
struct FNightUse
{
    ANightFighter* Patient=nullptr;
    ANightAmbulance* Van=nullptr;
    ANightChest* Chest=nullptr;
    ANightBuggy* Car=nullptr;
    ANightEvent* Action=nullptr;
    ANightSupply* Item=nullptr;
    FNightFruit Fruit;

    explicit FNightUse(const ANightFighter& Fighter,ANightSupply* Requested=nullptr)
    {
        if(Fighter.Downed)return;
        Patient=Fighter.ReviveTarget();
        if(Patient)return;
        // Loot under the chassis should not steal E from the rider on top.
        Car=ANightBuggy::Underfoot(Fighter);
        if(Car)return;
        Van=ANightAmbulance::Nearby(Fighter);
        if(Van)return;
        Chest=ANightChest::Nearby(Fighter);
        if(Chest)return;
        Item=Fighter.ClosestSupply(NightRules::CollectRadius,true,Requested);
        const FVector Here=Fighter.GetActorLocation();
        const double ToItem=Item?FVector::DistSquared(Here,Item->GetActorLocation()+FVector(0,0,50)):MAX_dbl;
        if(ToItem<FMath::Square(159.))return;
        Action=ANightEvent::Nearby(Fighter);
        if(Action){Item=nullptr;return;}
        Car=ANightBuggy::Nearby(Fighter);
        if(!Car){if(!Item)Fruit=FNightFruit::Near(Fighter);return;}
        if(ToItem<.58*FVector::DistSquared(Here,Car->GetActorLocation()))Car=nullptr;
        else Item=nullptr;
    }
};
