#pragma once

#import <Foundation/Foundation.h>
#import <Security/Security.h>

namespace NightPass
{
    // Shipped sessions live in the file-based login keychain. Its legacy
    // access-control dialogs need a guard as well as the per-query UI policy.
    // Never unlock a keychain or change an item's access controls.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    class FQuietKeychain
    {
        Boolean Restore=false;
        SecKeychainRef Chain=nullptr;

        NSMutableDictionary* Item(bool Legacy,bool Add=false) const
        {
            NSMutableDictionary* Query=[NSMutableDictionary dictionary];
            Query[(__bridge id)kSecClass]=(__bridge id)kSecClassGenericPassword;
            Query[(__bridge id)kSecAttrService]=@"fun.promptknight.game";
            Query[(__bridge id)kSecAttrAccount]=Legacy?@"player-session":@"player-session-v2";
            Query[(__bridge id)kSecUseAuthenticationUI]=(__bridge id)kSecUseAuthenticationUIFail;
            if(Add)Query[(__bridge id)kSecUseKeychain]=(__bridge id)Chain;
            else Query[(__bridge id)kSecMatchSearchList]=@[(__bridge id)Chain];
            return Query;
        }

    public:
        explicit FQuietKeychain(SecKeychainRef Selected=nullptr)
        {
            Boolean Allowed=false;
            if(SecKeychainGetUserInteractionAllowed(&Allowed)!=errSecSuccess)return;
            if(Allowed && SecKeychainSetUserInteractionAllowed(false)!=errSecSuccess)return;
            Restore=Allowed;
            if(Selected)Chain=(SecKeychainRef)CFRetain(Selected);
            else if(SecKeychainCopyDefault(&Chain)!=errSecSuccess)return;
            SecKeychainStatus State=0;
            if(Chain && (SecKeychainGetStatus(Chain,&State)!=errSecSuccess || !(State&kSecUnlockStateStatus)))
            {
                CFRelease(Chain);
                Chain=nullptr;
            }
        }
        FQuietKeychain(const FQuietKeychain&)=delete;
        FQuietKeychain& operator=(const FQuietKeychain&)=delete;
        ~FQuietKeychain()
        {
            if(Chain)CFRelease(Chain);
            if(Restore)SecKeychainSetUserInteractionAllowed(true);
        }

        bool Read(bool Legacy,char (&Text)[65]) const
        {
            if(!Chain)return false;
            NSMutableDictionary* Query=Item(Legacy);
            Query[(__bridge id)kSecReturnData]=@YES;
            Query[(__bridge id)kSecMatchLimit]=(__bridge id)kSecMatchLimitOne;
            CFTypeRef Blob=nullptr;
            const OSStatus Status=SecItemCopyMatching((__bridge CFDictionaryRef)Query,&Blob);
            if(!Blob)return false;
            const bool Valid=Status==errSecSuccess && CFGetTypeID(Blob)==CFDataGetTypeID() &&
                             CFDataGetLength((CFDataRef)Blob)==64;
            if(Valid)
            {
                CFDataGetBytes((CFDataRef)Blob,CFRangeMake(0,64),(UInt8*)Text);
                Text[64]=0;
            }
            CFRelease(Blob);
            return Valid;
        }

        bool Save(NSData* Data) const
        {
            if(!Chain || Data.length!=64)return false;
            NSDictionary* Values=@{(__bridge id)kSecValueData:Data};
            const OSStatus Updated=SecItemUpdate((__bridge CFDictionaryRef)Item(false),(__bridge CFDictionaryRef)Values);
            if(Updated!=errSecItemNotFound)return Updated==errSecSuccess;
            NSMutableDictionary* Query=Item(false,true);
            [Query addEntriesFromDictionary:Values];
            Query[(__bridge id)kSecAttrLabel]=@"PromptKnight game session";
            Query[(__bridge id)kSecAttrAccessible]=(__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
            return SecItemAdd((__bridge CFDictionaryRef)Query,nullptr)==errSecSuccess;
        }

        void Erase(bool Legacy) const
        {
            if(Chain)SecItemDelete((__bridge CFDictionaryRef)Item(Legacy));
        }
    };
#pragma clang diagnostic pop

    // Only a slot number goes into preferences. After sign-out or switching
    // accounts, never fall back to an earlier build's token, even if the
    // keychain was locked when we tried to erase it.
    enum class ESessionSlot : NSInteger { Legacy=0, Current=1, SignedOut=2 };
    static NSString* const SessionSlotKey=@"PromptKnightGameSessionSlot";
    inline ESessionSlot SessionSlot(NSUserDefaults* Prefs)
    {
        return (ESessionSlot)[Prefs integerForKey:SessionSlotKey];
    }
    inline bool RestoreSession(NSUserDefaults* Prefs,char (&Text)[65],SecKeychainRef Chain=nullptr)
    {
        const auto Slot=SessionSlot(Prefs);
        if(Slot!=ESessionSlot::Legacy && Slot!=ESessionSlot::Current)return false;
        return FQuietKeychain(Chain).Read(Slot==ESessionSlot::Legacy,Text);
    }
    inline bool RememberSession(NSUserDefaults* Prefs,NSData* Data,SecKeychainRef Chain=nullptr)
    {
        // A fresh browser sign-in creates a separate item for the signed app.
        // We never need permission to overwrite an inaccessible older item.
        [Prefs setInteger:(NSInteger)ESessionSlot::SignedOut forKey:SessionSlotKey];
        if(!FQuietKeychain(Chain).Save(Data))return false;
        [Prefs setInteger:(NSInteger)ESessionSlot::Current forKey:SessionSlotKey];
        return true;
    }
    inline void ForgetSession(NSUserDefaults* Prefs,SecKeychainRef Chain=nullptr)
    {
        const auto Slot=SessionSlot(Prefs);
        [Prefs setInteger:(NSInteger)ESessionSlot::SignedOut forKey:SessionSlotKey];
        if(Slot==ESessionSlot::Legacy || Slot==ESessionSlot::Current)
            FQuietKeychain(Chain).Erase(Slot==ESessionSlot::Legacy);
    }
}
