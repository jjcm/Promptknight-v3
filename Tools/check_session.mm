// Tests use randomly named disposable file keychains and synthetic bytes only.
// Every Security query explicitly selects the fixture. No login items, signing
// identities, browser credentials, network calls or real preferences are used.
#import "../Source/PromptsNight/Mac/NightSessionKeychain.h"
#include <cstdio>
#include <cstring>

@interface TestPrefs : NSUserDefaults
@property(nonatomic) NSInteger slot;
@end
@implementation TestPrefs
- (NSInteger)integerForKey:(NSString*)key
{
    if(![key isEqualToString:NightPass::SessionSlotKey])abort();
    return self.slot;
}
- (void)setInteger:(NSInteger)value forKey:(NSString*)key
{
    if(![key isEqualToString:NightPass::SessionSlotKey])abort();
    self.slot=value;
}
@end

using namespace NightPass;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
struct Fixture
{
    SecKeychainRef Chain=nullptr;
    NSString* Secret=[[NSUUID UUID] UUIDString];
    OSStatus Create()
    {
        NSString* Name=[[[NSUUID UUID] UUIDString] stringByAppendingString:@".keychain"];
        NSString* File=[NSTemporaryDirectory() stringByAppendingPathComponent:Name];
        return SecKeychainCreate([File fileSystemRepresentation],(UInt32)Secret.length,Secret.UTF8String,
                                 false,nullptr,&Chain);
    }
    OSStatus Unlock()
    {
        return SecKeychainUnlock(Chain,(UInt32)Secret.length,Secret.UTF8String,true);
    }
    ~Fixture()
    {
        if(Chain)
        {
            if(SecKeychainDelete(Chain)!=errSecSuccess)abort();
            CFRelease(Chain);
        }
    }
};

static OSStatus Seed(SecKeychainRef Chain,NSData* Data,bool RequiresApproval)
{
    SecAccessRef Access=nullptr;
    if(RequiresApproval)
    {
        OSStatus Status=SecAccessCreate(CFSTR("Disposable PromptKnight test"),(__bridge CFArrayRef)@[],&Access);
        if(Status!=errSecSuccess)return Status;
    }
    NSMutableDictionary* Stamp=[@{(__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrService:@"fun.promptknight.game",
        (__bridge id)kSecAttrAccount:@"player-session",
        (__bridge id)kSecUseKeychain:(__bridge id)Chain,
        (__bridge id)kSecValueData:Data} mutableCopy];
    if(Access)Stamp[(__bridge id)kSecAttrAccess]=(__bridge id)Access;
    const auto Status=SecItemAdd((__bridge CFDictionaryRef)Stamp,nullptr);
    if(Access)CFRelease(Access);
    return Status;
}

#define REQUIRE(Condition) do { if(!(Condition)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#Condition);return 1;} } while(false)
static int Check()
{
    TestPrefs* Prefs=[TestPrefs new];
    char Buf[65]={};
    NSData* Old=[[@"" stringByPaddingToLength:64 withString:@"a" startingAtIndex:0] dataUsingEncoding:NSASCIIStringEncoding];
    NSData* New=[[@"" stringByPaddingToLength:64 withString:@"b" startingAtIndex:0] dataUsingEncoding:NSASCIIStringEncoding];
    Boolean Initial=false,Allowed=false;
    REQUIRE(SecKeychainGetUserInteractionAllowed(&Initial)==errSecSuccess);
    Fixture F;
    REQUIRE(F.Create()==errSecSuccess && F.Chain);
    REQUIRE(!RestoreSession(Prefs,Buf,F.Chain));
    REQUIRE(Seed(F.Chain,Old,false)==errSecSuccess);
    REQUIRE(RestoreSession(Prefs,Buf,F.Chain) && !memcmp(Buf,Old.bytes,64));
    REQUIRE(SecKeychainGetUserInteractionAllowed(&Allowed)==errSecSuccess && Allowed==Initial);
    REQUIRE(SecKeychainLock(F.Chain)==errSecSuccess);
    REQUIRE(!RestoreSession(Prefs,Buf,F.Chain));
    REQUIRE(!RememberSession(Prefs,New,F.Chain));
    REQUIRE(F.Unlock()==errSecSuccess);
    REQUIRE(!RestoreSession(Prefs,Buf,F.Chain));
    REQUIRE(!RememberSession(Prefs,[NSData data],F.Chain));
    REQUIRE(RememberSession(Prefs,New,F.Chain));
    REQUIRE(RestoreSession(Prefs,Buf,F.Chain) && !memcmp(Buf,New.bytes,64));
    REQUIRE(RememberSession(Prefs,Old,F.Chain));
    REQUIRE(RestoreSession(Prefs,Buf,F.Chain) && !memcmp(Buf,Old.bytes,64));
    REQUIRE(SecKeychainLock(F.Chain)==errSecSuccess);
    ForgetSession(Prefs,F.Chain);
    REQUIRE(F.Unlock()==errSecSuccess && !RestoreSession(Prefs,Buf,F.Chain));
    REQUIRE(RememberSession(Prefs,New,F.Chain));
    ForgetSession(Prefs,F.Chain);
    REQUIRE(!RestoreSession(Prefs,Buf,F.Chain));
    REQUIRE(!FQuietKeychain(F.Chain).Read(false,Buf));
    REQUIRE(FQuietKeychain(F.Chain).Read(true,Buf));
    printf("PASS empty, legacy, locked, refresh, logout, no stale fallback\n");
    Fixture Blocked;
    REQUIRE(Blocked.Create()==errSecSuccess && Blocked.Chain);
    REQUIRE(Seed(Blocked.Chain,Old,true)==errSecSuccess);
    Prefs.slot=0;
    for(int I=0;I<3;++I)REQUIRE(!RestoreSession(Prefs,Buf,Blocked.Chain));
    REQUIRE(RememberSession(Prefs,New,Blocked.Chain));
    REQUIRE(RestoreSession(Prefs,Buf,Blocked.Chain) && !memcmp(Buf,New.bytes,64));
    REQUIRE(!FQuietKeychain(Blocked.Chain).Read(true,Buf));
    REQUIRE(SecKeychainGetUserInteractionAllowed(&Allowed)==errSecSuccess && Allowed==Initial);
    {
        FQuietKeychain Outer(Blocked.Chain);
        REQUIRE(RestoreSession(Prefs,Buf,Blocked.Chain));
        REQUIRE(SecKeychainGetUserInteractionAllowed(&Allowed)==errSecSuccess && !Allowed);
    }
    REQUIRE(SecKeychainGetUserInteractionAllowed(&Allowed)==errSecSuccess && Allowed==Initial);
    printf("PASS confirmation-required x3, new sign-in, old ACL preserved, interaction state restored\n");
    return 0;
}
#pragma clang diagnostic pop

int main()
{
    @autoreleasepool {return Check();}
}
