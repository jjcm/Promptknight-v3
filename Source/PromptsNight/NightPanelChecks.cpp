#include "NightPanelNet.h"
#if !UE_BUILD_SHIPPING

#include "Misc/FileHelper.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"

// Exercise the wire codec itself. Real channels, packet loss and ordering
// are exercised separately by the room test.
bool NightChecks::WearPages(const FString& Report)
{
    // Follows the production panel census from the full building walk.
    int32 Total=28610;
    FParse::Value(FCommandLine::Get(),TEXT("NightPanelCount="),Total);
    if(Total<5000 || Total>40000)return false;
    FNightWearLog Server,Client;
    int Errors=0;
    FString Rows=TEXT("case,panels,pages,page_bits,largest_page_bits,page_and_id_bytes,replay_edits\n");
    auto Expect=[&](bool OK){if(!OK)++Errors;};
    auto Copy=[&](int From,int To,int64& Bits,int64& Peak)
    {
        FBitWriter Wire(4096);
        bool Sent=false,Read=false;
        Server.Pages[From].NetSerialize(Wire,nullptr,Sent);
        FBitReader Reader(Wire.GetData(),Wire.GetNumBits());
        Client.Pages[To].NetSerialize(Reader,nullptr,Read);
        Expect(Sent && Read && Reader.GetBitsLeft()==0);
        Bits+=Wire.GetNumBits();
        Peak=FMath::Max(Peak,Wire.GetNumBits());
    };
    auto Check=[&](const TCHAR* Name,int Changed,int MaxId,int Pattern,uint32 Stamp)
    {
        const int Old=Client.Pages.Num();
        TArray<int32> All;
        for(int I=0;I<Old;++I)All.Add(I);
        const uint32 Before=Client.Revision;
        Server.Clear();
        for(int I=0;I<Changed;++I)
        {
            const int Id=int(int64(I)*MaxId/Changed);
            const int HP=Pattern==0?0:Pattern==1?1+I%480:Pattern==2?(I%4==0?11:0):65534-I;
            Server.Set(Id,HP,Stamp);
        }
        Client.PreReplicatedRemove(All,Server.Pages.Num());
        Client.Pages.Reset();
        All.Reset();
        int64 Bits=0,Peak=0;
        for(int I=0;I<Server.Pages.Num();++I)
        {
            const int To=Client.Pages.AddDefaulted();
            Copy(I,To,Bits,Peak);
            All.Add(To);
        }
        Client.PostReplicatedAdd(All,All.Num());
        Client.PostReplicatedReceive({});
        Expect(Client.Items.Num()==Changed && Client.Pages.Num()<=1024);
        int Count=0;
        Client.Since(Before,[&](const FNightWear& Edit)
        {
            const int* Index=Server.Indices.Find(Edit.Panel());
            Expect(Index && Edit.Round==Stamp && Edit.Health()==Server.Items[*Index].Health());
            ++Count;
        });
        Expect(Count==Changed);
        const int64 Bytes=(Bits+7)/8+4LL*All.Num();
        if(MaxId<=Total)Expect(Bytes<48*1024);
        Rows+=FString::Printf(TEXT("%s,%d,%d,%lld,%lld,%lld,%d\n"),Name,Changed,All.Num(),Bits,Peak,Bytes,Count);
    };
    Check(TEXT("single"),1,1,0,0);
    Check(TEXT("isolated"),2,Total,1,2);
    Check(TEXT("scattered"),5000,Total,1,3);
    Check(TEXT("gone"),Total,Total,0,4);
    Check(TEXT("mixed"),Total,Total,2,5);
    Check(TEXT("partial"),Total,Total,1,6);
    for(int I=0;I<7;++I)
    {
        // Overwrite one layer on an existing page, all the way to
        // a zero-width encoding. Unchanged neighbours stay untouched.
        const int Width=1<<(6-I);
        const uint32 Before=Client.Revision;
        for(int J=0;J<64;++J)Server.Set(J,I==6?0:Width,6);
        int64 Bits=0,Peak=0;
        Copy(0,0,Bits,Peak);
        TArray<int32> One={0};
        Client.PostReplicatedChange(One,Client.Pages.Num());
        Client.PostReplicatedReceive({});
        int Touched=0;
        Client.Since(Before,[&](const FNightWear& Edit)
        {
            Expect(Edit.Panel()<64 && Edit.Health()==(I==6?0:Width));
            ++Touched;
        });
        Expect(Touched==(I==0?63:64));
    }
    int Count=0;
    Client.Since(1,[&](const FNightWear&){++Count;});
    Expect(Count==Total);
    Check(TEXT("rematch"),0,Total,0,7);
    Check(TEXT("new_round"),1,1,1,8);
    Check(TEXT("id_domain"),65535,65535,3,0xf5b3a9c2u);
    Check(TEXT("reset"),0,Total,0,10);
    UE_LOG(LogTemp,Display,TEXT("Wear pages tests %d issues"),Errors);
    return FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && !Errors;
}
#endif
