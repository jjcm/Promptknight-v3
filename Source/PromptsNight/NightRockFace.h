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

// ---------------------------------------------------------------------------
// Crisp seams and rooted nests shared by the eight cliff artists.

// One reading of a seam family at a surface point. Gap is the signed distance
// in metres to the family's nearest centre line and should change by about a
// metre per metre. Open drives both the width and the strength of the seam:
// toward 0 it narrows a little and dissolves into the stone, so tips never
// thin to wires. Tone scales the stops of the style by their Faint share.
// Key names the feature; where corners of a triangle disagree each feature
// is carried on along its own gradient and dissolved before the far corner.
// A sample never written keeps the unset key.
struct FSeam
{
    static constexpr int32 Unset=-2147483647-1;
    float Gap=64.f;
    float Open=0.f;
    float Tone=1.f;
    int32 Key=Unset;
};

// Five slots for each upright drawing plane, two shared, two for nests.
constexpr int32 SeamSlots=14;
constexpr int32 SharedSlot=10;
constexpr int32 NestHollowSlot=12;
constexpr int32 NestFissureSlot=13;

// A pocket of two or three perches, each carrying a shrub, with smaller
// accents about them. World metres.
struct FNest
{
    static constexpr int32 MaxFeet=3;
    static constexpr int32 MaxAccents=4;
    FVector At=FVector::ZeroVector;      // on the undisplaced terrain
    FVector Normal=FVector::UpVector;
    FVector Out=FVector::ForwardVector;  // level, away from the wall
    FVector Along=FVector::RightVector;  // level, along the wall
    double Left=2.,Right=2.;             // reach of the pocket either way along the wall
    double Rise=3.;                      // height of the pocket above the root
    double Lean=0.;                      // run of the wall per metre of climb
    double Size=1.;
    double Wind=1.;                      // which way along the wall growth streams
    int32 Region=0;
    int32 Count=1;
    int32 Accents=0;
    int32 Id=0;
    uint32 Seed=0;
    // Each perch of the group: undisplaced root, ground normal, scale.
    FVector Feet[MaxFeet];
    FVector FootN[MaxFeet];
    double FootCrown[MaxFeet];
    double Scale[MaxFeet];
    // Smaller tufts on knuckles of rock beside the perches.
    FVector Sprig[MaxAccents];
    FVector SprigN[MaxAccents];
    double SprigCrown[MaxAccents];
    double SprigScale[MaxAccents];
    FNest()
    {
        for(int32 K=0;K<MaxFeet;++K){Feet[K]=FVector::ZeroVector;FootN[K]=FVector::UpVector;FootCrown[K]=0.;Scale[K]=1.;}
        for(int32 K=0;K<MaxAccents;++K){Sprig[K]=FVector::ZeroVector;SprigN[K]=FVector::UpVector;SprigCrown[K]=0.;SprigScale[K]=1.;}
    }
};

struct FSculpt
{
    double Depth=.5;
    FLinearColor Pigment=FLinearColor(.2f,.2f,.2f,0.f);
    double Perch=0.;                     // how well a shrub would sit here, 0..1
    const FNest* Nests=nullptr;
    int32 NestCount=0;
    bool bSeams=false;
    bool bFine=false;
    FSeam Seams[SeamSlots];
};

// One stop across the profile of a seam. Neighbouring stops bound a band and
// share their values, so a profile has no hard inner edge; the outermost
// stops are always read as untouched stone, which feathers every shoulder.
struct FSeamBand
{
    float At=0.f;        // metres across the seam at Open=1
    uint32 Ink=0;        // sRGB colour
    float Mix=0.f;       // share of the ink
    float Gain=1.f;      // value multiplier over the stone beneath
    float Tilt=0.f;      // lean of the normal toward +Gap
    float Faint=1.f;     // strength kept when the seam's Tone is 0
    float Hold=1.f;      // 1: ink only tints the stone's own value, 0: ink covers it
    float Sky=0.f;       // upward lean of the normal, to catch daylight
};

struct FSeamStyle
{
    int32 Count=0,FarCount=0;
    FSeamBand Stops[6];
    FSeamBand FarStops[4];
    float FarGrow=1.25f; // widens distant seams so they survive minification
    float FarPower=.9f;  // strength kept at distance
    float FarGate=0.f;   // weaker stretches drop out first at distance
    float Order=0.f;     // stacking among crossing seams
    float Stretch=3.f;   // largest believable gradient before a jump is assumed
    float Taper=.5f;     // share of the width kept where a tip dissolves
    float Fade=.55f;     // Open at which the seam reaches full strength
    float Fray=.3f;      // weathering of width and strength along the seam
    float FrayScale=5.f; // metres per beat of that weathering
    bool bKeyed=true;
};

using FSculptor=void(*)(const FRockFace&,FSculpt&);
void TeaSculpt(const FRockFace& Face,FSculpt& Out);
void SnowSculpt(const FRockFace& Face,FSculpt& Out);
void BloomSculpt(const FRockFace& Face,FSculpt& Out);
void MapleSculpt(const FRockFace& Face,FSculpt& Out);
void DuneSculpt(const FRockFace& Face,FSculpt& Out);
void GoldSculpt(const FRockFace& Face,FSculpt& Out);
void MirrorSculpt(const FRockFace& Face,FSculpt& Out);
void MarshSculpt(const FRockFace& Face,FSculpt& Out);

using FStylist=FSeamStyle(*)(int32);
FSeamStyle TeaStyle(int32 Slot);
FSeamStyle SnowStyle(int32 Slot);
FSeamStyle BloomStyle(int32 Slot);
FSeamStyle MapleStyle(int32 Slot);
FSeamStyle DuneStyle(int32 Slot);
FSeamStyle GoldStyle(int32 Slot);
FSeamStyle MirrorStyle(int32 Slot);
FSeamStyle MarshStyle(int32 Slot);
}
