#include "NightChecks.h"
#include "Wardrobe.h"
#include "NightBalance.h"
#include "NightFootfall.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"

namespace NightChecks
{
#if !UE_BUILD_SHIPPING
namespace ExposureTests
{
using Profile=FNightBalance;
using V=FVector3f;

// A cuboid has an exact known orthographic area in any direction. Two
// separated solids let us check each zone and physical scaling independently.
static bool Calibration()
{
    auto Measure=[](V Size,V Skull,float Limit)
    {
        FNightRig Example;
        Example.Rest={V(0,0,0),V(0,0,125)};
        Example.Parents={-1,0};
        FNightFrame F;
        F.Rotations={FQuat4f::Identity,FQuat4f::Identity};
        FNightTrack T;
        T.Frames.Add(F);
        Example.Tracks.Add(TEXT("idle"),T);
        for(int I:{0,1})
        {
            V Span=I?Skull:Size;
            for(int K=0;K<8;++K)
            {
                FNightSurface::FPoint P{};
                P.Bind=Example.Rest[I]+.5f*Span*V((K&1)?1:-1,(K&2)?1:-1,(K&4)?1:-1);
                P.Joint[0]=I;
                P.Weight[0]=255;
                P.Vital=I*255;
                Example.Surface.Vertices.Add(P);
            }
            const int Faces[]={0,1,3,2, 4,6,7,5, 0,4,5,1, 2,3,7,6, 0,2,6,4, 1,5,7,3};
            for(int C=0;C<24;C+=4)
                for(int J:{0,1,2,0,2,3})Example.Surface.Indices.Add(8*I+Faces[C+J]);
        }
        auto Exact=[](V Span)
        {
            double Sum=0;
            double Pitch[]={-4,-12,5,-22,-2,14,0,-10,3,-18,1,11};
            for(int Phase=0;Phase<24;++Phase)for(int I=0;I<12;++I)
            {
                FVector Look=FRotator(Pitch[(I+Phase)%12],30.*I+7.5*(Phase%4),0).Vector().GetAbs();
                Sum+=Look.X*Span.Y*Span.Z+Look.Y*Span.Z*Span.X+Look.Z*Span.X*Span.Y;
            }
            return Sum/(24*12);
        };
        const auto Measured=Profile::Measure(Example);
        const double Body=Exact(Size),Head=Exact(Skull);
        const double Delta=FMath::Max(FMath::Abs(1.-Measured.BodyArea/Body),FMath::Abs(1.-Measured.HeadArea/Head));
        UE_LOG(LogTemp,Display,TEXT("Area calibration measured %.2f / %.2f vs analytic %.2f / %.2f. Error %.5f"),
          Measured.BodyArea,Measured.HeadArea,Body,Head,Delta);
        return Delta<=Limit;
    };
    return Measure(V(39,64,97),V(24,26,31),.012f) &&
           Measure(V(30,27,55),V(59,61,50),.012f) &&
           Measure(V(68,84,132),V(18,19,21),.019f);
}

static bool FootstepPitch()
{
    auto Pitch=[](float Torso,float Head)
    {
        Profile P;
        P.BodyArea=Torso;
        P.HeadArea=Head;
        return NightFootfall::SizePitch(P);
    };
    const float B=Profile::StandardTorso,H=Profile::StandardHead;
    if(Pitch(B,H)!=1.f || Pitch(0,0)!=1.f || Pitch(B,H)!=Pitch(H,B))return false;
    float Last=1.261f;
    for(int I=-96;I<=96;++I)
    {
        const float Size=FMath::Exp2(I/12.f);
        const float Current=Pitch(B*Size,H*Size);
        if(!(Current>=.7936f && Current<Last))return false;
        Last=Current;
    }
    // Even opposite variations within a stride should preserve these cues.
    const float Small=Pitch(3778,711),Large=Pitch(14030,296);
    UE_LOG(LogTemp,Display,TEXT("Footstep pitch small %.3f, standard 1, large %.3f."),Small,Large);
    return Small*.977f>1.023f && Large*1.023f<.977f;
}

static bool Curves()
{
    const double B=Profile::StandardTorso,H=Profile::StandardHead;
    const auto Base=Profile::Scale(B,H);
    if(Base.Body!=1 || Base.Critical!=Profile::StandardCritical)return false;
    // Include both correlated and deliberately opposite proportions.
    for(int I=-48;I<=48;++I)for(int J=-48;J<=48;++J)
    {
        const double X=B*FMath::Exp2(I/12.),Y=H*FMath::Exp2(J/12.);
        const auto P=Profile::Scale(X,Y);
        if(!(P.Body>=.46 && P.Body<=1.451 && P.Critical<=3.161 && P.Critical>=1.04999f*P.Body))return false;
        if(P.Body<Profile::Scale(X*1.05,Y).Body || P.Critical<Profile::Scale(X,Y*1.05).Critical)return false;
        if((I<0 && P.Body<=1) || (I>0 && P.Body>=1))return false;
        if((J<0 && P.Critical<=Base.Critical) || (J>0 && P.Critical>=Base.Critical))return false;
    }
    return true;
}
}
#endif

bool Balance(UWorld* World,const TArray<FString>& Keys,const FString& Report)
{
#if !UE_BUILD_SHIPPING
    using namespace ExposureTests;
    const bool Calibrated=Calibration(),Monotone=Curves();
    UE_LOG(LogTemp,Display,TEXT("Damage checks. Physical units %d, 9409 combinations %d."),int(Calibrated),int(Monotone));
    bool OK=Calibrated && Monotone && FootstepPitch();
    FString Roster;
    FString CSV=TEXT("skin,body_cm2,head_cm2,body_mult,crit_mult,dense_body_cm2,dense_head_cm2\n");
    auto Line=[&](const FString& Key,Profile P,Profile Dense)
    {
        auto Row=FString::Printf(TEXT("%s,%.3f,%.3f,%.6f,%.6f,%.3f,%.3f"),*Key,
            P.BodyArea,P.HeadArea,P.Body,P.Critical,Dense.BodyArea,Dense.HeadArea);
        UE_LOG(LogTemp,Display,TEXT("Damage profile %s"),*Row);
        CSV+=Row+TEXT("\n");
    };
    for(const auto& Key:Keys)
    {
        auto Rig=World->GetSubsystem<UWardrobe>()->Load(Key);
        if(!Rig){OK=false;continue;}
        Profile P=Rig->Balance;
        auto Dense=Profile::Measure(*Rig,352,2);
        double Db=FMath::Abs(P.BodyArea-Dense.BodyArea)/FMath::Max(1.f,Dense.BodyArea);
        double Dh=FMath::Abs(P.HeadArea-Dense.HeadArea)/FMath::Max(1.f,Dense.HeadArea);
        if(Db>.025 || Dh>.05 || P.BodyArea<=0 || P.HeadArea<=0)OK=false;
        if(UWardrobe::IsHouse(Key))
        {
            TArray<uint8> Data;
            if(FFileHelper::LoadFileToArray(Data,*UWardrobe::PathFor(Key)))
            {
                Roster+=FString::Printf(TEXT("%s,%s,%.9f,%.9f\n"),*Key,*Profile::AreaKey(Data),P.BodyArea,P.HeadArea);
            }
            else OK=false;
        }
        Line(Key,P,Dense);
    }
    auto Trial=[&](const TCHAR* Name,float Body,float Head)
    {
        const auto P=Profile::Scale(Profile::StandardTorso*Body,Profile::StandardHead*Head);
        Line(Name,P,P);
    };
    Trial(TEXT("standard"),1,1);Trial(TEXT("large"),2,2);Trial(TEXT("small"),.5,.5);
    Trial(TEXT("broad_tiny_head"),2.5,.33);Trial(TEXT("little_big_head"),.35,3.);
    const FString Id=UWardrobe::IsKey(Report)?Report:TEXT("balance");
    OK=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Id+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && OK;
    if(OK && !Roster.IsEmpty())OK=FFileHelper::SaveStringToFile(Roster,*(FPaths::ProjectSavedDir()/(Id+TEXT(".pnt"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Damage checks %s"),OK?TEXT("completed"):TEXT("failed"));
    return OK;
#else
    return false;
#endif
}
}
