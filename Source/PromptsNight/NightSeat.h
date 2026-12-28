#pragma once
#include "NightAnimator.h"

// Preserve every link length. The tail follows the outside of the seat
// back and settles into a smaller coil against the luggage rack.
namespace NightSeat
{
    template<class SpaceT>
    void Coil(const FNightRig& Rig,const FNightDrive& Drive,FNightFrame& Pose,float Phase,SpaceT& S)
    {
        using V=FVector3f;
        using Q=FQuat4f;
        const int Tail=Rig.Bone("tail0"),Rise=Rig.Bone("rise0");
        if(Tail<1 || Rig.Parents[Tail]!=0 || Rise<1 || Rig.Parents[Rise]!=0)return;
        const Q Neck=S.Q[Rise];
        const float BaseZ=Pose.Root.Z;
        auto Arc=[&](float T)
        {
            const float Over=FMath::SmoothStep(3.22f,6.72f,T);
            const float End=FMath::SmoothStep(3.f,7.f,T);
            const float Lift=FMath::SmoothStep(.23f,2.6f,T)*(138.f-BaseZ)+
                22.f*FMath::SmoothStep(5.8f,8.1f,T);
            const float Wave=End*(3.f*FMath::Sin(Phase*UE_TWO_PI-.82f*T)-Drive.Wheel*5.f);
            return Pose.Root+V(-46.f+(46.f-19.f*Over)*FMath::Cos(T)-35.f*Over,
                (49.f-19.f*Over)*FMath::Sin(T)+Wave,Lift+End*Wave*.5f);
        };
        float Cursor=0.f;
        for(int Child=Tail;Child<Rig.Rest.Num();++Child)
        {
            const int Parent=Rig.Parents[Child];
            if(Child>Tail && Parent!=Child-1)break;
            const V Rest=Rig.Rest[Child]-Rig.Rest[Parent];
            const float Sq=Rest.SizeSquared();
            float Lo=Cursor,Hi=Cursor+.12f;
            // Match each chord to the real bone, even if the link lengths
            // differ from one skin to the next. Bound malformed chains.
            for(int J=0;J<19 && V::DistSquared(Arc(Hi),S.P[Parent])<Sq;++J)
                Hi+=.125f;
            for(int J=0;J<9;++J)
            {
                const float Mid=(Lo+Hi)*.5f;
                if(V::DistSquared(Arc(Mid),S.P[Parent])<Sq)Lo=Mid;
                else Hi=Mid;
            }
            Cursor=Hi;
            const V Next=(Arc(Cursor)-S.P[Parent]).GetSafeNormal(UE_SMALL_NUMBER,-V::ForwardVector);
            // Aim in plan first. This avoids a half turn about the tail
            // axis when a new segment points back toward the previous one.
            const float Yaw=FMath::Atan2(Next.Y,Next.X)-FMath::Atan2(Rest.Y,Rest.X);
            const Q Flat(V::UpVector,Yaw);
            const V Along=Flat.RotateVector(Rest).GetSafeNormal(UE_SMALL_NUMBER,Next);
            const Q Orientation=Q::FindBetweenNormals(Along,Next)*Flat;
            S.PointJoint(Rig,Parent,Orientation,Pose);
            S.Child(Rig,Child,Pose);
            if(Child==Tail)S.PointJoint(Rig,Rise,Neck,Pose);
            if(Child+1==Rig.Rest.Num() || Rig.Parents[Child+1]!=Child)
                S.PointJoint(Rig,Child,Orientation,Pose);
        }
        S.From(Rig,Pose);
    }
}
