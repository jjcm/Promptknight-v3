#include "NightAtlas.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

namespace NightReach
{
namespace
{
struct FSample
{
    int16 Z;
    uint16 Road;
    int16 Space;
    uint8 Weight[8];
    uint8 R,G,B,A;
};
static_assert(sizeof(FSample)==18);
struct FIslandBook
{
    uint32 Stamp=0;
    TArray<FSample> Land;
    TArray<FSite> Sites;

    FIslandBook()
    {
        const FString File=FPaths::ProjectContentDir()/TEXT("Archipelago/Lantern.pni");
        TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToArray(Bytes,*File))
        {
            UE_LOG(LogTemp,Fatal,TEXT("Missing island surface at %s"),*File);
            return;
        }
        Stamp=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());
        FMemoryReader Reader(Bytes);
        uint32 Key=0,Width=0,Stride=0,Count=0;
        Reader<<Key<<Width<<Stride<<Count;
        const int Expected=(Grid+1)*(Grid+1);
        if(Reader.IsError() || Key!=0x32494e50 || Width!=Grid+1 || Stride!=sizeof(FSample) ||
           Count>1024 || Count<10 || Bytes.Num()!=int(16+28*Count+Expected*sizeof(FSample)))
        {
            UE_LOG(LogTemp,Fatal,TEXT("Unexpected Lantern.pni layout"));
            return;
        }
        Sites.Reserve(Count);
        for(uint32 I=0;I<Count;I++)
        {
            float X,Y,Z,R,A;
            int Type,Edition;
            Reader<<X<<Y<<Z<<R<<A<<Type<<Edition;
            Sites.Add({FVector(X,Y,Z),R,A,Type,Edition});
        }
        Land.SetNumUninitialized(Expected);
        Reader.Serialize(Land.GetData(),Land.Num()*sizeof(FSample));
    }
};
const FIslandBook& Atlas()
{
    static const FIslandBook Book;
    return Book;
}
struct FLookup
{
    const FSample *A,*B,*C;
    double AB,AC;
    FLookup(double X,double Y)
    {
        const double U=FMath::Clamp((X+Half)/Pitch,0.,double(Grid));
        const double V=FMath::Clamp((Y+Half)/Pitch,0.,double(Grid));
        int I=FMath::Min(int(U),Grid-1),J=FMath::Min(int(V),Grid-1);
        A=Atlas().Land.GetData()+I+J*(Grid+1);
        const double DX=U-I,DY=V-J;
        // Both collision and raster terrain are split SW-NE. Evaluate the
        // same triangles, including diagonal saddles between four vertices.
        B=A+(DX>DY?1:Grid+1);
        C=A+Grid+2;
        AB=FMath::Abs(DX-DY);
        AC=FMath::Min(DX,DY);
    }
    double Blend(double First,double Second,double Third)const
    {
        return First+AB*(Second-First)+AC*(Third-First);
    }
};
}

// The paved roads are surveyed here as well, so the first wheel on asphalt does not wait for them.
// NightPaving.cpp answers Paved from its own table and never opens the island file.
void Preload(){(void)Atlas();(void)Paved(FVector2D::ZeroVector);}
uint32 IslandStamp(){return Atlas().Stamp;}
double Height(double X,double Y)
{
    FLookup S(X,Y);
    return S.Blend(S.A->Z,S.B->Z,S.C->Z);
}
float Trail(FVector2D P)
{
    FLookup S(P.X,P.Y);
    return float(S.Blend(S.A->Road,S.B->Road,S.C->Road));
}
float Clearance(FVector2D P)
{
    FLookup S(P.X,P.Y);
    return float(S.Blend(S.A->Space,S.B->Space,S.C->Space));
}
FClimate Climate(FVector2D P)
{
    FLookup S(P.X,P.Y);
    FClimate Value;
    float Total=0;
    for(int I=0;I<8;++I)
    {
        Value.Weight[I]=S.Blend(S.A->Weight[I],S.B->Weight[I],S.C->Weight[I]);
        Total+=Value.Weight[I];
    }
    for(float& Weight:Value.Weight)Weight/=FMath::Max(1.f,Total);
    Value.Paint=FLinearColor::FromSRGBColor(FColor(
        uint8(S.Blend(S.A->R,S.B->R,S.C->R)+.5),
        uint8(S.Blend(S.A->G,S.B->G,S.C->G)+.5),
        uint8(S.Blend(S.A->B,S.B->B,S.C->B)+.5)));
    return Value;
}
const TArray<FSite>& Lots(){return Atlas().Sites;}
const TCHAR* Region(int Index)
{
    static const TCHAR* Names[]={
        TEXT("Tea Terraces"),TEXT("Snowcap Ridge"),TEXT("Blossom Wood"),TEXT("Maple Vale"),
        TEXT("Saffron Dunes"),TEXT("Goldwind Downs"),TEXT("Mirror Flats"),TEXT("Moonlit Marsh")
    };
    return Names[FMath::Clamp(Index,0,7)];
}
}
