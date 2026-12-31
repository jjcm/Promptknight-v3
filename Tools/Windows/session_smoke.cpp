// Build in a Developer Command Prompt with the matching Windows SDK.
// cl /W4 /WX /EHsc /std:c++17 session_smoke.cpp Advapi32.lib
// Use a fresh synthetic suffix, run each step as a separate process.
#include <windows.h>
#include <wincred.h>
#include <cstdio>
#include <cwchar>
#include "../../Source/PromptsNight/Windows/NightWindowsSession.h"

int wmain(int argc,wchar_t** argv)
{
    using namespace NightWindowsSession;
    if(argc!=3 || wcslen(argv[2])!=16 || wcsspn(argv[2],L"0123456789abcdef")!=16)return 2;
    wchar_t Name[96]{};
    if(swprintf_s(Name,L"PromptKnight/QA/isolated/%ls",argv[2])<=0)return 2;
    auto Is=[&](const wchar_t* Op){return wcscmp(argv[1],Op)==0;};
    auto Check=[](unsigned long Value,unsigned long Expected)
    {
        if(Value==Expected)return true;
        std::printf("Unexpected Windows status %lu (expected %lu)\n",Value,Expected);
        return false;
    };
    Secret Token;
    if(Is(L"empty"))return Check(Fetch(Name,Token),ERROR_NOT_FOUND)?0:3;
    if(Is(L"remove"))return Check(Remove(Name),ERROR_SUCCESS)?0:4;
    if(Is(L"save") || Is(L"replace"))
    {
        for(auto& Byte:Token.Bytes)Byte=Is(L"save")?'e':'6';
        return Check(Save(Name,Token),ERROR_SUCCESS)?0:5;
    }
    if(Is(L"invalid"))
    {
        for(auto& Byte:Token.Bytes)Byte='M';
        if(!Check(Save(Name,Token),ERROR_INVALID_DATA))return 6;
        CREDENTIALW Bad{};
        Bad.Type=CRED_TYPE_GENERIC;
        Bad.TargetName=Name;
        Bad.Persist=CRED_PERSIST_LOCAL_MACHINE;
        Bad.CredentialBlobSize=Size-1;
        Bad.CredentialBlob=Token.Bytes;
        if(!CredWriteW(&Bad,0) || !Check(Fetch(Name,Token),ERROR_INVALID_DATA))return 7;
        for(unsigned char Byte:Token.Bytes)if(Byte)return 8;
        return 0;
    }
    if(!Is(L"restore") && !Is(L"replaced"))return 2;
    if(!Check(Fetch(Name,Token),ERROR_SUCCESS))return 9;
    for(unsigned char Byte:Token.Bytes)if(Byte!=(Is(L"restore")?'e':'6'))return 10;
    PCREDENTIALW Entry=nullptr;
    if(!CredReadW(Name,CRED_TYPE_GENERIC,0,&Entry))return 11;
    const bool Local=Entry->Persist==CRED_PERSIST_LOCAL_MACHINE;
    CredFree(Entry);
    return Local?0:12;
}
