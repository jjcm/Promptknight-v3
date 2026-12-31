#include "../NightPass.h"

#if PLATFORM_WINDOWS
#include "../NightDiagnostics.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <wincred.h>
#include "NightWindowsSession.h"
#include "Windows/HideWindowsPlatformTypes.h"

namespace NightPass
{
    // Stable across the old launcher, the updater and clean installs.
    static constexpr wchar_t Target[]=L"PromptKnight/https://promptknight.fun/game";

    FString Read()
    {
        NightWindowsSession::Secret Token;
        const auto Code=NightWindowsSession::Fetch(Target,Token);
        if(Code!=ERROR_SUCCESS)
        {
            if(Code!=ERROR_NOT_FOUND)NightDiagnostics::Event("session restore failed",int(Code));
            return {};
        }
        FString Value;
        Value.Reserve(NightWindowsSession::Size);
        for(unsigned char Byte:Token.Bytes)Value.AppendChar(TCHAR(Byte));
        return Value;
    }

    bool Store(const FString& Value)
    {
        if(Value.Len()!=int(NightWindowsSession::Size))return false;
        NightWindowsSession::Secret Token;
        for(int I=0;I<Value.Len();++I)
        {
            if(Value[I]>127)return false;
            Token.Bytes[I]=uint8(Value[I]);
        }
        const auto Code=NightWindowsSession::Save(Target,Token);
        if(Code!=ERROR_SUCCESS)NightDiagnostics::Event("session save failed",int(Code));
        return Code==ERROR_SUCCESS;
    }

    void Erase()
    {
        if(const auto Code=NightWindowsSession::Remove(Target))
            NightDiagnostics::Event("session removal failed",int(Code));
    }
}
#endif
