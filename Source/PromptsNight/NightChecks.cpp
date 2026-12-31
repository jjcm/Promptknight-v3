#include "NightChecks.h"
#include "NightPanelNet.h"
#include "NightBoarding.h"
#include "NightPacing.h"
#include "NightLandChecks.h"
#include "NightDestinations.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "NightAnimator.h"
#include "NightTravelLab.h"
#include "NightSkinTrace.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "NightGround.h"
#include "NightTouch.h"
#include "NightCadence.h"
#include "NightReach.h"
class FNightTouch;
#include "NightBook.h"
#include "Engine/GameInstance.h"

namespace NightChecks
{
bool Enabled()
{
#if UE_BUILD_SHIPPING
    return false;
#else
    return FParse::Param(FCommandLine::Get(),TEXT("NightCheck"));
#endif
}

struct FObservation
{
    TArray<float> Data;
    void Add(float X) { Data.Add(X); }
    float Max=0,Average=0,P95=0;
    void Finish()
    {
        if(!Data.Num())return;
        Data.Sort();
        for(float X:Data)Average+=X;
        Average/=Data.Num();
        Max=Data.Last();
        P95=Data[FMath::FloorToInt(.95f*(Data.Num()-1))];
    }
};

struct FPoints
{
    TArray<FVector3f> X;
    TArray<FQuat4f> R;
    bool Read(const FNightRig& Rig,const FNightFrame& Frame)
    {
        X.SetNumUninitialized(Rig.Names.Num());
        R.SetNumUninitialized(X.Num());
        if(Frame.Rotations.Num()!=X.Num() || Frame.Prop.ContainsNaN() || !Frame.PropRotation.IsNormalized())return false;
        for(int J=0;J<X.Num();++J)
        {
            const int Parent=Rig.Parents[J];
            R[J]=Frame.Rotations[J];
            if(Parent>=0)
            {
                X[J]=X[Parent]+R[Parent].RotateVector(Rig.Rest[J]-Rig.Rest[Parent]);
                R[J]=R[Parent]*R[J];
            }
            else X[J]=Frame.Root;
            if(X[J].ContainsNaN() || X[J].GetAbsMax()>780 || !R[J].IsNormalized())return false;
        }
        return true;
    }
    float Floor(const FNightSole& Foot,int& Index,FVector3f Normal=FVector3f::UpVector) const
    {
        const int J=Foot.Bone;
        const FVector3f Up=R[J].UnrotateVector(Normal);
        float Low=BIG_NUMBER;
        for(int K=0;K<Foot.Support.Num();++K)
        {
            float Height=Up|Foot.Support[K];
            if(Height<Low){Index=K; Low=Height;}
        }
        return Low+(Normal|X[J]);
    }
    FVector3f On(const FNightSole& Foot,int Index) const
    {
        return X[Foot.Bone]+R[Foot.Bone].RotateVector(Foot.Support[Index]);
    }
};


#if !UE_BUILD_SHIPPING
// Replay a Motion Lab gun shot without a renderer. Use the same zero-delta
// warmup and phase as NightStage so two platforms sample the same reload.
static bool DriveTrace(UWorld* World,const TArray<FString>& Keys,const FString& Report,int Gun,int Rate)
{
    const TCHAR* Cmd=FCommandLine::Get();
    float Phase=.17f;
    int Count=60,Warmup=35,Profile=0;
    FParse::Value(Cmd,TEXT("NightPhase="),Phase);
    FParse::Value(Cmd,TEXT("NightFrames="),Count);
    FParse::Value(Cmd,TEXT("NightWarmup="),Warmup);
    FParse::Value(Cmd,TEXT("NightScenario="),Profile);
    if(!UWardrobe::IsKey(Report) || Keys.IsEmpty() || Count<1 || Count>2048 || Warmup<4 || Warmup>1000 ||
       Gun<0 || Gun>4 || Profile<0 || Profile>7 || !FMath::IsFinite(Phase) || Phase<0 || Phase>=12.f)return false;
    for(const auto& Key:Keys)
    {
        const auto Rig=World->GetSubsystem<UWardrobe>()->Load(Key);
        if(!Rig || Rig->Surface.Vertices.IsEmpty())return false;
        FNightAnimator Motion;
        Motion.Reset(*Rig);
        FNightSkinTrace Film;
        Film.Start(*Rig);
        FString GunPath=TEXT("frame,x,y,z,w,scale,pad,angle,arm_x,arm_y,arm_z,swivel,visible,cell,slide\n");
        FNightFrame Pose;
        FPoints Body;
        for(int I=-Warmup;I<Count;++I)
        {
            const float T=Phase+float(FMath::Max(I,0))/Rate;
            const int Visible=Motion.Evaluate(*Rig,FNightDrive::Rehearsal(T,Gun,Profile),I<0?0.f:1.f/Rate,Pose);
            if(I<0)continue;
            if(!Body.Read(*Rig,Pose))return false;
            Film.Begin(Rate,Gun,I,T,Pose.Prop,Body.X,Body.R);
            const FQuat4f Rotation=Pose.PropRotation;
            const auto Pad=Motion.StockTest(),Arm=Motion.SleeveTest();
            GunPath.Appendf(TEXT("%d,%.8f,%.8f,%.8f,%.8f,%.6f,%.6f,%.6f,%.7f,%.7f,%.7f,%.7f,%d,%.8f,%.8f\n"),
                I,Rotation.X,Rotation.Y,Rotation.Z,Rotation.W,Pose.PropScale,Pad.Y,Pad.Z,Arm.X,Arm.Y,Arm.Z,Arm.W,Visible,Pose.Mechanism.X,Pose.Mechanism.Y);
            for(int J=0;J<Film.Pins;++J)
            {
                const int Index=Film.Pin(J);
                const auto& V=Rig->Surface.Vertices[Index];
                FVector3f A=FVector3f::ZeroVector;
                for(int K=0;K<4;++K)if(V.Weight[K])
                {
                    const int B=V.Joint[K];
                    A+=(Body.X[B]+Body.R[B].RotateVector(V.Bind-Rig->Rest[B]))*(V.Weight[K]/255.f);
                }
                Film.Verify(Index,A);
            }
        }
        if(!Film.Save(Report,Key))return false;
        const FString File=FPaths::ProjectSavedDir()/TEXT("Surface")/Report/(Key+TEXT(".csv"));
        if(!FFileHelper::SaveStringToFile(GunPath,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    }
    return true;
}

// A separate check for soft forms. Evaluate the skinned surface rather than
// assuming a tentacle, a tail or a wing should have a conventional heel.
struct FSurfaceSweep
{
    using P=FVector3f;
    struct FCell
    {
        P At=P::ZeroVector;
        float Height=BIG_NUMBER;
        int Bone=-1;
    };
    TArray<FMatrix44f> Frames;
    TArray<FCell> Cells;
    TArray<int> Busy;
    TArray<FCell> Refinement;
    static constexpr int W=76;
    void Inspect(const FNightRig& Rig,const FPoints& Body,const FNightGround& Ground,
                 float Shift,int Mode,int Lane,int Sample,float Incline,float Rate,
                 FString& Table,FObservation& Error,float Estimate)
    {
        if(Cells.IsEmpty())Cells.SetNum(W*W);
        Busy.Reset();
        Refinement.Reset();
        Frames.SetNumUninitialized(Body.X.Num());
        for(int I=0;I<Frames.Num();++I)
        {
            const P Delta=Body.X[I]-Body.R[I].RotateVector(Rig.Rest[I]);
            Frames[I]=FTransform3f(Body.R[I],Delta).ToMatrixNoScale();
        }
        const P Normal=Ground.Normal();
        for(const auto& V:Rig.Surface.Vertices)
        {
            P Pos=P::ZeroVector;
            for(int I=0;I<4;++I)if(V.Weight[I])
                Pos+=P(Frames[V.Joint[I]].TransformPosition(V.Bind))*float(V.Weight[I]);
            Pos*=1.f/255.f;
            const float Height=Normal|Pos;
            if(Height>126.f)continue;
            if(Height<32.f)Refinement.Add({Pos,Height,V.Joint[0]});
            const int X=FMath::FloorToInt(.120f*Pos.X)+W/2;
            const int Y=FMath::FloorToInt(.120f*Pos.Y)+W/2;
            if(X<0 || Y<0 || X>=W || Y>=W)continue;
            const int Index=Y*W+X;
            auto& Cell=Cells[Index];
            if(Height>=Cell.Height)continue;
            if(Cell.Bone<0)Busy.Add(Index);
            Cell={Pos,Height,V.Joint[0]};
        }
        int Valid=0,Near=0,Pierce=0;
        float Worst=BIG_NUMBER;
        FCell Bottom;
        for(int Index:Busy)
        {
            auto& Cell=Cells[Index];
            FNightGround::FPatch Surface;
            if(Ground.Sample(Cell.At,Surface))
            {
                const float Dist=Cell.At.Z+Shift-Surface.Z;
                if(Dist<Worst){Bottom=Cell;Worst=Dist;}
                if(Dist<2)++Near;
                if(Dist<-2)++Pierce;
                ++Valid;
            }
            Cell=FCell();
        }
        const float Sparse=Worst;
        float Detailed=Worst;
        if(Mode==2 && Valid && FMath::Abs(Worst)>.84f)
        {
            for(const auto& Point:Refinement)
            {
                FNightGround::FPatch Check;
                if(!Ground.Sample(Point.At,Check))continue;
                const float Exact=Point.At.Z+Shift-Check.Z;
                if(Exact<Detailed){Bottom=Point;Detailed=Exact;}
            }
        }
        if(Valid)
        {
            Worst=Detailed;
            Error.Add(FMath::Abs(Worst));
            Table+=FString::Printf(TEXT("%s,%d,%d,%d,%s,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%d,%d,%.4f,%.4f,%.4f\n"),
                *Rig.Id,Mode,Lane,Sample,*Rig.Names[Bottom.Bone].ToString(),Incline,Rate,
                Worst,Shift,Bottom.At.X,Bottom.At.Y,Bottom.At.Z,Valid,Near,Pierce,Body.X[0].Z,Estimate,Sparse);
        }
    }
};
#endif

// Repeat the same traversal over the cooked collision triangles with only
// a capsule plane, with base alignment, and with per-sole support.
static bool Footing(UWorld* World,const TArray<FString>& Keys,const FString& Label)
{
#if UE_BUILD_SHIPPING
    return false;
#else
    if(!UWardrobe::IsKey(Label))return false;
    auto* State=World->GetGameState<ANightState>();
    if(!State)return false;
    State->Phase=ENightPhase::Battle;
    auto* Land=State->Prepare();
    if(!Land)return false;
    Land->Show(true);
    using P=FVector3f;
    using V=FVector;
    const FCollisionShape Volume=FCollisionShape::MakeCapsule(38,88);
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(NightTerrain),false);
    struct FStep
    {
        FNightGround Ground;
        V Position=V::ZeroVector;
        P Normal=P::UpVector;
        float Speed=0;
        int Lane=0;
        bool Start=false;
    };
    TArray<FStep> Steps;
    int Lane=0;
    int Steep=0;
    // Keep the original outskirts lanes, then walk the steeper ground
    // beyond each town. New landmarks and level roads occupy some of
    // the original approaches. Preserve the steep-sample requirement.
    for(double Offset:{622.,3230.})for(const auto& Town:ANightIsland::Places())
        for(int I=0;I<4;++I)
        {
            const bool Reverse=((I+Lane/4)%2)!=0;
            const float Speed=I%3==0?253.f:I%3==1?454.f:597.f;
            const double Angle=Lane*2.3999632;
            const FVector2D Ray(FMath::Cos(Angle),FMath::Sin(Angle));
            const FQuat Facing=FRotator(0.,FMath::RadiansToDegrees(Angle)+(Reverse?180.:0.),0.).Quaternion();
            bool Restart=true;
            for(int K=0;K<246;++K)
            {
                const double Distance=Town.Flatten+Offset+(K-123)*(Reverse?-Speed:Speed)/60.;
                const FVector2D XY=Town.At+Ray*Distance;
                const V Foot(XY,Land->Height(XY.X,XY.Y));
                FHitResult Hit;
                const bool On=World->SweepSingleByChannel(Hit,Foot+V(0,0,142),Foot+V(0,0,35),
                        FQuat::Identity,ECC_Pawn,Volume,Params);
                if(!On || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.73 || Foot.Z<54.)
                {
                    Restart=true;continue;
                }
                FStep Trial;
                Trial.Speed=Speed;
                Trial.Normal=P(Facing.UnrotateVector(Hit.ImpactNormal));
                Trial.Position=Hit.Location-V(0,0,88.-2.15);
                if(!Trial.Ground.Place(World,Trial.Position,Facing)){Restart=true;continue;}
                Trial.Lane=Lane;
                Trial.Start=Restart || Steps.IsEmpty() || FMath::Abs(Steps.Last().Position.Z-Trial.Position.Z)>13.;
                if(Trial.Ground.Normal().Z<.955f)++Steep;
                Steps.Add(Trial);
                Restart=false;
            }
            ++Lane;
        }
    UE_LOG(LogTemp,Display,TEXT("Night grade %d lanes, %d samples, %d on slopes above 17 degrees"),Lane,Steps.Num(),Steep);
    if(Steps.Num()<4500 || Steep<120)return false;
    int ProbeRate=0;
    FParse::Value(FCommandLine::Get(),TEXT("NightUnderside="),ProbeRate);
    const bool Full=ProbeRate>0;
    const bool FinalOnly=FParse::Param(FCommandLine::Get(),TEXT("NightGradeOnly"));
    FSurfaceSweep Sweep;
    FString CSV=Full?TEXT("key,mode,lane,sample,bone,incline,rate,delta,settling,x,y,z,cells,near,pierce,root_z,estimate,initial\n"):
        TEXT("key,mode,lane,sample,foot,load,base_z,incline,x,y,delta,rate,balance_z,settling,probe,contact_x,contact_z,roll,pitch\n");
    auto* Closet=World->GetSubsystem<UWardrobe>();
    for(const auto& Key:Keys)
    {
        auto Rig=Closet->Load(Key);
        if(!Rig)return false;
        if(!Full && !Rig->Feet.Num())continue;
        for(int Strategy=FinalOnly?2:0;Strategy<3;++Strategy)
        {
            FObservation Gaps;
            FNightFrame Pose;
            FPoints Body;
            FNightAnimator Motion;
            float Lift=0;
            int Active=0;
            TArray<FQuat4f> Prior;
            for(int K=0;K<Steps.Num();++K)
            {
                const auto& S=Steps[K];
                if(S.Start)
                {
                    Motion.Reset(*Rig);
                    Active=0;
                    Lift=0;
                    Prior.Reset();
                }
                FNightDrive Driver;
                Driver.Velocity=P(S.Speed,0,0);
                Driver.Gun=(S.Lane%5);
                Driver.Floor=Strategy?S.Ground.Normal():S.Normal;
                Driver.Ground=Strategy==2?&S.Ground:nullptr;
                Motion.Evaluate(*Rig,Driver,1.f/60,Pose);
                if(!Body.Read(*Rig,Pose))return false;
                if(Strategy)Lift+=FMath::Clamp(S.Ground.Offset()-Lift,-272.f/60,272.f/60);
                float Rate=0;
                if(!Prior.IsEmpty())for(int I=0;I<Prior.Num();++I)
                    Rate=FMath::Max(Rate,FMath::RadiansToDegrees(Prior[I].AngularDistance(Pose.Rotations[I])));
                Prior=Pose.Rotations;
                if(++Active<22)continue;
                if(Full)
                {
                    if(K%ProbeRate==0)Sweep.Inspect(*Rig,Body,S.Ground,Lift-S.Ground.Offset(),Strategy,S.Lane,K,
                        FMath::RadiansToDegrees(FMath::Acos(S.Ground.Normal().Z)),Rate,CSV,Gaps,Motion.SupportEstimate);
                    continue;
                }
                for(int J=0;J<Rig->Feet.Num();++J)
                {
                    const auto& Sole=Rig->Feet[J];
                    float Load=Motion.WeightOnFoot(J);
                    if(Load<.86f)continue;
                    FNightGround::FPatch Contact;
                    if(!S.Ground.Sample(Body.X[Sole.Bone],Contact))continue;
                    int Index=0;
                    Body.Floor(Sole,Index,Contact.Up);
                    const P Pivot=Body.On(Sole,Index);
                    if(!S.Ground.Sample(Pivot,Contact))continue;
                    const float Settling=Lift-S.Ground.Offset();
                    const float Probe=Pivot.Z+Settling-Contact.Z;
                    // Check the complete sole, including a heel on another
                    // triangle. This is independent of the animator's probe.
                    float Gap=Probe;
                    for(int I=0;I<Sole.Support.Num();++I)
                    {
                        if(I==Index)continue;
                        const P Sample=Body.On(Sole,I);
                        FNightGround::FPatch Surface;
                        if(S.Ground.Sample(Sample,Surface))
                            Gap=FMath::Min(Gap,Sample.Z+Settling-Surface.Z);
                    }
                    Gaps.Add(FMath::Abs(Gap));
                    CSV+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.4f,%.4f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n"),
                        *Key,Strategy,S.Lane,K,J,Load,S.Ground.Offset(),FMath::RadiansToDegrees(FMath::Acos(S.Ground.Normal().Z)),
                        S.Position.X,S.Position.Y,Gap,Rate,Motion.GroundAdjustment(),Settling,Probe,Pivot.X,Contact.Z,
                        Contact.Up.Y,Contact.Up.X);
                }
            }
            Gaps.Finish();
            UE_LOG(LogTemp,Display,TEXT("Night footing %s %d %d mean %.3f p95 %.3f max %.3f"),
                *Key,Strategy,Gaps.Data.Num(),Gaps.Average,Gaps.P95,Gaps.Max);
            if(Gaps.Data.Num()<(Full?FMath::Max(9,3500/ProbeRate):500))return false;
        }
    }
    return FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Label+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
#endif
}

#if !UE_BUILD_SHIPPING
// Compare the recoverable knock to the old crouch-only presentation.
// Measure skinned extrema, not bone centres. A bent leg can clear the floor
// while the seat, a tail or a pack intersects it.
static bool Knockdowns(UWorld* World,const TArray<FString>& Keys,const FString& Label,TArrayView<const float> Rates)
{
    if(!UWardrobe::IsKey(Label) || Keys.IsEmpty())return false;
    FNightGround Flat;
    float Pitch=0.f,Roll=0.f;
    FParse::Value(FCommandLine::Get(),TEXT("NightKnockPitch="),Pitch);
    FParse::Value(FCommandLine::Get(),TEXT("NightKnockRoll="),Roll);
    if(!(FMath::Abs(Pitch)<=46.f && FMath::Abs(Roll)<=46.f))return false;
    const FVector3f Normal=FRotator3f(Pitch,0,Roll).RotateVector(FVector3f::UpVector);
    // Match the steepest ground ANightFighter can stand on.
    if(Normal.Z<FMath::Cos(FMath::DegreesToRadians(46.01f)))return false;
    Flat.UsePlatform(Normal);
    auto* Closet=World->GetSubsystem<UWardrobe>();
    const bool Lab=FParse::Param(FCommandLine::Get(),TEXT("NightRecovery"));
    const float Total=Lab?NightTravelLab::Duration(NightTravelLab::Recovery)-NightTravelLab::DownAt:6.f;
    const float Settled=Total-.1f;
    FString Report=TEXT("skin,hz,t,knocked,gun,low,high,floor_joint,root_step,head_speed,turn,turn_joint,change\n");
    bool Ok=true;
    for(const auto& Key:Keys)
    {
        auto Rig=Closet->Load(Key);
        if(!Rig || !Rig->Find("down"))return false;
        for(float Rate:Rates)
        {
            FNightAnimator Test,Control;
            Test.Reset(*Rig);
            Control.Reset(*Rig);
            FNightFrame Pose,Other;
            FPoints Body,Previous,Old;
            TArray<FVector4f> Terms;
            Terms.SetNumUninitialized(Rig->Rest.Num());
            float Change=0.f,LowMark=BIG_NUMBER,MaxRise=0.f;
            const int Head=FMath::Max(0,Rig->Bone("head"));
            for(int I=-int(Rate);I<=FMath::RoundToInt(Rate*Total);++I)
            {
                const float Time=I/Rate;
                FNightDrive D;
                D.Knocked=Time>=0.f && Time<4.5f;
                D.Crouching=D.Knocked;
                D.Gun=D.Knocked?-1:0;
                D.AimPitch=D.Knocked?-30.f:0.f;
                D.Velocity.X=Time>2.f && Time<3.6f?84.f:0.f;
                if(Lab)
                {
                    const float T=NightTravelLab::DownAt+Time;
                    D=FNightDrive::Rehearsal(T,0,NightTravelLab::Recovery);
                    if(D.Knocked!=(T>=NightTravelLab::DownAt && T<NightTravelLab::RevivedAt()) ||
                        D.Crouching!=D.Knocked || D.Gun!=(D.Knocked?-1:0))return false;
                }
                D.Floor=Normal;
                D.Ground=&Flat;
                const int Gun=Test.Evaluate(*Rig,D,1.f/Rate,Pose);
                if((D.Knocked && Gun>=0) || (Time>Settled && Gun!=0))Ok=false;
                const bool Down=D.Knocked;
                D.Knocked=false;
                Control.Evaluate(*Rig,D,1.f/Rate,Other);
                if(!Body.Read(*Rig,Pose) || !Old.Read(*Rig,Other))return false;
                if(Time>=-.1f)
                {
                    float Delta=0.f,Angle=-1.f;
                    int Joint=0;
                    for(int J=0;J<Terms.Num();++J)
                    {
                        const FVector3f Up=Body.R[J].UnrotateVector(Normal);
                        Terms[J]=FVector4f(Up,(Body.X[J]|Normal)-(Up|Rig->Rest[J]));
                        const float Rot=FMath::RadiansToDegrees(Previous.R[J].AngularDistance(Body.R[J]));
                        if(Rot>Angle){Angle=Rot;Joint=J;}
                        Delta=FMath::Max(Delta,FVector3f::Distance(Body.X[J],Old.X[J]));
                    }
                    // A half-turn flip between adjacent samples is visible at
                    // normal speed even at high rates. Compare at 60 Hz.
                    if(Angle*Rate>45.f*60.f)Ok=false;
                    if(Down)Change=FMath::Max(Change,Delta);
                    if(Time>Settled)MaxRise=FMath::Max(MaxRise,Delta);
                    float Low=BIG_NUMBER,High=-BIG_NUMBER;
                    int Part=-1;
                    for(const auto& Vertex:Rig->Surface.Vertices)
                    {
                        float Z=0;
                        for(int J=0;J<4;++J)if(Vertex.Weight[J])
                        {
                            const auto& Q=Terms[Vertex.Joint[J]];
                            Z+=float(Vertex.Weight[J])*(Vertex.Bind.X*Q.X+Vertex.Bind.Y*Q.Y+Vertex.Bind.Z*Q.Z+Q.W);
                        }
                        if(Z<Low){Low=Z;Part=Vertex.Joint[0];}
                        High=FMath::Max(High,Z);
                    }
                    if(Part<0)return false;
                    LowMark=FMath::Min(LowMark,Low/255.f);
                    Report.Appendf(TEXT("%s,%.0f,%.5f,%d,%d,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%d,%.3f\n"),
                        *Key,Rate,Time,int(Down),Gun,Low/255.f,High/255.f,Part,
                        FVector3f::Distance(Body.X[0],Previous.X[0]),Rate*FVector3f::Distance(Body.X[Head],Previous.X[Head]),Angle,Joint,Delta);
                }
                Previous=Body;
            }
            Ok&=Change>.2f && MaxRise<.5f && LowMark>=-1.5f;
            UE_LOG(LogTemp,Display,TEXT("Night knock %s %.0f Hz change %.2f restored %.2f low %.2f"),*Key,Rate,Change,MaxRise,LowMark);
        }
    }
    return FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Label+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Ok;
}

// Sweep the actual skin, on a common horizontal plane, through distinct
// entrances to a landing. Include the last airborne tick and the residual
// animation after CharacterMovement has already returned to walking.
static bool Flight(UWorld* World,const TArray<FString>& Keys,const FString& Label,TArrayView<const float> Rates)
{
    using P=FVector3f;
    if(!UWardrobe::IsKey(Label))return false;
    FNightGround Flat;
    Flat.UsePlatform();
    auto* Closet=World->GetSubsystem<UWardrobe>();
    FString Report=TEXT("skin,hz,route,frame,time_s,air,clearance_cm,velocity_z,lowest,bottom_cm,visible_z,travel,turn,gear_cm\n");
    for(const auto& Key:Keys)
    {
        auto Rig=Closet->Load(Key);
        if(!Rig)return false;
        TArray<FVector4f> Terms;
        Terms.SetNumUninitialized(Rig->Rest.Num());
        float Worst=BIG_NUMBER;
        for(const float Hz:Rates)for(int Track=0;Track<5;++Track)
        {
            FNightAnimator Motion;
            Motion.Reset(*Rig);
            FNightFrame Pose;
            FPoints Body;
            P Last=P::ZeroVector;
            TArray<FQuat4f> Prior;
            const float Gravity=980.f*1.31f*NightRules::JumpPull;
            const float Launch=NightRules::JumpLift;
            const float Dt=1.f/Hz;
            const float Duration=Track<2?2.f*Launch/Gravity:1.18f;
            for(int I=-FMath::RoundToInt(.65f*Hz);I<Hz*(Duration+.61f);++I)
            {
                const float Sec=I/Hz;
                FNightDrive D;
                D.Airborne=(Track>=2 || I>=0) && Sec<Duration;
                D.Gliding=Track==2 && D.Airborne;
                D.Gun=D.Gliding?-1:Track==1?4:0;
                D.Velocity.X=(Track==0 || Track==4)?0.f:Track==1?544.f:355.f;
                float Space=0;
                if(!D.Airborne)D.Ground=&Flat;
                else if(Track<=1)
                {
                    Space=FMath::Max(0.f,Sec*(Launch-.5f*Gravity*Sec));
                    D.Velocity.Z=Launch-Gravity*Sec;
                }
                else
                {
                    D.Velocity.Z=Track==2?-368.f:Track==3?-872.f:-182.f;
                    Space=(Duration-Sec)*-D.Velocity.Z;
                }
                if(D.Airborne && D.Velocity.Z<0)D.FloorDistance=Space;
                const int Gun=Motion.Evaluate(*Rig,D,Dt,Pose);
                if(!Body.Read(*Rig,Pose))return false;
                if(Sec<-.12f || (Track>=2 && Sec<.44f))continue;
                float Angular=0;
                for(int J=0;J<Terms.Num();++J)
                {
                    const P Up=Body.R[J].UnrotateVector(P::UpVector);
                    Terms[J]=FVector4f(Up,Body.X[J].Z-(Up|Rig->Rest[J]));
                    if(Prior.Num())Angular=FMath::Max(Angular,FMath::RadiansToDegrees(Prior[J].AngularDistance(Body.R[J])));
                }
                float Low=BIG_NUMBER;
                int Part=-1;
                for(const auto& Vertex:Rig->Surface.Vertices)
                {
                    float Z=0;
                    for(int J=0;J<4;++J)if(Vertex.Weight[J])
                    {
                        const auto& Q=Terms[Vertex.Joint[J]];
                        Z+=float(Vertex.Weight[J])*(Vertex.Bind.X*Q.X+Vertex.Bind.Y*Q.Y+Vertex.Bind.Z*Q.Z+Q.W);
                    }
                    if(Z<Low){Low=Z;Part=Vertex.Joint[0];}
                }
                if(Part<0)return false;
                Low=Low/255.f+Space;
                Worst=FMath::Min(Worst,Low);
                const float Gear=Gun<0?999.f:FNightAnimator::PropGap(*Rig,Pose,Gun,P::UpVector)+Space;
                Report+=FString::Printf(TEXT("%s,%d,%d,%d,%.6f,%d,%.4f,%.3f,%s,%.5f,%.5f,%.5f,%.4f,%.4f\n"),
                    *Key,int(Hz),Track,I,Sec-Duration,int(D.Airborne),Space,D.Velocity.Z,
                    *Rig->Names[Part].ToString(),Low,Body.X[0].Z,Prior.Num()?(Last-Body.X[0]).Size():0.f,Angular,Gear);
                Last=Body.X[0];
                Prior=Body.R;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Night flight %s lowest %.3f"),*Key,Worst);
    }
    return FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Label+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
#endif

#if !UE_BUILD_SHIPPING
// The component origin and the tip can follow entirely different paths
// through an equipment transition. Measure the actual skinned surface
// on each grasping arm, including the suction cups and the web.
class FStrandSurvey
{
    TArray<int8> Zones;
    TArray<FVector4f> Terms;
public:
    bool Init(const FNightRig& Rig,int Profile)
    {
        if(!Rig.IsOctopus() || (Profile!=4 && Profile!=6) ||
           !FParse::Param(FCommandLine::Get(),TEXT("NightStrands")))return false;
        Zones.Init(2,Rig.Rest.Num());
        Terms.SetNum(Rig.Rest.Num());
        for(int I=0;I<2;++I)for(int J=0;J<10;++J)
        {
            const int K=Rig.Bone(FName(*FString::Printf(TEXT("t%d_%d"),Rig.Arms[I],J)));
            if(K>0)Zones[K]=I;
        }
        return true;
    }

    void Measure(const FNightRig& Rig,const FPoints& Body,FString& Out)
    {
        for(int J=0;J<Terms.Num();++J)
        {
            const auto Up=Body.R[J].UnrotateVector(FVector3f::UpVector);
            Terms[J]=FVector4f(Up,Body.X[J].Z-(Up|Rig.Rest[J]));
        }
        float Low[]={BIG_NUMBER,BIG_NUMBER,BIG_NUMBER};
        int Bone[]={0,0,0};
        for(const auto& Vertex:Rig.Surface.Vertices)
        {
            float Z=0;
            for(int J=0;J<4;++J)if(Vertex.Weight[J])
            {
                const auto& Q=Terms[Vertex.Joint[J]];
                Z+=float(Vertex.Weight[J])*(Vertex.Bind.X*Q.X+Vertex.Bind.Y*Q.Y+Vertex.Bind.Z*Q.Z+Q.W);
            }
            const int K=Vertex.Joint[0],Area=Zones[K];
            if(Z<Low[Area]){Low[Area]=Z;Bone[Area]=K;}
        }
        for(int I=0;I<3;++I)
            Out+=FString::Printf(TEXT(",%.4f,%s"),Low[I]/255.f,*Rig.Names[Bone[I]].ToString());
    }
};
#endif

static bool Check(const FNightRig& Rig,int Gun,float Hz,FString& Report,bool Partial,int Profile,FNightTouch* Touch,FString* Dynamics,FString* Flex)
{
    FCadence Cadence;
    if(Dynamics)Cadence.Init(Rig);
    FNightAnimator Motion;
    Motion.Reset(Rig);
    FPoints A,B;
    FNightFrame Frame;
    int32 DiagnosticGun=1;
    FParse::Value(FCommandLine::Get(),TEXT("NightDetailGun="),DiagnosticGun);
#if !UE_BUILD_SHIPPING
    FString TraceBranch;
    FParse::Value(FCommandLine::Get(),TEXT("NightBranch="),TraceBranch);
    const int TraceJoint=TraceBranch.IsEmpty()?INDEX_NONE:Rig.Bone(FName(*TraceBranch));
#endif
    const bool Detail=(!FParse::Param(FCommandLine::Get(),TEXT("NightSweepHz")) || Hz==60.f) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightDetail")) && (Gun==DiagnosticGun || DiagnosticGun<0);
    FString Diagnostics;
#if !UE_BUILD_SHIPPING
    FReach Reach;
    const bool Audit=Flex && Reach.Start(Rig);
    // Export only when explicitly inspecting the support arm in a development
    // rehearsal. Each row records contact state, weapon and every bone in
    // component space for a separate reconstruction on the packed surface.
    const bool TrackArm=Audit && FParse::Param(FCommandLine::Get(),TEXT("NightArmPath"));
    TArray<float> ArmTrace;
    FStrandSurvey Strands;
    const bool MeasureArms=Detail && Strands.Init(Rig,Profile);
#endif
    if(Detail)Diagnostics=TEXT("frame,seconds,speed_x,speed_y,air,cycle,stride,height,travel,angle,worst,pitch,look,x,y,z,elevation,weapon_step,weapon_turn,ground,face,grip,lift");
    if(Detail)
    {
        for(int J=0;J<Rig.Feet.Num();++J)
            Diagnostics+=FString::Printf(TEXT(",load%d,slide%d,height%d,shift%d"),J,J,J,J);
        Diagnostics+=TEXT(",pad_request,pad,arc,advance,rail,held,release,scale,leg_room,relief_x,relief_y,relief_z,swivel");
#if !UE_BUILD_SHIPPING
        if(MeasureArms)Diagnostics+=TEXT(",primary,primary_joint,offhand,offhand_joint,mantle,mantle_joint");
#endif
        Diagnostics+=LINE_TERMINATOR;
    }
    FObservation Grip,Floor,Slide,Angular,RootStep,PropStep,PropChange;
    FVector3f OldPoint=FVector3f::ZeroVector;
    FQuat4f OldAim=FQuat4f::Identity;
    float PrevLoad[NightMaxFeet]={};
    int PreviousWeapon=-1;
    const int Samples=FMath::RoundToInt(Hz*12.0f);
    int WorstFrame=0,WorstJoint=0;
    float Peak=0,Gap=100,GapAt=0,FloorGap=1000.f,FloorGapAt=0,SwapPeak=0;
    if(Rig.Equipment[Gun].Num()<10)return false;
    for(int I=0;I<Samples;++I)
    {
        float T=I/Hz;
        auto Input=FNightDrive::Rehearsal(T,Gun,Profile);
        const bool Hidden=Input.Gliding || Input.Heal>=0 || Input.Down>=0 || Input.Win>=0;
        int Weapon=Motion.Evaluate(Rig,Input,1.f/Hz,Frame);
        if((Weapon<0 && !Hidden) || (Weapon>=0 && Profile!=3 && Weapon!=Gun) || !B.Read(Rig,Frame))return false;
#if !UE_BUILD_SHIPPING
        if(Audit)Reach.Observe(*Flex,Rig,Profile,Gun,I,Hz,B.X,B.R);
        if(TrackArm)
        {
            auto SaveBone=[&ArmTrace](FVector3f P,FQuat4f Q)
            {
                ArmTrace.Append({P.X,P.Y,P.Z,Q.X,Q.Y,Q.Z,Q.W});
            };
            ArmTrace.Append({float(Weapon),Motion.SupportRelease(),Motion.GripError(),Frame.PropScale});
            SaveBone(Frame.Prop,Frame.PropRotation);
            for(int J=0;J<B.X.Num();++J)SaveBone(B.X[J],B.R[J]);
        }
        if(Touch)Touch->Observe(B.X,B.R,Frame,Profile,Gun,Weapon,FMath::RoundToInt(Hz),I,Motion.SupportRelease());
#endif
        if(!Input.Airborne && Weapon>=0)
        {
            const float H=FNightAnimator::PropGap(Rig,Frame,Weapon,Input.Floor);
            if(H<FloorGap){FloorGap=H;FloorGapAt=T;}
        }
        if(Weapon>=0 && Motion.FaceGap()<Gap){Gap=Motion.FaceGap();GapAt=T;}
        if(Weapon>=0 && (Rig.IsHuman() || Rig.IsOctopus()))Grip.Add(Motion.GripError());
        float CurrentAngle=0;
        int CurrentJoint=0;
        if(I>0)
        {
            if(Dynamics)Cadence.Frame(A.X,A.R,B.X,B.R,I,Hz);
            RootStep.Add((B.X[0]-A.X[0]).Size());
            for(int J=0;J<B.X.Num();++J)
            {
                const float D=FMath::RadiansToDegrees(A.R[J].AngularDistance(B.R[J]));
                Angular.Add(D);
#if !UE_BUILD_SHIPPING
                static const bool Fingers=FParse::Param(FCommandLine::Get(),TEXT("NightFingers"));
                if((Fingers && D*Hz>590 && Rig.Names[J]==TEXT("fingerL14")) || (J==TraceJoint && D*Hz>500))
                {
                    FString Path;
                    for(int K=J;K>0;K=Rig.Parents[K])
                    {
                        int Parent=Rig.Parents[K];
                        const FQuat4f Start=A.R[Parent].Inverse()*A.R[K],End=B.R[Parent].Inverse()*B.R[K];
                        // Direction changes bend the link, whereas changes to its roll
                        // can be absorbed without moving either end. Keep both in the
                        // diagnostic so fast turns and actual positional pops are distinct.
                        const FVector3f Old=(A.X[K]-A.X[Parent]).GetSafeNormal();
                        const FVector3f Now=(B.X[K]-B.X[Parent]).GetSafeNormal();
                        const float Bend=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Old|Now,-1.f,1.f)));
                        Path+=FString::Printf(TEXT(" %s=%.2f/%.2f/%.2f/%.2f"),*Rig.Names[K].ToString(),
                            FMath::RadiansToDegrees(A.R[K].AngularDistance(B.R[K]))*Hz/60.f,
                            FMath::RadiansToDegrees(Start.AngularDistance(End))*Hz/60.f,
                            Bend, (B.X[K]-A.X[K]).Size());
                    }
                    if(J==TraceJoint)
                    {
                        const auto Pos=B.X[J];
                        if(Rig.IsHuman() && TraceBranch.StartsWith(TEXT("roll")))
                        {
                            const int Elbow=Rig.Parents[J];
                            const int Wrist=Rig.Bone(TraceBranch.Contains(TEXT("rollR"))?TEXT("wristR"):TEXT("wristL"));
                            if(Wrist>0 && Elbow>0)
                            {
                                const auto Before=(A.X[Wrist]-A.X[Elbow]).GetSafeNormal();
                                const auto After=(B.X[Wrist]-B.X[Elbow]).GetSafeNormal();
                                Path+=FString::Printf(TEXT(" forearm=%.2f wrist_cm=%.2f"),
                                    FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Before|After,-1.f,1.f))),
                                    (B.X[Wrist]-A.X[Wrist]).Size());
                            }
                        }
                        UE_LOG(LogTemp,Display,TEXT("TraceJoint %.5f %.3f %.3f %.3f%s"),T,Pos.X,Pos.Y,Pos.Z,*Path);
                    }
                    if(Fingers)UE_LOG(LogTemp,Display,TEXT("Fingertip %.4f %.3f %.3f%s"),T,Input.Swap,Motion.SupportRelease(),*Path);
                }
#endif
                if(Input.Swap>=0)SwapPeak=FMath::Max(SwapPeak,D);
                if(D>CurrentAngle){CurrentAngle=D;CurrentJoint=J;}
                if(D>Peak){Peak=D;WorstFrame=I;WorstJoint=J;}
            }
        }
        const bool Visible=Weapon>=0 && PreviousWeapon>=0;
        PreviousWeapon=Weapon;
        const float PropDistance=Visible?(Frame.Prop-OldPoint).Size():0.f;
        const float PropTurn=Visible?FMath::RadiansToDegrees(OldAim.AngularDistance(Frame.PropRotation)):0.f;
        PropStep.Add(PropDistance);
        PropChange.Add(PropTurn);
        OldPoint=Frame.Prop;
        OldAim=Frame.PropRotation;
        if(Detail)Diagnostics+=FString::Printf(TEXT("%d,%.5f,%.3f,%.3f,%d,%.5f,%.5f,%.3f,%.4f,%.4f,%s"),I,T,Input.Velocity.X,Input.Velocity.Y,int(Input.Airborne),Motion.Phase(),Motion.Stride(),
                         Frame.Root.Z,I?(B.X[0]-A.X[0]).Size():0.f,CurrentAngle,*Rig.Names[CurrentJoint].ToString());
        if(Detail)Diagnostics+=FString::Printf(TEXT(",%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f"),
            Input.AimPitch,Input.AimYaw,Frame.Prop.X,Frame.Prop.Y,Frame.Prop.Z,Frame.PropRotation.Rotator().Pitch,
            PropDistance,PropTurn,FNightAnimator::PropGap(Rig,Frame,Weapon,Input.Floor),Motion.FaceGap(),Motion.GripError());
        if(Detail)Diagnostics+=FString::Printf(TEXT(",%.4f"),Motion.GroundAdjustment());
        for(int J=0;J<Rig.Feet.Num();++J)
        {
            const FNightSole& Sole=Rig.Feet[J];
            const float Weight=Motion.WeightOnFoot(J);
            if(Detail)
            {
                int Pt=0;
                float H=B.Floor(Sole,Pt,Input.Floor);
                auto Step=I>0?FQuat4f(FVector3f::UpVector,FMath::DegreesToRadians(Input.YawSpeed/Hz)).RotateVector(B.On(Sole,Pt)+Input.Velocity/Hz)-A.On(Sole,Pt):FVector3f::ZeroVector;
                Diagnostics+=FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.4f"),Weight,Step.Size2D(),H,Motion.ContactShift(J));
            }
            if(Weight>.96f && !Input.Airborne && Input.Win<0 && Input.Down<0)
            {
                int PointIndex=0;
                float Z=B.Floor(Sole,PointIndex,Input.Floor);
                Floor.Add(FMath::Abs(Z));
                if(PrevLoad[J]>.96f && (Profile==12 || Input.Velocity.Size2D()>100.f))
                {
                    const FVector3f Delta=FQuat4f(FVector3f::UpVector,FMath::DegreesToRadians(Input.YawSpeed/Hz)).RotateVector(B.On(Sole,PointIndex)+Input.Velocity/Hz)-A.On(Sole,PointIndex);
                    Slide.Add(Delta.Size2D());
                }
            }
            PrevLoad[J]=Weight;
        }
        if(Detail)
        {
            const auto S=Motion.StockTest();
            Diagnostics+=FString::Printf(TEXT(",%.3f,%.3f,%.4f,%.3f,%.3f,%d,%.4f"),
                S.X,S.Y,S.Z,S.W,Motion.RailTest(),Weapon,Motion.SupportRelease());
            const auto Turn=Motion.SleeveTest();
            Diagnostics+=FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.4f,%.4f,%.4f"),Weapon>=0?Frame.PropScale:0.f,Motion.ThighTest(),
                Turn.X,Turn.Y,Turn.Z,Turn.W);
#if !UE_BUILD_SHIPPING
            if(MeasureArms)Strands.Measure(Rig,B,Diagnostics);
#endif
            Diagnostics+=LINE_TERMINATOR;
        }
        Swap(A,B);
    }
#if !UE_BUILD_SHIPPING
    if(TrackArm)
    {
        const FString File=FString::Printf(TEXT("QA/arm-%s-%d-%d-%d.f32"),*Rig.Id,Profile,Gun,FMath::RoundToInt(Hz));
        const auto Bytes=MakeArrayView(reinterpret_cast<const uint8*>(ArmTrace.GetData()),ArmTrace.Num()*int32(sizeof(float)));
        if(!FFileHelper::SaveArrayToFile(Bytes,*(FPaths::ProjectSavedDir()/File)))return false;
    }
#endif
    if(Detail)
    {
        FString File=Gun==1 && Profile==0?Rig.Id+TEXT("-drive.csv"):FString::Printf(TEXT("%s-drive-%d-%d.csv"),*Rig.Id,Profile,Gun);
        FFileHelper::SaveStringToFile(Diagnostics,*(FPaths::ProjectSavedDir()/TEXT("QA")/File),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
    for(auto* Stat:{&Grip,&Floor,&Slide,&Angular,&RootStep,&PropStep,&PropChange})Stat->Finish();
    FString Row=FString::Printf(TEXT("%s,%d,%.0f,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%s,%.3f,%.4f"),
        *Rig.Id,Gun,Hz,Samples,Rig.Tracks.Num(),Grip.P95,Grip.Max,Floor.P95,Floor.Max,
        Slide.Average,Slide.P95,Slide.Max,Angular.P95,Angular.Max,*Rig.Names[WorstJoint].ToString(),WorstFrame/Hz,RootStep.Max);
    Row+=FString::Printf(TEXT(",%.3f,%.3f"),Gap,GapAt);
    Row+=FString::Printf(TEXT(",%.3f,%.3f,%.3f,%d"),FloorGap,FloorGapAt,SwapPeak,Profile);
    Row+=FString::Printf(TEXT(",%.3f,%.3f,%.3f,%.3f"),PropStep.P95,PropStep.Max,PropChange.P95,PropChange.Max);
    Report+=Row+LINE_TERMINATOR;
    if(Dynamics)Cadence.Append(*Dynamics,Rig,Gun,Profile,Hz);
    UE_LOG(LogTemp,Display,TEXT("Drive test %s"),*Row);
    return Partial || (Grip.Max<.85f && Angular.Max<85.f && RootStep.Max<24.f && Floor.P95<3.5f);
}

bool Wardrobe(UWorld* World)
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightPacingCheck")))
    {
        FNightPacing W;
        W.Add(1.,1.);
        W.Add(2.,1.);
        for(int I=0;I<95;++I)W.Add(3.+I,3.0091+I);
        for(double Delay:{.025,.050,.100,.250,.251})W.Add(100.,100.+Delay);
        const bool Ok=W.Count==100 && W.First==3. && W.TotalUs==1540500 && W.PeakUs==251000 &&
            W.Over25==4 && W.Over50==3 && W.Over100==2 && W.PeakAt==W.End &&
            W.PercentileBin(95)==37 && W.PercentileBin(99)==1000 &&
            W.PercentileBin(100)==FNightPacing::Overflow;
        UE_LOG(LogTemp,Display,TEXT("Frame windows, overflow and threshold checks. Passed %d"),int(Ok));
        return Ok;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightBoarding")))
    {
        FNightBoarding Local,Network;
        const float Begin=FNightBoarding::BeforeIsland(.5f,true);
        const float Next=FNightBoarding::BeforeIsland(.55f,true);
        // Reproduce a cold stream that completed only 33 frames in 25.6s.
        const bool Ok=Begin>0 && Next>Begin && FNightBoarding::Building(0.f)>=FNightBoarding::BeforeIsland(1.f,true) &&
            FNightBoarding::Building(1.f)==1.f &&
            !Local.Stalled(Begin,0.,181,false) && !Local.Stalled(Begin,25.6,214,false) &&
            !Local.Stalled(Next,27.,215,false) && !Local.Stalled(Next,51.9,8000,false) &&
            Local.Stalled(Next,52.1,8001,false) && !Local.Stalled(Next+1.,53.,8002,false) &&
            !Network.Stalled(0.,5.,1,true) && !Network.Stalled(0.,52.9,1000,true) &&
            Network.Stalled(0.,53.1,1001,true);
        UE_LOG(LogTemp,Display,TEXT("Boarding progress, hitches, local and crew timeouts. Passed %d"),Ok?1:0);
        return Ok;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightFlights")))return NightDestinations::Survey();
#endif
    if(FParse::Param(FCommandLine::Get(),TEXT("NightLandscape")))return Landscape(World);
    if(FParse::Param(FCommandLine::Get(),TEXT("NightRoutes")))return Routes(World);
    if(FParse::Param(FCommandLine::Get(),TEXT("NightEscape")))return Escape(World);
    TArray<FString> Keys=UWardrobe::HouseSkins();
    int32 Gun=-1;
    float Rate=60.f;
    FString Actors,ReportKey;
    const TCHAR* Cmd=FCommandLine::Get();
    FParse::Value(Cmd,TEXT("NightGun="),Gun);
    FParse::Value(Cmd,TEXT("NightHz="),Rate);
    Rate=FMath::Clamp(Rate,24.f,144.f);
    TArray<float,TInlineAllocator<6>> Rates;
    if(FParse::Param(Cmd,TEXT("NightSweepHz")))Rates={24.f,30.f,45.f,60.f,90.f,120.f};
    else Rates.Add(Rate);
    if(FParse::Value(Cmd,TEXT("NightOut="),ReportKey) && !UWardrobe::IsKey(ReportKey))
    {
        UE_LOG(LogTemp,Error,TEXT("Invalid check output name. Use a lowercase key to keep reports distinct."));
        return false;
    }
    if(FParse::Value(Cmd,TEXT("NightCast="),Actors))Actors.ParseIntoArray(Keys,TEXT("+"),true);
#if !UE_BUILD_SHIPPING
    if(FParse::Param(Cmd,TEXT("NightLocker")))return World->GetGameInstance()->GetSubsystem<UNightBook>()->Test();
    if(FParse::Param(Cmd,TEXT("NightGarage")))return Garage(World);
    if(FParse::Param(Cmd,TEXT("NightDriveTrace")))return DriveTrace(World,Keys,ReportKey,Gun,FMath::RoundToInt(Rate));
    if(FParse::Param(Cmd,TEXT("NightStunts")))return Stunts(World,Keys,ReportKey,Rates);
    if(FParse::Param(Cmd,TEXT("NightTerraces")))return Terraces(World,ReportKey);
    if(FParse::Param(Cmd,TEXT("NightTraversal")))return Traversal(World);
    if(FParse::Param(Cmd,TEXT("NightChutes")))return Chutes(World,ReportKey,Rates);
    if(FParse::Param(Cmd,TEXT("NightConstruction")))return Construction(World);
    if(FParse::Param(Cmd,TEXT("NightWearPages")))return WearPages(ReportKey);
    if(FParse::Param(Cmd,TEXT("NightHammers")))return Hammers(World,Keys,ReportKey,Rates);
    if(FParse::Param(Cmd,TEXT("NightVictory")))return Victory(World,Keys,ReportKey);
    if(FParse::Param(Cmd,TEXT("NightViews")))return Views(World,Keys,ReportKey);
    if(FParse::Param(Cmd,TEXT("NightCloth")))return Cloth(World,Keys,ReportKey,Rates);
    if(FParse::Param(Cmd,TEXT("NightWings")))return Wings(World,Keys,ReportKey);
    if(FParse::Param(Cmd,TEXT("NightTrails")))return Trails(World,Keys,ReportKey);
    if(FParse::Param(Cmd,TEXT("NightKnockdowns")))return Knockdowns(World,Keys,ReportKey,Rates);
    if(FParse::Param(Cmd,TEXT("NightFlight")))return Flight(World,Keys,ReportKey,Rates);
    if(FParse::Param(Cmd,TEXT("NightRange")))return FireTest(World,Keys,ReportKey);
#endif
    if(FParse::Param(Cmd,TEXT("NightFooting")))return Footing(World,Keys,ReportKey);
    if(FParse::Param(Cmd,TEXT("NightSurface")))return Surfaces(World,Keys);
    if(FParse::Param(Cmd,TEXT("NightBalance")))return Balance(World,Keys,ReportKey);
    bool Partial=FParse::Param(Cmd,TEXT("NightPartial"));
    const bool Measure=FParse::Param(Cmd,TEXT("NightCadence"));
    const bool Audit=FParse::Param(Cmd,TEXT("NightReach"));
    FString Flex=TEXT("skin,profile,gun,hz,frame,seconds,side,width,bend,head_upper,head_sleeve,head_hand,chest,ux,uy,uz,fx,fy,fz,px,py,pz\n");
    FString MotionRows=TEXT("skin,profile,gun,hz,region,metric,frames,p95,p99,peak,joint,seconds\n");
    auto* Wardrobe=World->GetSubsystem<UWardrobe>();
    bool Ok=Keys.Num()>0 && World->GetGameInstance()->GetSubsystem<UNightBook>()->Test();
    FString CSV=TEXT("skin,weapon,hz,frames,tracks,grip_p95_cm,grip_max_cm,plant_p95_cm,plant_max_cm,slide_mean_cm_per_frame,slide_p95_cm_per_frame,slide_max_cm_per_frame,joint_p95_deg,joint_max_deg,joint,time_s,root_max_cm,face_gap_min_cm,face_gap_at_s,gear_floor_min_cm,gear_floor_at_s,swap_max_deg,profile,gear_step_p95,gear_step_max,gear_turn_p95,gear_turn_max\n");
    for(const auto& Key:Keys)
    {
        auto Rig=Wardrobe->Load(Key);
        if(!Rig){ Ok=false;continue; }
        if(!Partial && Rig->Tracks.Num()<51)Ok=false;
        FNightTouch* Probe=nullptr;
#if !UE_BUILD_SHIPPING
        FNightTouch Touch;
        if((FParse::Param(Cmd,TEXT("NightContact")) && (Rig->IsHuman() || Rig->IsOctopus())) ||
           (FParse::Param(Cmd,TEXT("NightHull")) && Rig->Harness.Base>=0) ||
           (FParse::Param(Cmd,TEXT("NightTailor")) && (Rig->IsHuman() || Rig->IsOctopus())))
        {
            if(!UWardrobe::IsKey(ReportKey) || !Touch.Begin(*Rig))
            {
                UE_LOG(LogTemp,Error,TEXT("Probe calibration unavailable for %s"),*Rig->Id);
                Ok=false;
                continue;
            }
            Probe=&Touch;
        }
#endif
        for(const auto& Track:Rig->Tracks)
        {
#if !UE_BUILD_SHIPPING
            if(Probe && (Rig->Harness.Base>=0 || FParse::Param(Cmd,TEXT("NightTailor"))) && Track.Value.Weapon>=0 && FParse::Param(Cmd,TEXT("NightLibrary")))
            {
                // Measure the actual interpolated Motion Lab sequence too.
                const auto& Cut=Track.Value;
                FPoints Pose;
                FNightFrame Frame;
                const int Count=FMath::Max(1,FMath::RoundToInt(60.f*Cut.Duration));
                const int Label=Probe->Label(Track.Key);
                for(int I=0;I<=Count;++I)
                {
                    Cut.Sample(float(I)/Count,Frame);
                    if(!Pose.Read(*Rig,Frame)){ Ok=false;break; }
                    Probe->Observe(Pose.X,Pose.R,Frame,Label,Cut.Weapon,Cut.Weapon,60,I,0.f);
                }
            }
#endif
            if(Track.Value.Loop)
            {
                FNightFrame L,R;
                Track.Value.Sample(0,L);Track.Value.Sample(1,R);
                if(!L.Root.Equals(R.Root,.0001f) || !L.Prop.Equals(R.Prop,.0001f))Ok=false;
                for(int J=0;J<L.Rotations.Num();++J)if(!L.Rotations[J].Equals(R.Rotations[J],.00001f))Ok=false;
            }
        }
        for(int I=0;I<5;++I)
            if(Gun==-1 || Gun==I)
            {
                int First=FParse::Param(Cmd,TEXT("NightElevate"))?1:0;
                int Last=FParse::Param(Cmd,TEXT("NightMatrix"))?7:First;
                if(FParse::Param(Cmd,TEXT("NightStress"))){First=8;Last=11;}
                int Selected=-1;
                FParse::Value(Cmd,TEXT("NightScenario="),Selected);
                if(Selected>=0 && Selected<=12)First=Last=Selected;
                for(int Scenario=First;Scenario<=Last;++Scenario)
                    for(const float Hz:Rates)
                        if(!Check(*Rig,I,Hz,CSV,Partial,Scenario,Probe,Measure?&MotionRows:nullptr,Audit?&Flex:nullptr))Ok=false;
            }
#if !UE_BUILD_SHIPPING
        if(Probe && !Probe->Finish(ReportKey))Ok=false;
#endif
    }
    const FString Name=UWardrobe::IsKey(ReportKey)?ReportKey:TEXT("drive");
    if(Audit && !FFileHelper::SaveStringToFile(Flex,*(FPaths::ProjectSavedDir()/(Name+TEXT("-reach.csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))Ok=false;
    if(Measure && !FFileHelper::SaveStringToFile(MotionRows,*(FPaths::ProjectSavedDir()/(Name+TEXT("-cadence.csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))Ok=false;
    if(!FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))Ok=false;
    UE_LOG(LogTemp,Display,TEXT("Night drive checks %s"),Ok?TEXT("completed"):TEXT("failed"));
    return Ok;
}
}
