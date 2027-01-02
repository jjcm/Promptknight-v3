#include "NightPilot.h"
#include "NightOnline.h"
#include "NightMode.h"
#include "NightBook.h"
#include "NightHUD.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Wardrobe.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Misc/FileHelper.h"

namespace NightTransfer
{
    constexpr int MaxSkin=44*1024*1024;
    // The envelope carries only a thumbnail of the selected rig's public
    // portrait. No metadata, paths, prompt or image decoder on the wire.
    constexpr int Card=128;
    constexpr int PictureBytes=Card*Card*4;
    constexpr int Trailer=PictureBytes+4;
    static_assert(MaxSkin+Trailer==NightStream::Limit);
    constexpr uint8 Seal[4]={'P','N','I','1'};

    FString Portrait(const FString& Key)
    {
        return UWardrobe::CustomRoot()/(Key+TEXT(".png"));
    }
    void Enclose(const FString& Key,TArray<uint8>& Data)
    {
        const FString Path=Portrait(Key);
        const int64 Size=IFileManager::Get().FileSize(*Path);
        if(Size<1 || Size>1024*1024)return;
        FImage Full,Icon;
        if(!FImageUtils::LoadImage(*Path,Full) || Full.NumSlices!=1 || Full.SizeX!=Full.SizeY ||
           (Full.SizeX!=384 && Full.SizeX!=Card))return;
        if(Full.SizeX==Card)Full.CopyTo(Icon,ERawImageFormat::BGRA8,EGammaSpace::sRGB);
        else Full.ResizeTo(Icon,Card,Card,ERawImageFormat::BGRA8,EGammaSpace::sRGB);
        if(Icon.RawData.Num()!=PictureBytes)return;
        Data.Append(Icon.RawData.GetData(),PictureBytes);
        Data.Append(Seal,4);
    }
    bool Unwrap(TArray<uint8>& Data,FImage& Icon)
    {
        const int32 Count=Data.Num();
        if(Count<Trailer+1024 || FMemory::Memcmp(Data.GetData()+Count-4,Seal,4))return false;
        Icon.Init(Card,Card,ERawImageFormat::BGRA8,EGammaSpace::sRGB);
        FMemory::Memcpy(Icon.RawData.GetData(),Data.GetData()+Count-Trailer,PictureBytes);
        Data.SetNum(Count-Trailer,EAllowShrinking::No);
        return true;
    }
    void Show(UWorld* World,const FString& Key,const FImage& Icon)
    {
        auto& Files=IFileManager::Get();
        const FString Path=Portrait(Key);
        if(Files.FileExists(*Path))return;
        const FString Temp=Path+TEXT(".recv.")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".png");
        if(!FImageUtils::SaveImageByExtension(*Temp,Icon) || !Files.Move(*Path,*Temp,false,true,false,true))
        {
            Files.Delete(*Temp);
            return;
        }
        if(auto* PC=World->GetFirstPlayerController())
            if(auto* HUD=Cast<ANightHUD>(PC->GetHUD()))HUD->Textures.Remove(Key);
    }

    bool Custom(const FString& Key)
    {
        return !UWardrobe::IsHouse(Key) && UNightBook::IsTrialKey(Key);
    }
    bool Has(const FString& Key)
    {
        if(!Custom(Key))return UWardrobe::IsHouse(Key);
        int64 Size=IFileManager::Get().FileSize(*UWardrobe::PathFor(Key));
        return Size>0 && Size<=MaxSkin;
    }
}
void ANightPilot::Handshake()
{
    if(!Book || !IsLocalController() || IsReview())return;
    if(!Book->Selected.IsEmpty() && !NightTransfer::Has(Book->Selected))
    {
        Toast(TEXT("Missing a local skin. Choose another in your locker."));
        return;
    }
    auto* Entry=Book->Find(Book->Selected);
    ServerEnroll(Book->PlayerId,Book->SafeName(),Book->Selected,Entry?Entry->Title:FString(),Entry && Entry->Kept(),Service?Service->SeatProof():FString());
    Greeted=true;
}
void ANightPilot::ServerEnroll_Implementation(const FString& Id,const FString& Name,const FString& Key,const FString& SkinLabel,bool Keeps,const FString& Proof)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!Mode)return;
    auto* Net=GetGameInstance()->GetSubsystem<UNightOnline>();
    if(Net && Net->Matched() && Mode->Online)
    {
        if(!Mode->Match || Mode->Match->Phase!=ENightPhase::Room)return;
        const auto* Reserved=Net->Authorize(*this,Id,Key,Proof);
        if(!Reserved){ClientNotice(TEXT("This player does not match the reserved seat."));return;}
        SquadId=Reserved->Team;
        Observer=Reserved->Observer;
        WatchSide=Reserved->Side;
        AutoSub=Reserved->AutoSub;
        Mode->Enroll(this,Reserved->Id,Reserved->Name,Reserved->Skin,SkinLabel,Keeps);
        return;
    }
    Mode->Enroll(this,Id,Name,Key,SkinLabel,Keeps);
}
void ANightPilot::ServerReady_Implementation(bool On)
{
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Ready(this,On);
}
void ANightPilot::ServerStart_Implementation()
{
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Start(this);
}
void ANightPilot::ServerRetire_Implementation(const FString& Ticket)
{
    auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    ClientRetired(Ticket,Mode && Mode->Retire(this,Ticket));
}
void ANightPilot::ServerLeave_Implementation()
{
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Leave(this);
}
void ANightPilot::SyncRoster()
{
    if(!Book)return;
    auto* Match=StateOfPlay();
    if(!Match)return;
    const double Now=FPlatformTime::Seconds();
    TSet<FString> Needed;
    auto Fetch=[this,&Needed,Now](const FString& Key)
    {
        if(!NightTransfer::Custom(Key))return;
        Needed.Add(Key);
        if(!NightTransfer::Has(Key))
        {
            const double* Asked=Want.Find(Key);
            if(!HasAuthority() && (!Asked || (Now-*Asked>4. && Receiving.Key!=Key)))
            {
                Want.Add(Key,Now);
                ServerAsk(Key);
            }
            return;
        }
        Want.Remove(Key);
        if(!HasAuthority() && !SentAck.Contains(Key))
        {
            SentAck.Add(Key);
            ServerReceived(Key);
        }
        if(FString* Name=WaitingPool.Find(Key))
        {
            Book->Blend(Key,*Name);
            WaitingPool.Remove(Key);
        }
    };
    for(const auto& P:Match->Roster)Fetch(P.Skin);
    for(const auto& Key:Match->PublicPool)Fetch(Key);
    // A seat can temporarily switch to a house skin. The host will drop
    // outstanding requests, so expire the observer's matching state too.
    for(auto It=Want.CreateIterator();It;++It)if(!Needed.Contains(It.Key()))It.RemoveCurrent();
    if(!HasAuthority() && !Receiving.Key.IsEmpty() && !Needed.Contains(Receiving.Key))StopReceiving();
}

void ANightPilot::ClientBlend_Implementation(const FString& Key,const FString& Name)
{
    if(!Book || !UNightBook::IsTrialKey(Key) || Book->Find(Key))return;
    if(!NightTransfer::Has(Key))WaitingPool.Add(Key,Name);
    else Book->Blend(Key,Name);
}
void ANightPilot::ServerReceived_Implementation(const FString& Key)
{
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>())Mode->Synced(this,Key);
}
void ANightPilot::ServerAsk_Implementation(const FString& Key)
{
    const auto* Mode=GetWorld()->GetAuthGameMode<ANightMode>();
    if(!NightTransfer::Custom(Key) || !Mode || !Mode->CanShare(Key) || Sending.Key==Key || Ship.Num()>32 || HasAssets.Contains(Key))return;
    Ship.AddUnique(Key);
}
void ANightPilot::ClientAsk_Implementation(const FString& Key)
{
    // Authorize only the asset actively worn by this player. A host can never
    // ask for another locker entry, arbitrary file, or original prompt.
    if(Book && Book->Selected==Key && NightTransfer::Custom(Key) && Sending.Key!=Key)
        Ship.AddUnique(Key);
}
void ANightPilot::Transfer(float Dt)
{
    const double Now=FPlatformTime::Seconds();
    if(Receiving.Id)
    {
        FNightFeedback Feedback;
        Feedback.TransferId=Receiving.Id;
        if(Receiving.Window.Report(Now,Feedback.Report))
        {
            if(HasAuthority())ClientReport(Feedback);
            else ServerReport(Feedback);
        }
    }
    if(!Sending.Key.IsEmpty() && Sending.Ack>=Sending.Total)
    {
        UE_LOG(LogTemp,Display,TEXT("Night synced %d bytes in %.2f s (%d parts, %d repeats)"),
               Sending.Total,Now-Sending.Began,Sending.Window.Next,Sending.Window.Repeated);
        Sending.Clear();
    }
    if(Sending.Key.IsEmpty() && Ship.IsEmpty())return;
    auto* Mode=HasAuthority()?GetWorld()->GetAuthGameMode<ANightMode>():nullptr;
    auto Authorized=[this,Mode](const FString& Key)
    {
        return HasAuthority()?(Mode && Mode->CanShare(Key)):(Book && Book->Selected==Key);
    };
    if(!Sending.Key.IsEmpty() && !Authorized(Sending.Key))
    {
        UE_LOG(LogTemp,Display,TEXT("Night cancelled obsolete transfer at %d of %d"),Sending.Offset,Sending.Total);
        Sending.Clear();
    }
    if(Sending.Key.IsEmpty())
    {
        for(int I=0;I<Ship.Num();++I)
        {
            FString Key=Ship[I];
            if(!Authorized(Key))
            {
                Ship.RemoveAt(I--);
                continue;
            }
            if(!NightTransfer::Has(Key))continue;
            Ship.RemoveAt(I);
            if(FFileHelper::LoadFileToArray(Sending.Data,*UWardrobe::PathFor(Key)) &&
               Sending.Data.Num()<=NightTransfer::MaxSkin)
            {
                NightTransfer::Enclose(Key,Sending.Data);
                Sending.Total=Sending.Data.Num();
                Sending.Key=Key;
                if(!++NextTransfer)++NextTransfer;
                Sending.Id=NextTransfer;
                Sending.Began=Now;
                if(HasAuthority())ClientOffer(Key,Sending.Id,Sending.Total);
                else ServerOffer(Key,Sending.Id,Sending.Total);
            }
            else Sending.Clear();
            break;
        }
    }
    if(!Sending.Window.Accepted)return;
    // Leave bandwidth for normal UE replication and the packet history
    // needed to acknowledge actor channels, including during hitches.
    UNetConnection* Link=GetNetConnection();
    const ANightState* Match=StateOfPlay();
    const int Budget=NightStream::Budget(Dt,Match && Match->Phase==ENightPhase::Room);
    Sending.Window.Pump(Sending.Total,Budget,Now,[&](int Index)
    {
        if(!Link || !Link->IsNetReady() || Link->IsPacketSequenceWindowFull(44))return false;
        FNightChunk Chunk;
        Chunk.TransferId=Sending.Id;
        Chunk.Index=uint16(Index);
        Chunk.Count=uint16(NightStream::Length(Sending.Total,Index));
        const int At=Index*NightStream::Bytes;
        FMemory::Memcpy(Chunk.Data,Sending.Data.GetData()+At,Chunk.Count);
        Sending.Offset=FMath::Max(Sending.Offset,At+int32(Chunk.Count));
        if(HasAuthority())ClientPart(Chunk);
        else ServerPart(Chunk);
        return true;
    });
}

bool ANightPilot::AcceptSkin(const FString& Key,uint32 TransferId,int32 Total)
{
    if(!TransferId || !NightTransfer::Custom(Key) || Total<1024 || Total>NightStream::Limit ||
       (HasAuthority()?Requested!=Key:!Want.Contains(Key)) || NightTransfer::Has(Key))return false;
    if(Receiving.Id==TransferId)return Receiving.Total==Total && Receiving.Key==Key;
    StopReceiving();
    Receiving.Key=Key;
    Receiving.Id=TransferId;
    Receiving.Total=Total;
    Receiving.Began=FPlatformTime::Seconds();
    Receiving.Data.SetNumUninitialized(Total);
    return true;
}

void ANightPilot::StopReceiving()
{
    if(!Receiving.Id)return;
    if(HasAuthority())ClientAck(Receiving.Id,-1);
    else ServerAck(Receiving.Id,-1);
    Receiving.Clear();
}

void ANightPilot::Receive(const FNightChunk& Bytes)
{
    if(!Receiving.Id || Receiving.Id!=Bytes.TransferId)return;
    if(HasAuthority()?Requested!=Receiving.Key:!Want.Contains(Receiving.Key))
    {
        StopReceiving();
        return;
    }
    // Every accepted block contributes to Offset exactly once. Holes
    // or a short final block cannot expose uninitialised bytes to the loader.
    if(!Receiving.Window.Take(Receiving.Total,Bytes.Index,Bytes.Count))return;
    FMemory::Memcpy(Receiving.Data.GetData()+Bytes.Index*NightStream::Bytes,Bytes.Data,Bytes.Count);
    Receiving.Offset+=Bytes.Count;
    if(Receiving.Offset!=Receiving.Total)return;
    const uint32 Id=Receiving.Id;
    const int Total=Receiving.Total;
    const bool Valid=Receiving.Window.First==NightStream::Blocks(Total) && InstallSkin();
    Receiving.Clear();
    if(HasAuthority())ClientAck(Id,Valid?Total:-1);
    else ServerAck(Id,Valid?Total:-1);
}

bool ANightPilot::InstallSkin()
{
    const FString Key=Receiving.Key;
    auto& Files=IFileManager::Get();
    Files.MakeDirectory(*UWardrobe::CustomRoot(),true);
    const FString Path=UWardrobe::PathFor(Key),Temp=Path+TEXT(".recv.")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FImage Icon;
    const bool HasPicture=NightTransfer::Unwrap(Receiving.Data,Icon);
    if(Receiving.Data.Num()>NightTransfer::MaxSkin || !UWardrobe::CheckPackage(Key,Receiving.Data))
    {
        UE_LOG(LogTemp,Warning,TEXT("Night refused invalid skin package"));
        return false;
    }
    // Two peers may be wearing one shared Blender skin. A matching key
    // already installed by a completed transfer wins the file race.
    if(!NightTransfer::Has(Key) &&
       (!FFileHelper::SaveArrayToFile(Receiving.Data,*Temp) || !Files.Move(*Path,*Temp,false,true,false,true)))
    {
        Files.Delete(*Temp);
        UE_LOG(LogTemp,Warning,TEXT("Night refused skin write"));
        return false;
    }
    if(HasPicture)NightTransfer::Show(GetWorld(),Key,Icon);
    UE_LOG(LogTemp,Display,TEXT("Night received verified skin (%d bytes)"),Receiving.Total);
    Want.Remove(Key);
    if(HasAuthority())ServerReceived_Implementation(Key);
    else {SentAck.Add(Key);ServerReceived(Key);}
    return true;
}

void ANightPilot::ServerOffer_Implementation(const FString& Key,uint32 TransferId,int32 Total)
{
    const bool Accepted=AcceptSkin(Key,TransferId,Total);
    ClientAck(TransferId,Accepted?0:-1);
}
void ANightPilot::ClientOffer_Implementation(const FString& Key,uint32 TransferId,int32 Total)
{
    const bool Accepted=AcceptSkin(Key,TransferId,Total);
    ServerAck(TransferId,Accepted?0:-1);
}
void ANightPilot::ServerPart_Implementation(const FNightChunk& Bytes)
{
    Receive(Bytes);
}
void ANightPilot::ClientPart_Implementation(const FNightChunk& Bytes)
{
    Receive(Bytes);
}
void ANightPilot::ClientReport_Implementation(const FNightFeedback& Feedback)
{
    if(!Feedback.TransferId || Feedback.TransferId!=Sending.Id)return;
    Sending.Window.Confirm(Sending.Total,Feedback.Report,FPlatformTime::Seconds());
    Sending.Ack=FMath::Max(Sending.Ack,FMath::Min(Sending.Total-1,Sending.Window.Acknowledged));
}
void ANightPilot::ServerReport_Implementation(const FNightFeedback& Feedback)
{
    ClientReport_Implementation(Feedback);
}
void ANightPilot::ClientAck_Implementation(uint32 TransferId,int32 Offset)
{
    // A late reply to a cancelled selection cannot affect another upload,
    // even when a player returns immediately to the same skin.
    if(!TransferId || TransferId!=Sending.Id)return;
    if(Offset<0){Sending.Clear();return;}
    if(Offset==0)Sending.Window.Accepted=true;
    if(Offset==Sending.Total && Sending.Offset==Sending.Total)Sending.Ack=Offset;
}
void ANightPilot::ServerAck_Implementation(uint32 TransferId,int32 Offset)
{
    ClientAck_Implementation(TransferId,Offset);
}
