#pragma once
#include "CoreMinimal.h"

/** World movement uses a stable capsule. Shot queries use the deformed
 *  triangles, including open spaces under a wing and between tentacles. */
struct FNightContact
{
    double Distance=0;
    FVector Normal=FVector::ZeroVector;
    int Face=INDEX_NONE;
    bool Critical=false;
};

struct FNightSurface
{
    struct FPoint
    {
        FVector3f Bind;
        uint8 Joint[4],Weight[4];
        uint8 Vital=0;
    };
    struct FLink
    {
        FVector3f Offset;
        float Radius=0;
        int Joint=-1;
    };
    struct FGroup
    {
        int Start=0,Count=0,From=0,Links=0;
    };
    TArray<FPoint> Vertices;
    TArray<uint32> Indices;
    TArray<uint32> CameraSites;
    TArray<FGroup> Groups;
    TArray<FLink> Bounds;
    TArray<FLink> Body;
    int Head=INDEX_NONE;
    void Prepare(TConstArrayView<uint32> Triangles,TConstArrayView<FVector3f> Joints,int Skull,
                 float Height,bool Biped,bool OnlyMask=false,TConstArrayView<uint8> FaceJoints={});
};

/** Per-pawn working data. Vertex positions are evaluated on demand and shared
 *  by the camera ray, all pellets and other shots in the same animation tick. */
struct FNightShape
{
    void Reset();
    void Update(const FNightSurface& Surface,TConstArrayView<FTransform> Pose);
    bool BelowLens(const FNightSurface& Surface,TConstArrayView<FVector3f> Rest,
                   FVector Start,FVector Axis,FVector Up);
    bool Cast(const FNightSurface& Surface,TConstArrayView<FVector3f> Rest,
              FVector Start,FVector Axis,FNightContact& Hit);
    FVector Vertex(int Index,const FNightSurface& Surface,TConstArrayView<FVector3f> Rest);
    const FBox3f& Volume() const {return Broad;}
private:
    TArray<FVector> Posed;
    TArray<FTransform> Exact;
    TArray<FTransform3f> Bones;
    TArray<uint32> Revision;
    FBox3f Broad=FBox3f(ForceInit);
    TArray<FBox3f> Limits;
    void Boxes(const FNightSurface& Surface);
    uint32 Version=0,BoxVersion=0,LensVersion=0;
    FVector LensAxis=FVector::ZeroVector,LensUp=FVector::ZeroVector;
    double LensNear=0.,LensTop=0.;
};
