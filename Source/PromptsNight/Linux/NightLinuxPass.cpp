#include "NightLinuxPass.h"
#include "NightKeyring.h"
#include "../NightDiagnostics.h"
#include "../NightRemote.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
    FString Locator()
    {
        return FPaths::ProjectSavedDir()/TEXT("Login/KeyringSlot");
    }
}

void FNightLinuxPass::Restore()
{
    FString Id;
    if(IFileManager::Get().FileSize(*Locator())!=32 || !FFileHelper::LoadFileToString(Id,*Locator()) ||
        !NightRemote::Hex(Id,32))
    {
        NightDiagnostics::Event("keyring no saved sign-in");
        return;
    }
    Slot=Id;
    NightDiagnostics::Event("keyring restoring");
    Loading=Async(EAsyncExecution::ThreadPool,[Id]
    {
        char Value[65]={};
        NightKeyring::Read(TCHAR_TO_UTF8(*Id),Value);
        FString Result=UTF8_TO_TCHAR(Value);
        NightKeyring::Wipe(Value,sizeof Value);
        return Result;
    });
}

void FNightLinuxPass::Remember(const FString& Token)
{
    Forget();
    if(!NightRemote::Hex(Token,64))return;
    Slot=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
    Saving=Async(EAsyncExecution::ThreadPool,[Id=Slot,Secret=Token]()mutable
    {
        char Value[65]={};
        for(int I=0;I<64;++I)Value[I]=char(Secret[I]);
        FMemory::Memzero(Secret.GetCharArray().GetData(),Secret.Len()*sizeof(TCHAR));
        const auto Result=NightKeyring::Store(TCHAR_TO_UTF8(*Id),Value);
        NightKeyring::Wipe(Value,sizeof Value);
        return int(Result);
    });
}

bool FNightLinuxPass::Poll(FString& Token,bool& SaveFailed)
{
    if(Saving.IsValid() && Saving.IsReady())
    {
        const int Mode=Saving.Get();
        Saving.Reset();
        if(!Mode || !FFileHelper::SaveStringToFile(Slot,*Locator(),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        {
            NightDiagnostics::Event(Mode?"keyring locator write failed":"keyring store unavailable");
            SaveFailed=true;
            Forget();
        }
        else NightDiagnostics::Event(Mode==1?"keyring saved on desktop":"keyring saved for Linux login");
    }
    if(!Loading.IsValid() || !Loading.IsReady())return false;
    Token=Loading.Get();
    Loading.Reset();
    NightDiagnostics::Event(Token.IsEmpty()?"keyring unavailable":"keyring restored");
    return NightRemote::Hex(Token,64);
}

void FNightLinuxPass::Forget()
{
    StopReading();
    if(Slot.IsEmpty())return;
    NightDiagnostics::Event("keyring removing sign-in");
    // Drop the locator immediately, even if the keyring is currently locked.
    // Wait for an outstanding store in the worker, never in the lobby.
    IFileManager::Get().Delete(*Locator(),false,true,true);
    Async(EAsyncExecution::ThreadPool,[Id=Slot,Pending=MoveTemp(Saving)]()mutable
    {
        if(Pending.IsValid())Pending.Wait();
        NightKeyring::Forget(TCHAR_TO_UTF8(*Id));
    });
    Saving.Reset();
    Slot.Reset();
}
