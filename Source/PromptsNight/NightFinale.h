#pragma once
class UWorld;
class UProceduralMeshComponent;
struct FMinimalViewInfo;
struct FNightFinalShot;
namespace NightFinale
{
void Camera(UWorld* World,const FNightFinalShot& Shot,float Age,FMinimalViewInfo& View);
void Draw(const FNightFinalShot& Shot,float Age,UProceduralMeshComponent* Metal,UProceduralMeshComponent* Light);
}
