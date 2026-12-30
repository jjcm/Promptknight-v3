#pragma once

// No dependency on a specific desktop. Resolve libsecret at runtime so the
// launcher still works on minimal desktops without a Secret Service provider.
// Only random lookup identifiers are stored on disk. The value is the game's
// scoped session, never the website password, browser cookie or linking code.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace NightKeyring
{
    inline bool Hex(const char* Value,size_t N)
    {
        return Value && strnlen(Value,N+1)==N && strspn(Value,"0123456789abcdef")==N;
    }

    inline void Wipe(void* Data,size_t N)
    {
        auto* P=static_cast<volatile unsigned char*>(Data);
        while(N--)*P++=0;
    }

    struct SecretSchema;
    struct GError;
    struct GCancellable;
    struct Desktop
    {
        // libsecret uses a process-wide GType registry. Load once and keep
        // the library resident while GLib has callbacks registered.
        void* Library=dlopen("libsecret-1.so.0",RTLD_NOW|RTLD_LOCAL);
        using NewSchema=SecretSchema*(*)(const char*,int,...);
        using Lookup=char*(*)(const SecretSchema*,GCancellable*,GError**,...);
        using Store=int(*)(const SecretSchema*,const char*,const char*,const char*,GCancellable*,GError**,...);
        using Remove=int(*)(const SecretSchema*,GCancellable*,GError**,...);
        using Release=void(*)(char*);
        NewSchema New=nullptr;
        Lookup Read=nullptr;
        Store Save=nullptr;
        Remove Erase=nullptr;
        Release Free=nullptr;
        const SecretSchema* Schema=nullptr;
        Desktop()
        {
            if(!Library)return;
            New=reinterpret_cast<NewSchema>(dlsym(Library,"secret_schema_new"));
            Read=reinterpret_cast<Lookup>(dlsym(Library,"secret_password_lookup_sync"));
            Save=reinterpret_cast<Store>(dlsym(Library,"secret_password_store_sync"));
            Erase=reinterpret_cast<Remove>(dlsym(Library,"secret_password_clear_sync"));
            Free=reinterpret_cast<Release>(dlsym(Library,"secret_password_free"));
            // SECRET_SCHEMA_NONE and SECRET_SCHEMA_ATTRIBUTE_STRING are zero.
            if(New && Read && Save && Erase && Free)
                Schema=New("fun.promptknight.Game",0,"profile",0,static_cast<const char*>(nullptr));
        }
    };
    inline Desktop& Vault()
    {
        static Desktop D;
        return D;
    }

    // If no desktop keyring is installed, share the session between launches
    // within this Linux login only. Keys stay in the kernel, expire and carry
    // no group/other permissions. A blocked keyring leaves the game in guest
    // storage mode, with the current sign-in valid for this process.
    struct Session
    {
        using Serial=int32_t;
        static constexpr Serial Ring=-3; // KEY_SPEC_SESSION_KEYRING
        void* Library=dlopen("libkeyutils.so.1",RTLD_NOW|RTLD_LOCAL);
        using Add=Serial(*)(const char*,const char*,const void*,size_t,Serial);
        using Search=long(*)(Serial,const char*,const char*,Serial);
        using Read=long(*)(Serial,char*,size_t);
        using Unlink=long(*)(Serial,Serial);
        using Timeout=long(*)(Serial,unsigned);
        using Perm=long(*)(Serial,uint32_t);
        Add Put=nullptr;
        Search Find=nullptr;
        Read Get=nullptr;
        Unlink Drop=nullptr;
        Timeout Expire=nullptr;
        Perm Restrict=nullptr;
        Session()
        {
            if(!Library)return;
            Put=reinterpret_cast<Add>(dlsym(Library,"add_key"));
            Find=reinterpret_cast<Search>(dlsym(Library,"keyctl_search"));
            Get=reinterpret_cast<Read>(dlsym(Library,"keyctl_read"));
            Drop=reinterpret_cast<Unlink>(dlsym(Library,"keyctl_unlink"));
            Expire=reinterpret_cast<Timeout>(dlsym(Library,"keyctl_set_timeout"));
            Restrict=reinterpret_cast<Perm>(dlsym(Library,"keyctl_setperm"));
        }
        bool Available() const {return Put && Find && Get && Drop && Expire && Restrict;}
    };
    inline Session& Login()
    {
        static Session K;
        return K;
    }
    enum class Result { Missing,DesktopKey,LoginKey };
    inline Result Store(const char* Slot,const char* Token)
    {
        if(!Hex(Slot,32) || !Hex(Token,64))return Result::Missing;
        auto& D=Vault();
        if(D.Schema && D.Save(D.Schema,"default","PromptKnight game session",Token,nullptr,nullptr,
                              "profile",Slot,static_cast<const char*>(nullptr)))return Result::DesktopKey;
        auto& K=Login();
        if(!K.Available())return Result::Missing;
        char Label[64];
        snprintf(Label,sizeof Label,"promptknight.session.%s",Slot);
        const auto Id=K.Put("user",Label,Token,64,Session::Ring);
        if(Id>0)
        {
            // KEY_USR_ALL only. Unlink immediately if the limits cannot be set.
            if(K.Restrict(Id,0x003f0000U)==0 && K.Expire(Id,7U*86400U)==0)return Result::LoginKey;
            K.Drop(Id,Session::Ring);
        }
        return Result::Missing;
    }
    inline Result Read(const char* Slot,char (&Token)[65])
    {
        Wipe(Token,sizeof Token);
        if(!Hex(Slot,32))return Result::Missing;
        auto& K=Login();
        if(K.Available())
        {
            char Label[64];
            snprintf(Label,sizeof Label,"promptknight.session.%s",Slot);
            const auto Id=K.Find(Session::Ring,"user",Label,0);
            if(Id>0 && K.Get(Session::Serial(Id),Token,64)==64 && Hex(Token,64))return Result::LoginKey;
            Wipe(Token,sizeof Token);
        }
        auto& D=Vault();
        if(!D.Schema)return Result::Missing;
        char* Raw=D.Read(D.Schema,nullptr,nullptr,"profile",Slot,static_cast<const char*>(nullptr));
        if(!Raw)return Result::Missing;
        const bool Good=Hex(Raw,64);
        if(Good)memcpy(Token,Raw,64);
        D.Free(Raw);
        return Good?Result::DesktopKey:Result::Missing;
    }
    inline void Forget(const char* Slot)
    {
        if(!Hex(Slot,32))return;
        auto& K=Login();
        if(K.Available())
        {
            char Label[64];
            snprintf(Label,sizeof Label,"promptknight.session.%s",Slot);
            const auto Id=K.Find(Session::Ring,"user",Label,0);
            if(Id>0)K.Drop(Session::Serial(Id),Session::Ring);
        }
        auto& D=Vault();
        if(D.Schema)D.Erase(D.Schema,nullptr,nullptr,"profile",Slot,static_cast<const char*>(nullptr));
    }
}
