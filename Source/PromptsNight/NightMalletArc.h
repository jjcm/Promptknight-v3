#pragma once
#include "CoreMinimal.h"

namespace NightMalletAim
{
// A saddle has a free ball joint. At very short range even a fully
// retracted mallet cannot point straight at the wall. The remaining arc
// of legal positions is a circle, and nearest-point projection switches
// sides when the filmed shaft crosses the wall normal. Plan the turn *on*
// that circle once, keeping the original grip and recorded endpoints.
struct FArc
{
    using V=FVector3f;
    using Q=FQuat4f;
    V Normal=V::ForwardVector;
    V Hinge=V::RightVector;
    Q Start=Q::Identity,End=Q::Identity;
    float Azimuth=0.f,Pitch=0.f,Roll=0.f,Weight=0.f,Time=-1.f,Rim=0.f;

    void Aim(V Inward,Q Target,float Clearance)
    {
        Time=-1.f;
        Normal=Inward;
        End=Target;
        Rim=1.f-FMath::SmoothStep(69.f,92.f,Clearance);
        Weight=FMath::Lerp(.79f,1.f,Rim);
    }

    Q Frame(float T) const
    {
        return (Q(Normal,Azimuth*T)*Q(Hinge,Pitch*T)*Start*Q(V::UpVector,Roll*T)).GetNormalized();
    }

    void Load(Q Held,float Phase)
    {
        Time=Phase;
        Start=Held;
        const V A=Start.GetAxisZ(),B=End.GetAxisZ();
        const V Across=V::VectorPlaneProject(A,Normal);
        const V Goal=V::VectorPlaneProject(B,Normal);
        const V From=Across.GetSafeNormal(.0001f,Goal.GetSafeNormal(.0001f,V::UpVector));
        const V To=Goal.GetSafeNormal(.0001f,From);
        Hinge=(Normal^From).GetSafeNormal(.0001f,V::RightVector);
        Azimuth=FMath::Atan2(Normal|(From^To),From|To);
        Pitch=FMath::Atan2(Goal.Size(),Normal|B)-FMath::Atan2(Across.Size(),Normal|A);
        Roll=0.f;
        const V X=Frame(1.f).GetAxisX();
        const V Y=End.GetAxisX();
        Roll=FMath::Atan2(B|(X^Y),X|Y);
    }

    Q Carry(Q Raw,float Phase,float Strength)
    {
        if(Weight<=0.f || Phase<.179f || Phase>=.81f)return Raw;
        if(Time<0.f)
        {
            if(Phase>.27f)return Raw;
            Load(Raw,Phase);
        }
        const float LoadAt=FMath::SmoothStep(Time,.418f,Phase);
        const float Unload=FMath::SmoothStep(.498f,.758f,Phase);
        const float Mix=Weight*Strength*FMath::SmoothStep(Time,.253f,Phase)*
            (1.f-FMath::SmoothStep(.635f,.81f,Phase));
        // With enough room to swing directly, follow a great circle
        // between the recorded guard and the fitted impact. Preserve
        // some wrist variation from the in-between frames on long blows.
        const float T=LoadAt*(1.f-Unload);
        const Q Travel=Q::Slerp(Start,End,T);
        const Q Guided=Rim<=0.f?Travel:Q::Slerp(Travel,Frame(T),Rim);
        return Q::Slerp(Raw,Guided,Mix);
    }
};
}
