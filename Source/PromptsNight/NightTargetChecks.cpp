#include "NightChecks.h"
#include "NightAnimator.h"
#include "NightSurface.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"

namespace NightChecks
{
#if !UE_BUILD_SHIPPING
namespace Projection
{
using V=FVector;
using V2=FVector2D;

// Independent double precision orthographic scan conversion. A pixel
// describes the first visible skin surface along an orthographic ray.
// Compare this reference with the server's actual accelerated shot query.
static bool Draw(const FNightRig& Rig,const FNightFrame& Frame,FRotator R,int Size,
                 const FString& Folder,const FString& Clip,FString& CSV)
{
    const auto& S=Rig.Surface;
    TArray<FTransform> Pose;
    for(int I=0;I<Rig.Rest.Num();++I)
    {
        int Parent=Rig.Parents[I];
        FTransform Bone(FQuat(Frame.Rotations[I]),V(Parent<0?Frame.Root:Rig.Rest[I]-Rig.Rest[Parent]));
        Pose.Add(Parent<0?Bone:Bone*Pose[Parent]);
    }
    const V Axis=R.Vector(),Side=FRotationMatrix(R).GetUnitAxis(EAxis::Y);
    const V Down=-(Axis^Side);
    TArray<V> Pixels;
    FBox Bounds(ForceInit);
    for(auto& Vertex:S.Vertices)
    {
        V Point(0);
        for(int I=0;I<4;++I)if(Vertex.Weight[I])
        {
            int J=Vertex.Joint[I];
            V D=V(Vertex.Bind)-V(Rig.Rest[J]);
            Point+=Pose[J].TransformPosition(D)*(Vertex.Weight[I]/255.);
        }
        V Pixel(Point|Side,Point|Down,Point|Axis);
        Pixels.Add(Pixel);
        Bounds+=Pixel;
    }
    const V Center=Bounds.GetCenter();
    const double Span=FMath::Max(Bounds.GetSize().X,Bounds.GetSize().Y)*1.125;
    const double Step=Span/Size;
    double Distance=Clip==TEXT("aim_rifle")?31547.78:6739.21;
    V Top=Side*Center.X+Down*Center.Y+Axis*(Center.Z-Distance)-(Side+Down)*(.5*(Size-1)*Step);
    for(auto& P:Pixels)
        P=V((P.X-Center.X)/Step+.5*(Size-1),(P.Y-Center.Y)/Step+.5*(Size-1),P.Z-Center.Z+Distance);
    TArray<double> Z;
    Z.Init(1.e9,Size*Size);
    TArray<uint8> IsCritical;
    IsCritical.Init(0,Size*Size);
    for(int K=0;K<S.Indices.Num();K+=3)
    {
        const V A=Pixels[S.Indices[K]],B=Pixels[S.Indices[K+1]],C=Pixels[S.Indices[K+2]];
        const V2 U(B-A),W(C-A);
        const double Area=U^W;
        if(FMath::Abs(Area)<1.e-12)continue;
        int X0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.X,B.X,C.X)));
        int X1=FMath::Min(Size-1,FMath::FloorToInt(FMath::Max3(A.X,B.X,C.X)));
        int Y0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.Y,B.Y,C.Y)));
        int Y1=FMath::Min(Size-1,FMath::FloorToInt(FMath::Max3(A.Y,B.Y,C.Y)));
        for(int Y=Y0;Y<=Y1;Y++)for(int X=X0;X<=X1;X++)
        {
            V2 D=V2(X,Y)-V2(A);
            double H=(D^W)/Area,T=(U^D)/Area;
            if(H<0 || T<0 || H+T>1)continue;
            auto& Depth=Z[Y*Size+X];
            const double Front=A.Z+(B.Z-A.Z)*H+(C.Z-A.Z)*T;
            if(Front>=Depth)continue;
            Depth=Front;
            double Weight=S.Vertices[S.Indices[K]].Vital*(1.-H-T)
                         +S.Vertices[S.Indices[K+1]].Vital*H
                         +S.Vertices[S.Indices[K+2]].Vital*T;
            IsCritical[Y*Size+X]=Weight>127.5;
        }
    }
    FNightShape Live;
    Live.Update(S,Pose);
    TArray<uint8> Ink;
    int Hits=0,Misses=0,Extra=0,DepthErrors=0,Leaks=0,Critical=0,Checks=0,Labels=0;
    const double Begin=FPlatformTime::Seconds();
    for(int Y=0;Y<Size;++Y)for(int X=0;X<Size;++X)
    {
        const auto Depth=Z[Y*Size+X];
        V Origin=Top+Step*(Side*X+Down*Y);
        FNightContact Hit;
        Hit.Distance=32500;
        bool On=Live.Cast(S,Rig.Rest,Origin,Axis,Hit);
        bool Expected=Depth<32500.;
        uint8 Code=0;
        if(On)
        {
            ++Hits;
            if(Hit.Critical)++Critical;
            Code=Hit.Critical?192:112;
        }
        if(On!=Expected)
        {
            if(On)++Extra;else ++Misses;
            Code=255;
        }
        else if(On && FMath::Abs(Hit.Distance-Depth)>.25)
        {
            ++DepthErrors;
            Code=233;
        }
        else if(On && Hit.Critical!=bool(IsCritical[Y*Size+X]))
        {
            ++Labels;
            Code=234;
        }
        if(Expected && (X+Y*Size)%31==0)
        {
            // A solid object two centimeters in front of the observed
            // surface caps the ray before any damage can be delivered.
            FNightContact Blocked;
            Blocked.Distance=Depth-2;
            ++Checks;
            if(Live.Cast(S,Rig.Rest,Origin,Axis,Blocked))++Leaks;
        }
        Ink.Add(Code);
    }
    const double Us=1.e6*(FPlatformTime::Seconds()-Begin)/(Size*Size+Checks);
    const FString Row=FString::Printf(TEXT("%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f"),
        *Rig.Id,*Clip,Size*Size,Hits,Critical,Misses,Extra,DepthErrors,Checks,Leaks,Labels,Us);
    CSV+=Row+TEXT("\n");
    UE_LOG(LogTemp,Display,TEXT("Surface test %s"),*Row);
    bool Saved=FFileHelper::SaveArrayToFile(Ink,*(Folder/(Rig.Id+TEXT("_")+Clip+TEXT(".raw"))));
    int Budget=FMath::Max(1,FMath::FloorToInt(Size*Size*.00014));
    return Saved && Checks>0 && Leaks==0 && Hits>0 && Hits<Size*Size*.85 &&
        Misses+Extra+DepthErrors+Labels<=Budget;
}
}
#endif

bool Surfaces(UWorld* World,const TArray<FString>& Keys)
{
#if !UE_BUILD_SHIPPING
    const FString Folder=FPaths::ProjectSavedDir()/TEXT("SurfaceChecks");
    IFileManager::Get().MakeDirectory(*Folder,true);
    int Size=110;
    FParse::Value(FCommandLine::Get(),TEXT("NightGrid="),Size);
    Size=FMath::Clamp(Size,64,640);
    auto* Wardrobe=World->GetSubsystem<UWardrobe>();
    FString CSV=TEXT("skin,clip,rays,hits,critical,miss,extra,depth_over_0.25cm,cover_checks,cover_leaks,wrong_zone,us_per_ray\n");
    bool OK=true;
    for(const auto& Key:Keys)
    {
        auto Rig=Wardrobe->Load(Key);
        if(!Rig || Rig->Surface.Groups.IsEmpty()){OK=false;continue;}
        struct FCase {const TCHAR* Clip; float Time; FRotator R;};
        const FCase Angles[]={
            {TEXT("run"),.28f,FRotator(-7,131,0)},
            {TEXT("aim_rifle"),.45f,FRotator(-2.4,176,0)},
            {TEXT("carry_smg"),.77f,FRotator(-3.2,87,0)},
            {TEXT("jump"),.55f,FRotator(-67,163,0)}
        };
        for(const auto& Scenario:Angles)
        {
            auto* Track=Rig->Find(FName(Scenario.Clip));
            if(!Track){OK=false;continue;}
            FNightFrame Out;
            Track->Sample(Scenario.Time,Out);
            if(!Projection::Draw(*Rig,Out,Scenario.R,Size,Folder,Scenario.Clip,CSV))OK=false;
        }
    }
    OK=FFileHelper::SaveStringToFile(CSV,*(Folder/TEXT("checks.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && OK;
    UE_LOG(LogTemp,Display,TEXT("Coverage checks %s"),OK?TEXT("completed"):TEXT("failed"));
    return OK;
#else
    return false;
#endif
}
}
