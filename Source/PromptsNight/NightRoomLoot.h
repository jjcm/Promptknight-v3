#pragma once
#include "CoreMinimal.h"

struct FNightChestSocket;

// Host only. Compiled once from the authored island, before any stocking rolls.
struct FNightRoomLoot
{
    static TSharedPtr<const FNightRoomLoot> Load(TConstArrayView<FNightChestSocket> Rooms);
    int Weapon(FRandomStream& Dice,int Socket) const;
#if !UE_BUILD_SHIPPING
    bool Verify(TConstArrayView<FNightChestSocket> Rooms) const;
#endif

private:
    static constexpr int Tickets=80;
    struct FRow
    {
        FString Area,Group;
        uint8 Kind[Tickets]{};
    };
    TArray<FRow> Rows;
    TArray<int> ByRoom;
    bool Compile(TConstArrayView<FNightChestSocket> Rooms,const TArray<FString>& Lines,FString& Error);
};
