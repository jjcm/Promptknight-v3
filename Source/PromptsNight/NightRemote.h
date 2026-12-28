#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"

namespace NightRemote
{
    using Json=TSharedPtr<FJsonObject>;
    inline const FString Site=TEXT("https://promptknight.fun");
    inline Json New(){return MakeShared<FJsonObject>();}
    inline bool Hex(const FString& Text,int Length)
    {
        if(Text.Len()!=Length)return false;
        for(TCHAR C:Text)if(!FChar::IsHexDigit(C) || FChar::IsUpper(C))return false;
        return true;
    }
    inline FString Str(const Json& V,const TCHAR* Key)
    {
        FString Out;
        if(V)V->TryGetStringField(Key,Out);
        return Out;
    }
    inline bool Flag(const Json& V,const TCHAR* Key)
    {
        bool Value=false;
        return V && V->TryGetBoolField(Key,Value) && Value;
    }
    inline double Num(const Json& V,const TCHAR* Key,double Fallback=0.)
    {
        double N=0.;
        return V && V->TryGetNumberField(Key,N) && FMath::IsFinite(N)?N:Fallback;
    }
    inline Json Object(const Json& V,const TCHAR* Key)
    {
        const Json* Child=nullptr;
        return V && V->TryGetObjectField(Key,Child) && Child?*Child:nullptr;
    }
    inline TArray<Json> Rows(const Json& V,const TCHAR* Key)
    {
        TArray<Json> Out;
        const TArray<TSharedPtr<FJsonValue>>* Children=nullptr;
        if(V && V->TryGetArrayField(Key,Children))
            for(const auto& Item:*Children)if(Item && Item->Type==EJson::Object)Out.Add(Item->AsObject());
        return Out;
    }
    inline FString Encode(const Json& V)
    {
        FString Result;
        if(V)FJsonSerializer::Serialize(V.ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result));
        return Result;
    }
    inline Json Decode(const FString& Value)
    {
        Json Out;
        return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Value),Out)?Out:nullptr;
    }
}
