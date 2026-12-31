#pragma once
#include "ReefGeometry.h"

namespace ShoalArt
{
// A face sits on the actual walkable terrain. X follows the contour, Y climbs
// the steep slope and Z points out from the stone. All distances are in cm.
// The host applies this orthonormal frame after the artist builds local rock.
struct FRockFace
{
    double Width;      // full width, 470..1230
    double Height;     // full distance up the slope, 520..1480
    double Altitude;   // metres above sea level
    double Slope;      // inclination above the horizontal, degrees, 47..87
    double Level;      // 0 at the talus, 1 near the crest
    uint32 Seed;       // stable per outcrop
    bool Far;          // distant pass keeps the main silhouette
};

void TeaFace(Reef::FReefMesh& Out,const FRockFace& Face);
void SnowFace(Reef::FReefMesh& Out,const FRockFace& Face);
void BloomFace(Reef::FReefMesh& Out,const FRockFace& Face);
void MapleFace(Reef::FReefMesh& Out,const FRockFace& Face);
void DuneFace(Reef::FReefMesh& Out,const FRockFace& Face);
void GoldFace(Reef::FReefMesh& Out,const FRockFace& Face);
void MirrorFace(Reef::FReefMesh& Out,const FRockFace& Face);
void MarshFace(Reef::FReefMesh& Out,const FRockFace& Face);
}
