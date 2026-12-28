#include "NightBalance.h"
#include "Async/ParallelFor.h"
#include "Hash/Blake3.h"
#include "Misc/FileHelper.h"
#include "Wardrobe.h"
#include "NightAim.h"

namespace NightCoverage
{
using V=FVector3f;
using R=FQuat4f;
struct FView
{
    const char* Clip;
    float Phase;
};

static constexpr FView Samples[]={
    {"idle",.18f},{"ready_pistol",.56f},{"ready_smg",.08f},{"ready_shotgun",.82f},
    {"aim_rifle",.3f},{"aim_sniper",.6f},{"aim_pistol",.13f},{"aim_smg",.84f},
    {"walk",.1f},{"walk",.66f},{"carry_pistol",.02f},{"carry_smg",.32f},
    {"carry_rifle",.54f},{"carry_shotgun",.73f},{"carry_sniper",.93f},{"sprint",.24f},
    {"sprint",.58f},{"left",.4f},{"right",.76f},{"reload",.36f},
    {"crouch",.5f},{"crouch_walk",.32f},{"crouch_walk",.61f},{"jump",.47f}
};
static constexpr float Pitch[]={-4,-12,5,-22,-2,14,0,-10,3,-18,1,11};
static_assert(UE_ARRAY_COUNT(Samples)==FNightBalance::Poses);
static_assert(UE_ARRAY_COUNT(Pitch)==FNightBalance::Views);

struct FGrid
{
    struct FPixel
    {
        float Depth=MAX_flt;
        bool Critical=false;
    };
    TArray<V> Position,Projected;
    TArray<FPixel> Frame;
#if !UE_BUILD_SHIPPING
    bool Targets=false;
    TArray<uint8>* Labels=nullptr;
    V Focus=V::ZeroVector;
#endif

    void Skin(const FNightRig& Rig,const FNightFrame& Input)
    {
        TArray<V,TInlineAllocator<128>> Joints;
        TArray<R,TInlineAllocator<128>> Rot;
        const int N=Rig.Rest.Num();
        Joints.SetNumUninitialized(N);Rot.SetNumUninitialized(N);
        Joints[0]=Input.Root;
        Rot[0]=Input.Rotations[0];
        for(int J=1;J<N;++J)
        {
            const int I=Rig.Parents[J];
            Rot[J]=(Rot[I]*Input.Rotations[J]).GetNormalized();
            Joints[J]=Joints[I]+Rot[I].RotateVector(Rig.Rest[J]-Rig.Rest[I]);
        }
#if !UE_BUILD_SHIPPING
        if(Targets)
        {
            Focus=V(NightAim::Body(Rig,[&](FName Name)
            {
                int I=Rig.Bone(Name);
                return Joints.IsValidIndex(I)?FVector(Joints[I]):FVector::ZeroVector;
            }));
        }
#endif
        const auto& Points=Rig.Surface.Vertices;
        Position.SetNumUninitialized(Points.Num());
        for(int I=0;I<Points.Num();++I)
        {
            const auto& In=Points[I];
            V P=V::ZeroVector;
            for(int W=0;W<4;++W)if(In.Weight[W])
            {
                const auto Bone=In.Joint[W];
                P+=(Rot[Bone].RotateVector(In.Bind-Rig.Rest[Bone])+Joints[Bone])*float(In.Weight[W]);
            }
            Position[I]=P*(1.f/255.f);
        }
    }

#if !UE_BUILD_SHIPPING
    // Integrate a normalized 2D aim distribution in physical space over the
    // visible silhouette. Keep misses in the denominator. This diagnostic
    // never influences gameplay and makes no assumptions about player skill.
    void Trial(int N,double Pixel,int View,float Yaw,float Elevation,FVector2D Actor,FString& Log) const
    {
        FVector2D Center(0,0),Critical(0,0);
        int B=0,H=0;
        for(int I=0;I<Frame.Num();++I)
        {
            const auto& P=Frame[I];
            if(P.Depth==MAX_flt)continue;
            FVector2D C(I%N,I/N);
            Center+=C;
            if(P.Critical){++H;Critical+=C;}
            else ++B;
        }
        if(B+H==0)return;
        Center/=B+H;
        if(H>0)Critical/=H;
        // Preserve the original centroid and head tests. The additional
        // reference points distinguish the gameplay aim anchor from a
        // target chosen by a viewer who can see the actual projection.
        FVector2D Aims[]={Center,H?Critical:Center,Actor,Center,H?Critical:Center};
        const TCHAR* Names[]={TEXT("center"),TEXT("head"),TEXT("anchor"),TEXT("body_core"),TEXT("head_core")};
        if(Targets)
        {
            // Find a point surrounded by each zone. A two-pass chamfer
            // distance gives approximately the widest inscribed disc in
            // that zone. Break ties in favour of its centre of mass.
            TArray<float> Width;
            Width.SetNumUninitialized(Frame.Num());
            for(int Z=0;Z<2;++Z)
            {
                for(int I=0;I<Frame.Num();++I)
                    Width[I]=Frame[I].Depth<MAX_flt && int(Frame[I].Critical)==Z?float(N):0.f;
                double Peak=0;
                FVector2D Best=Aims[Z];
                for(int I=N+1;I<Frame.Num()-N-1;++I)
                {
                    if(Width[I]==0)continue;
                    const float Straight=1.f+FMath::Min(Width[I-1],Width[I-N]);
                    const float Diagonal=1.414214f+FMath::Min(Width[I-N-1],Width[I-N+1]);
                    Width[I]=FMath::Min3(Straight,Diagonal,Width[I]);
                }
                for(int I=Frame.Num()-N-2;I>N;--I)
                {
                    if(Width[I]==0)continue;
                    const float Straight=1.f+FMath::Min(Width[I+1],Width[I+N]);
                    const float Diagonal=1.414214f+FMath::Min(Width[I+N-1],Width[I+N+1]);
                    Width[I]=FMath::Min3(Width[I],Straight,Diagonal);
                    const FVector2D Pos(I%N,I/N);
                    double Score=Width[I]-.000001*(Pos-Aims[Z]).SizeSquared();
                    if(Score>Peak){Peak=Score;Best=Pos;}
                }
                Aims[Z+3]=Best;
            }
        }
        if(Labels)
        {
            const int Start=Labels->AddUninitialized(Frame.Num());
            for(int I=0;I<Frame.Num();++I)
                (*Labels)[Start+I]=Frame[I].Depth==MAX_flt?0:(Frame[I].Critical?2:1);
        }
        for(int Aim=0;Aim<(Targets?5:2);++Aim)
        {
            const auto At=Aims[Aim];
            const int X=FMath::RoundToInt(At.X),Y=FMath::RoundToInt(At.Y);
            const FPixel* Sample=X>=0 && X<N && Y>=0 && Y<N?&Frame[Y*N+X]:nullptr;
            for(double Sigma:{12.,31.,62.})
            {
                double BodyP=0,HeadP=0;
                const double K=.5*Pixel*Pixel/(Sigma*Sigma);
                for(int I=0;I<Frame.Num();++I)
                {
                    if(Frame[I].Depth==MAX_flt)continue;
                    const double D=(At-FVector2D(I%N,I/N)).SizeSquared();
                    (Frame[I].Critical?HeadP:BodyP)+=FMath::Exp(-K*D);
                }
                BodyP*=K/UE_DOUBLE_PI;
                HeadP*=K/UE_DOUBLE_PI;
                Log+=FString::Printf(TEXT("%d,%.2f,%.1f,%s,%.0f,%.2f,%.2f,%.9f,%.9f"),
                    View,Yaw,Elevation,Names[Aim],Sigma,
                    Pixel*Pixel*B,Pixel*Pixel*H,BodyP,HeadP);
                if(Targets)Log+=!Sample || Sample->Depth==MAX_flt?TEXT(",miss"):Sample->Critical?TEXT(",head"):TEXT(",body");
                if(Labels)Log+=FString::Printf(TEXT(",%.8f,%.8f,%.8f"),Pixel,At.X,At.Y);
                Log+=TEXT("\n");
            }
        }
    }
#endif
    FVector2D Exposure(const FNightSurface& Shape,int N,float Yaw,float Elevation,int View,FString* Diagnostics)
    {
        // Constant orthographic scale per view. Recover the true pixel
        // footprint below, rather than comparing normalized image sizes.
        const FRotationMatrix44f Axes(FRotator3f(Elevation,Yaw,0));
        const V Forward=Axes.GetUnitAxis(EAxis::X);
        const V Right=Axes.GetUnitAxis(EAxis::Y);
        const V Up=Axes.GetUnitAxis(EAxis::Z);
        Projected.SetNumUninitialized(Position.Num(),EAllowShrinking::No);
        FBox3f Bounds(ForceInit);
        for(int I=0;I<Position.Num();++I)
        {
            const V P=Position[I];
            const V Screen(P|Right,P|Up,P|Forward);
            Projected[I]=Screen;
            Bounds+=Screen;
        }
        float Pixel=FMath::Max(1.f,FMath::Max(Bounds.GetSize().X,Bounds.GetSize().Y))/(N-2);
        V Offset=Bounds.GetCenter()-V(.5f*(N-1)*Pixel);
        for(auto& P:Projected)
        {
            P.X=(P.X-Offset.X)/Pixel;
            P.Y=(P.Y-Offset.Y)/Pixel;
        }
        Frame.Init(FPixel{},N*N);
        const auto& Vertices=Shape.Vertices;
        const auto& Elements=Shape.Indices;
        for(int K=0;K<Elements.Num();K+=3)
        {
            const int A=Elements[K],B=Elements[K+1],C=Elements[K+2];
            const V P=Projected[A],Q=Projected[B],T=Projected[C];
            const int Left=FMath::Max(0,FMath::CeilToInt(FMath::Min3(P.X,Q.X,T.X)));
            const int RightEdge=FMath::Min(N-1,FMath::FloorToInt(FMath::Max3(P.X,Q.X,T.X)));
            if(Left>RightEdge)continue;
            const int Bottom=FMath::Max(0,FMath::CeilToInt(FMath::Min3(P.Y,Q.Y,T.Y)));
            const int Top=FMath::Min(N-1,FMath::FloorToInt(FMath::Max3(P.Y,Q.Y,T.Y)));
            if(Bottom>Top)continue;
            const V U=Q-P,W=T-P;
            const float D=U.X*W.Y-U.Y*W.X;
            if(FMath::Abs(D)<1.e-10f)continue;
            const float Inv=1.f/D;
            for(int J=Bottom;J<=Top;++J)
                for(int I=Left;I<=RightEdge;++I)
                {
                    const float X=I-P.X,Y=J-P.Y;
                    const float RB=(X*W.Y-Y*W.X)*Inv;
                    const float RC=(Y*U.X-X*U.Y)*Inv;
                    if(RB<0 || RC<0 || RB+RC>1)continue;
                    const float Depth=P.Z+U.Z*RB+W.Z*RC;
                    auto& Cell=Frame[J*N+I];
                    if(Depth>=Cell.Depth)continue;
                    Cell.Depth=Depth;
                    Cell.Critical=Vertices[A].Vital*(1.f-RB-RC)+Vertices[B].Vital*RB+Vertices[C].Vital*RC>127.5f;
                }
        }
#if !UE_BUILD_SHIPPING
        if(Diagnostics)Trial(N,Pixel,View,Yaw,Elevation,FVector2D(
            ((Focus|Right)-Offset.X)/Pixel,((Focus|Up)-Offset.Y)/Pixel),*Diagnostics);
#endif
        int Body=0,Head=0;
        for(const auto& Cell:Frame)
        {
            if(Cell.Depth==MAX_flt)continue;
            if(Cell.Critical)++Head;
            else ++Body;
        }
        return FVector2D(Body,Head)*(double(Pixel)*Pixel);
    }
};
}

FString FNightBalance::AreaKey(const TArray<uint8>& Package)
{
    const FBlake3Hash Digest=FBlake3::HashBuffer(Package.GetData(),Package.Num());
    return FString::FromInt(AreaRevision)+TEXT("-")+BytesToHex(Digest.GetBytes(),32);
}

bool FNightBalance::Precomputed(const FString& Skin,const TArray<uint8>& Package,FNightBalance& Out)
{
    // The roster includes only first-party assets. An uploaded skin never
    // supplies its own measurements. A changed bundle automatically opts out.
    if(!UWardrobe::IsHouse(Skin))return false;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightBalance")) ||
       FParse::Param(FCommandLine::Get(),TEXT("NightResample")))return false;
#endif
    TArray<FString> Lines;
    const FString Path=FPaths::ProjectContentDir()/TEXT("Wardrobe/Exposure.pnt");
    if(!FPaths::FileExists(Path) || !FFileHelper::LoadFileToStringArray(Lines,*Path))return false;
    for(const FString& Line:Lines)
    {
        TArray<FString> Parts;
        if(Line.ParseIntoArray(Parts,TEXT(","))!=4 || Parts[0]!=Skin)continue;
        double BodyCm=0.,HeadCm=0.;
        if(!LexTryParseString(BodyCm,*Parts[2]) || !LexTryParseString(HeadCm,*Parts[3]) ||
           !(BodyCm>1 && HeadCm>1 && BodyCm<300000 && HeadCm<300000) ||
           Parts[1]!=AreaKey(Package))return false;
        Out=Scale(BodyCm,HeadCm);
        UE_LOG(LogTemp,Display,TEXT("Baked target area %s"),*Skin);
        return true;
    }
    return false;
}

FNightBalance FNightBalance::Scale(double BodyCm2,double HeadCm2)
{
    FNightBalance Result;
    Result.BodyArea=BodyCm2;
    Result.HeadArea=HeadCm2;
    // Aiming at centre mass already hits most broad bodies at close range.
    // Give those bodies a gentler discount than a pure inverse-width curve.
    // Tiny heads remain difficult even for tightly grouped shots. Each curve
    // is continuous, monotone and bounded with unitless log-area input.
    auto Curve=[](double Standard,double Measured,double Mid,double Min,double Max,double Slope)
    {
        const double Span=Measured>Standard?Mid-Min:Max-Mid;
        return Mid+Span*FMath::Tanh(Slope*FMath::Loge(Standard/FMath::Max(1.,Measured))/Span);
    };
    double BodyScale=Curve(StandardTorso,BodyCm2,1.,.46,1.45,BodyCm2>StandardTorso?.20:.30);
    double CritScale=Curve(StandardHead,HeadCm2,StandardCritical,1.068,3.16,HeadCm2>StandardHead?.60:1.20);
    // In the extreme tiny-body/giant-head corner, share the adjustment
    // between both zones. A critical always pays at least a five percent
    // premium and both targets retain a monotone response to their area.
    const double Excess=FMath::Max(0.,BodyScale*1.05-CritScale);
    Result.Body=BodyScale-.5*Excess/1.05;
    Result.Critical=CritScale+.5*Excess;
    return Result;
}

FNightBalance FNightBalance::Measure(const FNightRig& Rig,int Resolution,int Subviews)
{
    using namespace NightCoverage;
    if(Rig.Surface.Vertices.IsEmpty() || Rig.Surface.Indices.IsEmpty())return {};
    Resolution=FMath::Clamp(Resolution,64,640);
    Subviews=FMath::Clamp(Subviews,1,8);
    // Fixed samples across all opponents and weapons. A roster change,
    // changing posture, or the camera zoom cannot reroll a skin's profile.
    FVector2D Observed[Poses];
    TArray<FString> Trials;
#if !UE_BUILD_SHIPPING
    const bool Targets=FParse::Param(FCommandLine::Get(),TEXT("NightFocusTrials"));
    if(Resolution==Grid && Subviews==1 && !Rig.Id.IsEmpty() &&
       FParse::Param(FCommandLine::Get(),TEXT("NightBalance")) &&
       (Targets || FParse::Param(FCommandLine::Get(),TEXT("NightAimTrials"))))Trials.SetNum(Poses);
    TArray<uint8> Labels[Poses];
#endif
    ParallelFor(Poses,[&](int I)
    {
        const FView& Shot=Samples[I];
        const auto* Track=Rig.Find(FName(Shot.Clip));
        if(!Track)Track=Rig.Find("idle");
        FNightFrame Input;
        Track->Sample(Shot.Phase,Input);
        FGrid Raster;
#if !UE_BUILD_SHIPPING
        Raster.Targets=Targets && !Trials.IsEmpty();
        if(Raster.Targets)Raster.Labels=&Labels[I];
#endif
        Raster.Skin(Rig,Input);
        FVector2D Sum(0,0);
        for(int A=0;A<Views;++A)
            for(int B=0;B<Subviews;++B)
            {
                const float Offset=(I%4)*.25f+(B+.5f)/Subviews-.5f;
                const float Angle=360.f*(A+Offset)/Views;
                Sum+=Raster.Exposure(Rig.Surface,Resolution,Angle,Pitch[(A+I)%Views],I,Trials.IsEmpty()?nullptr:&Trials[I]);
            }
        Observed[I]=Sum/(Views*Subviews);
    });
#if !UE_BUILD_SHIPPING
    if(!Trials.IsEmpty())
    {
        const FString Dir=FPaths::ProjectSavedDir()/(Targets?TEXT("FocusSamples"):TEXT("AreaSamples"));
        IFileManager::Get().MakeDirectory(*Dir,true);
        FString Records=TEXT("pose,yaw_deg,pitch_deg,aim,sigma_cm,body_cm2,head_cm2,body_p,critical_p");
        if(Targets)
        {
            Records+=TEXT(",axis,cm_per_pixel,x,y");
            auto Writer=TUniquePtr<FArchive>(IFileManager::Get().CreateFileWriter(*(Dir/(Rig.Id+TEXT(".masks")))));
            if(Writer)for(auto& Sheet:Labels)Writer->Serialize(Sheet.GetData(),Sheet.Num());
        }
        Records+=TEXT("\n");
        for(const FString& View:Trials)Records+=View;
        FFileHelper::SaveStringToFile(Records,*(Dir/(Rig.Id+TEXT(".csv"))),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
#endif
    FVector2D Total(0,0);
    for(const auto& Value:Observed)Total+=Value;
    return Scale(Total.X/Poses,Total.Y/Poses);
}
