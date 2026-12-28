#pragma once
#if !UE_BUILD_SHIPPING
#include "Wardrobe.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"

// Take the skin as loaded by Wardrobe and the final matrices after contact
// constraints. Keep reference samples evaluated by the game to validate the
// independent, double precision analysis. No certificate from joint targets.
struct FNightSkinTrace
{
    using P=FVector3f;
    TArray<uint8> Bytes;
    static constexpr int Pins=61;
    int Next=0;
    int Count=0;
    void Number(int32 N){Bytes.Append(reinterpret_cast<const uint8*>(&N),4);}
    void Scalar(float X){Bytes.Append(reinterpret_cast<const uint8*>(&X),4);}
    void Point(const P& V){Scalar(V.X);Scalar(V.Y);Scalar(V.Z);}
    void Start(const FNightRig& R)
    {
        const auto& Skin=R.Surface;
        Count=Skin.Vertices.Num();
        Number(1);Number(Count);Number(Skin.Indices.Num());Number(R.Rest.Num());Number(Pins);
        for(const P& B:R.Rest)Point(B);
        for(int J=0;J<R.Rest.Num();++J)
        {
            Number(R.Parents[J]);
            const FString Name=R.Names[J].ToString();
            const FTCHARToUTF8 Field(*Name);
            Number(Field.Length());
            Bytes.Append(reinterpret_cast<const uint8*>(Field.Get()),Field.Length());
        }
        for(const auto& V:Skin.Vertices)
        {
            Point(V.Bind);
            Bytes.Append(V.Joint,4);Bytes.Append(V.Weight,4);
        }
        Bytes.Append(reinterpret_cast<const uint8*>(Skin.Indices.GetData()),4*Skin.Indices.Num());
    }
    int Pin(int I) const{return int(int64(Count-1)*I/(Pins-1));}
    void Begin(float Rate,int Test,int Frame,float T,P Ledge,const TArray<P>& At,const TArray<FQuat4f>& Spin)
    {
        Next=0;
        Scalar(Rate);Scalar(Test);Scalar(Frame);Scalar(T);Point(Ledge);
        for(int J=0;J<At.Num();++J)
        {
            Point(At[J]);
            const auto& Q=Spin[J];
            Scalar(Q.X);Scalar(Q.Y);Scalar(Q.Z);Scalar(Q.W);
        }
    }
    void Verify(int Index,const P& A)
    {
        while(Next<Pins && Index==Pin(Next)){Point(A);++Next;}
    }
    bool Save(const FString& Report,const FString& Key) const
    {
        const FString Folder=FPaths::ProjectSavedDir()/TEXT("Surface")/Report;
        if(Next!=Pins || !UWardrobe::IsKey(Key) || !IFileManager::Get().MakeDirectory(*Folder,true))return false;
        return FFileHelper::SaveArrayToFile(Bytes,*(Folder/(Key+TEXT(".nsb"))));
    }
};
#endif
