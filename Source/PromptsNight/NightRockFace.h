#pragma once
#include "ReefGeometry.h"

// Every sample is a fixed point in the island, independent of tile, viewpoint
// or level of detail. All coordinates within a stone artist are in metres.
namespace ShoalArt
{
struct FRockFace
{
    FVector P;          // absolute surface position in metres
    FVector N;          // smooth, unit normal of the underlying terrain, Z is up
    double Crown;       // exposed, convex edges +1 through recessed joins -1
    FLinearColor Base;  // this stone's base pigment, linear RGB
};

struct FCarving
{
    double Depth;          // normalized 0 (recess) to 1 (full shoulder)
    FLinearColor Pigment;  // linear albedo, unlit
};

namespace Stone
{
inline double Unit(double V)
{
    return FMath::Clamp(V,0.,1.);
}
inline double Ease(double A,double B,double X)
{
    const double T=Unit((X-A)/(B-A));
    return T*T*(3.-2.*T);
}
inline double Hash(int32 X,int32 Y)
{
    uint32 H=uint32(X)*0x8da6b343u ^ uint32(Y)*0xd8163841u;
    H^=H>>16; H*=0x7feb352du; H^=H>>15; H*=0x846ca68bu; H^=H>>16;
    return double(H&0x00ffffffu)/8388607.5-1.;
}
// Continuous, smooth value noise in [-1,1], unit lattice.
inline double Noise(double X,double Y)
{
    const int I=FMath::FloorToInt(X),J=FMath::FloorToInt(Y);
    const double A=Ease(0.,1.,X-I),B=Ease(0.,1.,Y-J);
    return FMath::BiLerp(Hash(I,J),Hash(I+1,J),Hash(I,J+1),Hash(I+1,J+1),A,B);
}
inline FLinearColor Mix(FLinearColor A,FLinearColor B,double T)
{
    return FMath::Lerp(A,B,float(Unit(T)));
}
inline FLinearColor Ink(uint32 Hex)
{
    return Reef::Dye(Hex,0.f);
}
}

FCarving MirrorFace(const FRockFace& Face);
FCarving SnowFace(const FRockFace& Face);
FCarving MapleFace(const FRockFace& Face);
FCarving TeaFace(const FRockFace& Face);
FCarving DuneFace(const FRockFace& Face);
FCarving GoldFace(const FRockFace& Face);
FCarving BloomFace(const FRockFace& Face);
FCarving MarshFace(const FRockFace& Face);
}
