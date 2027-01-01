#include "NightDrifts.h"
#include "NightAtlas.h"
#include "ReefGeometry.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace NightDrifts
{
namespace
{
using namespace NightReach;
constexpr int N=Subdivisions;
constexpr int Row=N+1;
constexpr int Header=16;
constexpr int Record=4+Row*Row*2;
constexpr double Step=Pitch/N;
constexpr int MaxSplits=6; // 2 bisections per doubling

// Each retained cell includes all four borders, even between different tiles.
// A shared bit on an edge requests a vertex on BOTH sides of the edge.
struct FCell
{
    const uint8* Data;
    explicit operator bool() const{return Data!=nullptr;}
    int Address(FIntPoint P) const{return 2*(P.X+Row*P.Y);}
    double HeightAt(FIntPoint P) const{return Data[Address(P)]*.25;}
    bool Split(FIntPoint P) const{return (Data[Address(P)+1]&128)!=0;}
};

uint32 Word(const uint8* P)
{
    uint32 Value;
    FMemory::Memcpy(&Value,P,4);
    return Value;
}

struct FBook
{
    TArray<uint8> Bytes;
    TArray<uint16> Lookup;
    FBook()
    {
        const FString File=FPaths::ProjectContentDir()/TEXT("Archipelago/LanternDrifts.pni");
        if(!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<Header)
        {
            UE_LOG(LogTemp,Fatal,TEXT("Cannot load the snow collision survey at %s"),*File);
            return;
        }
        const uint8* Src=Bytes.GetData();
        const uint32 Count=Word(Src+8);
        if(Word(Src)!=0x31444e50u || Word(Src+4)!=IslandStamp() || Count>65535u ||
            Bytes.Num()!=Header+int(Count)*Record ||
            FCrc::MemCrc32(Src+Header,Bytes.Num()-Header)!=Word(Src+12))
        {
            UE_LOG(LogTemp,Fatal,TEXT("Corrupt snow survey or mismatched Lantern terrain"));
            return;
        }
        Lookup.SetNumZeroed(Grid*Grid);
        for(uint32 I=0;I<Count;++I)
        {
            const uint32 Key=Word(Src+Header+I*Record);
            if(Key>=Grid*Grid || Lookup[Key])
            {
                UE_LOG(LogTemp,Fatal,TEXT("Invalid bank cell %u"),Key);
                return;
            }
            Lookup[Key]=uint16(I+1);
        }
        UE_LOG(LogTemp,Display,TEXT("Night snow survey %u cells"),Count);
    }
    FCell Cell(int X,int Y) const
    {
        const int Index=Lookup[X+Grid*Y];
        return {Index?Bytes.GetData()+Header+4+(Index-1)*Record:nullptr};
    }
    const uint8* Sample(int X,int Y) const
    {
        if(uint32(X)>=Grid*N || uint32(Y)>=Grid*N)return nullptr;
        const FCell C=Cell(X/N,Y/N);
        return C?C.Data+2*(X%N+Row*(Y%N)):nullptr;
    }
    double At(int X,int Y) const
    {
        const uint8* P=Sample(X,Y);
        return P?P[0]*.25:0.;
    }
};
const FBook& Book(){static const FBook Data;return Data;}

struct FCorner
{
    FIntPoint XY;
    int Index;
};

struct FBuilder
{
    Reef::FReefMesh& Mesh;
    TMap<int32,int32> Midpoints;
    explicit FBuilder(Reef::FReefMesh& M):Mesh(M){}

    void Add(FCell Cell,FCorner A,FCorner B,FCorner C,int Remaining)
    {
        const FIntPoint Mid=(A.XY+B.XY)/2;
        if(Remaining==0 || !Cell.Split(Mid))
        {
            Mesh.Tri(A.Index,B.Index,C.Index);
            return;
        }
        const int I=A.Index,J=B.Index;
        const FVector P=(Mesh.P[I]+Mesh.P[J])*.5;
        const int Key=FMath::RoundToInt((P.X+Half)/Step)+(Grid*N+1)*FMath::RoundToInt((P.Y+Half)/Step);
        int K;
        if(const int32* Known=Midpoints.Find(Key))K=*Known;
        else
        {
            K=Mesh.P.Num();
            Midpoints.Add(Key,K);
            Mesh.Vertex(P,(Mesh.N[I]+Mesh.N[J])*.5,Reef::FPaint((Mesh.Colors[I]+Mesh.Colors[J])*.5f));
        }
        Add(Cell,C,A,{Mid,K},Remaining-1);
        Add(Cell,B,C,{Mid,K},Remaining-1);
    }
};
}

bool Refined(int I,int J)
{
    return bool(Book().Cell(I,J));
}

double Depth(double X,double Y)
{
    const double U=(X+Half)/Pitch,V=(Y+Half)/Pitch;
    if(!(U>=0 && U<Grid && V>=0 && V<Grid))return 0.;
    const int I=int(U),J=int(V);
    const FCell Cell=Book().Cell(I,J);
    if(!Cell)return 0.;

    // Follow the exact same bisections as collision. Carry barycentric weights
    // through each split so a wheel on a lip sees the same height as a trace.
    const double DX=U-I,DY=V-J;
    FIntPoint A(0,0),B(N,N),C=DX>DY?FIntPoint(N,0):FIntPoint(0,N);
    double WA=1.-FMath::Max(DX,DY),WB=FMath::Min(DX,DY),WC=FMath::Abs(DX-DY);
    for(int Level=0;Level<MaxSplits;++Level)
    {
        const FIntPoint Mid=(A+B)/2;
        if(!Cell.Split(Mid))break;
        const double Center=2.*FMath::Min(WA,WB);
        if(WA>=WB){B=A;A=C;WB=WA-WB;WA=WC;}
        else{A=B;B=C;WA=WB-WA;WB=WC;}
        C=Mid;WC=Center;
    }
    return WA*Cell.HeightAt(A)+WB*Cell.HeightAt(B)+WC*Cell.HeightAt(C);
}

void Surface(Reef::FReefMesh& M,int FirstX,int FirstY,int Side)
{
    const FBook& Data=Book();
    FBuilder Builder(M);
    for(int J=0;J<Side;++J)for(int I=0;I<Side;++I)
    {
        const int A=I+J*(Side+1),B=A+Side+2;
        const FCell Cell=Data.Cell(FirstX+I,FirstY+J);
        if(!Cell)
        {
            if(AcrossGrade(FirstX+I,FirstY+J))
            {
                M.Tri(A,B-1,A+1);
                M.Tri(A+1,B-1,B);
            }
            else
            {
                M.Tri(A,B,A+1);
                M.Tri(A,B-1,B);
            }
            continue;
        }
        Builder.Add(Cell,{{0,0},A},{{N,N},B},{{N,0},A+1},MaxSplits);
        Builder.Add(Cell,{{N,N},B},{{0,0},A},{{0,N},B-1},MaxSplits);
    }

    // Do this last. New midpoints interpolate the original bedrock, never a
    // lifted vertex. Global derivative samples keep both sides of a tile lit alike.
    for(int K=0;K<M.P.Num();++K)
    {
        FVector& P=M.P[K];
        const int X=FMath::RoundToInt((P.X+Half)/Step),Y=FMath::RoundToInt((P.Y+Half)/Step);
        const uint8* S=Data.Sample(X,Y);
        if(!S){M.UV[K]=FVector2D::ZeroVector;continue;}
        P.Z+=.25*S[0];
        M.UV[K]=FVector2D(S[0]*.25,(S[1]&127)/127.);
        FVector& Normal=M.N[K];
        Normal.X+=Normal.Z*(Data.At(X-1,Y)-Data.At(X+1,Y))/(2.*Step);
        Normal.Y+=Normal.Z*(Data.At(X,Y-1)-Data.At(X,Y+1))/(2.*Step);
        Normal.Normalize();
    }
}
}
