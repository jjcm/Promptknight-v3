#include "NightChecks.h"
#if !UE_BUILD_SHIPPING

#include "NightAnimator.h"
#include "NightGround.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"

float FNightAnimator::MeasureStance(const FNightRig& Rig,const FNightGround& Ground,const FNightFrame& Frame)
{
    if(Rig.Belly.Probes.IsEmpty() && Rig.Feet.IsEmpty())return 0.f;
    Body.From(Rig,Frame);
    static const bool Complete=FParse::Param(FCommandLine::Get(),TEXT("NightFullSurface"));
    if(Complete)
    {
        // Evaluate every weighted vertex against the plane, independent
        // of the sparse support probes. A triangle reaches its lowest
        // point at a vertex, so this also bounds the whole skinned face.
        const Point Normal=Ground.Normal();
        struct FProjection {Point Axis;float Bias;};
        TArray<FProjection,TInlineAllocator<128>> Terms;
        for(int J=0;J<Body.P.Num();++J)
        {
            const Point Axis=Body.Q[J].UnrotateVector(Normal);
            Terms.Add({Axis,(Body.P[J]|Normal)-(Rig.Rest[J]|Axis)});
        }
        float LowestPoint=BIG_NUMBER;
        int LowestJoint=-1,Index=0,Site=-1;
        for(const auto& V:Rig.Surface.Vertices)
        {
            float Sum=0.f;
            for(int I=0;I<4;++I)if(V.Weight[I])
            {
                const auto& P=Terms[V.Joint[I]];
                Sum+=((P.Axis|V.Bind)+P.Bias)*float(V.Weight[I]);
            }
            if(Sum<LowestPoint)
            {
                LowestPoint=Sum;
                int Main=0;
                for(int I=1;I<4;++I)if(V.Weight[I]>V.Weight[Main])Main=I;
                LowestJoint=V.Joint[Main];
                Site=Index;
            }
            ++Index;
        }
        const float Result=LowestPoint/(255.f*Normal.Z);
        static const bool Details=FParse::Param(FCommandLine::Get(),TEXT("NightGripTrace"));
        if(Details)
            UE_LOG(LogTemp,Display,TEXT("Lowest point %.3f %d %s"),Result,Site,*Rig.Names[LowestJoint].ToString());
        static const bool ShowSupport=FParse::Param(FCommandLine::Get(),TEXT("NightStanceTrace"));
        if(ShowSupport)
            UE_LOG(LogTemp,Display,TEXT("Stance shift %.3f estimate %.3f surface %.3f point %d bone %s"),
                BellyOffset,SupportEstimate,Result,Site,*Rig.Names[LowestJoint].ToString());
        return Result;
    }
    if(Rig.IsOctopus())
    {
        // On a planar fixture check every sampled skin point separately,
        // including the arms which grip the tool.
        const Point Up=Ground.Normal();
        float Gaps[]={BIG_NUMBER,BIG_NUMBER,BIG_NUMBER};
        int Zones[]={-1,-1,-1};
        for(const auto& Site:Rig.Belly.Probes)
        {
            const auto& V=Rig.Surface.Vertices[Site.Vertex];
            Point Pos=Point::ZeroVector;
            for(int I=0;I<4;++I)if(V.Weight[I])
            {
                const int Bone=V.Joint[I];
                Pos+=(Body.P[Bone]+Body.Q[Bone].RotateVector(V.Bind-Rig.Rest[Bone]))*float(V.Weight[I]);
            }
            const float Gap=(Up|Pos)/(255.f*Up.Z);
            const int Arm=Site.Zone>0?(Site.Zone-1)/5:-1;
            const int Kind=Arm==Rig.Arms[0]?1:Arm==Rig.Arms[1]?2:0;
            if(Gap<Gaps[Kind]){Gaps[Kind]=Gap;Zones[Kind]=Site.Zone;}
        }
        static const bool Detail=FParse::Param(FCommandLine::Get(),TEXT("NightGripTrace"));
        if(Detail)
            UE_LOG(LogTemp,Display,TEXT("Skin height %.3f [%d]  %.3f [%d]  %.3f [%d]"),
                Gaps[0],Zones[0],Gaps[1],Zones[1],Gaps[2],Zones[2]);
        return FMath::Min3(Gaps[0],Gaps[1],Gaps[2]);
    }
    if(!Rig.Belly.Probes.IsEmpty())
        return Rig.Belly.Height(Rig,Ground,Body.P,Body.Q,Ground.Normal());
    const Point Up=Ground.Normal();
    float Lowest=BIG_NUMBER;
    for(const auto& Foot:Rig.Feet)
    {
        const int J=Foot.Bone;
        const Point Axis=Body.Q[J].UnrotateVector(Up);
        for(const auto& P:Foot.Support)
            Lowest=FMath::Min(Lowest,((Body.P[J]|Up)+(Axis|P))/Up.Z);
    }
    return Lowest==BIG_NUMBER?0.f:Lowest;
}

// The regular shaft test excludes the wrapped section of the handle.
// In a single-handed performance measure each palm on that section too.
// This opt-in check is for a known one-handed sample in the practice test.
static bool CheckSoloGrip()
{
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("NightSoloGrip")) &&
        FParse::Param(FCommandLine::Get(),TEXT("NightPractice"));
    return Enabled;
}

// Measure the fitted, moving skin in tool space. The core cylinder is
// deliberately inside the rounded bell. Test only the exposed shaft
// above the top hand. A negative distance is a real overlap at a sampled
// vertex. A positive one does not rule out a crossing between samples.
void FNightAnimator::ProbeTool(const FNightRig& Rig,const FNightFrame& Frame,FString& Line)
{
    Body.From(Rig,Frame);
    static const bool Full=FParse::Param(FCommandLine::Get(),TEXT("NightFullSurface"));
    struct FLocal {Point X,Y,Z,Offset;};
    TArray<FLocal,TInlineAllocator<128>> Bones;
    const Quat Inverse=Frame.PropRotation.Inverse();
    for(int J=0;J<Body.Q.Num();++J)
    {
        const Quat Q=Inverse*Body.Q[J];
        const Point D=Inverse.RotateVector(Body.P[J]-Frame.Prop)-Q.RotateVector(Rig.Rest[J]);
        Bones.Add({Q.GetAxisX(),Q.GetAxisY(),Q.GetAxisZ(),D});
    }
    const int Count=Rig.Surface.Vertices.Num();
    const int Step=Full?1:FMath::Max(1,Count/1750);
    const float Scale=Frame.PropScale;
    const float End=65.f+Frame.Mechanism.X;
    const float Factor=1.f/(255.f*Scale);
    float Bell=BIG_NUMBER,Shaft=BIG_NUMBER,Wrap=BIG_NUMBER;
    int Cover=0,Metal=0,Outer=0,Socket=0;
    float Trim=100.f,TubeSkirt=100.f;
    const bool Hands=CheckSoloGrip();
    float Palm[2]={BIG_NUMBER,BIG_NUMBER};
    TArray<int8,TInlineAllocator<128>> Side;
    if(Hands)
    {
        Side.Init(-1,Rig.Rest.Num());
        const int R=Rig.Bone("wristR"),L=Rig.Bone("wristL");
        for(int J=0;J<Side.Num();++J)
        {
            const int Parent=Rig.Parents[J];
            if(J==R || J==L)Side[J]=J==R?0:1;
            else if(Parent>=0 && Parent<J)Side[J]=Side[Parent];
        }
    }
    for(int I=0;I<Count;I+=Step)
    {
        const auto& V=Rig.Surface.Vertices[I];
        Point Pos=Point::ZeroVector;
        for(int K=0;K<4;++K)if(V.Weight[K])
        {
            const auto& Space=Bones[V.Joint[K]];
            const Point P=Space.X*V.Bind.X+Space.Y*V.Bind.Y+Space.Z*V.Bind.Z+Space.Offset;
            Pos+=P*float(V.Weight[K]);
        }
        Pos*=Factor;
        if(Hands)
        {
            // Match hammer_seat.Palm on the final byte weights and the
            // same capped handle segment in tool space.
            int Amount[2]={};
            for(int K=0;K<4;++K)
                if(V.Weight[K] && Side[V.Joint[K]]>=0)Amount[Side[V.Joint[K]]]+=V.Weight[K];
            for(int Arm=0;Arm<2;++Arm)if(Amount[Arm]>.55f*255.f)
            {
                const float Past=FMath::Max(0.f,FMath::Abs(Pos.Z-6.f)-18.f);
                const float Distance=FMath::Sqrt(Pos.SizeSquared2D()+Past*Past)-2.55f;
                Palm[Arm]=FMath::Min(Palm[Arm],Distance*Scale);
            }
        }
        const float Gap=FMath::Max(FMath::Abs(Pos.X)-18.8f,
            FMath::Sqrt(Pos.Y*Pos.Y+FMath::Square(Pos.Z-End))-9.f);
        const float Tube=FMath::Max3(FMath::Sqrt(Pos.X*Pos.X+Pos.Y*Pos.Y)-2.f,26.f-Pos.Z,Pos.Z-End+9.f);
        // Track the larger shape separately from the two solid cores.
        // The casting is a softened square section in NightMaul.cpp and
        // the flared end of its socket moves with the bell. No source
        // texture, grip wrap or sleeve vertex substitutes for the skin.
        if(Gap<7.f)
        {
            const float X=FMath::Abs(Pos.X);
            const float Y=FMath::Abs(Pos.Y);
            const float Z=FMath::Abs(Pos.Z-End)/.96f;
            const float BarrelWidth=9.55f+.006f*X*X;
            const float Width=FMath::Lerp(BarrelWidth,12.35f,FMath::SmoothStep(12.25f,16.55f,X));
            const float Radius=FMath::Pow(Y*Y*Y+Z*Z*Z,1.f/3.f);
            const float Rim=FMath::Max(X-20.78f,Radius-Width);
            if(Rim<Trim){Trim=Rim;Outer=V.Joint[0];}
        }
        if(Tube<7.f && !Rig.SwingHull.Gripping[V.Joint[0]])
        {
            const float Height=End-Pos.Z;
            const float Rail=Pos.Z<35.8f?2.9f:(Height>23.55f?2.19f:2.6f);
            const float Flare=FMath::Lerp(3.5f,6.65f,FMath::SmoothStep(-16.1f,-7.1f,-Height));
            const float Radius=Height<16.1f?Flare:Rail;
            const float Lip=FMath::Max3(Pos.Size2D()-Radius,26.f-Pos.Z,7.1f-Height);
            if(Lip<TubeSkirt){TubeSkirt=Lip;Socket=V.Joint[0];}
        }
        if(Gap<Bell){Bell=Gap;Cover=V.Joint[0];}
        if(Rig.SwingHull.Gripping[V.Joint[0]])Wrap=FMath::Min(Tube,Wrap);
        else if(Tube<Shaft){Shaft=Tube;Metal=V.Joint[0];}
    }
    Line+=FString::Printf(TEXT(",%.4f,%s,%.4f,%s,%.4f,%.4f,%s,%.4f,%s,%d,%d"),Bell*Scale,*Rig.Names[Cover].ToString(),
        Shaft*Scale,*Rig.Names[Metal].ToString(),FMath::Min(99.f,Wrap*Scale),Trim*Scale,*Rig.Names[Outer].ToString(),
        TubeSkirt*Scale,*Rig.Names[Socket].ToString(),Count,Step);
    if(Hands)Line+=FString::Printf(TEXT(",%.5f,%.5f"),Palm[0],Palm[1]);
    Line+=TEXT("\n");
}

// Reconstruct the 60 Hz pose cache used in the Motion Lab. Check the
// interpolated frame the player sees at the cue, including moving blows.
static bool PracticeChecks(UWorld* World,const TArray<FString>& Keys,const FString& Report)
{
    auto* Closet=World->GetSubsystem<UWardrobe>();
    bool Valid=!Keys.IsEmpty();
    int Hits=0,Only=0;
    FParse::Value(FCommandLine::Get(),TEXT("NightPanelTest="),Only);
    if(Only<0 || Only>=FNightDrive::MalletTargets)return false;
    const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("NightBlows"));
    const bool Inspect=FParse::Param(FCommandLine::Get(),TEXT("NightToolClearance"));
    const bool Timing=FParse::Param(FCommandLine::Get(),TEXT("NightPoseTiming"));
    FString Times=TEXT("skin,station,tick,phase,us\n");
    FString Surface=TEXT("skin,station,stroke,tick,phase,bell_cm,bell_bone,shaft_cm,shaft_bone,wrap_cm,trim_cm,trim_bone,collar_cm,collar_bone,vertices,every");
    if(CheckSoloGrip())
    {
        if(!Inspect || !FParse::Param(FCommandLine::Get(),TEXT("NightFullSurface")))return false;
        Surface+=TEXT(",right_hand_cm,left_hand_cm");
    }
    Surface+=TEXT("\n");
    FString Dumps=TEXT("skin,station,stroke,tick,phase,tip_x,tip_y,tip_z,hand_x,hand_y,hand_z,slide,gap,floor,yaw,pitch,turn,roll,axis_x,axis_y,axis_z,offset,aim_x,aim_y,aim_z,dip_cm,ankle_error_cm\n");
    FString Rows=TEXT("skin,station,stroke,at,plane_gap_cm,frame_gap_cm,plane_offset_cm,closest_cm,sole_cm,grip_cm,step_cm,peak_deg,phase,link\n");
    for(const auto& Key:Keys)
    {
        auto Rig=Closet->Load(Key);
        if(!Rig || Rig->Swing.Takes.IsEmpty()){Valid=false;continue;}
        if(Timing)UE_LOG(LogTemp,Display,TEXT("Swing samples %s %.2f %.2f %.2f %d %d %d %d"),*Key,
            Rig->Dimensions.X,Rig->Dimensions.Y,Rig->Dimensions.Z,Rig->SwingHull.Sites.Num(),
            Rig->SwingHull.HeadSites.Num(),Rig->SwingHull.Coil[0].Num(),Rig->SwingHull.Coil[1].Num());
        for(int Id=1;Id<FNightDrive::MalletTargets;++Id)
        {
            if(Only && Only!=Id)continue;
            FNightAnimator Reader;
            Reader.Reset(*Rig);
            FNightFrame Last,Frame;
            FVector3f Previous=FVector3f::ZeroVector;
            struct FStroke
            {
                float Contact=BIG_NUMBER,First=BIG_NUMBER,Offset=0.f;
                float Closest=BIG_NUMBER,Low=BIG_NUMBER,Travel=0.f,Turn=0.f,At=0.f;
                FName Joint;
            };
            FStroke Results[12];
            for(int Tick=0;Tick<=720;++Tick)
            {
                const float Time=FMath::Min(11.99999f,Tick/60.f);
                const auto Input=FNightDrive::Rehearsal(Time,0,FNightDrive::MalletPractice+Id);
                const double Before=Timing?FPlatformTime::Seconds():0.;
                const int Equipped=Reader.Evaluate(*Rig,Input,1.f/60.f,Frame);
                if(Timing)Times+=FString::Printf(TEXT("%s,%d,%d,%.4f,%.2f\n"),*Key,Id,Tick,Input.Swing,
                    (FPlatformTime::Seconds()-Before)*1.e6);
                if(Equipped!=FNightSwing::VisualId || !Input.ToolPoint.IsSet())return false;
                auto End=[](const FNightFrame& F)
                {
                    return F.Prop+F.PropRotation.GetAxisZ()*((65.f+F.Mechanism.X)*F.PropScale);
                };
                auto Gap=[&](const FNightFrame& F,FVector3f Into,float Depth)
                {
                    const auto N=F.PropRotation.UnrotateVector(Into);
                    return Depth-(End(F)|Into)-F.PropScale*(20.8f*FMath::Abs(N.X)+12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z));
                };
                auto Face=[&](const FNightFrame& F){return Gap(F,Input.ToolNormal,Input.ToolDepth);};
                if(Trace)
                {
                    const auto Tip=End(Frame);
                    const int Anchor=Rig->Swing.Anchor;
                    const auto Aim=Input.ToolPoint.GetValue();
                    const auto Chest=Frame.Rotations[Anchor].Rotator();
                    const auto Axis=Frame.PropRotation.GetAxisZ();
                    Dumps+=FString::Printf(TEXT("%s,%d,%d,%d,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.5f\n"),
                        *Key,Id,Input.Stroke,Tick,Input.Swing,Tip.X,Tip.Y,Tip.Z,Frame.Prop.X,Frame.Prop.Y,Frame.Prop.Z,
                        Frame.Mechanism.X,Face(Frame),Gap(Frame,-FVector3f::UpVector,0.f),Frame.Rotations[0].Rotator().Yaw,
                        Chest.Pitch,Chest.Yaw,Chest.Roll,Axis.X,Axis.Y,Axis.Z,FVector3f::VectorPlaneProject(Aim-Tip,Input.ToolNormal).Size(),
                        Aim.X,Aim.Y,Aim.Z,Reader.KneeShift(),Reader.HammerPlant);
                }
                if(Inspect)
                {
                    Surface+=FString::Printf(TEXT("%s,%d,%d,%d,%.4f"),*Key,Id,Input.Stroke,Tick,Input.Swing);
                    Reader.ProbeTool(*Rig,Frame,Surface);
                }
                FStroke& Test=Results[Input.Stroke];
                if(Input.Swing>=.2f && Input.Swing<=.8f)
                {
                    const float Distance=Face(Frame);
                    Test.Closest=FMath::Min(Test.Closest,Distance);
                    Test.Low=FMath::Min(Test.Low,Gap(Frame,-FVector3f::UpVector,0.f));
                    Test.Travel=FMath::Max(Test.Travel,(End(Frame)-Previous).Size());
                    for(int J=0;J<Frame.Rotations.Num();++J)
                    {
                        const auto Angle=FMath::RadiansToDegrees(Frame.Rotations[J].AngularDistance(Last.Rotations[J]));
                        if(Angle>Test.Turn)
                        {
                            Test.Turn=Angle;
                            Test.Joint=Rig->Names[J];
                            Test.At=Input.Swing;
                        }
                    }
                    if(Input.Swing>=FNightSwing::Impact && Test.First==BIG_NUMBER)Test.First=Distance;
                }
                const float Cursor=60.f*(FNightDrive::MalletLead+FNightDrive::MalletStep*Input.Stroke+
                    FNightSwing::Impact*FNightSwing::Seconds);
                if(Tick==FMath::FloorToInt(Cursor)+1)
                {
                    auto Display=Last;
                    Display.Blend(Frame,Cursor-(Tick-1));
                    Test.Contact=Face(Display);
                    Test.Offset=FVector3f::VectorPlaneProject(End(Display)-Input.ToolPoint.GetValue(),Input.ToolNormal).Size();
                }
                Previous=End(Frame);
                Swap(Last,Frame);
            }
            for(int K=0;K<UE_ARRAY_COUNT(Results);++K)
            {
                const auto& Test=Results[K];
                const float Time=FNightDrive::MalletLead+K*FNightDrive::MalletStep+FNightSwing::Impact*FNightSwing::Seconds;
                Rows+=FString::Printf(TEXT("%s,%d,%d,%.5f,%.4f,%.4f,%.3f,%.4f,%.4f,%.5f,%.3f,%.3f,%.4f,%s\n"),
                    *Key,Id,K,Time,Test.Contact,Test.First,Test.Offset,Test.Closest,Test.Low,Reader.HammerSlip,Test.Travel,
                    Test.Turn,Test.At,*Test.Joint.ToString());
                if(FMath::Abs(Test.Contact)<=.5f && FMath::Abs(Test.First)<=.5f && Test.Closest>=-.5f &&
                   Test.Low>=-.5f && Reader.HammerSlip<=.01f)++Hits;
                else Valid=false;
            }
        }
    }
    if(Timing && !FFileHelper::SaveStringToFile(Times,*(FPaths::ProjectSavedDir()/(Report+TEXT("-times.csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    if(Inspect && !FFileHelper::SaveStringToFile(Surface,*(FPaths::ProjectSavedDir()/(Report+TEXT("-tool.csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    if(Trace && !FFileHelper::SaveStringToFile(Dumps,*(FPaths::ProjectSavedDir()/(Report+TEXT("-poses.csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    UE_LOG(LogTemp,Display,TEXT("Night practice checks %d/%d contacts"),Hits,Keys.Num()*(Only?1:FNightDrive::MalletTargets-1)*12);
    return FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Valid;
}

bool NightChecks::Hammers(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates)
{
    if(FParse::Param(FCommandLine::Get(),TEXT("NightPractice")))return PracticeChecks(World,Keys,Report);
    bool Good=!Keys.IsEmpty() && !Rates.IsEmpty();
    FString CSV=TEXT("skin,hz,depth,stroke,closest_cm,at_phase,nearest_hit_cm,gap_at_hit,travel_min,travel_max,step_max_cm,step_at,joint_peak,joint_at,floor_gap,late_cm,joint_peak_name,sockets,mount_min_cm,mount_max_cm,mount_step_cm,azimuth,withdrawal_cm,arc_cm,release_cm,pre_gap_cm,max_rise_cm,projected_cm,center_x,center_y,center_z,retarget_slip_cm,lateral,sole_min_cm,sole_min_at,sole_hit_cm,sole_max_cm\n");
    const bool Study=FParse::Param(FCommandLine::Get(),TEXT("NightBlows"));
    const bool AuditTool=FParse::Param(FCommandLine::Get(),TEXT("NightArcClearance"));
    FString Trace=TEXT("skin,hz,depth,stroke,azimuth,elevation,lateral,tick,phase,bell_cm,bell_bone,shaft_cm,shaft_bone,wrap_cm,trim_cm,trim_bone,collar_cm,collar_bone,vertices,every\n");
    FString Inspect=TEXT("skin,hz,depth,stroke,phase,hand_x,hand_y,hand_z,tip_x,tip_y,tip_z,travel,wall_gap,com_x,com_y,yaw,joint_delta,name,azimuth,sole_cm,floor_cm\n");
    const bool Angles=FParse::Param(FCommandLine::Get(),TEXT("NightAngles"));
    // The swing can also be aimed at a floor or graded ramp. Here depth
    // measures horizontal reach and the angle is the uphill grade.
    const bool Floor=FParse::Param(FCommandLine::Get(),TEXT("NightFloorBlows"));
    float Elevation=0.f;
    if(!Floor && FParse::Value(FCommandLine::Get(),TEXT("NightElevation="),Elevation))
    {
        Elevation=FMath::Clamp(Elevation,-55.f,55.f);
        UE_LOG(LogTemp,Display,TEXT("Night wall elevation %.3f degrees"),Elevation);
    }
    float Lateral=0.f;
    FParse::Value(FCommandLine::Get(),TEXT("NightLateral="),Lateral);
    const bool InRange=FParse::Param(FCommandLine::Get(),TEXT("NightInReach"));
    FNightGround Platform;
    const bool FollowGrade=FParse::Param(FCommandLine::Get(),TEXT("NightRamp"));
    const bool Loaded=FollowGrade || FParse::Param(FCommandLine::Get(),TEXT("NightLoaded"));
    TArray<float> Bearings=Floor?TArray<float>{-24.f,-12.f,0.f,12.f,24.f}:Angles?TArray<float>{-58.f,-34.f,-15.f,0.f,15.f,34.f,58.f}:TArray<float>{0.f};
    TArray<float> Distances=Floor?TArray<float>{22.f,36.f,55.f,72.f,96.f,118.f,146.f}:
        TArray<float>{0.f,25.f,30.f,35.f,38.f,44.f,52.f,58.f,65.f,90.f,110.f,132.f,155.f,180.f,201.f};
    float One=0.f;
    if(FParse::Value(FCommandLine::Get(),TEXT("NightDistance="),One))Distances={One};
    if(FParse::Value(FCommandLine::Get(),TEXT("NightBearing="),One))Bearings={One};
    auto* Wardrobe=World->GetSubsystem<UWardrobe>();
    int Rows=0;
    for(const auto& Key:Keys)
    {
        auto Actor=Wardrobe->Load(Key);
        if(!Actor || Actor->Swing.Takes.IsEmpty()){Good=false;continue;}
        const auto& Linkage=Actor->Harness;
        const int Sockets=Actor->IsRay() || Linkage.Paired()?2:Actor->IsHound() || Actor->IsCrawler() || Actor->SideMount()?1:0;
        for(int End=0;End<Sockets;++End)if(!Linkage.Paired() && !Actor->Surface.Vertices.IsValidIndex(Linkage.Pin[End]))
        {
            UE_LOG(LogTemp,Error,TEXT("Missing surface socket %d on %s"),End,*Key);
            Good=false;
        }
        TArray<FTransform> Space;
        if(Sockets)Space.SetNum(Actor->Parents.Num());
        for(float Hz:Rates)for(float Depth:Distances)
        for(float Azimuth:Bearings)
        for(int Blow=0;Blow<Actor->Swing.Takes.Num();++Blow)
        {
            if(!Floor && (Depth==0.f || Depth>132.f) && Azimuth!=0.f)continue;
            const FVector3f Normal=Floor?-FVector3f::UpVector.RotateAngleAxis(-Azimuth,FVector3f::RightVector):
                FVector3f::ForwardVector.RotateAngleAxis(Azimuth,FVector3f::UpVector);
            const FVector3f StrikePoint=Floor?FVector3f(Depth,Lateral,Depth*FMath::Tan(FMath::DegreesToRadians(Azimuth))):
                FVector3f(Depth/Normal.X,0.f,136.f+Depth/Normal.X*FMath::Tan(FMath::DegreesToRadians(Elevation)));
            Platform.UsePlatform(FollowGrade && Floor?-Normal:FVector3f::UpVector);
            float Sole=0.f,LowSole=BIG_NUMBER,HighSole=-BIG_NUMBER,SoleAt=-1.f,WeightAt=0.f;
            const FVector3f Aim=StrikePoint-FVector3f(0.f,0.f,136.f);
            if((Floor || Angles) && InRange && (Aim.SizeSquared()>204.f*204.f || (StrikePoint.Z<0.f && !Floor)))continue;
            const float Plane=Floor?0.f:Depth;
            TArray<FVector3f,TInlineAllocator<48>> Lift;
            FVector3f Impact(0.f);
            float Arc=0.f,Release=0.f,Withdraw=0.f,PrepGap=-10000.f,Rise=0.f;
            FNightAnimator Reader;
            Reader.Reset(*Actor);
            FNightFrame Frame,Old;
            FVector3f Earlier(0.f);
            float Closest=10000.f,When=-1.f,Timed=10000.f,AtImpact=10000.f,ShiftMin=0.f,ShiftMax=0.f;
            FName PeakBone;
            double ShortLink=Sockets?BIG_NUMBER:0.,LongLink=0.,Change=0.;
            double Last[2]={-1.,-1.};
            float Distance=0.f,Peak=-1.f,Angle=0.f,Joint=-1.f,Ground=10000.f,Late=10000.f;
            const float Dt=1.f/Hz;
            auto Bound=[](FVector3f N){return 20.8f*FMath::Abs(N.X)+12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z);};
            for(int K=-FMath::CeilToInt(Hz*.31f);K<=FMath::CeilToInt(Hz*.84f);++K)
            {
                FNightDrive Input;
                const float T=K*Dt/FNightSwing::Seconds;
                if(Loaded){Input.Ground=&Platform;Input.Floor=Platform.Normal();}
                Input.Gun=0;
                Input.Mallet=true;
                Input.Swing=T<0.f || T>=1.f?-1.f:T;
                Input.Stroke=Blow;
                if(Depth>0.f)
                {
                    Input.ToolDepth=Plane;
                    Input.ToolNormal=Normal;
                    Input.ToolPoint=StrikePoint;
                    Input.AimPitch=Floor?Aim.Rotation().Pitch:Elevation;
                }
                int Visual=Reader.Evaluate(*Actor,Input,Dt,Frame);
                if(Visual!=FNightSwing::VisualId)Good=false;
                const float Shift=Frame.Mechanism.X;
                const FVector3f Tip=Frame.Prop+Frame.PropRotation.GetAxisZ()*((65.f+Shift)*Frame.PropScale);
                if(Tip.ContainsNaN() || Frame.Root.ContainsNaN()){Good=false;break;}
                const float Gap=Plane-(Tip|Normal)-Frame.PropScale*Bound(Frame.PropRotation.UnrotateVector(Normal));
                if(T>=0)
                {
                    if(AuditTool && T<=1.f)
                    {
                        Trace+=FString::Printf(TEXT("%s,%.0f,%.0f,%d,%.0f,%.0f,%.0f,%d,%.4f"),
                            *Key,Hz,Depth,Blow,Azimuth,Elevation,Lateral,K,T);
                        Reader.ProbeTool(*Actor,Frame,Trace);
                    }
                    if(Loaded)Sole=Reader.MeasureStance(*Actor,Platform,Frame);
                    if(Sole<LowSole){LowSole=Sole;SoleAt=T;}
                    HighSole=FMath::Max(Sole,HighSole);
                    if(T>.065f && T<.345f)
                    {
                        Lift.Add(Tip);
                        PrepGap=FMath::Max(Gap,PrepGap);
                    }
                    if(T>=.58f && T<=.87f)Release=FMath::Max(Release,(Impact-Tip).Size());
                    ShiftMin=FMath::Min(ShiftMin,Shift);
                    ShiftMax=FMath::Max(ShiftMax,Shift);
                    const float Step=(Tip-Earlier).Size();
                    if(Step>Distance){Distance=Step;Peak=T;}
                    float Largest=0;
                    FName Link;
                    for(int J=0;J<Frame.Rotations.Num();++J)
                    {
                        const float Degrees=FMath::RadiansToDegrees(Old.Rotations[J].AngularDistance(Frame.Rotations[J]));
                        if(Degrees>Largest){Link=Actor->Names[J];Largest=Degrees;}
                        if(Degrees>Angle){Angle=Degrees;Joint=T;PeakBone=Actor->Names[J];}
                    }
                    if(Sockets)
                    {
                        for(int I=0;I<Space.Num();++I)
                        {
                            const int Parent=Actor->Parents[I];
                            const FTransform Bone(FQuat(Frame.Rotations[I]),
                                FVector(Parent<0?Frame.Root:Actor->Rest[I]-Actor->Rest[Parent]));
                            Space[I]=Parent<0?Bone:Bone*Space[Parent];
                        }
                        const FTransform Tool(FQuat(Frame.PropRotation),FVector(Frame.Prop),FVector(Frame.PropScale));
                        for(int End=0;End<Sockets;++End)
                        {
                            const FVector Surface=Linkage.Contact(*Actor,Space,End);
                            const FVector Swivel=Tool.TransformPosition(Actor->IsRay()?FVector(0.,End?1.9:-1.9,2.4):
                                FVector(0.,0.,2.05));
                            const double Length=(Surface-Swivel).Size();
                            if(!FMath::IsFinite(Length))Good=false;
                            ShortLink=FMath::Min(ShortLink,Length);
                            LongLink=FMath::Max(LongLink,Length);
                            if(Last[End]>=0.)Change=FMath::Max(Change,FMath::Abs(Length-Last[End]));
                            Last[End]=Length;
                        }
                    }
                    if(Study)
                        Inspect+=FString::Printf(TEXT("%s,%.0f,%.0f,%d,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.2f,%s,%.0f,%.3f,%.3f\n"),
                            *Key,Hz,Depth,Blow,T,Frame.Prop.X,Frame.Prop.Y,Frame.Prop.Z,Tip.X,Tip.Y,Tip.Z,
                            Shift,Gap,Frame.Root.X,Frame.Root.Y,Frame.Rotations[0].Rotator().Yaw,Largest,*Link.ToString(),Azimuth,Sole,Tip.Z-Frame.PropScale*Bound(Frame.PropRotation.UnrotateVector(FVector3f::UpVector)));
                    if(T>.2f && T<.8f && Gap<Closest){Closest=Gap;When=T;}
                    if(T>=.62f)Late=FMath::Min(Late,Gap);
                    if(T>=FNightSwing::Impact && AtImpact==10000.f)
                    {
                        AtImpact=Gap;
                        Impact=Tip;
                        WeightAt=Sole;
                        for(auto& Start:Lift)
                        {
                            Withdraw=FMath::Max(Withdraw,(Impact-Start)|Normal);
                            Arc=FMath::Max(Arc,(Impact-Start).Size());
                            Rise=FMath::Max(Rise,Start.Z-Impact.Z);
                        }
                    }
                    if(FMath::Abs(T-FNightSwing::Impact)<.071f)Timed=FMath::Min(Timed,Gap);
                    Ground=FMath::Min(Ground,Tip.Z-Frame.PropScale*Bound(Frame.PropRotation.UnrotateVector(FVector3f::UpVector)));
                }
                Old=Frame;
                Earlier=Tip;
            }
            CSV+=FString::Printf(TEXT("%s,%.0f,%.0f,%d,%.3f,%.4f,%.3f,%.3f,%.2f,%.2f,%.2f,%.4f,%.1f,%.4f,%.3f,%.3f,%s,%d,%.3f,%.3f,%.3f,%.0f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%.1f,%.3f,%.4f,%.3f,%.3f\n"),
                *Key,Hz,Depth,Blow,Closest,When,Timed,AtImpact,ShiftMin,ShiftMax,Distance,Peak,Angle,Joint,Ground,Late,*PeakBone.ToString(),Sockets,ShortLink,LongLink,Change,Azimuth,Withdraw,Arc,Release,PrepGap,Rise,
                FVector3f::VectorPlaneProject(Impact-StrikePoint,Normal).Size(),Impact.X,Impact.Y,Impact.Z,Reader.HammerSlip,Lateral,LowSole,SoleAt,WeightAt,HighSole);
            ++Rows;
            if(Closest==10000.f || AtImpact==10000.f || ShiftMin<-14.01f || ShiftMax>289.01f || Angle>165.f)Good=false;
        }
    }
    if(AuditTool && !FFileHelper::SaveStringToFile(Trace,*(FPaths::ProjectSavedDir()/(Report+TEXT("-tool.csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    if(Study)FFileHelper::SaveStringToFile(Inspect,*(FPaths::ProjectSavedDir()/(Report+TEXT("-blows.csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Night hammer checks %d rigs %d animated tests"),Keys.Num(),Rows);
    return FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Good;
}

#endif
