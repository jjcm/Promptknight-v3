#include "NightRoomLoot.h"
#include "NightDestinations.h"
#include "NightRules.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    // Probability of no other stocked socket within 75 m, conditional on this
    // one winning. Choose gives each empty house a uniform second chance.
    double HalfPower(int N){return FMath::Pow(.5,double(N));}
    double Isolation(TConstArrayView<FNightChestSocket> Rooms,int Id,const TArray<int>& Sizes)
    {
        const auto& Here=Rooms[Id];
        TMap<int,int,TInlineSetAllocator<8>> Nearby;
        for(int I=0;I<Rooms.Num();++I)
            if(I!=Id && FVector::DistSquared2D(Here.Foot,Rooms[I].Foot)<=FMath::Square(7500.))
                ++Nearby.FindOrAdd(Rooms[I].Building);

        double Chance=1.;
        for(const auto& Pair:Nearby)
        {
            const int House=Pair.Key,Count=Pair.Value;
            if(House==INDEX_NONE){Chance*=HalfPower(Count);continue;}
            const int Size=Sizes[House];
            const double Reserve=HalfPower(Size)/Size;
            // In our house, the reserve can pick this precise socket. In a
            // different house, subtract reserve picks inside the circle.
            if(House==Here.Building)Chance*=(.5*HalfPower(Count)+Reserve)/(.5+Reserve);
            else if(Count==Size)return 0.;
            else Chance*=HalfPower(Count)-Count*Reserve;
        }
        return Chance;
    }

    const TCHAR* GroupFor(double Chance)
    {
        if(Chance==0.)return TEXT("Cluster");
        if(Chance>=1.-1.e-10)return TEXT("Alone");
        return Chance>=.5-1.e-10?TEXT("At risk"):TEXT("Standard");
    }

    // Keep the original five bands of sixteen wherever possible. Four of
    // the old sniper tickets stay snipers. Split the rest among short guns.
    int BaseKind(int Ticket)
    {
        using namespace NightRules;
        constexpr int Extra[]={Pistol,SMG,Pistol,Shotgun,Pistol,Pistol,SMG,SMG,SMG,Shotgun,Shotgun,Shotgun};
        return Ticket<68?Ticket/16:Extra[Ticket-68];
    }
}

bool FNightRoomLoot::Compile(TConstArrayView<FNightChestSocket> Rooms,const TArray<FString>& Lines,FString& Error)
{
    using namespace NightRules;
    int Default=INDEX_NONE;
    for(const FString& Line:Lines)
    {
        Error=TEXT("Invalid or duplicate jade row: ")+Line;
        TArray<FString> Cells;
        Line.ParseIntoArray(Cells,TEXT(","),false);
        if(Cells.Num()!=2+Ammo)return false;
        for(auto& Cell:Cells)Cell.TrimStartAndEndInline();
        if(Cells[0].IsEmpty() || Cells[1].IsEmpty() ||
           Rows.ContainsByPredicate([&](const FRow& R){return R.Area==Cells[0] && R.Group==Cells[1];}))return false;
        if(Cells[0]==TEXT("Default") && Cells[1]==TEXT("Any"))Default=Rows.Num();
        FRow& Row=Rows.AddDefaulted_GetRef();
        Row.Area=Cells[0];
        Row.Group=Cells[1];
        int Left[Ammo]={},Total=0;
        for(int K=0;K<Ammo;++K)
        {
            const FString& Value=Cells[2+K];
            if(Value.IsEmpty() || Value.Len()>2)return false;
            for(TCHAR C:Value)if(C<'0' || C>'9')return false;
            Left[K]=FCString::Atoi(*Value);
            Total+=Left[K];
        }
        if(Total!=Tickets)return false;
        // Retain the earliest tickets of each family and fill only the
        // surplus positions. Local pistol/SMG swaps cannot move a rifle.
        for(int I=0;I<Tickets;++I)
        {
            const int K=BaseKind(I);
            if(Left[K]){Row.Kind[I]=K;--Left[K];}
            else Row.Kind[I]=Ammo;
        }
        int Next=0;
        for(uint8& K:Row.Kind)if(K==Ammo)
        {
            while(!Left[Next])++Next;
            K=Next;
            --Left[Next];
        }
    }
    if(Default==INDEX_NONE){Error=TEXT("Missing Default,Any jade row");return false;}

    TArray<int> Sizes;
    Sizes.Init(0,Rooms.Num());
    for(const auto& Room:Rooms)if(Room.Building!=INDEX_NONE)++Sizes[Room.Building];
    TArray<double> Risk;
    Risk.Init(0.,Rooms.Num());
    for(int I=0;I<Rooms.Num();++I)
    {
        const int House=Rooms[I].Building;
        // All rooms of a house are equally likely to stock. Even if its
        // first socket misses, the entire building uses that socket's area.
        if(House==INDEX_NONE)Risk[I]=Isolation(Rooms,I,Sizes);
        else Risk[House]+=Isolation(Rooms,I,Sizes)/Sizes[House];
    }
    TBitArray<> Used(false,Rows.Num());
    Used[Default]=true;
    ByRoom.Init(Default,Rooms.Num());
    for(int I=0;I<Rooms.Num();++I)
    {
        const int House=Rooms[I].Building;
        if(House!=INDEX_NONE && House!=I){ByRoom[I]=ByRoom[House];continue;}
        const FString Area=NightDestinations::LootArea(Rooms[I].Foot);
        const TCHAR* Group=GroupFor(Risk[I]);
        int General=Default,Exact=INDEX_NONE;
        for(int J=0;J<Rows.Num();++J)
        {
            if(Rows[J].Area!=Area)continue;
            if(Rows[J].Group==TEXT("Any"))General=J;
            else if(Rows[J].Group==Group)Exact=J;
            else continue;
            Used[J]=true;
        }
        ByRoom[I]=Exact==INDEX_NONE?General:Exact;
    }
    for(int I=0;I<Rows.Num();++I)if(!Used[I])
    {
        Error=TEXT("Unknown or unused jade row: ")+Rows[I].Area+TEXT(",")+Rows[I].Group;
        return false;
    }
    return true;
}

TSharedPtr<const FNightRoomLoot> FNightRoomLoot::Load(TConstArrayView<FNightChestSocket> Rooms)
{
#if !UE_BUILD_SHIPPING
    // The isolated workshop has no island districts.
    if(FParse::Param(FCommandLine::Get(),TEXT("NightLoft")))return nullptr;
#endif
    const double Start=FPlatformTime::Seconds();
    TArray<FString> Lines;
    GConfig->GetArray(TEXT("PromptKnight.Chests"),TEXT("Jade"),Lines,GGameIni);
    auto Table=MakeShared<FNightRoomLoot>();
    FString Error;
    if(!Table->Compile(Rooms,Lines,Error))
    {
        UE_LOG(LogTemp,Error,TEXT("%s. Using equal weapon odds for all rooms."),*Error);
        return nullptr;
    }
    UE_LOG(LogTemp,Display,TEXT("Night jade loot %d rows for %d rooms in %.2f ms"),
        Lines.Num(),Rooms.Num(),1000.*(FPlatformTime::Seconds()-Start));
    return Table;
}

int FNightRoomLoot::Weapon(FRandomStream& Dice,int Socket) const
{
    if(!ByRoom.IsValidIndex(Socket))return Dice.RandRange(NightRules::Pistol,NightRules::Sniper);
    return Rows[ByRoom[Socket]].Kind[Dice.RandRange(0,Tickets-1)];
}

#if !UE_BUILD_SHIPPING
bool FNightRoomLoot::Verify(TConstArrayView<FNightChestSocket> Rooms) const
{
    if(ByRoom.Num()!=Rooms.Num())return false;
    // A pair in one guaranteed house has a 60% chance of opening alone.
    // Two independent outdoor sockets right on the boundary have 50%.
    TArray<FNightChestSocket> Pair;
    Pair.SetNum(2);
    Pair[0].Foot=FVector::ZeroVector;
    Pair[1].Foot=FVector(7500.,0.,350.);
    const TArray<int> Sizes={2,0};
    if(Isolation(Pair,0,Sizes)!=.5)return false;
    Pair[0].Building=Pair[1].Building=0;
    if(!FMath::IsNearlyEqual(Isolation(Pair,0,Sizes),.6))return false;
    Pair[1].Building=1;
    if(Isolation(Pair,0,TArray<int>{1,1})!=0.)return false;
    Pair[1].Foot.X+=1.;
    if(Isolation(Pair,0,Sizes)!=1.)return false;
    Pair[0].Building=Pair[1].Building=INDEX_NONE;

    const FString Base=TEXT("Default,Any,20,20,16,20,4");
    FString Error;
    for(const TCHAR* Bad:{TEXT("Default,Any,20,20,16,20,3"),TEXT("Default,Any,20,20,16,20,4x"),
                          TEXT("Default,Any,20,20,16,,24"),TEXT("Default,Any,-1,21,16,40,4")})
        if(FNightRoomLoot().Compile(Pair,{Bad},Error))return false;
    if(FNightRoomLoot().Compile(Pair,{Base,Base},Error) ||
       FNightRoomLoot().Compile(Pair,{Base,TEXT("Missing,Alone,0,0,0,0,80")},Error))return false;

    // A concrete group wins over the whole-area row in either file order.
    const FString Area=NightDestinations::LootArea(Pair[0].Foot);
    const FString All=Area+TEXT(",Any,0,80,0,0,0"),Single=Area+TEXT(",Alone,0,0,80,0,0");
    FNightRoomLoot Test;
    if(!Test.Compile(Pair,{Single,Base,All},Error))return false;
    for(uint8 K:Test.Rows[Test.ByRoom[0]].Kind)if(K!=NightRules::Rifle)return false;

    // Check all 80 tickets against an independent mixed-row fixture. In
    // this swap four original shotgun tickets move, but no rifle does.
    FNightRoomLoot Mixed;
    if(!Mixed.Compile(Pair,{Base,Area+TEXT(",Alone,24,24,16,12,4")},Error))return false;
    const TCHAR* Tail=TEXT("00004444010100111111");
    for(int I=0;I<Tickets;++I)
        if(Mixed.Rows[Mixed.ByRoom[0]].Kind[I]!=(I<60?I/16:Tail[I-60]-'0'))return false;

    const bool Audit=FParse::Param(FCommandLine::Get(),TEXT("NightAuditLoot"));
    for(int I=0;I<Rooms.Num();++I)
    {
        const int House=Rooms[I].Building;
        if(!Rows.IsValidIndex(ByRoom[I]) || (House!=INDEX_NONE && ByRoom[I]!=ByRoom[House]))return false;
        if(Audit)
        {
            FString Kinds;
            for(uint8 K:Rows[ByRoom[I]].Kind)Kinds.AppendChar(TCHAR('0'+K));
            UE_LOG(LogTemp,Display,TEXT("Night jade tickets %d %s"),I,*Kinds);
        }
    }
    return true;
}
#endif
