#pragma once
#include "Net/Serialization/FastArraySerializer.h"
#include "NightPanelNet.generated.h"

// The same logical edits on authority and replicas. Ids come from the
// deterministic layout and stay fixed until the island is rebuilt.
struct FNightWear
{
    uint32 Word=0;
    uint32 Round=0;
    int Panel() const {return int(Word>>16);}
    int Health() const {return int(Word&0xffffu);}
};

// A rematch can remove the entire wear log in a single replication pass.
// With 64 neighbours in one item even the full 16-bit id space occupies
// at most 1024 items. A zero HP value means gone, an absent bit pristine.
USTRUCT()
struct FNightWearPage : public FFastArraySerializerItem
{
    GENERATED_BODY()
    uint32 Round=0;
    uint16 Number=0;
    uint64 Mask=0;
    uint16 HP[64]={};
    bool NetSerialize(FArchive& Ar,UPackageMap* Map,bool& Success);
};

template<> struct TStructOpsTypeTraits<FNightWearPage> : TStructOpsTypeTraitsBase2<FNightWearPage>
{
    enum {WithNetSerializer=true};
};

USTRUCT()
struct FNightWearLog : public FFastArraySerializer
{
    GENERATED_BODY()
    FNightWearLog(){SetDeltaSerializationEnabled(false);}

    UPROPERTY() TArray<FNightWearPage> Pages;
    // Local views. Only Pages goes on the wire.
    TArray<FNightWear> Items;
    TMap<int,int> Indices;
    uint32 Revision=0;

    void Set(int Id,int Health,uint32 Round);
    void Clear();
    void PreReplicatedRemove(const TArrayView<int32>& Removed,int32 FinalSize);
    void PostReplicatedAdd(const TArrayView<int32>& Added,int32 FinalSize);
    void PostReplicatedChange(const TArrayView<int32>& Changed,int32 FinalSize);
    void PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters&);

    // A single packet between frames is the common case. Initial state,
    // a new match and multiple outstanding packets replay the local snapshot.
    template<class Visitor> void Since(uint32 Seen,Visitor&& Visit) const
    {
        if(Seen && Revision==Seen+1 && !Rebuilt)
        {
            for(int Index:Latest)Visit(Items[Index]);
        }
        else for(const auto& Item:Items)Visit(Item);
    }

    bool NetDeltaSerialize(FNetDeltaSerializeInfo& Delta)
    {
        return FastArrayDeltaSerialize<FNightWearPage,FNightWearLog>(Pages,Delta,*this);
    }
private:
    TMap<int,int> ByNumber;
    TArray<int> Incoming,Latest;
    bool RemovedPages=false,Rebuilt=false;
    void Record(int Id,int Health,uint32 Round,bool Track);
    void Accept(const FNightWearPage& Page);
};
template<> struct TStructOpsTypeTraits<FNightWearLog> : TStructOpsTypeTraitsBase2<FNightWearLog>
{
    enum {WithNetDeltaSerializer=true};
};

#if !UE_BUILD_SHIPPING
namespace NightChecks { bool WearPages(const FString& Report); }
#endif
