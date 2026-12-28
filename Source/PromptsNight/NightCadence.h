#pragma once
#include "Wardrobe.h"

namespace NightChecks
{
/** Frame-by-frame changes of direction on the played skeleton. Positions
 * are measured in character space. Report the largest link per chain each
 * tick so fingers and long tentacles do not dilute a single bad transition.
 * Keep velocity and its change separate and retain the offending joint. */
struct FCadence
{
    enum { Core,Leg,Foot,Collar,Arm,Hand,Digit,Head,Loose,Limb,Total };
    static const TCHAR* Group(int I)
    {
        static const TCHAR* Labels[]={TEXT("core"),TEXT("leg"),TEXT("foot"),TEXT("collar"),TEXT("arm"),
            TEXT("hand"),TEXT("digit"),TEXT("head"),TEXT("loose"),TEXT("limb")};
        return Labels[I];
    }
    static int Index(const FString& Bone)
    {
        auto Is=[&](const TCHAR* P){ return Bone.StartsWith(P); };
        if(Is(TEXT("clavicle")))return Collar;
        if(Is(TEXT("ankle")) || Is(TEXT("toe")) || Is(TEXT("paw")))return Foot;
        if(Is(TEXT("hip")) || Is(TEXT("knee")))return Leg;
        if(Is(TEXT("shoulder")) || Is(TEXT("elbow")) || Is(TEXT("roll")))return Arm;
        if(Is(TEXT("wrist")) || Is(TEXT("palm")))return Hand;
        if(Is(TEXT("digit")) || Is(TEXT("thumb")))return Digit;
        if(Is(TEXT("tuft")) || Is(TEXT("ear")) || Is(TEXT("braid")) || Is(TEXT("tail")) || Is(TEXT("bell")))return Loose;
        if(Is(TEXT("head")) || Is(TEXT("neck")) || Is(TEXT("jaw")) || Is(TEXT("cheek")) ||
           Is(TEXT("lid")) || Is(TEXT("brow")) || Is(TEXT("tongue")) || Is(TEXT("upperLip")))return Head;
        if(Is(TEXT("pelvis")) || Is(TEXT("root")) || Is(TEXT("waist")) || Is(TEXT("chest")))return Core;
        return Limb;
    }
    struct FPeak
    {
        TArray<float> Values;
        int Joint=INDEX_NONE,Frame=0;
        float Peak=-1.f,Current=0.f;
        void Add(float X,int Bone,int Time)
        {
            Current=FMath::Max(Current,X);
            if(X>Peak){Peak=X;Joint=Bone;Frame=Time;}
        }
        void Tick(){Values.Add(Current);Current=0.f;}
        void Append(FString& Table,const FNightRig& Rig,int Tag,const TCHAR* Metric,float Hz,int Weapon,int Scenario)
        {
            if(!Values.Num() || Joint==INDEX_NONE)return;
            Values.Sort();
            const int Last=Values.Num()-1;
            Table.Appendf(TEXT("%s,%d,%d,%.0f,%s,%s,%d,%.4f,%.4f,%.4f,%s,%.5f\n"),
                *Rig.Id,Scenario,Weapon,Hz,Group(Tag),Metric,Last+1,Values[Last*95/100],Values[Last*99/100],
                Peak,*Rig.Names[Joint].ToString(),Frame/Hz);
        }
    };
    struct FChannel { FPeak Spin,Turn,Travel,Bump; } Channels[Total];
    TArray<int> Tags;
    TArray<FVector3f> Velocity,Angular;
    void Init(const FNightRig& Rig)
    {
        for(FName Name:Rig.Names)Tags.Add(Index(Name.ToString()));
        Velocity.SetNumZeroed(Tags.Num());
        Angular.SetNumZeroed(Tags.Num());
    }
    void Frame(TConstArrayView<FVector3f> A,TConstArrayView<FQuat4f> R,
               TConstArrayView<FVector3f> B,TConstArrayView<FQuat4f> Q,int N,float Hz)
    {
        const float Scale=Hz/60.f;
        for(int J=0;J<Tags.Num();++J)
        {
            auto& Channel=Channels[Tags[J]];
            const FVector3f Delta=(B[J]-A[J])*Scale;
            const auto D=Q[J]*R[J].Inverse();
            FVector3f W(D.X,D.Y,D.Z);
            const float S=W.Size();
            const float Rate=2.f*FMath::RadiansToDegrees(Scale);
            const float Step=S<.00001f?Rate:Rate*FMath::Atan2(S,FMath::Abs(D.W))/S;
            W*=D.W<0.f?-Step:Step;
            Channel.Spin.Add(W.Size(),J,N);
            Channel.Travel.Add(Delta.Size(),J,N);
            if(N>1)
            {
                Channel.Turn.Add((W-Angular[J]).Size()*Scale,J,N);
                Channel.Bump.Add((Delta-Velocity[J]).Size()*Scale,J,N);
            }
            Angular[J]=W;Velocity[J]=Delta;
        }
        for(auto& C:Channels)
        {
            C.Travel.Tick();C.Spin.Tick();
            if(N>1){C.Bump.Tick();C.Turn.Tick();}
        }
    }
    void Append(FString& Rows,const FNightRig& Rig,int Gun,int Test,float Hz)
    {
        for(int I=0;I<Total;I++)
        {
            auto& C=Channels[I];
            C.Spin.Append(Rows,Rig,I,TEXT("deg"),Hz,Gun,Test);
            C.Turn.Append(Rows,Rig,I,TEXT("deg2"),Hz,Gun,Test);
            C.Travel.Append(Rows,Rig,I,TEXT("cm"),Hz,Gun,Test);
            C.Bump.Append(Rows,Rig,I,TEXT("cm2"),Hz,Gun,Test);
        }
    }
};
}
