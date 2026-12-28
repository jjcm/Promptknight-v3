#include "NightPanelNet.h"

bool FNightWearPage::NetSerialize(FArchive& Ar,UPackageMap*,bool& Success)
{
    // One page number, one match stamp and a single bit width for the
    // HP values. A demolished page needs no HP bytes at all.
    Success=false;
    const bool Read=Ar.IsLoading();
    if(Read){Mask=0;Number=0;}
    Ar.SerializeBits(&Number,10);
    Ar.SerializeBits(&Round,32);
    uint8 Width=0;
    uint8 Count=0;
    if(!Read)
    {
        uint32 Peak=0;
        for(uint64 Bits=Mask;Bits;Bits&=Bits-1)
        {
            ++Count;
            Peak=FMath::Max(Peak,uint32(HP[FMath::CountTrailingZeros64(Bits)]));
        }
        check(Count && Number<1024);
        Width=FMath::CeilLogTwo(Peak+1);
        if(Count>10)Count=0;
    }
    Ar.SerializeBits(&Width,5);
    Ar.SerializeBits(&Count,4);
    if(Width>16 || Count>10){Ar.SetError();return true;}
    if(Count)
    {
        // A lone new panel costs six bits for its place in the page.
        uint64 Left=Mask;
        for(int I=0;I<Count;++I)
        {
            uint8 Bit=0;
            if(!Read){Bit=FMath::CountTrailingZeros64(Left);Left&=Left-1;}
            Ar.SerializeBits(&Bit,6);
            if(Read)
            {
                const uint64 Flag=uint64(1)<<Bit;
                if(Mask&Flag){Ar.SetError();return true;}
                Mask|=Flag;
            }
        }
    }
    else Ar.SerializeBits(&Mask,64);
    if(!Mask || (Number==1023 && (Mask>>63))){Ar.SetError();return true;}
    for(uint64 Bits=Mask;Bits;Bits&=Bits-1)
    {
        uint16& Value=HP[FMath::CountTrailingZeros64(Bits)];
        if(Read)Value=0;
        if(Width)Ar.SerializeBits(&Value,Width);
        if(Value==65535){Ar.SetError();return true;}
    }
    Success=!Ar.IsError();
    return true;
}

void FNightWearLog::Record(int Id,int Health,uint32 Round,bool Track)
{
    int& Index=Indices.FindOrAdd(Id,INDEX_NONE);
    const bool Added=Index==INDEX_NONE;
    if(Added)Index=Items.AddDefaulted();
    auto& Edit=Items[Index];
    const uint32 Value=(uint32(Id)<<16)|uint32(Health);
    if(Track && (Added || Edit.Word!=Value || Edit.Round!=Round))Latest.Add(Index);
    Edit.Word=Value;
    Edit.Round=Round;
}

void FNightWearLog::Set(int Id,int Health,uint32 Round)
{
    check(Id>=0 && Id<65535 && Health>=0 && Health<65535);
    const int Number=Id>>6,Bit=Id&63;
    int& Index=ByNumber.FindOrAdd(Number,INDEX_NONE);
    if(Index==INDEX_NONE)
    {
        Index=Pages.AddDefaulted();
        Pages[Index].Number=Number;
        Pages[Index].Round=Round;
    }
    auto& Page=Pages[Index];
    check(Page.Round==Round);
    Page.Mask|=uint64(1)<<Bit;
    Page.HP[Bit]=Health;
    Record(Id,Health,Round,false);
    MarkItemDirty(Page);
}

void FNightWearLog::Clear()
{
    Items.Reset();
    Indices.Reset();
    Pages.Reset();
    ByNumber.Reset();
    Incoming.Reset();
    Latest.Reset();
    MarkArrayDirty();
}

void FNightWearLog::PreReplicatedRemove(const TArrayView<int32>& Removed,int32)
{
    RemovedPages|=!Removed.IsEmpty();
}
void FNightWearLog::PostReplicatedAdd(const TArrayView<int32>& Added,int32)
{
    Incoming.Append(Added.GetData(),Added.Num());
}
void FNightWearLog::PostReplicatedChange(const TArrayView<int32>& Changed,int32)
{
    Incoming.Append(Changed.GetData(),Changed.Num());
}
void FNightWearLog::Accept(const FNightWearPage& Page)
{
    for(uint64 Bits=Page.Mask;Bits;Bits&=Bits-1)
    {
        const int Bit=FMath::CountTrailingZeros64(Bits);
        Record((int(Page.Number)<<6)+Bit,Page.HP[Bit],Page.Round,!Rebuilt);
    }
}

void FNightWearLog::PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters&)
{
    Latest.Reset();
    Rebuilt=RemovedPages;
    if(RemovedPages)
    {
        // Fast array swaps out deleted indices *after* the add/change
        // callbacks. A rematch may deliver both operations in one packet.
        Items.Reset();
        Indices.Reset();
        for(const auto& Page:Pages)Accept(Page);
    }
    else for(int Index:Incoming)Accept(Pages[Index]);
    Incoming.Reset();
    RemovedPages=false;
    ++Revision;
}
