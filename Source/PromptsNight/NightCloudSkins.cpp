#include "NightOnline.h"
#include "NightDiagnostics.h"
#include "NightRemote.h"
#include "NightBook.h"
#include "NightPilot.h"
#include "NightHUD.h"
#include "Engine/World.h"
#include "Wardrobe.h"
#include "HttpModule.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IHttpRequest.h"
#include "Misc/FileHelper.h"
#include "Async/Async.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"

THIRD_PARTY_INCLUDES_START
#include <openssl/sha.h>
THIRD_PARTY_INCLUDES_END

using namespace NightRemote;

enum class ENightAssetIssue : uint8
{
    None, Transport, Http, Header, Size, Digest, Portrait, Package, Write, Replace
};

namespace NightCloud
{
    using Issue=ENightAssetIssue;
    static const char* Reason(Issue Problem)
    {
        switch(Problem)
        {
            case Issue::Transport:return "skin transport failed (http, bytes)";
            case Issue::Http:return "skin HTTP rejected (http, bytes)";
            case Issue::Header:return "skin checksum header mismatch (http, bytes)";
            case Issue::Size:return "skin size rejected (http, bytes)";
            case Issue::Digest:return "skin data checksum mismatch (http, bytes)";
            case Issue::Portrait:return "skin PNG rejected (http, bytes)";
            case Issue::Package:return "skin package rejected (http, bytes)";
            case Issue::Write:return "skin cache write failed (http, bytes)";
            case Issue::Replace:return "skin cache replace failed (http, bytes)";
            default:return "skin verified (http, bytes)";
        }
    }
    static const TCHAR* Notice(Issue Problem)
    {
        switch(Problem)
        {
            case Issue::Write:
            case Issue::Replace:return TEXT("Can't save skin. Check disk space and permissions.");
            case Issue::Transport:
            case Issue::Http:return TEXT("Skin download interrupted. Retrying…");
            default:return TEXT("Skin check failed. Downloading again…");
        }
    }
    static bool Valid(const FNightJob& Item)
    {
        return Item.Id.StartsWith(TEXT("p")) && Hex(Item.Id.Mid(1),32) &&
            Hex(Item.Digest,64) && Hex(Item.Portrait,64) && !Item.Title.IsEmpty();
    }
    static FNightJob Read(const Json& Row)
    {
        FNightJob V;
        V.Id=Str(Row,TEXT("id"));
        V.Title=UNightBook::Clean(Str(Row,TEXT("title")),32);
        V.Digest=Str(Row,TEXT("digest"));V.Portrait=Str(Row,TEXT("portrait"));
        V.Prompt=UNightBook::Clean(Str(Row,TEXT("prompt")),240);
        V.Stage=Str(Row,TEXT("state"));V.Ownership=Str(Row,TEXT("ownership"));
        V.Imperfect=Str(Row,TEXT("grade"))==TEXT("imperfect");
        V.Message=UNightBook::Clean(Str(Row,TEXT("message")),120);
        V.Position=FMath::Max(0,int(Num(Row,TEXT("position"))));
        V.Seconds=FMath::Max(0,int(Num(Row,TEXT("seconds"))));
        V.Progress=FMath::Clamp(Num(Row,TEXT("progress")),0.,1.);
        V.Art=Str(Row,TEXT("art")); V.Preview=Str(Row,TEXT("preview")); V.Phase=Str(Row,TEXT("step"));
        V.Lane=Str(Row,TEXT("lane"));V.Reference=Flag(Row,TEXT("hasReference"));
        return V;
    }
    static Issue Validate(const FNightJob& Item,bool Photo,const TArray<uint8>& Bytes)
    {
        if(Bytes.Num()<8 || Bytes.Num()>(Photo?2:44)*1024*1024)return Issue::Size;
        uint8 Hash[SHA256_DIGEST_LENGTH];
        if(!SHA256(Bytes.GetData(),Bytes.Num(),Hash) ||
           !BytesToHex(Hash,UE_ARRAY_COUNT(Hash)).Equals(Photo?Item.Portrait:Item.Digest,ESearchCase::IgnoreCase))return Issue::Digest;
        if(Photo)
        {
            constexpr uint8 Signature[]={137,80,78,71,13,10,26,10};
            return FMemory::Memcmp(Bytes.GetData(),Signature,8)==0?Issue::None:Issue::Portrait;
        }
        return UWardrobe::CheckPackage(Item.Id,Bytes)?Issue::None:Issue::Package;
    }
    static bool Check(const FNightJob& Item,bool Photo,const TArray<uint8>& Bytes)
    {
        return Validate(Item,Photo,Bytes)==Issue::None;
    }
}

// The studio can repair an existing skin without changing its ownership
// key. A previous verification only describes that exact pair of files.
void UNightOnline::Remember(const FNightJob& Item)
{
    if(const auto* Old=Inventory.Find(Item.Id);Old &&
        (Old->Digest!=Item.Digest || Old->Portrait!=Item.Portrait))
    {
        Verified.Remove(Item.Id);
        RetryAssets.Remove(Item.Id);
    }
    Inventory.Add(Item.Id,Item);
}

void UNightOnline::ReadQueue(const Json& Info)
{
    const Json Free=Object(Info,TEXT("free"));
    WorkerReady=Flag(Free,TEXT("online"));CanPay=Flag(Info,TEXT("canPay"));
    TestPayments=Flag(Info,TEXT("test"));
    QueueCount=int(Num(Free,TEXT("waiting")));FreeSeconds=int(Num(Free,TEXT("seconds")));
}
void UNightOnline::Profiles()
{
    Fetching=true;
    NextAssets=FPlatformTime::Seconds()+20.;
    Call(TEXT("/v1/skins"),nullptr,[this](const FNightReply& R)
    {
        Fetching=false;
        if(!R.Good()){Error(R.Error(),false);return;}
        ReadQueue(Object(R.Data,TEXT("queue")));
        const auto* Previous=CurrentJob();
        const FString Active=Previous?Previous->Id:FString();
        Jobs.Reset();
        for(const auto& Row:Rows(R.Data,TEXT("skins")))
        {
            FNightJob Item=NightCloud::Read(Row);
            if(!UNightBook::IsTrialKey(Item.Id) || UWardrobe::IsHouse(Item.Id))continue;
            if(Item.Stage==TEXT("ready") && NightCloud::Valid(Item))
            {
                Remember(Item);
                if(Item.Id==Active && Item.Ownership==TEXT("trial"))
                {
                    PendingEquip=Item.Id;
                    NextStats=0.;
                }
            }
            if(Item.Id==Active && (Item.Stage==TEXT("failed") || Item.Stage==TEXT("refunded")))
                Error(Item.Message.IsEmpty()?TEXT("Skin creation failed. Open the studio for details."):Item.Message);
            Jobs.Add(MoveTemp(Item));
        }
        PreviewJob();
        NextAssets=FPlatformTime::Seconds()+(CurrentJob()?5.:20.);
    });
}
void UNightOnline::PreviewJob()
{
    // Private transient artwork never enters the installable skin cache.
    const auto* Active=CurrentJob();
    if(!Active || !Active->Active() || !Hex(Active->Preview,64) ||
       (Active->Art!=TEXT("concept") && Active->Art!=TEXT("bind")))
    {
        Sketch=nullptr;
        SketchKey.Reset(); SketchPending.Reset();
        return;
    }
    const FString Token=Active->Id+Active->Preview;
    if(Token==SketchKey || Token==SketchPending)return;
    SketchPending=Token;
    Sketch=nullptr; SketchKey.Reset();
    auto Request=FHttpModule::Get().CreateRequest();
    Request->SetVerb(TEXT("GET"));
    Request->SetURL(NightRemote::Endpoint(Sandbox)+TEXT("/v1/skins/")+Active->Id+TEXT("/preview?v=")+Active->Preview);
    Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+Auth);
    Request->SetTimeout(14.f);
    Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
    Request->OnProcessRequestComplete().BindWeakLambda(this,
        [this,Token,Generation=Serial](FHttpRequestPtr,FHttpResponsePtr Reply,bool OK)
        {
            if(Serial!=Generation || Token!=SketchPending)return;
            SketchPending.Reset();
            const auto* Item=CurrentJob();
            if(!Item || !Item->Active() || Item->Id+Item->Preview!=Token || !OK || !Reply ||
               Reply->GetResponseCode()!=200)return;
            const auto& Data=Reply->GetContent();
            FNightJob Photo;
            Photo.Portrait=Item->Preview;
            if(Data.Num()<32 || !NightCloud::Check(Photo,true,Data))return;
            // The server emits a new PNG at 448 px or less per side.
            auto Size=[&](int Offset){ return (uint32(Data[Offset])<<24)|(uint32(Data[Offset+1])<<16)|
                (uint32(Data[Offset+2])<<8)|uint32(Data[Offset+3]); };
            if(Size(16)>448 || Size(20)>448 || Size(16)<1 || Size(20)<1)return;
            Sketch=FImageUtils::ImportBufferAsTexture2D(Data);
            if(Sketch){Sketch->NeverStream=true; SketchKey=Token;}
        });
    if(!Request->ProcessRequest())SketchPending.Reset();
}
FString UNightOnline::ReadOpponent(const Json& Row)
{
    if(!Row)return {};
    auto Item=NightCloud::Read(Row);
    if(UWardrobe::Starters().Contains(Item.Id))return Item.Id;
    if(!NightCloud::Valid(Item))return {};
    // A visible opponent carries no equip rights. Retain any stronger
    // existing entitlement when its package is repaired in place.
    if(const auto* Old=Inventory.Find(Item.Id))
    {
        Item.Ownership=Old->Ownership;
        Item.Imperfect=Old->Imperfect;
        Item.Prompt=Old->Prompt;
        Item.Stage=Old->Stage;
    }
    else Item.Stage=TEXT("rival");
    Remember(Item);
    return Item.Id;
}
void UNightOnline::Locker()
{
    if(LockerSync || !PendingScores.IsEmpty())return;
    LockerSync=true;
    Call(TEXT("/v1/locker?draw=1&history=1&retired=1"),nullptr,[this](const FNightReply& R)
    {
        LockerSync=false;
        const auto Assignment=R.Good()?Object(R.Data,TEXT("assigned")):nullptr;
        if(!Assignment || !PendingScores.IsEmpty())
        {
            if(!LockerReady)NextStats=FPlatformTime::Seconds()+4.;
            return;
        }
        auto Pick=NightCloud::Read(Assignment);
        if(!Pick.Id.IsEmpty() && !UWardrobe::Starters().Contains(Pick.Id) && !NightCloud::Valid(Pick))return;
        BlenderPick=Pick.Id;
        OwnTrial=Num(Assignment,TEXT("wins"),0)<0;
        WaitingTrials.Reset();
        Acquired.Reset();
        for(const auto& Row:Rows(R.Data,TEXT("locker")))
        {
            auto Item=NightCloud::Read(Row);
            if(!UNightBook::IsTrialKey(Item.Id))continue;
            int Victories=FMath::Clamp(int(Num(Row,TEXT("wins"),-1.)),-1,100000);
            Acquired.Add(Item.Id,Victories);
            if(!NightCloud::Valid(Item))continue;
            if(Victories<0 && Item.Id!=BlenderPick)WaitingTrials.Add(Item.Title);
            Item.Ownership=Victories<0?TEXT("trial"):Victories>0?TEXT("kept"):TEXT("blended");
            if(const auto* Previous=Inventory.Find(Item.Id))Item.Prompt=Previous->Prompt;
            Remember(Item);
        }
        if(NightCloud::Valid(Pick))
        {
            Pick.Ownership=OwnTrial?TEXT("trial"):TEXT("blended");
            if(const auto* Prev=Inventory.Find(Pick.Id))Pick.Prompt=Prev->Prompt;
            Remember(Pick);
        }
        Legacy.Reset();
        for(const auto& Row:Rows(R.Data,TEXT("records")))
        {
            const FString Id=Str(Row,TEXT("id"));
            if(!UNightBook::IsTrialKey(Id))continue;
            auto Read=[&](const TCHAR* Name){return int(FMath::Clamp(Num(Row,Name),0.,1.e9));};
            FNightLegacy D;
            D.Plays=Read(TEXT("plays")); D.Tags=Read(TEXT("tags")); D.Best=Read(TEXT("best"));
            D.Games=Read(TEXT("games")); D.Crowns=Read(TEXT("crowns"));
            D.Eliminations=Read(TEXT("eliminations")); D.Keepers=Read(TEXT("owners"));
            D.Original=Flag(Row,TEXT("created"));
            D.First=int64(FMath::Clamp(Num(Row,TEXT("first")),0.,253402300799.));
            D.Last=int64(FMath::Clamp(Num(Row,TEXT("last")),0.,253402300799.));
            Legacy.Add(Id,D);
        }
        for(const auto& Row:Rows(R.Data,TEXT("retired")))
        {
            const FString Id=Str(Row,TEXT("id"));
            if(UNightBook::IsTrialKey(Id) && !UWardrobe::IsHouse(Id) &&
               Id!=BlenderPick && !Acquired.Contains(Id))RetiredTrials.Add(Id);
        }
        ReturningSkin=ReadOpponent(Object(R.Data,TEXT("return")));
        IsRematch=Flag(R.Data,TEXT("rematch"));
        LockerReady=true;
        RefreshPending=true;
#if !UE_BUILD_SHIPPING
        UE_LOG(LogTemp,Display,TEXT("Night remote locker %d rights, %d generated"),Acquired.Num(),Inventory.Num());
#endif
    });
}
const FNightJob* UNightOnline::CurrentJob() const
{
    return Jobs.FindByPredicate([](const FNightJob& Entry){return Entry.Active() || Entry.Stage==TEXT("checkout");});
}
FString UNightOnline::QueueLabel() const
{
    if(Submitting)return TEXT("Sending your request…");
    if(!Downloading.IsEmpty())return TEXT("Downloading and checking game art…");
    if(const auto* J=CurrentJob())
    {
        if(J->Stage==TEXT("checkout"))return TEXT("Finish checkout on the website");
        if(J->Lane==TEXT("free") && !WorkerReady)return TEXT("Waiting for Sabin to reconnect");
        const int Minutes=FMath::Max(1,(J->Seconds+59)/60);
        if(J->Stage==TEXT("queued"))return FString::Printf(TEXT("Queue #%d    •    About %d min"),FMath::Max(1,J->Position),Minutes);
        return FString::Printf(TEXT("%d%%    •    About %d min left"),int(J->Progress*100.),Minutes);
    }
    if(!SignedIn())return TEXT("Sign in to send a prompt and sync your skins.");
    if(FreeSeconds<=0)return TEXT("Checking the free queue…");
    if(!WorkerReady)return TEXT("Sabin is offline. Your place in line is saved.");
    return FString::Printf(TEXT("Free queue    •    %d ahead    •    About %d min"),QueueCount,FMath::Max(1,(FreeSeconds+59)/60));
}
void UNightOnline::OpenStudio(const FString& Prompt)
{
    if(Sandbox)return;
    FString Address=Site+TEXT("/studio");
    if(!Prompt.IsEmpty())Address+=TEXT("#from-game=")+FGenericPlatformHttp::UrlEncode(UNightBook::Clean(Prompt,240));
    FPlatformProcess::LaunchURL(*Address,nullptr,nullptr);
    NextAssets=FPlatformTime::Seconds()+3.;
}
void UNightOnline::Create(const FString& Text)
{
    const FString Prompt=UNightBook::Clean(Text,240).TrimStartAndEnd();
    if(!SignedIn() || !LocalGame() || Submitting || CurrentJob() || Prompt.Len()<3 || Matched())return;
    // Keep the request ID across timeouts so a retry cannot start another job.
    if(NewJob.IsEmpty() || NewPrompt!=Prompt)NewJob=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    NewPrompt=Prompt;
    Submitting=true;
    auto Body=New();
    Body->SetStringField(TEXT("request"),NewJob);Body->SetStringField(TEXT("prompt"),Prompt);
    Body->SetStringField(TEXT("lane"),TEXT("free"));
    Call(TEXT("/v1/skins"),Body,[this](const FNightReply& R)
    {
        Submitting=false;
        NextAssets=0.;
        if(!R.Good()){Error(R.Error());return;}
        const FString Key=Str(R.Data,TEXT("id"));
        if(!UNightBook::IsTrialKey(Key) || UWardrobe::IsHouse(Key))return;
        PendingEquip=Key;
        NewJob.Reset();
        if(Pilot.IsValid())
        {
            Pilot->Draft.Reset();
            if(Pilot->Modal==ENightPopup::Prompt)Pilot->Popup(ENightPopup::None);
            Pilot->Toast(TEXT("Added to the free queue. You can play while it runs."),5.f);
        }
    });
}
void UNightOnline::CancelSkin(const FString& Id)
{
    auto* Item=CurrentJob();
    if(!Item || Item->Id!=Id || !UNightBook::IsTrialKey(Id) || Submitting || !SignedIn())return;
    Submitting=true;
    Call(TEXT("/v1/skins/")+Id+TEXT("/cancel"),New(),[this](const FNightReply& R)
    {
        Submitting=false;
        NextAssets=0.;
        if(!R.Good())Error(R.Error());
        else PendingEquip.Reset();
    });
}

bool UNightOnline::HasSyncedSkin(const FString& Key) const
{
    return UWardrobe::IsHouse(Key) || (Verified.Contains(Key) && IFileManager::Get().FileExists(*UWardrobe::PathFor(Key)));
}

// A separate, session-only index. Nothing in this list counts as an
// assignment, entitles the user to equip a skin, or enters a local save.
void UNightOnline::RefreshLab()
{
    if(LoadingLab || !MayUseLab())return;
    PendingCatalog.Reset();
    LoadingLab=true;
    NextLab=FPlatformTime::Seconds()+45.;
    LabPage({});
}
void UNightOnline::LabPage(const FString& Before)
{
    FString Path=TEXT("/v1/lab/skins");
    if(!Before.IsEmpty())Path+=TEXT("?before=")+Before;
    Call(Path,nullptr,[this,Before](const FNightReply& R)
    {
        if(!MayUseLab() || !R.Good())
        {
            LoadingLab=false;
            PendingCatalog.Reset();
            if(R.Status==403)
            {
                LabAllowed=false;
                LabCatalog.Reset();LabPictures.Reset();
            }
            else Error(TEXT("Motion Lab catalog unavailable. Retrying shortly."));
            return;
        }
        for(const auto& Row:Rows(R.Data,TEXT("skins")))
        {
            FNightJob Item=NightCloud::Read(Row);
            if(!NightCloud::Valid(Item))continue;
            Item.Stage=TEXT("rival");
            PendingCatalog.Add(Item.Id,Item);
        }
        const FString Next=Str(R.Data,TEXT("next"));
        if(!Next.IsEmpty() && Next.Len()<=19 && Next.IsNumeric() && FCString::Atoi64(*Next)>0 &&
           (Before.IsEmpty() || FCString::Atoi64(*Next)<FCString::Atoi64(*Before)))
        {
            LabPage(Next);
            return;
        }
        LoadingLab=false;
        for(const auto& Pair:LabCatalog)
        {
            const auto* Newer=PendingCatalog.Find(Pair.Key);
            if(!Newer || Pair.Value.Portrait!=Newer->Portrait)
            {
                LabPictures.Remove(Pair.Key);
                RecentlySeen.Remove(Pair.Key);
                PictureRetry.Remove(Pair.Key);
            }
        }
        LabCatalog=MoveTemp(PendingCatalog);
        // Invalidate an old verified package only on a real asset revision.
        // Preserve any personal rights and prompt independently of the lab.
        for(const auto& Pair:LabCatalog)
        {
            if(const auto* Prior=Inventory.Find(Pair.Key))
            {
                auto Item=*Prior;
                Item.Digest=Pair.Value.Digest;
                Item.Portrait=Pair.Value.Portrait;
                Item.Title=Pair.Value.Title;
                Remember(Item);
            }
        }
#if !UE_BUILD_SHIPPING
        UE_LOG(LogTemp,Display,TEXT("Night lab catalog ready: %d generated"),LabCatalog.Num());
#endif
    });
}

void UNightOnline::AppendLab(TArray<FString>& List) const
{
    if(!MayUseLab())return;
    for(const auto& Entry:LabCatalog)List.Add(Entry.Key);
}

// Fetch only portraits the operator is actually looking at. Keep them
// separate from the HUD's ordinary skin cache and bound the working set.
UTexture2D* UNightOnline::LabPortrait(const FString& Key)
{
    const auto* Item=LabItem(Key);
    if(!Item)return nullptr;
    if(auto* Pic=LabPictures.Find(Key))
    {
        RecentlySeen.Remove(Key);RecentlySeen.Add(Key);
        return Pic->Get();
    }
    if(RequestingPictures.Num()>=4 || RequestingPictures.Contains(Key) ||
       PictureRetry.FindRef(Key)>FPlatformTime::Seconds())return nullptr;
    RequestingPictures.Add(Key);
    auto Request=FHttpModule::Get().CreateRequest();
    Request->SetURL(NightRemote::Endpoint(Sandbox)+TEXT("/v1/skins/")+Key+TEXT("/portrait"));
    Request->SetVerb(TEXT("GET"));
    Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+Auth);
    Request->SetTimeout(18.f);
    Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
    Request->OnProcessRequestComplete().BindWeakLambda(this,
        [this,Key,Version=Item->Portrait,Generation=Serial](FHttpRequestPtr,FHttpResponsePtr Reply,bool OK)
        {
            if(Generation!=Serial)return;
            RequestingPictures.Remove(Key);
            const auto* Current=LabItem(Key);
            if(!Current || Version!=Current->Portrait)return;
            PictureRetry.Add(Key,FPlatformTime::Seconds()+30.);
            if(!OK || !Reply || Reply->GetResponseCode()!=200 || Reply->GetHeader(TEXT("X-Checksum-SHA256"))!=Version ||
                !NightCloud::Check(*Current,true,Reply->GetContent()))return;
            const auto& Bytes=Reply->GetContent();
            if(Bytes.Num()<32)return;
            for(int I:{16,20})
            {
                const uint32 N=(uint32(Bytes[I])<<24)|(uint32(Bytes[I+1])<<16)|(uint32(Bytes[I+2])<<8)|Bytes[I+3];
                if(!N || N>2048)return;
            }
            if(auto* Pic=FImageUtils::ImportBufferAsTexture2D(Bytes))
            {
                Pic->NeverStream=true;
                PictureRetry.Remove(Key);
                RecentlySeen.Add(Key);
                LabPictures.Add(Key,Pic);
                while(RecentlySeen.Num()>32)
                {
                    LabPictures.Remove(RecentlySeen[0]);
                    RecentlySeen.RemoveAt(0);
                }
            }
        });
    if(!Request->ProcessRequest())
    {
        RequestingPictures.Remove(Key);
        PictureRetry.Add(Key,FPlatformTime::Seconds()+12.);
    }
    return nullptr;
}
// A failed background preview must never replace a party error or leave
// a warning behind after a later poll, a new selection or a successful retry.
FString UNightOnline::SkinNotice() const
{
    if(!Book || SkinReady() || RetryAssets.IsEmpty())return {};
    const FString* Keys[]={&Book->Selected,&PendingEquip,&BlenderPick};
    for(const FString* Key:Keys)
        if(const auto* Retry=RetryAssets.Find(*Key);Retry && !Retry->Notice.IsEmpty())return Retry->Notice;
    return {};
}
void UNightOnline::Download()
{
    // The lobby downloads one selection at a time. A large match may need
    // many distinct packages. Bound parallel decompression and HTTP work.
    const int Limit=Matched()?4:1;
    if(Downloading.Num()>=Limit || !SignedIn() || Book->Committed())return;
    const double Now=FPlatformTime::Seconds();
    auto Needed=[this,Now](const FString& Key)
    {
        if(Key.IsEmpty() || UWardrobe::IsHouse(Key) || RetiredTrials.Contains(Key) || Downloading.Contains(Key) ||
           Verified.Contains(Key))return false;
        if(const auto* Retry=RetryAssets.Find(Key);Retry && Retry->At>Now)return false;
        if(const auto* Item=Inventory.Find(Key);Item && NightCloud::Valid(*Item))
        {
            Install(*Item);
            return true;
        }
        return false;
    };
    if(Matched())
    {
        // Verify actual competitors before any optional returning rivals.
        for(const auto& Seat:Seats)if(Needed(Seat.Skin) && Downloading.Num()>=Limit)return;
        for(const auto& Seat:Seats)if(Needed(Seat.Opponent) && Downloading.Num()>=Limit)return;
        return;
    }
    if(auto* Local=Pilot.Get();Local && Local->Screen==ENightScreen::Studio && MayUseLab())
    {
        const FString& Key=Local->StudioKey;
        if(const auto* Item=LabItem(Key))
        {
            if(!Inventory.Contains(Key))Remember(*Item);
            if(Needed(Key))return;
        }
    }
    if(Needed(BlenderPick) || Needed(PendingEquip) || Needed(Book->Selected))return;
    for(const auto& Member:Party)if(Member.Id!=Account && Needed(Member.Skin))return;
    if(Needed(ReturningSkin))return;
    for(const auto& Job:Jobs)if(Needed(Job.Id))return;
    for(const auto& Pair:Acquired)if(Needed(Pair.Key))return;
}
void UNightOnline::Install(const FNightJob& Item)
{
    if(Downloading.Contains(Item.Id) || !NightCloud::Valid(Item))return;
    Downloading.Add(Item.Id);
    Retrieve(Item,false);
}
void UNightOnline::Retrieve(FNightJob Item,bool Photo,bool Network)
{
    using Issue=ENightAssetIssue;
    // Hash, decompress and validate PNS off the game thread before an
    // atomic rename. A corrupt cache entry is re-fetched once from HTTPS.
    const FString Path=Photo?UWardrobe::CustomRoot()/(Item.Id+TEXT(".png")):UWardrobe::PathFor(Item.Id);
    const int Generation=Serial;
    TWeakObjectPtr<UNightOnline> Weak=this;
    auto Check=[Weak,Generation,Path,Item,Photo,Network](TArray<uint8> Bytes)
    {
        Async(EAsyncExecution::ThreadPool,[Weak,Generation,Path,Item,Photo,Network,Raw=MoveTemp(Bytes)]()mutable
        {
            auto& Files=IFileManager::Get();
            if(!Network && Files.FileSize(*Path)>0 && Files.FileSize(*Path)<=(Photo?2:44)*1024*1024)
                FFileHelper::LoadFileToArray(Raw,*Path);
            auto Problem=NightCloud::Validate(Item,Photo,Raw);
            if(Problem==Issue::None && Network)
            {
                Files.MakeDirectory(*FPaths::GetPath(Path),true);
                const FString Temp=Path+TEXT(".")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".part");
                if(!FFileHelper::SaveArrayToFile(Raw,*Temp))Problem=Issue::Write;
                else if(!Files.Move(*Path,*Temp,true,false,false,true))Problem=Issue::Replace;
                if(Problem!=Issue::None)Files.Delete(*Temp,false,true);
            }
            AsyncTask(ENamedThreads::GameThread,[Weak,Generation,Item,Photo,Network,Problem,Size=Raw.Num()]()
            {
                if(auto* Self=Weak.Get();Self && Self->Serial==Generation)Self->Received(Item,Photo,Problem,Network,Network?200:0,Size);
            });
        });
    };
    if(!Network){Check({});return;}
    auto Request=FHttpModule::Get().CreateRequest();
    Request->SetURL(NightRemote::Endpoint(Sandbox)+TEXT("/v1/skins/")+Item.Id+(Photo?TEXT("/portrait"):TEXT("/skin")));
    Request->SetVerb(TEXT("GET"));
    Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+Auth);
    if(RetryAssets.Contains(Item.Id))Request->SetHeader(TEXT("Cache-Control"),TEXT("no-cache"));
    Request->SetTimeout(90.f);
    Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
    auto Processed=MakeShared<bool>(false);
    auto Finish=[this,Generation,Item,Photo,Check,Processed](FHttpRequestPtr Sent,FHttpResponsePtr Reply,bool OK)
    {
        if(*Processed || Generation!=Serial)return;
        *Processed=true;
        const int HttpCode=Reply?Reply->GetResponseCode():0;
        const int Size=Reply?Reply->GetContent().Num():0;
        Issue Problem=Issue::None;
        if(!OK || !Reply)Problem=Issue::Transport;
        else if(HttpCode!=200)Problem=Issue::Http;
        else if(Size>(Photo?2:44)*1024*1024)Problem=Issue::Size;
        else if(!Reply->GetHeader(TEXT("X-Checksum-SHA256")).Equals(Photo?Item.Portrait:Item.Digest,ESearchCase::IgnoreCase))
            Problem=Issue::Header;
        if(Problem!=Issue::None)
        {
            Received(Item,Photo,Problem,true,HttpCode,Size);
            return;
        }
        Check(Reply->GetContent());
    };
    Request->OnProcessRequestComplete().BindWeakLambda(this,Finish);
    if(!Request->ProcessRequest())Finish(Request,nullptr,false);
}
void UNightOnline::Received(FNightJob Item,bool Photo,ENightAssetIssue Issue,bool Network,int HttpCode,int Size)
{
    using Problem=ENightAssetIssue;
    const bool Valid=Issue==Problem::None;
    // An older request can finish after the next locker poll. Never mark
    // the replacement ready using the previous download's hashes.
    const auto* Current=Inventory.Find(Item.Id);
    if(!Current || Current->Digest!=Item.Digest || Current->Portrait!=Item.Portrait)
    {
        Downloading.Remove(Item.Id);
        return;
    }
    if(!Valid && !Network)
    {
        if(Size>0)NightDiagnostics::Event("skin cache rejected (portrait, bytes)",Photo,Size);
        Retrieve(Item,Photo,true);
        return;
    }
    if(Valid && !Photo){Retrieve(Item,true);return;}
    Downloading.Remove(Item.Id);
    if(Valid)
    {
        if(const auto* Retry=RetryAssets.Find(Item.Id))
            NightDiagnostics::Event("skin download recovered (attempts, match)",Retry->Attempts,Matched());
        RetryAssets.Remove(Item.Id);
        // Until both assets pass verification, leave the old actor on the
        // pedestal. Prime will prepare its replacement off the game thread.
        if(auto* Local=Pilot.Get())
        {
            if(auto* HUD=Cast<ANightHUD>(Local->GetHUD()))HUD->Textures.Remove(Item.Id);
            if(auto* World=Local->GetWorld())
                if(auto* Closet=World->GetSubsystem<UWardrobe>())Closet->RefreshCustom(Item.Id);
        }
        Verified.Add(Item.Id);
        RefreshPending=true;
#if !UE_BUILD_SHIPPING
        UE_LOG(LogTemp,Display,TEXT("Night verified skin and portrait from service, validated package"));
#endif
    }
    else
    {
        const bool InMatch=Matched() && Seats.ContainsByPredicate([&](const auto& Seat)
            {return Seat.Skin==Item.Id || Seat.Opponent==Item.Id;});
        const bool Mine=Item.Id==BlenderPick || Item.Id==PendingEquip || (Book && Book->Selected==Item.Id);
        const bool Preview=Party.ContainsByPredicate([&](const auto& Member){return Member.Id!=Account && Member.Skin==Item.Id;});
        const bool Lab=Pilot.IsValid() && Pilot->Screen==ENightScreen::Studio && Pilot->StudioKey==Item.Id && MayUseLab();
        // Party members can change outfits during the request. A revoked
        // preview is expected. Do not retry it or raise a lobby error.
        if(!InMatch && !Mine && !Preview && !Lab && Item.Id!=ReturningSkin && !Acquired.Contains(Item.Id) &&
           !Jobs.ContainsByPredicate([&](const auto& Job){return Job.Id==Item.Id;}))
        {
            RetryAssets.Remove(Item.Id);
            NightDiagnostics::Event("skin preview no longer needed (http, portrait)",HttpCode,Photo);
            return;
        }
        const bool Disk=Issue==Problem::Write || Issue==Problem::Replace;
        auto& Retry=RetryAssets.FindOrAdd(Item.Id);
        const int Attempt=++Retry.Attempts;
        const int Delay=Disk?22:Attempt==1?2:Attempt==2?6:22;
        Retry.At=FPlatformTime::Seconds()+Delay;
        // Refresh stale metadata once. The selection priority and the
        // normal concurrency bounds still apply when the retry is due.
        if(Attempt==1 && !InMatch && (HttpCode==404 || Issue==Problem::Header))
        {
            NextSocial=0.;
            if(Mine)NextStats=0.;
        }
        if(Attempt<=3 || Attempt%10==0)
        {
            NightDiagnostics::Event(NightCloud::Reason(Issue),HttpCode,Size);
            NightDiagnostics::Event(InMatch?"match skin retry (portrait, seconds)":
                Mine?"local skin retry (portrait, seconds)":Preview?"party preview retry (portrait, seconds)":
                "background skin retry (portrait, seconds)",Photo,Delay);
        }
        // Keep background work quiet. An interrupted transfer often
        // resolves before the user even opens the locker.
        if(Disk || Attempt>=2)Retry.Notice=NightCloud::Notice(Issue);
        if((Disk?Attempt==1:Attempt==2) && (InMatch || Mine || Lab))
            if(auto* Local=Pilot.Get())Local->Toast(Retry.Notice,4.4f);
    }
}
void UNightOnline::InstallResults(ANightPilot& Local)
{
    if(!RefreshPending || !LockerReady || Book->Committed() || Locked() || !PendingScores.IsEmpty())return;
    RefreshPending=false;
    bool Dirty=false;
    // Only the signed-in owner's explicit tombstone authorizes cache cleanup.
    // Wait for the results screen and any active file writer to finish first.
    for(const auto& Key:RetiredTrials)
    {
        if(ClearedTrials.Contains(Key) || Downloading.Contains(Key) || Key==BlenderPick || Acquired.Contains(Key))continue;
        auto* Skin=Book->Find(Key);
        if(Skin && Skin->Kept())continue;
        if(Skin && !Skin->Retired())
        {
            Skin->Imperfect=true;
            Skin->Right=ENightRight::Retired;
            Dirty=true;
        }
        if(Key==PendingEquip)PendingEquip.Reset();
        Inventory.Remove(Key);
        Verified.Remove(Key);
        RetryAssets.Remove(Key);
        Jobs.RemoveAll([&](const FNightJob& Item){return Item.Id==Key;});
        if(auto* HUD=Cast<ANightHUD>(Local.GetHUD()))HUD->Textures.Remove(Key);
        if(auto* World=Local.GetWorld())
            if(auto* Closet=World->GetSubsystem<UWardrobe>())Closet->RefreshCustom(Key);
        auto& Files=IFileManager::Get();
        if(Files.Delete(*UWardrobe::PathFor(Key)) &&
           Files.Delete(*(UWardrobe::CustomRoot()/(Key+TEXT(".png")))))ClearedTrials.Add(Key);
    }
    auto Rights=[&](FNightSkin& Skin,int Won)
    {
        if(Won>0 && (!Skin.Kept() || Skin.Victories<Won))
        {
            Skin.Right=ENightRight::Won;
            Skin.Victories=Won;
            Dirty=true;
        }
        else if(Won<0 && Skin.Imperfect && Skin.Retired())
        {
            // An authoritative retry may have restored the original trial.
            Skin.Right=ENightRight::Trial;
            Dirty=true;
        }
        else if(Won==0 && Skin.Right==ENightRight::Trial)
        {
            Skin.Right=Skin.Imperfect?ENightRight::Retired:ENightRight::Blended;
            Dirty=true;
        }
    };
    for(const auto& Pair:Acquired)
        if(auto* Skin=Book->Find(Pair.Key))Rights(*Skin,Pair.Value);
    for(const auto& Pair:Inventory)
    {
        const auto& Item=Pair.Value;
        if(!Verified.Contains(Item.Id) || Item.Stage==TEXT("rival"))continue;
        // A completed download can outlive its trial. Only a current grant
        // can put a private skin back into the locker after reconciliation.
        if(Item.Imperfect && Item.Id!=BlenderPick && !Acquired.Contains(Item.Id))continue;
        auto* Skin=Book->Find(Item.Id);
        if(!Skin)
        {
            Skin=&Book->Skins.Add_GetRef(FNightSkin{Item.Id,Item.Title,Item.Prompt.IsEmpty()?TEXT("From the Blender"):Item.Prompt});
            Dirty=true;
            if(Item.Ownership==TEXT("trial") && Item.Id!=BlenderPick)Local.Toast(Item.Title+TEXT(" is waiting in your locker."),5.);
        }
        if(Item.Imperfect && !Skin->Imperfect)
        {
            Skin->Imperfect=true;
            Dirty=true;
        }
        const int ByJob=Item.Ownership==TEXT("kept")?1:Item.Ownership==TEXT("blended")?0:-1;
        const int* Count=Acquired.Find(Item.Id);
        Rights(*Skin,Count?*Count:ByJob);
        if(Item.Id==PendingEquip)PendingEquip.Reset();
    }
    // A cached guest profile, a finished download or a client-supplied ID
    // cannot confer ownership on an account. The synchronized win list can.
    for(auto& S:Book->Skins)
    {
        if(const auto* D=Legacy.Find(S.Key);D && S.Record!=*D)
        {
            S.Record=*D;
            Dirty=true;
        }
        if(S.Imperfect && !S.Retired() && S.Key!=BlenderPick && !Acquired.Contains(S.Key))
        {
            // Another device may have settled the trial since our last visit.
            S.Victories=0;
            S.Right=ENightRight::Retired;
            Dirty=true;
        }
        if(!S.Kept() || Acquired.FindRef(S.Key)>0)continue;
        S.Victories=0;
        S.Right=S.Imperfect?ENightRight::Retired:ENightRight::Blended;
        Dirty=true;
    }
    Book->Counterpart=ReturningSkin;
    const FString Recovered=IsRematch?BlenderPick:FString();
    const bool NewChance=!Recovered.IsEmpty() && Book->Rematch!=Recovered;
    Dirty|=Book->Rematch!=Recovered;
    Book->Rematch=Recovered;
    if(BlenderPick.IsEmpty() || (HasSyncedSkin(BlenderPick) && Book->Find(BlenderPick)))
    {
        const bool Changed=Book->Assigned()!=BlenderPick;
        const FString Before=Book->Selected;
        Book->SetAssignment(BlenderPick,Drawing || NewChance || ((OwnTrial || IsRematch) && Changed));
        if(!HasSyncedSkin(Book->Selected) && !BlenderPick.IsEmpty())Book->Draw();
        if(IsRematch && (Drawing || Changed || NewChance))
            Local.Toast(TEXT("Second chance   /   ")+Book->Title(BlenderPick));
        else if(Drawing || (OwnTrial && Changed))
            Local.Toast((OwnTrial?TEXT("Your trial   /   "):TEXT("Random draw   /   "))+Book->Title(BlenderPick));
        Drawing=false;
        Dirty|=Changed || Before!=Book->Selected;
    }
    if(Dirty)
    {
        Book->Write();
        Local.RosterChanged();
    }
}
void UNightOnline::DrawSkin()
{
    if(!SignedIn() || !LocalGame() || Locked() || Saving() || Drawing || !Pilot.IsValid())return;
    const bool WasDraw=Book->Selected==Book->Assigned();
    if(LockerReady && BlenderPick==Book->Assigned() && Book->Draw())
    {
        Pilot->RosterChanged();
        if(!WasDraw)Pilot->Toast(TEXT("Your draw   /   ")+Book->Title(Book->Selected));
        return;
    }
    if(LockerReady && BlenderPick.IsEmpty())
    {
        Pilot->Toast(TEXT("You own every available skin."));
        return;
    }
    Drawing=true;
    Locker();
    RefreshPending=true;
}
