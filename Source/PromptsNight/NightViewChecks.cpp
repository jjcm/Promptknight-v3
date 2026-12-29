#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightView.h"
#include "NightAnimator.h"
#include "NightRules.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"
#include "Async/ParallelFor.h"

namespace NightChecks::Lens
{
struct FScreen
{
    double Closest=1.e5, Side=0;
    void Point(FVector P,const FNightView& View,FVector Axis)
    {
        P.Z-=View.Height+View.Raise;
        const double Depth=View.Arm+P.X*Axis.X+P.Z*Axis.Z;
        if(Depth<10.)return;
        const double V=P.Z*Axis.X-P.X*Axis.Z;
        const double U=P.Y-View.Offset;
        Closest=FMath::Min(Closest,(V*V+U*U)/(Depth*Depth));
        constexpr double Slope=.05678412; // tan(3.25 degrees)
        const double Span=Depth*Depth*Slope*Slope-V*V;
        if(Span>0)Side=FMath::Max(Side,P.Y+FMath::Sqrt(Span));
    }
    double Degrees() const {return FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(Closest)));}
};

// The hovering rig may fit under the centre ray at eye heights
// that would normally hide it. Check both clearance planes against
// every rendered triangle, then reuse the pose from a second angle.
static int InspectLens(FNightShape& Shape,const FNightRig& Rig,FVector Forward,FVector Up)
{
    const auto& S=Rig.Surface;
    double Nearest=DBL_MAX,Crown=-DBL_MAX;
    for(const uint32 J:S.Indices)
    {
        const FVector P=Shape.Vertex(J,S,Rig.Rest);
        Nearest=FMath::Min(Nearest,P|Forward);
        Crown=FMath::Max(Crown,P|Up);
    }
    int Errors=0;
    for(int Case=0;Case<4;++Case)
    {
        // Straddle both 17 and 9 cm margins by one millimetre.
        const double X=Nearest-(Case&1?17.1:16.9);
        const double Z=Crown+(Case&2?9.1:8.9);
        const bool Clear=Shape.BelowLens(S,Rig.Rest,Forward*X+Up*Z,Forward,Up);
        Errors+=int(Clear!=(Case==3));
    }
    return Errors;
}

static int Assess(const FNightRig& Rig,int Gun,FString& CSV,FIntPoint& Checks)
{
    using namespace NightRules;
    int Contacts=0;
    FNightFrame Frame;
    FNightShape Shape;
    const auto& S=Rig.Surface;
    TArray<FTransform> Pose;
    FNightDrive D;
    FNightAnimator Animator;
    for(int Ads=0;Ads<(Gun==Sniper?1:2);++Ads)
    for(int Stance=0;Stance<6;++Stance)
    for(int Pitch:{-82,-60,-42,-24,-10,0,14,27,47,72})
    {
        D=FNightDrive();
        D.Gun=Gun;
        D.Aiming=Ads!=0;
        D.Crouching=Stance==1 || Stance==5;
        const float Speed=D.Crouching?CrouchSpeed:D.Aiming?AimSpeed:RunSpeed;
        if(Stance==2)D.Velocity.X=Speed;
        if(Stance==3)D.Velocity.Y=Speed;
        if(Stance==4 || Stance==5)D.Velocity.Y=-Speed;
        D.AimPitch=Pitch;
        Animator.Reset(Rig);
        const FVector Axis=FRotator(Pitch,0.,0.).Vector();
        const auto View=FNightView::Plan(&Rig,Pitch,Ads,D.Crouching);
        const FVector Camera=FVector(0.,View.Offset,View.Height+View.Raise)-Axis*View.Arm;
        for(int T=0;T<=72;++T)
        {
            D.ShotAge=T<43?10.f:(T-43)/60.f;
            int Shown=Animator.Evaluate(Rig,D,1.f/60.f,Frame);
            if(T<36 || T%9!=0)continue;
            Pose.Reset();
            for(int J=0;J<Rig.Rest.Num();++J)
            {
                const int Parent=Rig.Parents[J];
                FTransform Local(FQuat(Frame.Rotations[J]),FVector(Parent<0?Frame.Root:Rig.Rest[J]-Rig.Rest[Parent]));
                Pose.Add(Parent<0?Local:Local*Pose[Parent]);
            }
            Shape.Update(S,Pose);
            if(Rig.IsHover() && T==36)
            {
                const FVector Up(-Axis.Z,0.,Axis.X);
                Checks.Y+=InspectLens(Shape,Rig,Axis,Up);
                Checks.Y+=InspectLens(Shape,Rig,FVector::RightVector,FVector::UpVector);
                Checks.X+=8;
            }
            FNightContact Hit;
            Hit.Distance=1200.;
            const int Contact=Shape.Cast(S,Rig.Rest,Camera,Axis,Hit)?1:0;
            Contacts+=Contact;
            FScreen Body,Prop;
            for(int J=0;J<S.Vertices.Num();++J)Body.Point(Shape.Vertex(J,S,Rig.Rest),View,Axis);
            if(Shown>=0 && Shown<5)
            {
                const FTransform Grip(FQuat(Frame.PropRotation),FVector(Frame.Prop),FVector(Frame.PropScale));
                for(const auto& P:Rig.Equipment[Shown])Prop.Point(Grip.TransformPosition(FVector(P)),View,Axis);
            }
            CSV+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.4f,%.4f,%d,%.2f,%.2f,%.1f,%.1f,%.1f"),
                *Rig.Id,Pitch,Gun,Stance,Ads,T,View.Arm,View.Offset,View.Height+View.Raise,Body.Degrees(),Prop.Degrees(),
                Contact,Body.Side,Prop.Side,Rig.Dimensions.X,Rig.Dimensions.Y,Rig.Dimensions.Z);
            CSV+=LINE_TERMINATOR;
        }
    }
    return Contacts;
}
}

bool NightChecks::Views(UWorld* World,const TArray<FString>& Keys,const FString& Report)
{
    FString Table=TEXT("skin,pitch,gun,stance,zoom,tick,arm,side,height,body,prop,contact,body_need,prop_need,x,y,z");
    Table+=LINE_TERMINATOR;
    auto* Clothes=World->GetSubsystem<UWardrobe>();
    bool Pass=true;
    for(const auto& Key:Keys)
    {
        auto Rig=Clothes->Load(Key);
        if(!Rig)return false;
        int Contacts[5]={};
        FIntPoint Checks[5]={};
        for(auto& Counts:Checks)Counts=FIntPoint(0,0);
        FString Sections[5];
        ParallelFor(5,[&](int Gun){Contacts[Gun]=Lens::Assess(*Rig,Gun,Sections[Gun],Checks[Gun]);});
        int Hits=0;
        for(int G=0;G<5;++G){Hits+=Contacts[G];Table+=Sections[G];}
        UE_LOG(LogTemp,Display,TEXT("Night sight %s %d contacts"),*Key,Hits);
        FIntPoint Planes(0,0);
        for(const auto& Counts:Checks)Planes+=Counts;
        if(Rig->IsHover())
        {
            UE_LOG(LogTemp,Display,TEXT("Night view %s %d lens checks, %d errors"),*Key,Planes.X,Planes.Y);
            if(Planes.X!=4320 || Planes.Y)Pass=false;
        }
        if(Hits)Pass=false;
        if(!FFileHelper::SaveStringToFile(Table,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    }
    return Pass;
}
#endif
