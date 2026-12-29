#include "NightBiomePaint.h"
#include "NightAtlas.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

namespace NightBiomePaint
{
namespace
{
constexpr int Side=NightReach::Grid+1;
constexpr int Channels=3;
constexpr int Header=12;

// Cartographic pigment was painted with the same contours as the terrain
// material. Keep it out of the surveyed archive that drives the live island.
struct FPaintBook
{
    TArray<uint8> Bytes;

    FPaintBook()
    {
        const FString File=FPaths::ProjectContentDir()/TEXT("Archipelago/LanternPaint.pni");
        if(!FFileHelper::LoadFileToArray(Bytes,*File))
        {
            UE_LOG(LogTemp,Warning,TEXT("Missing biome paint atlas at %s; using the terrain survey."),*File);
            return;
        }

        constexpr uint32 Magic=0x31504e50u; // PNP1
        FMemoryReader Reader(Bytes);
        uint32 Key=0,Stamp=0,Width=0;
        Reader<<Key<<Stamp<<Width;
        if(Reader.IsError() || Key!=Magic || Stamp!=NightReach::IslandStamp() || Width!=Side ||
           Bytes.Num()!=Header+Side*Side*Channels)
        {
            UE_LOG(LogTemp,Warning,TEXT("Ignoring biome paint for a different Lantern terrain survey."));
            Bytes.Reset();
            return;
        }
        UE_LOG(LogTemp,Display,TEXT("Night biome paint loaded at %u px for Lantern %08x."),Width,Stamp);
    }

    FColor At(FVector2D World) const
    {
        if(Bytes.IsEmpty())return NightReach::Climate(World).Paint.ToFColor(true);

        const double U=FMath::Clamp((World.X+NightReach::Half)/NightReach::Pitch,0.,double(Side-1));
        const double V=FMath::Clamp((World.Y+NightReach::Half)/NightReach::Pitch,0.,double(Side-1));
        const int I=FMath::Min(int(U),Side-2),J=FMath::Min(int(V),Side-2);
        const double FX=U-I,FY=V-J;
        const uint8* Top=Bytes.GetData()+Header+Channels*(I+J*Side);
        const uint8* Bottom=Top+Channels*Side;
        const auto Channel=[&](int K)
        {
            const double A=FMath::Lerp(double(Top[K]),double(Top[K+Channels]),FX);
            const double B=FMath::Lerp(double(Bottom[K]),double(Bottom[K+Channels]),FX);
            return uint8(FMath::RoundToInt(FMath::Lerp(A,B,FY)));
        };
        return FColor(Channel(0),Channel(1),Channel(2));
    }
};
}

FColor At(FVector2D World)
{
    static const FPaintBook Book;
    return Book.At(World);
}
}
