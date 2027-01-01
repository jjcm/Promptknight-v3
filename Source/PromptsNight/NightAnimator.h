#pragma once

#include "CoreMinimal.h"
#include "Wardrobe.h"
#include "NightMalletArc.h"

/** Only gameplay state crosses the network. Each client samples its own copy of
 *  the measured motion bank and makes the final ground and handle corrections. */
struct FNightDrive
{
    const struct FNightGround* Ground=nullptr; // borrowed during this evaluation
    FVector3f Velocity=FVector3f::ZeroVector; // cm/s in the character's facing frame
    // Actual horizontal displacement since the previous displayed pose,
    // expressed in this frame's orientation. Rehearsal drives use velocity.
    TOptional<FVector3f> Displacement;
    FVector3f Floor=FVector3f::UpVector;
    float FloorDistance=1000.f; // supporting surface below the mesh during flight, cm
    float AimPitch=0, AimYaw=0, YawSpeed=0;
    int Gun=-1;
    int Utility=INDEX_NONE;
    bool ReleasedUtility=false;
    bool Mallet=false;
    // The plane of the currently targeted solid in performer space.
    // Never authorizes damage or moves the character capsule.
    FVector3f ToolNormal=FVector3f::ZeroVector;
    float ToolDepth=0;
    TOptional<FVector3f> ToolPoint; // actual surface point under the reticle
    float Swing=-1.f;
    int Stroke=0;
    bool Aiming=false, Crouching=false, Airborne=false, Gliding=false;
    bool Knocked=false; // recoverable, unlike the terminal Motion Lab preview
    float ShotAge=10, HitAge=10, Reload=-1, Swap=-1, Heal=-1;
    float Down=-1, Win=-1;
    float Skid=-1,Climb=-1,Wheel=0,Throttle=0,SeatScale=1;
    bool Seated=false,Passenger=false;
    float SeatYaw=0.f;
    // Sign of the direction toward the adjacent seat, zero in the Buggy.
    int8 Inboard=0;
    // Direction of the other row, zero for a single row of seats.
    int8 Bench=0;
    FVector3f Ledge=FVector3f::ZeroVector; // edge relative to the animated origin
    FVector3f Approach=FVector3f::ForwardVector;
    float Wall=0.f; // nearby face while running or jumping toward a catch

    // Slots 0..7 are lab routines, 8..12 are stress and contact trials.
    static constexpr int MalletPractice=13;
    static constexpr int MalletTargets=7;
    static const TCHAR* MalletLabel(int Index);
    static constexpr float MalletLead=.23f;
    static constexpr float MalletStep=.928f;
    // Shared with the scrub controls so contact always shows the gameplay impact pose.
    static constexpr float MalletMark(int Index)
    {
        constexpr float Hit=FNightSwing::Impact*FNightSwing::Seconds;
        constexpr float Offset[]={.19f,Hit,.64f,MalletStep+.19f,MalletStep+Hit,MalletStep+.64f,3*MalletStep+Hit};
        return MalletLead+Offset[Index>=0 && Index<7?Index:0];
    }
    static FNightDrive Rehearsal(float At,int Gun,int Profile=0);
};

struct FNightAnimator
{
    void Reset(const FNightRig& Rig);
    int Evaluate(const FNightRig& Rig,const FNightDrive& Driver,float Delta,FNightFrame& Result);
    float Phase() const { return Cycle; }
    float WeightOnFoot(int Index) const { return Index>=0 && Index<NightMaxFeet ? Load[Index] : 0.f; }
    float GripError() const { return GripResidual; }
    float SupportRelease() const { return FreeHand; }
    float FaceGap() const { return Clearance; }
    static float GunHeadGap(const FNightRig& Rig,const FNightFrame& Out,int Gun,FVector3f Center,FQuat4f Facing);
    static float PropGap(const FNightRig& Rig,const FNightFrame& Out,int Gun,FVector3f Normal);
    float Stride() const { return CycleCm; }
    float ContactShift(int J) const { return Plants[J].Correction.Size2D(); }
#if !UE_BUILD_SHIPPING
    float SupportEstimate=0,HammerSlip=0,HammerPlant=0;
    float KneeShift() const { return WeightShift; }
    void ProbeTool(const FNightRig& Rig,const FNightFrame& Frame,FString& Line);
    float MeasureStance(const FNightRig& Rig,const FNightGround& Ground,const FNightFrame& Frame);
#endif
    float GroundAdjustment() const { return PelvisAdjust; }
    float ThighTest() const { return LegRoom; }
    FVector4f StockTest() const {return FVector4f(PadRequest,ShoulderPad,CuffAngle,PadTravel);}
    FVector4f SleeveTest() const {return EaseArm;}
    float RailTest() const {return OnRail;}

private:
    friend struct FNightSeatFit;
    using Point=FVector3f;
    using Quat=FQuat4f;
    struct FPlant
    {
        Point Last=Point::ZeroVector;
        Point Travel[3]={Point::ZeroVector,Point::ZeroVector,Point::ZeroVector};
        Point Spin[3]={Point::ZeroVector,Point::ZeroVector,Point::ZeroVector};
        Quat Contact=Quat::Identity;
        Point Displayed=Point::ZeroVector;
        Quat DisplayedRoll=Quat::Identity;
        float DisplayedLoad=0,LastLoad=0;
        Point Correction=Point::ZeroVector;
        Point TerrainUp=Point::UpVector;
        float TerrainZ=0;
        bool HasGround=false;
        bool HasSample=false;
    };
    struct FArm
    {
        int Clavicle=-1,Shoulder=-1,Elbow=-1,Wrist=-1,Palm=-1;
        int Links[10]={};
        // Roll at the first grip link, before distributing it upstream.
        Quat LastGrip=Quat::Identity;
        float TwistPhase=-1.f,TwistLag=0.f;
        int TwistStroke=-1;
        bool Bent=false;
        Point Curve[5]={};
        TArray<int> Digits;
        Point Knuckles=Point::ZeroVector;
        TArray<Quat> ShelfFingers;
        void PreparePalm(const FNightRig& Rig,float Side);
        int Sleeve[2]={-1,-1};
        Point Along=Point::ForwardVector;
        float Roll[2]={};
        Point Middle[2]={Point::ForwardVector,Point::ForwardVector};
        void Pronation(FNightFrame& Frame) const;
        TArray<Quat> Depart;
        TArray<Quat> FingerHold[5];
        Point Seat[5]={};
        Quat Contact[5]={Quat::Identity,Quat::Identity,Quat::Identity,Quat::Identity,Quat::Identity};
        bool Calibrated[5]={};
        bool WideCuff=false;
        bool IsBound=false;
    };
    struct FRigSpace
    {
        TArray<Point> P;
        TArray<Quat> Q;
        void From(const FNightRig& Rig,const FNightFrame& Frame);
        void Child(const FNightRig& Rig,int Joint,const FNightFrame& Frame);
        void PointJoint(const FNightRig& Rig,int Joint,Quat Absolute,FNightFrame& Frame);
        void AimJoint(const FNightRig& Rig,int Joint,int Next,Point Target,FNightFrame& Frame);
        void TwoBones(const FNightRig& Rig,int Start,int Bend,int End,Point Goal,Point BendDir,FNightFrame& Frame);
    };

    FNightDrive LastInput;
    void StuntPose(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Frame,float Dt);
    void ShapeCoils(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Frame,float Dt);
    Quat CoilPose[2][9]{};
    bool HasCoilPose=false,CoilSeated=false;
    FNightFrame TakePose;
    FRigSpace StuntSpace,EdgePose;
    Point LastLip=Point::ZeroVector;
    bool HasLip=false;
    float WheelTime=0;
    TArray<uint8> LandingLinks;
    // Per-joint membership for the grip patch and for a complete spread hand.
    struct FPadPart {uint8 Hand=0;int8 Digit=-1;};
    TArray<FPadPart> Pads;
    TBitArray<> TestedSurface;
    TBitArray<>& ClearSurfaceMask(int Num)
    {
        if(TestedSurface.Num()!=Num)TestedSurface.Init(false,Num);
        else if(Num)TestedSurface.SetRange(0,Num,false);
        return TestedSurface;
    }
    TArray<int> LandingSites[2];
    TArray<int> Shins;
    Point LastEdgeOffset=Point::ZeroVector;
    bool OnEdge=false;
    FNightFrame HammerFrame,ImpactFrame,ImpactBody;
    FRigSpace StrikeSpace;
    float HammerBlend=0.f,HammerContact=FNightSwing::Impact,HammerThrow=0.f,HammerDepth=0.f,HammerLift=0.f,HammerFold=0.f;
    float HammerGuard=0.f,GuardGoal=0.f,GuardRange=0.f,GuardSide=1.f;
    void WheelHands(const FNightRig& Rig,FNightFrame& Out,Point Normal,float Piston,
                    Point Relief,float Dt,bool InAir);
    Point LookAhead(const FNightRig& Rig,const FNightDrive& D,const FNightFrame& Out,int Visual,float Phase);
    bool PreviewMount=false;
    Point Plan[6]={Point::ZeroVector,Point::ZeroVector,Point::ZeroVector,
                   Point::ZeroVector,Point::ZeroVector,Point::ZeroVector};
    Point PlanNormal=Point::ZeroVector;
    TOptional<Point> ImpactRoute;
    int32 PlanStroke=-1;
    float PlannedAt=0.f,PlanDepth=0.f;
    float HandTurn=0.f;
    Point Chin=Point::ZeroVector,MountOffset=Point::ZeroVector;
    float WeightShift=0.f,WallLean=0.f;
    FVector3f LastWallDelta=FVector3f::ZeroVector;
    float LastWallPhase=0.f;
    void PressBlow(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Dt,int Visual);
    float KneeTurn[2]={};
    void GuardKnees(const FNightRig& Rig,FNightFrame& Out,float Dt,bool Armed);
    void OpenCoils(const FNightRig& Rig,FNightFrame& Out,float Piston);
    void TuckChin(const FNightRig& Rig,FNightFrame& Out,float Piston,float Dt);
    Point GuardAxis=Point::ZeroVector;
    float ContactSide=0.f;
    TOptional<FQuat4f> ReleaseChest;
    TOptional<float> ReleaseYaw;
    NightMalletAim::FArc HammerArc;
    FQuat4f HammerAim=FQuat4f::Identity,HammerSet=FQuat4f::Identity,HammerOrientation=FQuat4f::Identity;
    Point HammerEnd=Point::ZeroVector;
    float HammerReach=0.f;
    int HammerStroke=-1;
    bool HammerRebound=false;
    void SettleWrap(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float VisibleStep,float Phase);
    Point WallDraw=Point::ZeroVector,WallPlan=Point::ZeroVector;
    float WallTwist=0.f;
    void SightBlow(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Phase,float Dt,float Piston);
    int MalletPose(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out,int Visual,float& SupportStep);
    Point FloorStep=Point::ZeroVector;
    void SupportBody(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Elapsed);
    int Advance(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out,float SupportStep=-1.f);
    FArm Arms[2];
    int Head=-1,Neck=-1,Chest=-1,Waist=-1;
    FRigSpace Body,Hold;
    FNightFrame Mix,Base,Layer,Temp;
    float Cycle=0,Clock=0,CycleCm=0,Move=0,Crouch=0,CrouchIntent=0,Aim=0,Elevate=0,Twist=0;
    float Arrival=0,FlightMix=0,ElevationRate=0,TwistRate=0;
    float Air=0,Loft=0,Touchdown=10,Start=10,Stop=10,Turn=10,GripResidual=0;
    void RestHead(const FNightRig& Rig,FNightFrame& Frame,float Amount);
    float KnockTime=0,KnockBlend=0,CrawlWeight=0;
    TArray<Quat> KnockPrevious;
    float Load[NightMaxFeet]={},Clearance=99,FlightZ=0,Glide=0;
    FPlant Plants[NightMaxFeet];
    Point Lengthen[NightMaxFeet]={};
    Point ReachShift=Point::ZeroVector;
    float PelvisAdjust=0, Hover=0, BellyOffset=0, ThrustBlend=0;
    float PivotPhase=0,PivotWeight=0,PivotRate=0,PivotTail=10.f;
    float PivotAngle[NightMaxFeet]={};
    Point StrandBend[8][3]={};
    void Bends(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Dt);
    Point FloorUp=Point::UpVector;
    Point Travel=Point::ZeroVector;
    int Shown=-1,PreviousGun=-1,EnvelopeGun=-1,IncomingGrip=-1;
    float Reseat=1.f;
    Quat LeadShoulder=Quat::Identity;
    Quat TrailShoulder=Quat::Identity,NextTrail=Quat::Identity;
    bool HasLead=false;
    float Envelope=0.f,MotionStep=0;
    FNightFrame SmoothedHold,Interrupted;
    FNightFrame Previous;
    FRigSpace Departing,Arriving;
    // The last foot sample changes every step. Preserve the outgoing
    // arm pose for the entire draw, including intermediate substeps.
    FRigSpace Footing;
    void Bridge(const FNightRig& Rig,FNightFrame& Out,float Alpha,bool Cross);
    TArray<Quat> Handoff,TransferTarget;
    TArray<int> UpperJoints,Locks;
    TArray<int> Fringe,Collar;
    TArray<Point> Fabric;
    float Deflect=0;
    bool BroadHair=false;
    void FitCollar(const FNightRig& Rig);
    void Comb(const FNightRig& Rig,FNightFrame& Out,float Dt);
    float HandoffTime=1.f,HandoffArc=0.f;
    float FreeHand=0,HealMix=0,HealCursor=0;
    float FollowRelease=0,RecoveryTime=1.f;
    Point ReloadShift=Point::ZeroVector;
    bool FollowingReload=false,Exchanging=false;
    int ReloadGun=-1;
    float ReloadPhase=-1.f;
    FVector4f EaseArm=FVector4f(0,0,0,0),NextEaseArm=FVector4f(0,0,0,0);
    float ShoulderPad=0,NextPad=0,CuffAngle=0,NextAngle=0;
    float LegRoom=0,NextRoom=0;
    float SupportArc=0,NextSupportArc=0;
    Quat UnbracedLead=Quat::Identity;
    float CarryRail=0;
    float PadRequest=0,PadTravel=0,OnRail=0;
    FVector2f OutgoingParts=FVector2f::ZeroVector;
    int Outgoing=-1;
    float OutgoingSize=1;
    Quat OutgoingAim=Quat::Identity;
    Point OutgoingMount=Point::ZeroVector;
    bool WasHolding=false;
    void SetSleeve(const FArm& A,FNightFrame& Out,float Dt,float Duration) const;
    int Equip(const FNightRig& Rig,FNightFrame& Out,float Dt);
    bool FilterGrip=false;
    bool First=true,Flying=false,WasMoving=false;

    void LowerBody(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out);
    void Settle(const FNightRig& Rig,FNightFrame& Out,int J,int Root,int Bend,int Ankle,
                Point Up,float Plane,float GroundFactor,float Dt);
    void Contacts(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out);
    void UpperBody(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out);
    float HeadGap(const FNightRig& Rig,const FNightFrame& Out,int Gun) const;
    Point ClearFace(const FNightRig& Rig,const FNightFrame& Out,int Gun,float Margin,float Softness=1.f) const;
    void WrapSleeve(const FNightRig& Rig,FNightFrame& Out,float Release);
    void Hands(const FNightRig& Rig,FNightFrame& Out,Quat AimRotation,float Release,int Gun);
    void Coils(const FNightRig& Rig,FNightFrame& Out,Quat AimRotation,float Release,int Gun,float SkidPhase);
};
