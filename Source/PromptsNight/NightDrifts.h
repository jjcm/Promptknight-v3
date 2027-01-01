#pragma once
#include "CoreMinimal.h"

namespace Reef {struct FReefMesh;}
namespace NightDrifts
{
    constexpr int Subdivisions=8;
    bool Refined(int I,int J);
    double Depth(double X,double Y);
    void Surface(Reef::FReefMesh& M,int FirstX,int FirstY,int Side);
}
