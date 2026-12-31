#pragma once

// Include after the Windows platform headers. The Windows smoke test builds
// this exact implementation under a separate, synthetic credential name.
namespace NightWindowsSession
{
    constexpr unsigned Size=64;
    struct Secret
    {
        unsigned char Bytes[Size]{};
        ~Secret(){SecureZeroMemory(Bytes,sizeof(Bytes));}

        bool Valid() const
        {
            for(unsigned char Byte:Bytes)
                if(!(Byte>='0' && Byte<='9') && !(Byte>='a' && Byte<='f'))return false;
            return true;
        }
    };

    inline unsigned long Fetch(const wchar_t* Name,Secret& Out)
    {
        SecureZeroMemory(Out.Bytes,Size);
        PCREDENTIALW Entry=nullptr;
        if(!CredReadW(Name,CRED_TYPE_GENERIC,0,&Entry))return GetLastError();
        const bool Fits=Entry->CredentialBlob && Entry->CredentialBlobSize==Size;
        if(Fits)CopyMemory(Out.Bytes,Entry->CredentialBlob,Size);
        if(Entry->CredentialBlob)SecureZeroMemory(Entry->CredentialBlob,Entry->CredentialBlobSize);
        CredFree(Entry);
        if(Fits && Out.Valid())return ERROR_SUCCESS;
        SecureZeroMemory(Out.Bytes,Size);
        return ERROR_INVALID_DATA;
    }

    inline unsigned long Save(const wchar_t* Name,Secret& Token)
    {
        if(!Token.Valid())return ERROR_INVALID_DATA;
        wchar_t Label[]=L"PromptKnight game session";
        CREDENTIALW Entry{};
        Entry.Type=CRED_TYPE_GENERIC;
        Entry.TargetName=const_cast<wchar_t*>(Name);
        Entry.UserName=Label;
        // Same signed-in Windows user and computer, including after an
        // update or a move to another folder. No roaming or file fallback.
        Entry.Persist=CRED_PERSIST_LOCAL_MACHINE;
        Entry.CredentialBlobSize=Size;
        Entry.CredentialBlob=Token.Bytes;
        if(!CredWriteW(&Entry,0))return GetLastError();
        Secret Probe;
        if(const auto Code=Fetch(Name,Probe))return Code;
        for(unsigned I=0;I<Size;++I)if(Probe.Bytes[I]!=Token.Bytes[I])return ERROR_INVALID_DATA;
        return ERROR_SUCCESS;
    }

    inline unsigned long Remove(const wchar_t* Name)
    {
        if(CredDeleteW(Name,CRED_TYPE_GENERIC,0))return ERROR_SUCCESS;
        const auto Code=GetLastError();
        return Code==ERROR_NOT_FOUND?ERROR_SUCCESS:Code;
    }
}
