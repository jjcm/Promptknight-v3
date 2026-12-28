#pragma once
#include "Wardrobe.h"

#if !UE_BUILD_SHIPPING
namespace NightChecks
{
// Diagnostic only. Screen trajectories in the animated head and chest
// frames before running the more expensive triangle tests on a transition.
struct FReach
{
    using V=FVector3f;
    int Chest=-1,Head=-1;
    int Arm[2][4]{};
    V Center=V::ZeroVector;
    float Diameter=0;
    bool Start(const FNightRig& Rig)
    {
        if(!Rig.IsHuman())return false;
        Chest=Rig.Bone("chest");Head=Rig.Bone("head");
        if(Chest<0 || Head<0)return false;
        for(int I=0;I<2;++I)
        {
            const char* Names[]={"shoulderR","elbowR","wristR","palmR","shoulderL","elbowL","wristL","palmL"};
            for(int J=0;J<4;++J)
            {
                Arm[I][J]=Rig.Bone(Names[4*I+J]);
                if(Arm[I][J]<0)return false;
            }
        }
        FBox3f Jaw(ForceInit);
        for(V P:Rig.Face)
            if(P.Z>0 && P.Z<Rig.Dimensions.Z*.115f)Jaw+=P;
        if(!Jaw.IsValid)return false;
        Center=Jaw.GetCenter();
        Diameter=(Rig.Rest[Arm[0][0]]-Rig.Rest[Arm[1][0]]).Size();
        return true;
    }
    static float Segment(V A,V B)
    {
        V Edge=B-A;
        const float H=FMath::Clamp(-(A|Edge)/FMath::Max(.0001f,Edge.SizeSquared()),0.f,1.f);
        return (A+H*Edge).Size();
    }
    void Observe(FString& Out,const FNightRig& Rig,int Trial,int Prop,int Frame,float Hz,
                 TConstArrayView<V> P,TConstArrayView<FQuat4f> Q)
    {
        const V Eye=P[Head]+Q[Head].RotateVector(Center);
        for(int I=0;I<2;++I)
        {
            const int* J=Arm[I];
            const V Mid=Q[Chest].UnrotateVector(P[J[1]]-P[J[0]]);
            const V Lower=Q[Chest].UnrotateVector(P[J[2]]-P[J[1]]);
            const V Cuff=Q[Chest].UnrotateVector(P[J[3]]-P[Chest]);
            const float Elbow=FMath::RadiansToDegrees(FMath::Acos(Mid.GetSafeNormal()|Lower.GetSafeNormal()));
            const float Upper=Segment(P[J[0]]-Eye,P[J[1]]-Eye);
            const float Sleeve=Segment(P[J[1]]-Eye,P[J[2]]-Eye);
            const float Palm=Segment(P[J[2]]-Eye,P[J[3]]-Eye);
            const float Breast=FMath::Min(Segment(P[J[1]]-P[Chest],P[J[2]]-P[Chest]),
                                          Segment(P[J[2]]-P[Chest],P[J[3]]-P[Chest]));
            Out.Appendf(TEXT("%s,%d,%d,%.0f,%d,%.5f,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f"),
                *Rig.Id,Trial,Prop,Hz,Frame,Frame/Hz,I,Diameter,Elbow,Upper,Sleeve,Palm,Breast);
            for(V X:{Mid,Lower,Cuff})
                Out.Appendf(TEXT(",%.3f,%.3f,%.3f"),X.X,I?-X.Y:X.Y,X.Z);
            Out+=LINE_TERMINATOR;
        }
    }
};
}
#endif
