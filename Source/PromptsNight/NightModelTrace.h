#pragma once
#if !UE_BUILD_SHIPPING
#include "NightStructure.h"
#include "HAL/FileManager.h"
#include "Serialization/Archive.h"

// A snapshot of the exact generated island meshes before upload. No filtering,
// welding or re-triangulation. Includes UV0 paint and separate cloth panels.
namespace NightModelTrace
{
inline void Save(const FNightArchitecture& Art)
{
    FString Tag;
    if(!FParse::Value(FCommandLine::Get(),TEXT("NightModelTrace="),Tag) || Tag.IsEmpty() || Tag.Len()>48)return;
    for(auto C:Tag)if(!FChar::IsAlnum(C) && C!='_')return;
    const FString Path=FPaths::ProjectSavedDir()/(Tag+TEXT(".nmt"));
    TUniquePtr<FArchive> File(IFileManager::Get().CreateFileWriter(*Path));
    if(!File){UE_LOG(LogTemp,Error,TEXT("Cannot open mesh study %s"),*Path);return;}
    int32 Code=0x31544d4e,Count=Art.Panels.Num();
    *File<<Code<<Count;
    struct FCorner {FVector3f Point,Normal;FLinearColor Ink;FVector2f Coat;};
    static_assert(sizeof(FCorner)==48);
    TArray<FCorner> Corners;
    int64 Total=0,Faces=0;
    for(int32 Id=0;Id<Count;++Id)
    {
        const auto& P=Art.Panels[Id];
        for(int32 Layer=0;Layer<2;++Layer)
        {
            auto* Mesh=Layer?P.Cloth.Get():P.Paint.Get();
            if(!Mesh || Mesh->P.IsEmpty() || Mesh->I.IsEmpty())continue;
            int32 N=Mesh->P.Num(),M=Mesh->I.Num();
            check(N==Mesh->N.Num() && N==Mesh->Colors.Num() && N==Mesh->UV.Num() && M%3==0);
            const FVector Origin=Mesh->P[0];
            int32 Role=int32(P.Type)+int32(P.Paving)*256+int32(P.Bedrock)*512+int32(P.Wild)*1024;
            *File<<Id<<Layer<<Role<<N<<M;
            double X=Origin.X,Y=Origin.Y,Z=Origin.Z;
            *File<<X<<Y<<Z;
            Corners.Reset(N);
            for(int J=0;J<N;++J)
                Corners.Add(FCorner{FVector3f(Mesh->P[J]-Origin),FVector3f(Mesh->N[J]),Mesh->Colors[J],FVector2f(Mesh->UV[J])});
            File->Serialize(Corners.GetData(),N*sizeof(FCorner));
            File->Serialize(Mesh->I.GetData(),M*sizeof(int32));
            Total+=N;
            Faces+=M/3;
        }
    }
    int32 End=INDEX_NONE;
    *File<<End;
    if(File->IsError() || !File->Close()){UE_LOG(LogTemp,Error,TEXT("Failed writing %s"),*Path);return;}
    UE_LOG(LogTemp,Display,TEXT("Night model study %s, %lld vertices, %lld triangles, %d panels"),*Tag,Total,Faces,Count);
}
}
#endif
