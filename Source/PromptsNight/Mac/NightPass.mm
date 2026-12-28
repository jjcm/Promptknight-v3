#include "../NightPass.h"
#include "Mac/MacSystemIncludes.h"
#include "NightSessionKeychain.h"

namespace NightPass
{
    FString Read()
    {
        @autoreleasepool
        {
            char Text[65]={};
            if(!RestoreSession([NSUserDefaults standardUserDefaults],Text))return {};
            FString Result=UTF8_TO_TCHAR(Text);
            FMemory::Memzero(Text,sizeof(Text));
            return Result;
        }
    }

    bool Store(const FString& Token)
    {
        @autoreleasepool
        {
            if(Token.Len()!=64)return false;
            const FTCHARToUTF8 Bytes(*Token);
            if(Bytes.Length()!=64)return false;
            return RememberSession([NSUserDefaults standardUserDefaults],
                                   [NSData dataWithBytes:Bytes.Get() length:Bytes.Length()]);
        }
    }

    void Erase()
    {
        @autoreleasepool { ForgetSession([NSUserDefaults standardUserDefaults]); }
    }
}
