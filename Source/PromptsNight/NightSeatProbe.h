#pragma once
#include "NightCabin.h"
#include "Wardrobe.h"

#if !UE_BUILD_SHIPPING
// Diagnostic volumes follow the soft cushion, the front of the backrest
// and the wheel. These don't enter gameplay collision or hit registration.
struct FNightSeatProbe
{
    using P=FVector3f;
    const P Axis=P(NightCabin::Column);
    P Lift;
    P Center=P(NightCabin::Hub);
    int Count=0,WheelHits=0,BackHits=0,UnderHits=0,HeadHits=0;
    float Gap=1.e4f,Wheel=1.e4f,Back=0,Under=0,Dash=0,Low=1.e4f;
    int WheelBone=-1,BackBone=-1,UnderBone=-1,LowBone=-1,FrontBone=-1;
    const FNightSeatFit& Fit;
    explicit FNightSeatProbe(float Turn,const FNightSeatFit& Seat)
        : Lift(NightCabin::Turn(Turn).RotateVector(FVector::RightVector^NightCabin::Column)),Fit(Seat) {}
    void Sample(P Skin,int Bone,bool Hand,bool Vital)
    {
        ++Count;
        const P V=Skin+P(NightCabin::Hip)-P(0,0,88);
        const float X=V.X,Y=FMath::Abs(V.Y),Z=V.Z;
        if(Z<Low){Low=Z;LowBone=Bone;}
        if(!Hand)
        {
            const P D=V-Center;
            const float Plane=D|Axis;
            const float Radial=FMath::Sqrt(FMath::Max(0.f,D.SizeSquared()-Plane*Plane));
            if((D|Lift)>=-19.5f && FMath::Abs(Plane)<42.f)
            {
                const float Sep=FMath::Sqrt(FMath::Square(Radial-23.f)+Plane*Plane)-2.3f;
                if(Sep<Wheel){Wheel=Sep;WheelBone=Bone;}
                if(Sep<0){++WheelHits;if(Vital)++HeadHits;}
            }
        }
        const float U=Z-Fit.PadHeight;
        const float Local=X-Fit.Runner;
        if(Y<23.f && Local>=-23.f && Local<=10.f)
        {
            Gap=FMath::Min(Gap,U-82.f);
            if(U<81.f && U>62.f)
            {
                ++UnderHits;
                const float Deep=FMath::Min(82.f-U,U-62.f);
                if(Deep>Under){Under=Deep;UnderBone=Bone;}
            }
        }
        const float Height=Z-Fit.PadHeight*.6;
        if(!Fit.LowBack && Y<23.f && Height>=82.f && Height<130.f)
        {
            const float Front=Fit.Runner-26.2f-.232f*(Height-82.f)-Fit.Recess;
            const float Deep=FMath::Min3(Front-X,X-Front+11.f,23.f-Y);
            if(Deep>0.f)++BackHits;
            if(Deep>Back){Back=Deep;BackBone=Bone;}
        }
        // The open toe box continues under the dash to a sloped bulkhead.
        if(Y<38.6f && X>64.f && X<112.f && Z>40.f && Z<109.f)
        {
            const float Front=84.f+FMath::Clamp((Z-40.f)*.5f,0.f,10.f);
            const float Board=68.f+.267f*FMath::Max(Z-96.5f,0.f);
            const float Deep=FMath::Max(X-Front,FMath::Min3(X-Board,Z-96.5f,109.f-Z));
            if(Deep>Dash){Dash=Deep;FrontBone=Bone;}
        }
    }
    static FString Start()
    {
        return TEXT("skin,kind,frame,turn,points,low,low_bone,clearance,rim,rim_hits,rim_bone,back,back_hits,back_bone,under,under_hits,under_bone,dash,dash_bone,shift,pad,folded,recess,runner,pitch,critical_hits\n");
    }
    void Append(FString& Out,const FNightRig& Rig,int Frame,float Angle) const
    {
        auto Bind=[&](int Bone){return Bone>=0?Rig.Names[Bone].ToString():FString(TEXT("-"));};
        Out+=FString::Printf(TEXT("%s,%s,%d,%.4f,%d,%.2f,%s,%.2f,%.2f,%d,%s,%.2f,%d,%s,%.2f,%d,%s,%.2f,%s,%.2f,%.2f,%d,%.2f,%.2f,%.2f,%d\n"),
                *Rig.Id,*Rig.Kind,Frame,Angle,Count,Low,*Bind(LowBone),Gap,Wheel,WheelHits,*Bind(WheelBone),
                Back,BackHits,*Bind(BackBone),Under,UnderHits,*Bind(UnderBone),Dash,*Bind(FrontBone),Fit.Shift.Size(),Fit.PadHeight,int(Fit.LowBack),Fit.Recess,Fit.Runner,Fit.Tilt,HeadHits);
    }
};
#endif
