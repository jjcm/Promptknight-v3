#include "NightChecks.h"
#include "NightSeatProbe.h"

#if !UE_BUILD_SHIPPING
#include "NightTraversal.h"
#include "NightLinkTrace.h"
#include "NightTravelLab.h"
#include "NightSlide.h"
#include "NightSkinTrace.h"
#include "NightAnimator.h"
#include "NightSupport.h"
#include "NightGround.h"
#include "NightCabin.h"
#include "Wardrobe.h"
#include "Misc/FileHelper.h"

// Interrupt a run on the stride before the catch. The reference performer
// takes identical steps on clear ground. Isolating the difference removes
// motion from the run cycle, weapon blend, camera turn and touchdown.
static bool BackAway(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates)
{
    using P=FVector3f;
    FString Rows=TEXT("skin,hz,case,item,setback,peak_speed,drift,prop_error,remaining,clear_ms\n");
    int Pairs=0,Faults=0,Loaded=0;
    FNightGround Floor;
    Floor.UsePlatform();
    for(const auto& Key:Keys)
    {
        auto Rig=World->GetSubsystem<UWardrobe>()->Load(Key);
        if(!Rig)return false;
        if(!Rig->IsHuman())continue;
        for(float Hz:Rates)for(int Task=0;Task<7;++Task)
        {
            const float Dt=1.f/Hz;
            const int Item=Task==1?3:Task==2 || Task==4?5:Task==3?2:Task==5?1:0;
            FNightAnimator Motion,Control;
            Motion.Reset(*Rig);
            Control.Reset(*Rig);
            FNightFrame Pose,Free;
            P Was=P::ZeroVector;
            float Start=0,Peak=0,OffAxis=0,PropError=0,Clear=0;
            for(int I=-FMath::CeilToInt(.35f*Hz);I<=FMath::CeilToInt(.29f*Hz);++I)
            {
                FNightDrive D;
                D.Ground=&Floor;
                D.Mallet=Item==5;
                D.Gun=D.Mallet?0:Item;
                D.Velocity=I<=0?P(690,0,0):P::ZeroVector;
                if(I>0)
                {
                    if(Task==1)D.YawSpeed=I*Dt<.21f?370.f:0.f;
                    if(Task==3)D.Aiming=true;
                    if(Task==4)D.Swing=I*Dt/FNightSwing::Seconds;
                    if(Task==6)D.Crouching=true;
                    if(Task==5)D.ShotAge=.01f;
                }
                Control.Evaluate(*Rig,D,Dt,Free);
                if(I<=0)D.Wall=38.4f-I*Dt*690.f;
                Motion.Evaluate(*Rig,D,Dt,Pose);
                const P Difference=Pose.Root-Free.Root;
                if(I==0)
                {
                    Start=Difference.Size();
                    if(Start>.1f)++Loaded;
                }
                if(I>=0)
                {
                    if(I>0)
                    {
                        const FQuat4f Turn(P::UpVector,FMath::DegreesToRadians(-D.YawSpeed*Dt));
                        const P Previous=Turn.RotateVector(Was);
                        const float Speed=(Difference-Previous).Size()*Hz;
                        Peak=FMath::Max(Peak,Speed);
                        const P Dir=Previous.GetSafeNormal();
                        OffAxis=FMath::Max(OffAxis,(Difference-Dir*FMath::Max(0.f,Difference|Dir)).Size());
                        if(Difference.Size()>Was.Size()+.01f || (D.Swing>.32f && Difference.Size()>.01f))++Faults;
                        if(Was.Size()>.01f && Difference.Size()<=.01f)Clear=I*Dt*1000.f;
                    }
                    PropError=FMath::Max(PropError,(Pose.Prop-Free.Prop-Difference).Size());
                    Was=Difference;
                }
            }
            Rows.Appendf(TEXT("%s,%.0f,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f\n"),
                *Key,Hz,Task,Item,Start,Peak,OffAxis,PropError,Was.Size(),Clear);
            if(Peak>576.f)++Faults;
            if(OffAxis>.02f || PropError>.02f || Was.Size()>.01f)++Faults;
            ++Pairs;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Wall interruptions %d pairs, %d with setback, %d faults"),Pairs,Loaded,Faults);
    return FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))))
        && Pairs>0 && Loaded>0 && !Faults;
}

// Use the same 4-weight point cloud as the server's hit test. A hand socket
// can be exactly at the requested point while the face is inside the wall.
bool NightChecks::Stunts(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates)
{
    if(!UWardrobe::IsKey(Report) || Keys.IsEmpty())return false;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightBackAway")))return BackAway(World,Keys,Report,Rates);
    using P=FVector3f;
    using Q=FQuat4f;
    FString Rows=TEXT("skin,rig,hz,part,test,frame,t,dx,dz,gapR,gapL,depth,points,inside,bind,face,top,rootz,step,prop,rootx,move,travel,local,bone,padR,padL,zoneR,zoneL\n");
    float Grade=0;
    FParse::Value(FCommandLine::Get(),TEXT("NightSlideSlope="),Grade);
    const bool Hill=Grade>0.f;
    const bool FollowGrade=Hill && FParse::Param(FCommandLine::Get(),TEXT("NightSlideFollow"));
    const bool TrackAim=Hill && FParse::Param(FCommandLine::Get(),TEXT("NightSlideAim"));
    if(Hill)Rows=Rows.LeftChop(1)+TEXT(",age,phase,azimuth,bank,gap,near5,near15,core,lowArms,gunFace,bootL,bootR,angleL,angleR\n");
    const bool Survey=FParse::Param(FCommandLine::Get(),TEXT("NightCabinSurvey"));
    const bool Passenger=Survey && FParse::Param(FCommandLine::Get(),TEXT("NightPassenger"));
    const bool Gunner=Passenger && FParse::Param(FCommandLine::Get(),TEXT("NightArmedRider"));
    FString Aiming=TEXT("skin,frame,weapon,visual,yaw,pitch,reload,shotAge,faceGap,propX,propY,propZ,tipX,tipY,tipZ\n");
    const bool SeatCircuit=Survey && FParse::Param(FCommandLine::Get(),TEXT("NightSeatCircuit"));
    int32 Inboard=0;
    if(Survey)FParse::Value(FCommandLine::Get(),TEXT("NightInboard="),Inboard);
    int32 Bench=0;
    if(Gunner)FParse::Value(FCommandLine::Get(),TEXT("NightBench="),Bench);
    if(FMath::Abs(Inboard)>1 || FMath::Abs(Bench)>1)return false;
    FString Cabin=FNightSeatProbe::Start();
    const bool Detail=FParse::Param(FCommandLine::Get(),TEXT("NightPoseTrace"));
    FString Trace=TEXT("skin,hz,test,frame,t,bone,x,y,z,skin_x,skin_z,depth,rad,move,angle\n");
    int32 StartHeld=0;
    FParse::Value(FCommandLine::Get(),TEXT("NightHeld="),StartHeld);
    if(StartHeld<0 || StartHeld>5 || (Gunner && (StartHeld==5 || !Inboard)))return false;
    const bool Runout=FParse::Param(FCommandLine::Get(),TEXT("NightDeckExit"));
    if(Runout && (Hill || Survey))return false;
    const bool ContactOnly=Runout || FParse::Param(FCommandLine::Get(),TEXT("NightContacts"));
    FString Pads=TEXT("skin,hz,test,frame,t,hand,centerX,centerY,centerZ,nearX,nearY,nearZ,zone,lowX,lowY,lowZ,depth\n");
    const bool CheckHardware=Survey && FParse::Param(FCommandLine::Get(),TEXT("NightSeatHardware"));
    FString Hardware=TEXT("skin,frame,hand,minX,minY,minZ,maxX,maxY,maxZ\n");
    FString Grippers=TEXT("skin,hz,test,frame,t,hand,pin,weight,anchor,contact,first,second,inset\n");
    FString Entry=TEXT("skin,hz,test,frame,t,chest,elbow,wrist,root,offset,reach,brace,travel\n");
    int Samples=0,Faults=0,Missing=0;
    int64 Points=0;
    const bool Study=FParse::Param(FCommandLine::Get(),TEXT("NightSkinTrace"));
    const bool Full=Study || FParse::Param(FCommandLine::Get(),TEXT("NightAllVertices"));
    const bool NeedFilm=FParse::Param(FCommandLine::Get(),TEXT("NightRequireTakes"));
    for(const auto& Key:Keys)
    {
        auto Rig=World->GetSubsystem<UWardrobe>()->Load(Key);
        if(!Rig)return false;
        const auto& R=*Rig;
        if(R.SkidTake.Frames.IsEmpty() || R.SteerTake.Frames.IsEmpty() || R.ClimbTake.Frames.IsEmpty())++Missing;
        const int Pair[2]{NightSupport::GripBone(R,0),NightSupport::GripBone(R,1)};
        // A palm joint can sit several centimetres above the lip (a gauntlet,
        // a turned-up paw). Measure the visible pads against the whole top
        // and against a bounded contact patch, independent of wrist length.
        TArray<int8> Trailing;
        Trailing.Init(-1,R.Rest.Num());
        if(Hill && R.IsOctopus())for(int K=0;K<8;++K)
        {
            const auto& Arm=R.Belly.Free[K];
            if(Arm.Valid)for(int J=2;J<10;++J)Trailing[Arm.Bones[J]]=K;
        }
        TArray<int8> Touch;
        Touch.Init(-1,R.Rest.Num());
        for(int K=0;K<2;++K)
        {
            if(Pair[K]<1)continue;
            int Start=Pair[K];
            if(R.IsHuman() || R.IsHound() || R.IsOctopus())Start=R.Parents[Start];
            if(Start<1)continue;
            Touch[Start]=int8(K);
            for(int J=Start+1;J<Touch.Num();++J)
                if(Touch[R.Parents[J]]==K)Touch[J]=int8(K);
        }
        TArray<P> Position,Previous,Deepest;TArray<Q> Rot,PrevRot;
        TArray<float> Penetration,Radial,Angle,MotionStep;
        if(Detail)
        {
            const int N=R.Rest.Num();
            Deepest.SetNumZeroed(N);Penetration.SetNumZeroed(N);Radial.SetNumZeroed(N);
            Angle.SetNumZeroed(N);MotionStep.SetNumZeroed(N);PrevRot.Init(Q::Identity,N);
        }
        Position.SetNumZeroed(R.Rest.Num());
        Previous.SetNumZeroed(R.Rest.Num());
        Rot.SetNumUninitialized(R.Rest.Num());
        const auto& Cloud=R.Surface.Vertices;
        if(Cloud.IsEmpty())return false;
        const int HeadJoint=R.Bone("head");
        const int Ankle[2]={R.Bone("ankleL"),R.Bone("ankleR")};
        const int Toe[2]={R.Bone("toeL"),R.Bone("toeR")};
        FNightSkinTrace Film;
        if(Study)Film.Start(R);
        const int Stride=Full?1:FMath::Max(1,Cloud.Num()/3400);
        FNightGround Floor;
        Floor.UsePlatform();
        for(float Hz:Rates)
        for(int Test=Survey?9:ContactOnly?6:0;Test<(Hill?6:Runout?9:10);++Test)
        {
            const float Dt=1.f/Hz;
            const bool Slide=Test<6,Seat=Test==9,Grip=!Slide && !Seat;
            const int Rise=Test==6?162:Test==7?230:102;
            FNightTraverseState L;
            L.Start=FVector(-38.4,0,88.-Rise);
            L.Lip=FVector(6,0,0);
            L.Landing=FVector(54,0,90.3);
            constexpr float HoldSeconds=4.f;
            const float Seconds=Slide?(Hill?HoldSeconds:0.f)+UNightMovement::SlideTime:Seat?(SeatCircuit?13.6f:1.7f):.37f+.00147f*Rise+.00062f*92.4f;
            FNightAnimator Motion;
            Motion.Reset(R);
            FNightFrame Pose;
            P LastEdge=P::ZeroVector,LastWorld=P::ZeroVector;
            const int End=FMath::RoundToInt(Seconds*Hz);
            const int Task=Test==7?NightTravelLab::High:Test==8?NightTravelLab::Step:NightTravelLab::Wall;
            const int Start=Runout?FMath::CeilToInt(NightTravelLab::CatchTime()*Hz):FMath::RoundToInt(.46f*Hz);
            const int Last=End+(Runout?FMath::RoundToInt(.43f*Hz):0);
            for(int I=-Start;I<=Last;++I)
            {
                const float StageTime=(I+Start)/Hz;
                const float T=Runout?(StageTime-NightTravelLab::CatchTime())/Seconds:float(I)/End;
                FNightDrive D;
                D.Gun=Slide?FMath::Min(Test,4):0;
                D.Mallet=Test==5;
                D.Ground=&Floor;
                const float Age=T*Seconds;
                float Yaw=0;
                if(Hill)
                {
                    // Face down the slope, check both flanks and look back
                    // upslope. The player keeps moving downhill throughout.
                    Yaw=UE_TWO_PI*FMath::SmoothStep(.5f,HoldSeconds+.35f,Age);
                    const float EaseOut=1.f-FMath::SmoothStep(HoldSeconds+.45f,Seconds,Age);
                    D.Floor=P(Grade*FMath::Cos(Yaw)*EaseOut,Grade*FMath::Sin(Yaw)*EaseOut,1.f).GetSafeNormal();
                    Floor.UsePlatform(D.Floor);
                    if(FollowGrade)
                    {
                        const float Dip=FMath::RadiansToDegrees(FMath::Atan(Grade*FMath::Cos(Yaw)*EaseOut));
                        D.AimPitch=FMath::Min(-6.f,-1.5f-Dip)*FMath::SmoothStep(0.f,.39f,Age);
                    }
                    if(TrackAim && !D.Mallet)
                    {
                        D.Aiming=Age>.15f;
                        D.AimPitch=42.f*FMath::Sin(3.45f*Age);
                        D.AimYaw=33.f*FMath::Sin(4.25f*Age);
                    }
                }
                if(I<0)D.Velocity=P(Seat?0:695,0,0);
                if(Grip && I>=-FMath::RoundToInt(.18f*Hz))
                {
                    D.Airborne=true;
                    D.Velocity=P(695,0,364);
                    D.Ground=nullptr;
                    if(I<0)D.Wall=38.4f-I*Dt*695.f;
                }
                if(I>=0 && !Runout)
                {
                    D.Crouching=Slide || Seat;
                    if(!Slide)D.Gun=-1;
                    if(Grip)
                    {
                        const P Edge=P(L.Lip-L.PositionAt(T,88.))+P(0,0,88.);
                        D.Climb=T;
                        D.Ledge=Edge;
                        D.Velocity=I==0?P(0,0,282):(LastEdge-Edge)/Dt;
                        LastEdge=Edge;
                    }
                    if(Hill)
                    {
                        constexpr float Time=UNightMovement::SlideTime;
                        const float Pause=Time*(1.f-NightSlide::Remaining);
                        const float Used=Age-FMath::Clamp(Age-Pause,0.f,HoldSeconds);
                        const float Phase=(NightSlide::Encode(Used/Time)-1)/62.f;
                        D.Skid=NightSlide::Pose(Phase,Age+Dt,FMath::Min(705.f+Age*244.f,925.f));
                    }
                    else if(Slide)D.Skid=T;
                    if(Seat)
                    {
                        D.Seated=true;
                        D.Inboard=int8(Inboard);
                        D.Bench=int8(Bench);
                        D.Throttle=SeatCircuit?.5f-.5f*FMath::Cos(UE_TWO_PI*2.f*T):.8f*T;
                        D.Wheel=Passenger?0.f:SeatCircuit?FMath::Clamp(FMath::Sin(UE_TWO_PI*6.f*T)*1.19f,-1.f,1.f):FMath::Sin(T*6.28f);
                        D.Ground=nullptr;
                    }
                }
                // Follow the fitting room clock through the first grounded
                // steps. The regular contact sweep stops on the last frame
                // of the pull and cannot see the transition back to the gun.
                P Deck=P::ZeroVector;
                if(Runout)
                {
                    const auto Scene=NightTravelLab::At(Task,StageTime,0);
                    D=Scene.Pose;
                    if(!D.Airborne)D.Ground=&Floor;
                    Deck=P(FVector(6,0,NightTravelLab::Deck(Task))-Scene.Feet);
                }
                if(Grip && I<0)
                {
                    D.Mallet=StartHeld==5;
                    D.Gun=D.Mallet?0:StartHeld;
                }
                if(Gunner)
                {
                    // Both shoulders, two complete turns including the yaw seam,
                    // recoil and a reload. Keep the normal seated entry blend.
                    D.Gun=StartHeld;
                    if(I>=0)
                    {
                        D.Passenger=true;
                        D.Aiming=true;
                        D.SeatYaw=FRotator3f::NormalizeAxis(-Inboard*720.f*T);
                        D.AimPitch=41.f*FMath::Sin(UE_TWO_PI*5.f*T);
                        const float Magazine=FMath::Fmod(Age,6.8f);
                        if(Magazine>4.8f)D.Reload=(Magazine-4.8f)*.5f;
                        else D.ShotAge=FMath::Fmod(Magazine,.52f);
                    }
                }
                const int Drawn=Motion.Evaluate(R,D,Dt,Pose);
                if(Detail && Grip && R.IsHuman() && T<=.42f && (Runout || D.Wall>0.f || I>=0))
                {
                    const float ActorX=Runout?6.f-Deck.X:I<0?-D.Wall:6.f-D.Ledge.X;
                    const int CC=R.Bone("chest"),EE=R.Bone("elbowL"),WW=R.Bone("wristL");
                    Position[0]=Pose.Root;
                    Rot[0]=Pose.Rotations[0];
                    for(int K=1;K<R.Rest.Num();++K)
                    {
                        const int Parent=R.Parents[K];
                        Position[K]=Position[Parent]+Rot[Parent].RotateVector(R.Rest[K]-R.Rest[Parent]);
                        Rot[K]=(Rot[Parent]*Pose.Rotations[K]).GetNormalized();
                    }
                    const auto Read=[&](int K){return (K>0?Position[K].X:Pose.Root.X)+ActorX;};
                    Entry.Appendf(TEXT("%s,%.0f,%d,%d,%.6f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d\n"),
                        *R.Id,Hz,Test,I,T,Read(CC),Read(EE),Read(WW),Read(0),Pose.Root.X,ActorX,D.Wall,int(Runout));
                }
                if(I<0)continue;
                if(Runout)D.Ledge=Deck;
                ++Samples;
                const auto& Joints=Pose.Rotations;
                if(Joints.Num()!=R.Rest.Num())return false;
                Position[0]=Pose.Root;
                Rot[0]=Joints[0];
                float Step=0,Advance=0,Movement=0,Local=0;
                float AirGap=MAX_flt;
                float Boot[2]={MAX_flt,MAX_flt};
                int Near5=0,Near15=0;
                uint32 Reached=0;
                int Leader=-1;
                const P Path=Grip?D.Ledge:P::ZeroVector;
                const P BodyStep=I?Position[0]-Previous[0]:P::ZeroVector;
                const P Delta=I?Path-LastWorld:P::ZeroVector;
                LastWorld=Path;
                for(int J=0;J<Joints.Num();++J)
                {
                    if(J)
                    {
                        const int Parent=R.Parents[J];
                        Position[J]=Position[Parent]+Rot[Parent].RotateVector(R.Rest[J]-R.Rest[Parent]);
                        Rot[J]=(Rot[Parent]*Joints[J]).GetNormalized();
                    }
                    if(Position[J].ContainsNaN() || !Rot[J].IsNormalized())++Faults;
                    if(I>0)
                    {
                        const P Change=Position[J]-Previous[J];
                        if(Change.Size()>Step){Step=Change.Size();Leader=J;}
                        Advance=FMath::Max(Advance,(Change-Delta).Size());
                        Local=FMath::Max(Local,(Change-BodyStep).Size());
                        if(!J)Movement=(Change-Delta).Size();
                    }
                    if(Detail)
                    {
                        Penetration[J]=-10000.f;
                        MotionStep[J]=I?P::Dist(Previous[J],Position[J]):0;
                        Angle[J]=I?FMath::RadiansToDegrees(PrevRot[J].AngularDistance(Rot[J])):0;
                        PrevRot[J]=Rot[J];
                    }
                    Previous[J]=Position[J];
                }
                if(Study)Film.Begin(Hz,Test,I,T,Path,Position,Rot);
                float Gap[2]{-1,-1};
                for(int K=0;K<2 && !Slide;++K)
                {
                    if(Pair[K]<0)continue;
                    const float S=K?-1.f:1.f;
                    const P Target=Grip?D.Ledge+P(0,S*NightSupport::Span(R),NightSupport::Padding(R)):
                        NightCabin::Grip(K,D.Wheel);
                    Gap[K]=P::Dist(Position[Pair[K]],Target);
                }
                float Pad[2]{1.e9f,1.e9f},Zone[2]{1.e9f,1.e9f};
                P Nearest[2]{},Low[2]{};
                Low[0].Z=Low[1].Z=1.e6f;
                const NightCabin::FRim Handles[2]={{0,D.Wheel},{1,D.Wheel}};
                if((Grip || Seat) && R.Harness.Gripper.Fitted() && FNightGripper::Weight(D)>.005)
                {
                    // The game anchors in component space. Independently
                    // skin the two vertices in float precision, then check
                    // the roots, elbows and visible ends of the hardware.
                    TArray<FTransform,TInlineAllocator<96>> Bones;
                    for(int J=0;J<Position.Num();++J)
                        Bones.Emplace(FQuat(Rot[J]),FVector(Position[J]));
                    const auto& Mount=R.Harness.Gripper;
                    for(int K=0;K<2;++K)
                    {
                        const auto& Skin=Cloud[Mount.Pads[K]];
                        P Point=P::ZeroVector;
                        for(int B=0;B<4;++B)if(Skin.Weight[B])
                        {
                            const int J=Skin.Joint[B];
                            Point+=(Position[J]+Rot[J].RotateVector(Skin.Bind-R.Rest[J]))*(Skin.Weight[B]/255.f);
                        }
                        const auto Arm=FNightGripper::Solve(D,K,Mount.Pad(R,Bones,K));
                        if(CheckHardware && Seat)
                        {
                            const FBox Box=NightLinkTrace::Geometry(Arm,K);
                            if(!Box.IsValid || Box.Min.ContainsNaN() || Box.Max.ContainsNaN())return false;
                            Hardware+=FString::Printf(TEXT("%s,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n"),
                                *Key,I,K,Box.Min.X,Box.Min.Y,Box.Min.Z,Box.Max.X,Box.Max.Y,Box.Max.Z);
                        }
                        const double Attachment=FVector::Distance(Arm.Root,FVector(Point));
                        const FVector Hand=Arm.Grip;
                        // At full reach both retaining bands should wrap
                        // the leather. A hook bears down across the top.
                        double Distance=0;
                        if(Seat)
                        {
                            for(double Offset:{-2.41,2.41})
                            {
                                const P Clamp(Hand+Arm.Up*Offset);
                                const double Miss=FMath::Sqrt(Handles[K].DistanceSquared(Clamp));
                                Distance=FMath::Max(Distance,Miss);
                            }
                        }
                        else
                        {
                            const FVector TouchOffset=Hand-FVector(D.Ledge);
                            Distance=FVector(TouchOffset.X,FMath::Max(0.,FMath::Abs(TouchOffset.Y)-35.),TouchOffset.Z).Size();
                        }
                        auto Segment=[&](FVector A,FVector B)
                        {
                            double WorstPoint=0.;
                            if(Grip)for(int J=0;J<=12;++J)
                            {
                                const FVector FromDeck=FMath::Lerp(A,B,J/12.)-FVector(D.Ledge);
                                WorstPoint=FMath::Max(WorstPoint,FMath::Min(FromDeck.X+6.,-FromDeck.Z));
                            }
                            return WorstPoint;
                        };
                        const double Inset=FMath::Max(Segment(Arm.Root,Arm.Elbow),Segment(Arm.Elbow,Arm.Wrist));
                        const double SpanA=FVector::Distance(Arm.Root,Arm.Elbow);
                        const double SpanB=FVector::Distance(Arm.Elbow,Arm.Wrist);
                        Grippers+=FString::Printf(TEXT("%s,%d,%d,%d,%.5f,%d,%d,%.6f,%.5f,%.5f,%.3f,%.3f,%.3f\n"),
                            *Key,int(Hz),Test,I,T,K,Mount.Pads[K],Arm.Amount,Attachment,Distance,SpanA,SpanB,Inset);
                    }
                }
                const float HalfSpan=NightSupport::Span(R);
                FNightSeatProbe SeatReport(D.Wheel,R.Seat);
                int Seen=0,Inside=0,Worst=-1;
                float Deep=0,Face=0,Top=-10000.f;
                for(int J=0;J<Cloud.Num();J+=Stride)
                {
                    const auto& V=Cloud[J];
                    P A=P::ZeroVector;
                    for(int K=0;K<4;++K)if(V.Weight[K])
                    {
                        const int B=V.Joint[K];
                        A+=(Position[B]+Rot[B].RotateVector(V.Bind-R.Rest[B]))*(V.Weight[K]/255.f);
                    }
                    if(Study)Film.Verify(J,A);
                    if(Survey)SeatReport.Sample(A,V.Joint[0],Touch[V.Joint[0]]>=0,V.Vital>=128);
                    ++Seen;
                    Top=FMath::Max(Top,A.Z);
                    const float Depth=Slide?-(A|D.Floor):Grip?FMath::Min(A.X-D.Ledge.X+6.f,D.Ledge.Z-A.Z):40.f-A.Z;
                    if(Hill)
                    {
                        if(-Depth<AirGap){AirGap=-Depth; Worst=V.Joint[0];}
                        if(R.IsHuman())for(int Side=0;Side<2;++Side)
                            if(V.Joint[0]==Ankle[Side] || V.Joint[0]==Toe[Side])
                                Boot[Side]=FMath::Min(Boot[Side],-Depth);
                        if(Depth>=-15.f)
                        {
                            ++Near15;
                            if(Depth>=-5.f)++Near5;
                            const int Tentacle=Trailing[V.Joint[0]];
                            if(Tentacle>=0)Reached|=1u<<Tentacle;
                        }
                    }
                    if(Depth>1.5f)++Inside;
                    if(Grip || Seat)
                    {
                        const int Hand=Touch[V.Joint[0]];
                        if(Hand>=0)
                        {
                            const P At=Grip?D.Ledge+P(0,Hand?-HalfSpan:HalfSpan,0):NightCabin::Grip(Hand,D.Wheel);
                            const P Offset=A-At;
                            const float TopGap=Grip?FMath::Square(FMath::Min(0.f,Offset.X+6.f))+FMath::Square(Offset.Z):Offset.SizeSquared();
                            const float ZoneGap=Grip?TopGap+FMath::Square(FMath::Max(0.f,Offset.X-17.f))+
                                FMath::Square(FMath::Max(0.f,FMath::Abs(Offset.Y)-15.f)):Handles[Hand].DistanceSquared(A);
                            if(ZoneGap<Zone[Hand])Nearest[Hand]=Offset;
                            if(Grip && Offset.X>=-5.7f && FMath::Abs(Offset.Y)<23.f && Offset.Z<Low[Hand].Z)Low[Hand]=Offset;
                            Pad[Hand]=FMath::Min(Pad[Hand],TopGap);
                            Zone[Hand]=FMath::Min(Zone[Hand],ZoneGap);
                        }
                    }
                    if(V.Vital>=128)Face=FMath::Max(Face,Depth);
                    if(Depth>Deep){Deep=Depth;Worst=V.Joint[0];}
                    if(Detail)
                    {
                        const int B=V.Joint[0];
                        if(Depth>Penetration[B]){Penetration[B]=Depth;Deepest[B]=A;}
                        Radial[B]=FMath::Max(Radial[B],P::Dist(V.Bind,R.Rest[B]));
                    }
                }
                if(Survey)SeatReport.Append(Cabin,R,I,D.Wheel);
                if(Gunner)
                {
                    if(Drawn!=StartHeld || !Pose.PropRotation.IsNormalized() || Pose.Prop.ContainsNaN())
                        ++Faults;
                    const P Barrel=P(World->GetSubsystem<UWardrobe>()->Muzzle(StartHeld));
                    const P Tip=Pose.Prop+Pose.PropRotation.RotateVector(Barrel*Pose.PropScale);
                    const float GapCm=HeadJoint>=0 && !R.Face.IsEmpty()?
                        FNightAnimator::GunHeadGap(R,Pose,StartHeld,Position[HeadJoint],Rot[HeadJoint]):0.f;
                    Aiming.Appendf(TEXT("%s,%d,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n"),
                        *Key,I,StartHeld,Drawn,D.SeatYaw,D.AimPitch,D.Reload,D.ShotAge,GapCm,
                        Pose.Prop.X,Pose.Prop.Y,Pose.Prop.Z,Tip.X,Tip.Y,Tip.Z);
                }
                Points+=Seen;
                if(Detail && (Grip || Seat))for(int B=0;B<Rot.Num();++B)
                {
                    const P J=Position[B]-Path,Spot=Deepest[B]-Path;
                    Trace+=FString::Printf(TEXT("%s,%d,%d,%d,%.4f,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n"),*Key,int(Hz),Test,I,T,
                        *R.Names[B].ToString(),J.X,J.Y,J.Z,Spot.X,Spot.Z,Penetration[B],Radial[B],MotionStep[B],Angle[B]);
                }
                const float FloorGap=Slide && Test<5?Motion.PropGap(R,Pose,D.Gun,D.Floor):0;
                const auto GapCm=[](float Squared){return Squared<1.e9f?FMath::Sqrt(Squared):-1.f;};
                if(Seat)for(int K=0;K<2;++K)if(Zone[K]<1.e9f)
                    Zone[K]=FMath::Square(FMath::Max(0.f,FMath::Sqrt(Zone[K])-float(NightCabin::Leather)));
                if(ContactOnly)for(int K=0;K<2;++K)if(Pair[K]>0)
                {
                    const P A=Position[Pair[K]]-(Grip?D.Ledge+P(0,K?-HalfSpan:HalfSpan,0):NightCabin::Grip(K,D.Wheel));
                    const P B=Nearest[K],C=Low[K];
                    Pads+=FString::Printf(TEXT("%s,%d,%d,%d,%.4f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n"),
                        *Key,int(Hz),Test,I,T,K,A.X,A.Y,A.Z,B.X,B.Y,B.Z,GapCm(Zone[K]),C.X,C.Y,C.Z,Deep);
                }
                Rows+=FString::Printf(TEXT("%s,%s,%d,%s,%d,%d,%.4f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%.2f,%.2f,%.2f,%.2f\n"),
                    *Key,*R.Kind,int(Hz),Slide?TEXT("slide"):Grip?TEXT("climb"):TEXT("steer"),Test,I,T,D.Ledge.X,D.Ledge.Z,Gap[0],Gap[1],
                    Deep,Seen,Inside,Worst<0?TEXT(""):*R.Names[Worst].ToString(),Face,Top,Pose.Root.Z,Step,FloorGap,Pose.Root.X,Movement,Advance,Local,Leader,GapCm(Pad[0]),GapCm(Pad[1]),GapCm(Zone[0]),GapCm(Zone[1]));
                if(Hill)
                {
                    Rows.RemoveAt(Rows.Len()-1,1,EAllowShrinking::No);
                    float SoleTilt[2]={-1.f,-1.f};
                    for(int Side=0;Side<2;++Side)
                    {
                        if(Boot[Side]==MAX_flt)Boot[Side]=-1.f;
                        if(Ankle[Side]>=0)SoleTilt[Side]=FMath::RadiansToDegrees(FMath::Acos(Rot[Ankle[Side]].GetUpVector()|D.Floor));
                    }
                    Rows+=FString::Printf(TEXT(",%.5f,%.5f,%.3f,%.5f,%.3f,%d,%d,%.3f,%d,%.3f,%.3f,%.3f,%.2f,%.2f\n"),
                        Age,D.Skid,FMath::RadiansToDegrees(Yaw),D.Floor.Y,AirGap,Near5,Near15,Pose.Root|D.Floor,
                        int(FMath::CountBits(Reached)),Test<5 && HeadJoint>=0 && !R.Face.IsEmpty()?
                            FNightAnimator::GunHeadGap(R,Pose,Test,Position[HeadJoint],Rot[HeadJoint]):0.f,
                        Boot[0],Boot[1],SoleTilt[0],SoleTilt[1]);
                }
            }
        }
        if(Study && !Film.Save(Report,Key))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Night travel poses %d frames across %d performers, %lld surface samples, %d invalid, %d lack takes"),
           Samples,Keys.Num(),Points,Faults,Missing);
    if(Gunner && !FFileHelper::SaveStringToFile(Aiming,*(FPaths::ProjectSavedDir()/(Report+TEXT("-aim.csv")))))return false;
    if(Survey && !FFileHelper::SaveStringToFile(Cabin,*(FPaths::ProjectSavedDir()/(Report+TEXT("-cabin.csv")))))return false;
    if(CheckHardware && !FFileHelper::SaveStringToFile(Hardware,*(FPaths::ProjectSavedDir()/(Report+TEXT("-hardware.csv")))))return false;
    if(!FFileHelper::SaveStringToFile(Grippers,*(FPaths::ProjectSavedDir()/(Report+TEXT("-grippers.csv")))))return false;
    if(ContactOnly && !FFileHelper::SaveStringToFile(Pads,*(FPaths::ProjectSavedDir()/(Report+TEXT("-pads.csv")))))return false;
    if(Detail && ContactOnly && !FFileHelper::SaveStringToFile(Entry,*(FPaths::ProjectSavedDir()/(Report+TEXT("-entry.csv")))))return false;
    if(Detail && !FFileHelper::SaveStringToFile(Trace,*(FPaths::ProjectSavedDir()/(Report+TEXT("-links.csv")))))return false;
    return FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv")))) && Faults==0 && (!NeedFilm || !Missing);
}
#endif
