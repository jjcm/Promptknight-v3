#pragma once
#include "NightRules.h"

namespace NightBots
{
    enum class ERole : uint8 { Hunter, Sniper, Rat, Collector, Daredevil, Coward, Opportunist, Count };

    struct FProfile
    {
        const TCHAR* Name;
        float Sight, Hearing;      // centimetres
        float Standoff, Scavenge;  // multipliers on weapon distance and routing
        float Reaction, Error;    // multipliers on aim settling and lead error
        float Panic;              // chance per new exchange, not per frame
        float Car;                // how far off route to look for a car
    };
    inline constexpr FProfile Profiles[]={
        {TEXT("Hunter"),       7550,14900, .70f, .87f,.83f,1.05f,.11f, 5900},
        {TEXT("Sniper"),      11900,11900,1.62f, .93f,.97f, .72f,.14f, 3600},
        {TEXT("Rat"),          4830, 8400, .78f,1.12f,.90f, .95f,.21f, 2950},
        {TEXT("Collector"),    5780, 9800,1.12f,1.61f,1.1f,1.08f,.28f, 7650},
        {TEXT("Daredevil"),    6280,11200, .65f, .92f,.95f,1.13f,.17f,15700},
        {TEXT("Coward"),       6320,11900,1.52f, .98f,1.2f,1.35f,.46f, 7160},
        {TEXT("Opportunist"),  7890,16200,1.19f,1.05f,1.0f, .94f,.23f, 5480}
    };
    static_assert(UE_ARRAY_COUNT(Profiles)==int(ERole::Count));

    inline uint32 Traits(int32 Seed)
    {
        // RandHelper(MAX_int32) leaves the low bits empty. Mix before
        // choosing a side or staggering a tick, without consuming a draw.
        return HashCombine(uint32(Seed),0x2c0a63b9u);
    }

    inline ERole Role(int32 Seed)
    {
        // A dedicated draw leaves the fight and landing streams unchanged.
        // Most fields have a few more pursuers than campers.
        const uint32 Draw=HashCombine(uint32(Seed),0x68ac53e5u)%100;
        return Draw<20?ERole::Hunter:Draw<32?ERole::Sniper:Draw<45?ERole::Rat:
            Draw<60?ERole::Collector:Draw<74?ERole::Daredevil:Draw<84?ERole::Coward:ERole::Opportunist;
    }

    inline int WeaponPreference(ERole Style,const FNightSlot& Slot,double Range,int Gun)
    {
        using namespace NightRules;
        if(!Slot.Equipped || Slot.Loaded+Slot.Spare==0)return MIN_int32;
        const int K=Slot.Type;
        int Score=K==Rifle?53:K==Sniper?(Range>3160?68:24):
            K==Shotgun?(Range<1150?67:12):K==SMG?(Range<2250?60:34):29;
        if(K==Gun)Score+=5;
        if(K==Sniper && Style==ERole::Sniper && Range>1960.)Score+=31;
        if(K==Shotgun && (Style==ERole::Rat || Style==ERole::Hunter) && Range<1410.)Score+=15;
        if(K==SMG && Style==ERole::Daredevil && Range<2750.)Score+=12;
        if(Slot.Loaded==0)Score-=Range<1370.?43:15;
        return Score+int(Slot.Tier)*(Style==ERole::Collector?6:3);
    }
}
