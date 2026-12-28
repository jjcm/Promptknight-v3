#include "../NightPass.h"
#include "Mac/MacSystemIncludes.h"
#import <Security/Security.h>

namespace NightPass
{
    static NSDictionary* Item()
    {
        return @{(__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
                 (__bridge id)kSecAttrService:@"fun.promptknight.game",
                 (__bridge id)kSecAttrAccount:@"player-session"};
    }

    FString Read()
    {
        @autoreleasepool
        {
            NSMutableDictionary* Query=[NSMutableDictionary dictionaryWithDictionary:Item()];
            Query[(__bridge id)kSecReturnData]=@YES;
            Query[(__bridge id)kSecMatchLimit]=(__bridge id)kSecMatchLimitOne;
            CFTypeRef Blob=nullptr;
            const OSStatus Status=SecItemCopyMatching((__bridge CFDictionaryRef)Query,&Blob);
            if(Status!=errSecSuccess || !Blob)return {};
            CFDataRef Data=(CFDataRef)Blob;
            FString Result;
            if(CFDataGetLength(Data)==64)
            {
                char Text[65]={};
                FMemory::Memcpy(Text,CFDataGetBytePtr(Data),64);
                Result=UTF8_TO_TCHAR(Text);
                FMemory::Memzero(Text,sizeof(Text));
            }
            CFRelease(Blob);
            return Result;
        }
    }

    bool Store(const FString& Token)
    {
        @autoreleasepool
        {
            NSData* Data=[NSData dataWithBytes:TCHAR_TO_UTF8(*Token) length:64];
            NSDictionary* Values=@{(__bridge id)kSecValueData:Data};
            const OSStatus Updated=SecItemUpdate((__bridge CFDictionaryRef)Item(),(__bridge CFDictionaryRef)Values);
            if(Updated!=errSecItemNotFound)return Updated==errSecSuccess;
            NSMutableDictionary* Query=[NSMutableDictionary dictionaryWithDictionary:Item()];
            [Query addEntriesFromDictionary:Values];
            Query[(__bridge id)kSecAttrLabel]=@"PromptKnight game session";
            Query[(__bridge id)kSecAttrAccessible]=(__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
            return SecItemAdd((__bridge CFDictionaryRef)Query,nullptr)==errSecSuccess;
        }
    }

    void Erase()
    {
        @autoreleasepool { SecItemDelete((__bridge CFDictionaryRef)Item()); }
    }
}
