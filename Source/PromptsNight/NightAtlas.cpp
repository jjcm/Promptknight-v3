#include "NightAtlas.h"
#include "NightBasins.h"
#include "NightDrifts.h"
#include "NightSkyDrive.h"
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

        // Apply the authored ridges once, before terrain rendering, cooking
        // collision or placing objects. The original biome paint and ecology
        // continue to identify the unmodified atlas by its stamp.
        TArray<uint8> Overlay;
        const FString Relief=FPaths::ProjectContentDir()/TEXT("Archipelago/LanternRelief.pni");
        if(!FFileHelper::LoadFileToArray(Overlay,*Relief))
        {
            UE_LOG(LogTemp,Fatal,TEXT("Missing island relief at %s"),*Relief);
            return;
        }
        FMemoryReader ReliefData(Overlay);
        uint32 Magic=0,Source=0,Changes=0,Digest=0;
        ReliefData<<Magic<<Source<<Changes<<Digest;
        if(ReliefData.IsError() || Magic!=0x31524e50u || Source!=Stamp || Changes>uint32(Expected) ||
            Overlay.Num()!=int(16+6*Changes) || FCrc::MemCrc32(Overlay.GetData()+16,Overlay.Num()-16)!=Digest)
        {
            UE_LOG(LogTemp,Fatal,TEXT("Invalid Lantern relief or mismatched base island (%08x vs %08x)"),Stamp,Source);
            return;
        }
        uint32 Last=0;
        for(uint32 I=0;I<Changes;++I)
        {
            uint32 Index=0;
            int16 Level=0;
            ReliefData<<Index<<Level;
            // This overlay only cuts below the old surface in the deep
            // Lantern gully. Match the survey bounds in relief.py.
            const double X=(Index%(Grid+1))*Pitch-Half,Y=(Index/(Grid+1))*Pitch-Half;
            const bool Cut=X>-87000. && X<-74300. && Y>81000. && Y<103200. && Level>3500;
            if((I && Index<=Last) || Index>=uint32(Expected) || Level==Land[Index].Z ||
                (Level<Land[Index].Z && (!Cut || Level<=Land[Index].Z-9500)))
            {
                UE_LOG(LogTemp,Fatal,TEXT("Invalid elevation entry %u"),I);
                return;
            }
            Land[Index].Z=Level;
            Last=Index;
        }

        NightBrooks::ShapeGround([this](int X,int Y)->int16&
        {
            return Land[X+Grid/2+(Y+Grid/2)*(Grid+1)].Z;
        });

        // The terrace and the foundation share exactly one surveyed plot.
        const FSite& Summit=NightSkyDrive::Hotel();
        Sites.Add(Summit);
        const FVector2D Base(Summit.Origin);
        const FIntPoint CellAt(FMath::RoundToInt((Base.X+Half)/Pitch),FMath::RoundToInt((Base.Y+Half)/Pitch));
        const int Range=FMath::CeilToInt((Summit.Radius+32768.)/Pitch);
        for(int J=FMath::Max(0,CellAt.Y-Range);J<=FMath::Min(Grid,CellAt.Y+Range);++J)
        for(int I=FMath::Max(0,CellAt.X-Range);I<=FMath::Min(Grid,CellAt.X+Range);++I)
        {
            const FVector2D Offset=FVector2D(I*Pitch-Half,J*Pitch-Half)-Base;
            if(Offset.SizeSquared()>FMath::Square(Summit.Radius+32768.))continue;
            auto& Cell=Land[I+J*(Grid+1)];
            const int Clear=FMath::RoundToInt(Offset.Size()-Summit.Radius);
            if(Clear<Cell.Space)Cell.Space=int16(Clear);
            if(Offset.X>1000. && Offset.X<12600. && FMath::Abs(Offset.Y)<3300.)
            {
                double Nearest=MAX_dbl;
                for(const auto& Dot:NightSkyDrive::Way)
                    Nearest=FMath::Min(Nearest,FVector2D::DistSquared(Offset,FVector2D(Dot.X,Dot.Y)));
                if(Nearest<=FMath::Square(1800.))
                {
                    const int Gap=FMath::Max(0,FMath::RoundToInt(FMath::Sqrt(Nearest))-50);
                    if(Gap<Cell.Road)Cell.Road=uint16(Gap);
                }
            }
        }
    }
};
const FIslandBook& Atlas()
{
    static const FIslandBook Book;
    return Book;
}
// On a steep diagonal cut a fixed split bridges the top straight to the
// foot. Select the diagonal running along the contour. Leave mild grades
// and the pre-tessellated powder banks on their original survey.
struct FDiagonals
{
    TBitArray<> Alternate;
    FDiagonals():Alternate(false,Grid*Grid)
    {
        const FSample* Z=Atlas().Land.GetData();
        for(int J=0;J<Grid;++J)for(int I=0;I<Grid;++I)
        {
            const FSample* Q=Z+I+J*(Grid+1);
            const int Span=FMath::Abs(Q[0].Z-Q[Grid+2].Z);
            if(Span>Pitch && Span>FMath::Abs(Q[1].Z-Q[Grid+1].Z)+50 && !NightDrifts::Refined(I,J))
                Alternate[I+J*Grid]=true;
        }
    }
};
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
        double DX=U-I;
        const double DY=V-J;
        if(AcrossGrade(I,J))
        {
            DX=1.-DX;
            B=A+(DX>DY?0:Grid+2);
            C=A+Grid+1;
            ++A;
        }
        else
        {
            B=A+(DX>DY?1:Grid+1);
            C=A+Grid+2;
        }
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
bool AcrossGrade(int I,int J)
{
    if(uint32(I)>=Grid || uint32(J)>=Grid)return false;
    static const FDiagonals Table;
    return Table.Alternate[I+Grid*J];
}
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
