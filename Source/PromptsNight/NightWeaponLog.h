#pragma once

#include "CoreMinimal.h"
#include "NightRules.h"

// Authority-local, one sparse row per weapon actually used in this round.
// No player names or events on the replication channel. Preserve this book
// across recalls so the report has exactly the same lifetime as Takedowns.
struct FNightWeaponLog
{
    struct FRow
    {
        int Shots=0,Hits=0,Damage=0,Knocks=0,Elims=0,VsPlayers=0;
    };
    TMap<int,FRow> Rows;

    // Published slot IDs in Server/weapons.go. Always use the release model,
    // even when the shooter changes gear during flight or before a squad wipe.
    static int Slot(int Cause,int Model)
    {
        using namespace NightRules;
        static_assert(Sniper==4 && Variants==3 && MaxTier==4);
        if(Cause==HammerElimination)return 75;
        if(Cause==MotorElimination)return 76;
        if(Cause==BarrelElimination)return 77;
        if(Cause<Pistol || Cause>Sniper || Model<0 || (Model&255)>=Variants || (Model>>8)>MaxTier)return INDEX_NONE;
        return (Cause*Variants+(Model&255))*(MaxTier+1)+(Model>>8);
    }
    void Fire(int Cause,int Model=INDEX_NONE)
    {
        const int Id=Slot(Cause,Model);
        if(Id!=INDEX_NONE)++Rows.FindOrAdd(Id).Shots;
    }
    void Hit(int Cause,int Model)
    {
        const int Id=Slot(Cause,Model);
        if(Id!=INDEX_NONE)++Rows.FindOrAdd(Id).Hits;
    }
    void Hurt(int Cause,int Model,int Effective,bool Downed)
    {
        const int Id=Slot(Cause,Model);
        if(Id==INDEX_NONE)return;
        auto& Row=Rows.FindOrAdd(Id);
        if(Cause==NightRules::HammerElimination)++Row.Hits;
        Row.Damage+=Effective;
        if(Downed)++Row.Knocks;
    }
    void Credit(int Cause,int Model,bool Player)
    {
        const int Id=Slot(Cause,Model);
        if(Id==INDEX_NONE)return;
        auto& Row=Rows.FindOrAdd(Id);
        ++Row.Elims;
        if(Player)++Row.VsPlayers;
    }
    void Merge(const FNightWeaponLog& Other)
    {
        for(const auto& Pair:Other.Rows)
        {
            auto& To=Rows.FindOrAdd(Pair.Key);
            const auto& From=Pair.Value;
            To.Shots+=From.Shots;
            To.Hits+=From.Hits;
            To.Damage+=From.Damage;
            To.Knocks+=From.Knocks;
            To.Elims+=From.Elims;
            To.VsPlayers+=From.VsPlayers;
        }
    }
};
