#include "NightAnimator.h"
#include "NightSupport.h"
#include "NightSeatAim.h"
#include "NightMalletAim.h"
#include "NightFloorAim.h"
#include "NightWallAim.h"
#include "NightGround.h"
#include "NightSlide.h"
#include "NightTravelLab.h"
#include "NightRules.h"

namespace NightMotion
{
    using P=FVector3f;
    using Q=FQuat4f;
    static float Ease(float A,float B,float T) { return FMath::SmoothStep(A,B,T); }
    static float EaseInOut(float T,float RampIn,float RampOut)
    {
        return Ease(0,RampIn,T)*(1.f-Ease(1.f-RampOut,1.f,T));
    }
    static float Weight(float Dt,float Speed) { return 1.f-FMath::Exp(-Speed*Dt); }
    static Q Pitch(float D) { return Q(P::RightVector,-FMath::DegreesToRadians(D)); }
    static Q Yaw(float D) { return Q(P::UpVector,FMath::DegreesToRadians(D)); }
    static Q Turn(Q A,Q B,float T) { return Q::Slerp(A,B,T); }
    static P Unit(P V,P Fallback=P::ForwardVector) { return V.GetSafeNormal(1.e-6f,Fallback); }
    static float Length(const FNightRig& Rig,int Index)
    {
        return (Rig.Rest[Index]-Rig.Rest[Rig.Parents[Index]]).Size();
    }
    static P Support(int Gun)
    {
        static const P Points[]={P(2.5,-4.2,-3),P(17,-1.7,-.35),P(26,-1.9,1.25),P(30,-1.9,1.25),P(31,-1.9,1.25)};
        return Points[FMath::Clamp(Gun,0,4)];
    }
    static bool Chain(const FNightRig& Rig,int A,int B,int C)
    {
        return A>=0 && B>=0 && C>=0 && Rig.Parents[C]==B && Rig.Parents[B]==A;
    }
}
using namespace NightMotion;

void FNightAnimator::FRigSpace::From(const FNightRig& Rig,const FNightFrame& Frame)
{
    P.SetNumUninitialized(Rig.Parents.Num());
    Q.SetNumUninitialized(Rig.Parents.Num());
    P[0]=Frame.Root;
    Q[0]=Frame.Rotations[0];
    for(int I=1;I<P.Num();++I)Child(Rig,I,Frame);
}
void FNightAnimator::FRigSpace::Child(const FNightRig& Rig,int Joint,const FNightFrame& Frame)
{
    const int Parent=Rig.Parents[Joint];
    P[Joint]=P[Parent]+Q[Parent].RotateVector(Rig.Rest[Joint]-Rig.Rest[Parent]);
    Q[Joint]=(Q[Parent]*Frame.Rotations[Joint]).GetNormalized();
}
void FNightAnimator::FRigSpace::PointJoint(const FNightRig& Rig,int Joint,Quat Absolute,FNightFrame& Frame)
{
    const int Parent=Rig.Parents[Joint];
    Q[Joint]=Absolute.GetNormalized();
    if(Parent>=0)
    {
        P[Joint]=P[Parent]+Q[Parent].RotateVector(Rig.Rest[Joint]-Rig.Rest[Parent]);
        Frame.Rotations[Joint]=(Q[Parent].Inverse()*Q[Joint]).GetNormalized();
    }
    else Frame.Rotations[0]=Q[0];
}
void FNightAnimator::FRigSpace::AimJoint(const FNightRig& Rig,int Joint,int Next,Point Target,FNightFrame& Frame)
{
    const Point Old=Q[Joint].RotateVector(Rig.Rest[Next]-Rig.Rest[Joint]);
    const Quat Delta=Quat::FindBetweenNormals(Unit(Old),Unit(Target-P[Joint]));
    PointJoint(Rig,Joint,Delta*Q[Joint],Frame);
    P[Next]=P[Joint]+Q[Joint].RotateVector(Rig.Rest[Next]-Rig.Rest[Joint]);
}
void FNightAnimator::FRigSpace::TwoBones(const FNightRig& Rig,int Root,int Bend,int End,Point Goal,Point BendDir,FNightFrame& Frame)
{
    const float A=Length(Rig,Bend),B=Length(Rig,End);
    if(FMath::Min(A,B)<.05f)return;
    const Point F=Unit(Goal-P[Root]);
    const float Distance=FMath::Clamp((Goal-P[Root]).Size(),FMath::Abs(A-B)+.03f,A+B-.03f);
    const float Along=(Distance*Distance+A*A-B*B)/FMath::Max(.03f,2.f*Distance);
    const Point Side=Unit(BendDir-F*(F|BendDir),Unit(F^Point::UpVector,Point::RightVector));
    const Point Mid=P[Root]+F*Along+Side*FMath::Sqrt(FMath::Max(0.f,A*A-Along*Along));
    AimJoint(Rig,Root,Bend,Mid,Frame);
    AimJoint(Rig,Bend,End,P[Root]+F*Distance,Frame);
    PointJoint(Rig,End,Q[End],Frame);
}

// The weapon start pose is different on each skin. Derive a relaxed,
// open hand in bind space once, only for complete three-link digits.
// Preserve each segment length and blend on the real knuckle rotations.
void FNightAnimator::FArm::PreparePalm(const FNightRig& Rig,float Side)
{
    if(!IsBound || Digits.Num()!=15)return;
    const Point Centerline=(Rig.Rest[Palm]-Rig.Rest[Wrist]).GetSafeNormal();
    Knuckles=Rig.Rest[Digits[3]]-Rig.Rest[Digits[12]];
    const Point Top=(Knuckles^Centerline).GetSafeNormal()*Side;
    if(Top.IsNearlyZero())return;
    const Point In=(Knuckles-Centerline*(Knuckles|Centerline)).GetSafeNormal();
    ShelfFingers.Reserve(Digits.Num());
    for(int Finger=0;Finger<5;++Finger)
    {
        // The thumb moves out from under the palm. Let the other four
        // trail the heel of the hand in a shallow arc toward the deck.
        const Point Guide=(Finger?Centerline+In*((2.5f-Finger)*.17f):In+Centerline*.45f).GetSafeNormal();
        Quat Basis=Quat::Identity;
        for(int Joint=0;Joint<2;++Joint)
        {
            const int I=3*Finger+Joint;
            const Point Ray=(Rig.Rest[Digits[I+1]]-Rig.Rest[Digits[I]]).GetSafeNormal();
            const Point Spread=(Ray-Top*(Ray|Top)).GetSafeNormal();
            const Point Open=FMath::Lerp(Guide,Spread,.51f).GetSafeNormal(1.e-6f,Centerline);
            const Point Want=(Open+Top*((Finger?-.12f:.235f)-Joint*.03f)).GetSafeNormal();
            const Quat Absolute=Ray.IsNearlyZero()?Basis:Quat::FindBetweenNormals(Ray,Want).GetNormalized();
            ShelfFingers.Add((Basis.Inverse()*Absolute).GetNormalized());
            Basis=Absolute;
        }
        ShelfFingers.Add(Quat::Identity);
    }
}

void FNightAnimator::FArm::Pronation(FNightFrame& Frame) const
{
    if(!IsBound || Sleeve[0]<0 || Sleeve[1]<0)return;
    // Match the sleeve_roll.py solve after aim, reload IK and draw.
    // Wrist rotation is local to the forearm. Extract only its rotation
    // about the forearm's own length, never its flexion or deviation.
    const auto& Q=Frame.Rotations[Wrist];
    const float Axial=Along|Point(Q.X,Q.Y,Q.Z);
    const float Size=Axial*Axial+Q.W*Q.W;
    const float Radians=2.f*FMath::Atan2(Q.W<0.f?-Axial:Axial,FMath::Abs(Q.W));
    const float SleeveRoll=Radians*Ease(.071f,.311f,Size)*(1.f-Ease(2.59f,PI,FMath::Abs(Radians)));
    Frame.Rotations[Sleeve[0]]=Quat(Along,.408f*SleeveRoll);
    Frame.Rotations[Sleeve[1]]=Quat(Along,.817f*SleeveRoll);
}

void FNightAnimator::Reset(const FNightRig& Rig)
{
    *this=FNightAnimator();
    for(auto& Arm:StrandBend)for(auto& Joint:Arm)Joint=Point::ZeroVector;
    Head=Rig.Bone("head");
    Neck=Rig.Bone("neck");
    Chest=Rig.Bone("chest");
    Waist=Rig.Bone("waist");
    if(Head>=0 && !Rig.IsRigid())UpperJoints.Add(Head);
    if(Neck>=0)UpperJoints.Add(Neck);
    if((Rig.IsHuman() || Rig.IsOctopus()) && Waist>=0)UpperJoints.Add(Waist);
    if(Rig.IsHuman() && Chest>=0)UpperJoints.Add(Chest);
    if(Rig.IsCrawler() && Rig.Bone("clawR")>=0)
        for(auto Label:{"clawBaseR","clawElbowR","clawR","clawBaseL","clawElbowL","clawL"})
        {
            const int Joint=Rig.Bone(FName(Label));
            if(Joint>=0)UpperJoints.Add(Joint);
        }
    if(Rig.IsHound())for(auto Label:{"earR","earL"})
    {
        int Index=Rig.Bone(FName(Label));
        if(Index>=0)UpperJoints.Add(Index);
    }
    for(int K=0;K<2;++K)
    {
        auto& A=Arms[K];
        if(Rig.IsHuman())
        {
            A.Clavicle=Rig.Bone(K?"clavicleL":"clavicleR");
            A.Shoulder=Rig.Bone(K?"shoulderL":"shoulderR");
            A.Elbow=Rig.Bone(K?"elbowL":"elbowR");
            A.Wrist=Rig.Bone(K?"wristL":"wristR");
            A.Palm=Rig.Bone(K?"palmL":"palmR");
            A.Digits=Rig.HandLinks(K,A.Palm);
            A.Depart.Init(Quat::Identity,A.Digits.Num());
            for(int I=0;I<2;++I)A.Sleeve[I]=Rig.Sleeve(K,I,A.Elbow);
            if(A.Elbow>=0 && A.Wrist>=0)A.Along=Unit(Rig.Rest[A.Wrist]-Rig.Rest[A.Elbow]);
            A.IsBound=Chain(Rig,A.Clavicle,A.Shoulder,A.Elbow) && Chain(Rig,A.Elbow,A.Wrist,A.Palm);
            A.PreparePalm(Rig,K?-1.f:1.f);
        }
        if(Rig.IsOctopus())
        {
            A.IsBound=true;
            for(int J=0;J<10;++J)
            {
                int Index=Rig.Bone(FName(*FString::Printf(TEXT("t%d_%d"),Rig.Arms[K],J)));
                A.Links[J]=Index;
                if(Index<=0 || (J>0 && Rig.Parents[Index]!=A.Links[J-1]))A.IsBound=false;
            }
        }
        if(A.IsBound)
        {
            if(Rig.IsHuman())for(int I:{A.Clavicle,A.Shoulder,A.Elbow,A.Wrist,A.Palm})UpperJoints.Add(I);
            if(Rig.IsOctopus())for(int I:A.Links)UpperJoints.Add(I);
        }
    }
    // Arms can move onto the lip independently. Exclude only those chains
    // from the torso clearance pass and constrain them after placing the body.
    LandingLinks.Init(0,Rig.Names.Num());
    Pads.SetNum(Rig.Names.Num());
    for(int K=0;K<2;++K)
    {
        int Branch=INDEX_NONE;
        if(Rig.IsHuman() && Arms[K].IsBound)Branch=Arms[K].Elbow;
        if(Rig.IsOctopus() && Arms[K].IsBound)Branch=Arms[K].Links[1];
        const int Fore=NightSupport::Forepaw(Rig,K);
        if(Fore>0)
        {
            Branch=Rig.Parents[Fore];
            if(Rig.IsHound() && Branch>0)Branch=Rig.Parents[Branch];
        }
        if(Branch<1)continue;
        LandingLinks[Branch]=uint8(K+1);
        for(int J=Branch+1;J<Rig.Parents.Num();++J)
            if(LandingLinks[Rig.Parents[J]]==K+1)LandingLinks[J]=uint8(K+1);
        // This classification is invariant. Resolve it once instead of
        // walking the skeleton for every skinned vertex at each IK step.
        const int Tip=NightSupport::GripBone(Rig,K);
        if(Tip<=0)continue;
        const int Contact=Rig.IsCrawler()?Tip:Rig.Parents[Tip];
        if(Contact<=0)continue;
        Pads[Contact].Hand=uint8(K+1);
        for(int J=Contact+1;J<Rig.Parents.Num();++J)
            if(Pads[Rig.Parents[J]].Hand==K+1)Pads[J].Hand=uint8(K+1);
        if(Arms[K].ShelfFingers.Num()==15)
            for(int I=0;I<15;++I)Pads[Arms[K].Digits[I]].Digit=int8(I/3);
    }
    if(Rig.IsHuman() || Rig.IsHound() || Rig.IsCrawler() || Rig.IsOctopus())
    {
        const int KneeR=Rig.IsHuman()?Rig.Bone("kneeR"):INDEX_NONE;
        const int KneeL=Rig.IsHuman()?Rig.Bone("kneeL"):INDEX_NONE;
        for(int I=0;I<Rig.Surface.Vertices.Num();++I)
        {
            const auto& V=Rig.Surface.Vertices[I];
            const int J=V.Joint[0];
            if(LandingLinks[J])LandingSites[LandingLinks[J]-1].Add(I);
            if(J==KneeL || J==KneeR)Shins.Add(I);
        }
    }
    // Fit is baked on Sabin against the visible surface. Read its two
    // sockets from a held aim frame. The offsets then survive crossfades,
    // when a linear blend of two hand positions would cut through the stock.
    if(Arms[0].IsBound && Arms[1].IsBound)
    {
        const FName Aims[]={"aim_pistol","aim_smg","aim_rifle","aim_shotgun","aim_sniper"};
        FRigSpace Ref;
        for(int G=0;G<5;++G)
        {
            const auto* Take=Rig.Find(Aims[G]);
            if(!Take || Take->Frames.IsEmpty() || Take->Weapon!=G)continue;
            const auto& Pose=Take->Frames[Take->Frames.Num()/2];
            Ref.From(Rig,Pose);
            for(int K=0;K<2;++K)
            {
                auto& A=Arms[K];
                Point Nominal=K?Support(G):Rig.IsHuman()?Point(0,1.75,-1.25):Point(0,.5,-.8);
                Point Seat=Pose.PropRotation.UnrotateVector(Ref.P[Rig.IsHuman()?A.Palm:A.Links[7]]-Pose.Prop);
                if(Rig.IsHuman())
                {
                    A.Contact[G]=(Pose.PropRotation.Inverse()*Ref.Q[A.Wrist]).GetNormalized();
                    A.Calibrated[G]=true;
                    A.FingerHold[G].Reset(A.Digits.Num());
                    for(int J:A.Digits)A.FingerHold[G].Add(J>=0?Pose.Rotations[J]:Quat::Identity);
                }
                if(Rig.IsOctopus())Seat.Y-=K?-3.65f:3.65f;
                Point Shift=Seat/FMath::Max(.3f,Pose.PropScale)-Nominal;
                A.Seat[G]=Shift.SizeSquared()<.0025f?Point::ZeroVector:Shift.GetClampedToMaxSize(Rig.IsHuman()?19.5f:15.f);
            }
        }
        // A rigid mitt can land on different ends of the same handle in
        // separate aim takes. On a very wide rig the collar then has more
        // leverage than the upper arm. Test the original sockets once,
        // before changing them. Keep articulated fingers and consistent
        // grips (including wide flippers) on their authored poses.
        auto& Trigger=Arms[0];
        if(Rig.IsHuman() && Trigger.Sleeve[1]>=0 && Trigger.Digits.IsEmpty() &&
           Trigger.Calibrated[1] && Trigger.Calibrated[2] && Trigger.Calibrated[3] && Trigger.Calibrated[4])
        {
            const float PalmLength=Length(Rig,Trigger.Palm);
            Trigger.WideCuff=PalmLength>1.f && Trigger.Seat[2].Z<-.75f*PalmLength &&
                (Trigger.Seat[1]-Trigger.Seat[2]).SizeSquared()>FMath::Square(PalmLength) &&
                (Rig.Rest[Trigger.Shoulder]-Rig.Rest[Arms[1].Shoulder]).SizeSquared()>FMath::Square(76.f) &&
                Length(Rig,Trigger.Shoulder)>Length(Rig,Trigger.Elbow);
        }
        if(Trigger.WideCuff)
        {
            // All four stocks use the rifle's trigger and grip in
            // arsenal.py. Pivot on the lower grip and open the wrist
            // farther on short stocks to clear the cuff. Work in gun
            // space so the usual draw and reload blends still apply.
            const Point Nominal(0,1.75,-1.25),Pivot(-2,2,-6);
            const Point Reference=Nominal+Trigger.Seat[2];
            const Quat HoldGrip=Trigger.Contact[2];
            const float Line=(Trigger.Seat[1].Y+Trigger.Seat[2].Y+Trigger.Seat[3].Y+Trigger.Seat[4].Y)*.25f;
            for(int G=1;G<=4;++G)
            {
                const Quat Swing(Point::RightVector,G==1?-.58f:G==2?-.35f:-.19f);
                Trigger.Seat[G]=Pivot+Swing.RotateVector(Reference-Pivot)-Nominal;
                Trigger.Seat[G].Y=Line+.30f;
                Trigger.Seat[G]+=Point(.24f,0.f,.6f);
                Trigger.Contact[G]=(Swing*HoldGrip).GetNormalized();
            }
        }
    }
    if(Rig.IsHuman() && Head>=0)
    {
        int Parent=Head;
        for(int K=0;K<5;++K)
        {
            const int J=Rig.Bone(FName(*FString::Printf(TEXT("braid%d"),K)));
            if(J<0 || Rig.Parents[J]!=Parent)break;
            Locks.Add(J);
            UpperJoints.Add(J);
            Parent=J;
        }
    }
    FitCollar(Rig);
    UpperJoints.Sort();
    Handoff.SetNumUninitialized(UpperJoints.Num());
    TransferTarget.SetNumUninitialized(UpperJoints.Num());
}

void FNightAnimator::LowerBody(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out)
{
    const auto* Idle=Rig.Find("idle");
    Idle->Sample(Clock/Idle->Duration,Out);
    auto Accumulate=[&](FName Key,float Position,float Amount,bool ByTime=false)
    {
        if(Amount<.001f)return;
        if(const auto* Track=Rig.Find(Key))
        {
            Track->Sample(ByTime?Position/Track->Duration:Position,Temp);
            Out.Blend(Temp,Amount);
        }
    };
    Accumulate("crouch",Clock,Crouch,true);
    // Keep a short torso above a folded knee. On a character whose head
    // accounts for half their height a full squat can leave less space
    // than the stock between shoulder and thigh. Reserve some of the leg
    // extension, then let the plant solve both boots on the actual floor.
    if(Rig.IsHuman() && Crouch>.001f)
    {
        const float Rest=Rig.Rest[0].Z;
        const float Short=1.f-Ease(.337f,.414f,Rest/FMath::Max(1.f,Rig.Dimensions.Z));
        const float Need=Rest*.736f-Out.Root.Z;
        Out.Root.Z+=Short*Crouch*.5f*(Need+FMath::Sqrt(Need*Need+4.f));
    }
    const float ShiftWeight=Rig.IsCrawler()?.167f:Rig.IsHound()?.275f:.54f;
    Accumulate("turn",Turn,ShiftWeight*EaseInOut(Turn/.83f,.16f,.25f)*(1.f-Move));
    // Blend gait vectors in distance space. Matching footfall phase survives
    // an interrupted sprint and diagonal transitions without restarting a take.
    const float Speed=D.Velocity.Size2D(), Smoothed=Travel.Size2D();
    const float Lateral=FMath::Abs(Travel.Y), Longitudinal=FMath::Abs(Travel.X);
    const float Side=Lateral/FMath::Max(1.f,Lateral+Longitudinal);
    const float GaitSpeed=FMath::Lerp(Smoothed,Speed,.57f);
    const float Fast=Rig.IsHound()?Ease(156,331,GaitSpeed):Ease(184,334,GaitSpeed);
    float Sprint=Ease(NightRules::RunSpeed+24.f,NightRules::SprintSpeed-5.f,GaitSpeed);
    if(Rig.IsHover())
    {
        // A hovercraft leans and gains altitude at full thrust. It can
        // cross the entire speed blend in a few frames when braking.
        // Let the hull settle without delaying character movement.
        ThrustBlend=First?Sprint:FMath::Lerp(ThrustBlend,Sprint,Weight(Dt,10.f));
        Sprint=ThrustBlend;
    }
    // A flying character tucks the whole hull into the low take.
    // Ease into that attitude over a wider speed interval on the brakes.
    const float Crawl=Crouch*(1.f-((Rig.IsRay() || Rig.IsHover())?
        Ease(104,293,Smoothed):Ease(138,237,Smoothed)));
    struct FChoice { const FNightTrack* Take; float Weight; Point Facing; };
    TArray<FChoice,TInlineAllocator<6>> Choices;
    Point StrideVector=Point::ZeroVector;
    float Sum=0;
    auto Add=[&](FName Name,float Amount,Point Forward)
    {
        if(Amount<.0001f)return;
        const FNightTrack* Track=Rig.Find(Name);
        if(!Track)Track=Rig.Find(Fast>.5f?"run":"walk");
        if(!Track)return;
        Choices.Add({Track,Amount,Forward});
        StrideVector+=Forward*Amount*FMath::Max(35.f,Track->Stride);
        Sum+=Amount;
    };
    Add(Travel.Y<0?"left":"right",Side,Point(0,Travel.Y<0?-1:1,0));
    if(Travel.X<0)Add("reverse",1.f-Side,-Point::ForwardVector);
    else
    {
        Add("crouch_walk",(1.f-Side)*Crawl,Point::ForwardVector);
        float Forward=(1.f-Side)*(1.f-Crawl);
        Add("walk",Forward*(1.f-Fast),Point::ForwardVector);
        Add("run",Forward*Fast*(1.f-Sprint),Point::ForwardVector);
        Add("sprint",Forward*Fast*Sprint,Point::ForwardVector);
    }
    CycleCm=StrideVector.Size()/FMath::Max(.1f,Sum);
    const float Cadence=Rig.IsCrawler()?3.24f:Rig.IsRay()?2.6f:Rig.IsHuman()?2.36f:Rig.IsHound()?2.57f:2.1f;
    float Frequency=FMath::Min(Speed/FMath::Max(45.f,CycleCm),Cadence);
    if(Rig.Feet.Num())
    {
        // Even as the capsule slows through a reversal the feet are
        // travelling around it. A wide stance describes a larger arc.
        const float SpinRate=FMath::Abs(D.YawSpeed);
        const float Turning=Rig.IsHuman()?Ease(85.f,295.f,SpinRate)*FMath::Min(Cadence,SpinRate/295.f):
            Ease(55.f,165.f,SpinRate)*FMath::Min(Cadence,SpinRate/155.f);
        Frequency=FMath::Max(Frequency,Turning);
    }
    if(Rig.IsHover())
    {
        // A filmed hover cycle may contain several changes of thrust.
        // There is no contact to pin. Play that whole cycle near the
        // recorded duration and let momentum set a modest speed change.
        float Duration=0.f;
        for(const auto& C:Choices)Duration+=C.Weight*C.Take->Duration;
        Duration/=FMath::Max(.1f,Sum);
        const float Rate=.79f+.452f*Ease(55.f,590.f,GaitSpeed);
        Frequency=Rate/FMath::Clamp(Duration,1.12f,3.2f);
    }
    // A small character's sidestep may be a quarter of the stride of a
    // long-legged knight. Give those footsteps the extra travel required
    // by the shared game speed. Distribute equally before and after contact
    // so the reactive plant solver only has to correct small residuals.
    const Point Extended=Unit(Travel.GetSafeNormal2D(),Point::ForwardVector)*
        FMath::Max(0.f,Speed/Cadence-CycleCm);
    const float ReachBoost=Extended.Size();
    const float Pace=Ease(.9f,2.63f,Frequency);
    for(Point& P:Lengthen)P=Point::ZeroVector;
    Cycle=FMath::Frac(Cycle+Dt*Frequency*(1.f-.78f*Air));
    // On a reversal the filtered velocity crosses zero after the game
    // has already begun moving the other way. Fade through the standing
    // pose over that interval instead of jumping across the whole stride.
    const float Gait=Move*((Rig.Feet.Num() || Rig.IsRay() || Rig.IsHover())?Ease(.25f,38.f,Smoothed):1.f);
    float Applied=0;
    for(float& T:Load)T=0;
    for(auto& C:Choices)
    {
        const auto& Track=*C.Take;
        Track.Sample(Cycle,Temp);
        if(Pace>.01f)
        {
            // A 60 fps motion bank can advance by several samples per
            // display frame at full speed. Low-pass the neighboring poses
            // symmetrically about impact, with no added latency.
            const float Span=FMath::Min(.09f,Frequency*(Rig.IsHound()?.031f:.026f));
            Track.Sample(Cycle-Span,Base);
            Track.Sample(Cycle+Span,Layer);
            Base.Blend(Layer,.5f);
            Temp.Blend(Base,.53f*Pace);
            if(Rig.IsCrawler() && Rig.Harness.Paired() && Track.Loop && Track.Frames.Num()>=4)
            {
                // A short sideways scuttle can cross several keys in one
                // display frame. Integrate the shell between the outer
                // samples too. Feet and claw rotations keep the film phase.
                const auto Shell=[&](float Phase)
                {
                    const int Count=Track.Frames.Num();
                    const float Cursor=(Phase-FMath::FloorToFloat(Phase))*Count;
                    const int I=FMath::Min(FMath::FloorToInt(Cursor),Count-1);
                    return FMath::Lerp(Track.Frames[I].Root,Track.Frames[(I+1)%Count].Root,Cursor-I);
                };
                const Point Mid=.5f*(Shell(Cycle-Span*.5f)+Shell(Cycle+Span*.5f));
                Temp.Root=FMath::Lerp(Temp.Root,Mid,.48f*Pace);
            }
        }
        if(!Applied)Mix=Temp;
        else Mix.Blend(Temp,C.Weight/(Applied+C.Weight));
        Applied+=C.Weight;
        for(int J=0;J<Rig.Feet.Num();++J)
        {
            const float Offset=FMath::Frac(Cycle+1.5f-Track.MidStance[J])-.5f;
            const float Diff=FMath::Abs(Offset);
            float Dwell=Track.Duty[J]*.5f;
            if(Dwell<=0)continue;
            const float Stretch=ReachBoost/FMath::Max(40.f,CycleCm);
            Dwell/=1.f+.65f*Stretch;
            if(Rig.IsHound())Dwell*=1.f-.16f*Ease(365.f,534.f,GaitSpeed);
            const float Spin=Rig.IsHuman()?Ease(117.f,485.f,FMath::Abs(D.YawSpeed)):
                Ease(35.f,225.f,FMath::Abs(D.YawSpeed));
            Dwell*=1.f-(Rig.IsHound()?.36f+.201f*Ease(294.f,521.f,FMath::Abs(D.YawSpeed)):.36f)*Spin;
            // A short leg may be moving over two and a half times the
            // distance seen in the film. Spread the weight transfer over
            // an additional 16 ms when a boot will have to travel that far.
            const float Rush=Rig.IsHuman()?Ease(.83f,1.46f,Stretch)*Pace:0.f;
            Load[J]+=C.Weight*(1.f-Ease(Dwell*(.74f-.053f*Rush),Dwell+.064f+.073f*Rush,Diff));
            const float Spare=FMath::Clamp(.413f-.077f*Stretch,.253f,.413f);
            const float Stance=Offset*(1.f-Ease(Dwell*.61f,Spare,Diff));
            auto Shift=-Extended*Stance;
            if(Spin>0.f)
            {
                // Step into the turn. Without this lead the boot has to
                // traverse a large arc during the short support interval.
                const float Segment=Rig.IsHuman()?FMath::Clamp(D.YawSpeed/FMath::Max(1.8f,Frequency),-298.f,298.f):
                    FMath::Clamp(D.YawSpeed/FMath::Max(1.2f,Frequency),-200.f,200.f);
                const float Angle=-Spin*Stance*Segment;
                const Point Anchor=Rig.Rest[Rig.Feet[J].Bone]+Shift*.5f;
                Shift+=Yaw(Angle).RotateVector(Anchor)-Anchor;
            }
            // Shortened stance frees an interval for the paw to swing
            // underneath. Carry it clear of the ground during that arc.
            Shift.Z+=Ease(3.f,48.f,ReachBoost)*Ease(Dwell*.77f,Dwell+.132f,Diff)*
                (1.f-Ease(Dwell+.14f,.443f,Diff))*(Rig.IsHound()?5.6f:6.7f-3.6f*Rush);
            if(Side>.01f)
                Shift.Y+=(J%2?-1.f:1.f)*Side*FMath::Min(3.2f,.042f*FMath::Abs(Extended.Y));
            if(Rig.IsCrawler())
            {
                // Bring both rows in before a long sideways plant. The
                // trailing pad now has room to extend during push-off.
                const float Across=FMath::Abs(Extended.Y);
                const float Foot=Rig.Rest[Rig.Feet[J].Bone].Y;
                Shift.Y-=FMath::Sign(Foot)*Side*FMath::Min(6.4f,.086f*Across);
            }
            Lengthen[J]+=Shift*C.Weight*Gait*(1.f-Air);
        }
    }
    for(float& T:Load)T=FMath::Lerp(1.f,T,Gait)*(1.f-Air);
    if(Applied>0)Out.Blend(Mix,Gait);

    // The turn take contains the weight shift, but a change of facing in
    // the game is continuous and can be much larger than the filmed pivot.
    // Swing alternate feet into it. Hounds step in diagonal pairs, and an
    // insect uses alternating rows, leaving a tripod to carry the shell.
    if(Rig.Feet.Num())
    {
        PivotRate=FMath::Lerp(PivotRate,D.YawSpeed,Weight(Dt,28.f));
        const float Omega=FMath::Abs(PivotRate);
        // A strafe reversal passes through zero speed for a frame.
        // Wait for the stride to settle before giving the feet to a
        // stationary pivot. Otherwise both steps can claim the same pad.
        const float Wait=1.f-Ease(.095f,.745f,Move);
        const float Room=(1.f-Ease(11.f,112.f,Speed))*(1.f-Air)*Wait;
        // At the end of a turn complete the step. Rotating a planted
        // foot straight back to neutral would drag it across the floor.
        if(Omega>64.f && Room>.61f)PivotTail=0.f;
        else PivotTail+=Dt;
        const float Returning=1.f-Ease(.134f,.32f,PivotTail);
        const float Intent=Room*FMath::Max(Returning,Ease(8.f,64.f,Omega));
        if(PivotWeight<.012f)PivotPhase=PivotRate<0.f?.568f:.068f;
        PivotWeight=FMath::Lerp(PivotWeight,Intent,Weight(Dt,Intent>PivotWeight?32.f:23.f));
        const float Limit=Rig.IsHuman()?3.16f:Rig.IsHound()?3.71f:4.19f;
        const float Coast=2.58f*Returning*(1.f-Ease(59.f,132.f,Omega));
        const float Tempo=FMath::Min(Limit,FMath::Max(Coast,.62f+Omega/(Rig.IsHuman()?144.f:124.f)));
        const float Rapid=Ease(161.f,570.f,Omega);
        PivotPhase=FMath::Frac(PivotPhase+Dt*Tempo*Ease(.002f,.47f,PivotWeight));
        for(int J=0;J<Rig.Feet.Num();++J)
        {
            const float Group=((J+J/2)%2)*.5f;
            const float Phase=FMath::Frac(PivotPhase+1.5f-Group)-.5f;
            const float Distance=FMath::Abs(Phase);
            const float Planted=.214f-(Rig.IsCrawler()?.102f:Rig.IsHound()?.086f:.062f)*Rapid;
            const float Plant=1.f-Ease(Planted,.368f,Distance);
            Load[J]=FMath::Lerp(Load[J],Plant*(1.f-Air),PivotWeight);
            const float Swing=Ease(.244f,.487f,Distance);
            const float Across=Phase*(1.f-Ease(Planted*.89f,.5f,Distance));
            PivotAngle[J]=-Across*PivotRate/Tempo*PivotWeight;
            const Point Center=Rig.Rest[Rig.Feet[J].Bone];
            Lengthen[J]+=Yaw(PivotAngle[J]).RotateVector(Center)-Center;
            const float Lift=.55f+.45f*Ease(57.f,247.f,Omega);
            Lengthen[J].Z+=PivotWeight*Swing*Lift*FMath::Clamp(.052f*Rig.Dimensions.Z,5.2f,10.f);
        }
    }
    Accumulate("start",Start/.41f,.29f*EaseInOut(Start/.41f,.28f,.5f)*(.16f+.84f*Move));
    Accumulate("stop",Stop/.41f,.41f*EaseInOut(Stop/.41f,.35f,.51f)*(1.f-.84f*Move));
    // Finish the pull with the arms still in the airborne take. The feet
    // plant first. Transferring to the running arm swing for a few frames
    // between dropping the ledge and drawing the weapon snaps the elbows.
    const bool Pulling=D.Climb>=0.f && Rig.IsHuman();
    if(Air>.001f || Pulling)
    {
        if(Arrival>0)Base=Out;
        // Carry the last flight pose through touchdown. CharacterMovement has
        // already cleared vertical speed on the first grounded tick.
        const float Fall=Ease(16,267,-FlightZ);
        float JumpFrame=FMath::Clamp(.5f-FlightZ*.00075f,.056f,.98f);
        Accumulate("jump",JumpFrame,FlightMix);
        Accumulate("fall",Loft,FlightMix*Fall,true);
        if(Glide>.001f)Accumulate("glide",Loft,Glide*FlightMix,true);
        if(Arrival>0)
        {
            if(Pulling)
            {
                for(int J:UpperJoints)Base.Rotations[J]=Out.Rotations[J];
                for(const auto& Arm:Arms)for(int J:Arm.Digits)if(J>=0)Base.Rotations[J]=Out.Rotations[J];
            }
            Out.Blend(Base,Arrival);
        }
    }
    const float Land=Touchdown/.38f;
    // Ease into compression. A shallow drop and a hovering hull have
    // less travel to absorb than a hard landing on paws.
    const float Impact=.43f+.57f*Ease(96.f,492.f,-FlightZ);
    const float LoadScale=Rig.IsRay()?.47f:Rig.IsHover()?.79f:Rig.IsOctopus()?.86f:1.f;
    Accumulate("landing",Land,Impact*LoadScale*(1.f-.51f*Move)*EaseInOut(Land,.33f,.51f));
    if(D.HitAge<.47f)
    {
        const float Event=D.HitAge/.47f;
        Accumulate("hit",Event,(.58f-.24f*Move)*EaseInOut(Event,.18f,.35f));
    }
    if(D.Heal>=0)
    {
        HealCursor=D.Heal;
        HealMix=EaseInOut(HealCursor,.11f,.15f);
    }
    else if(HealMix>0)
    {
        HealCursor+=Dt/1.97f;
        HealMix=FMath::Max(0.f,HealMix-5.21f*Dt);
    }
    if(HealMix>0)Accumulate("heal",HealCursor,HealMix);
}

// During contact the paw is constrained in world space, but bones are
// stored in parent space. Solve for the rotations of the individual links
// in character space, where their effects on the endpoint simply add up.
// Capping a shoulder after inverse kinematics would slide a loaded foot.
void FNightAnimator::Settle(const FNightRig& Rig,FNightFrame& Out,int J,int Root,int Bend,int Ankle,
    Point Up,float Plane,float GroundFactor,float Dt)
{
    const FNightSole& Sole=Rig.Feet[J];
    const int End=Sole.Bone;
    const int Count=End==Ankle?2:3;
    const int Links[]={Root,Bend,Ankle,End};
    const Quat Shoe=Body.Q[End];
    const Point Goal=Body.P[End];
    const float LoadNow=Ease(.055f,.964f,Load[J]);
    const float Share=Ease(.068f,.954f,Load[J]);
    const float Step=FMath::Min(2.75f,Dt*60.f);
    const float Speed=FMath::DegreesToRadians(22.f+(HammerBlend>0.f?0.f:3.3f*LoadNow*Ease(.25f,1.f,GroundFactor)))*Step;
    const float Accel=FMath::DegreesToRadians(16.f+9.f*LoadNow)*Step*Step;
    const float Blend=1.f-FMath::Exp(-Step*(2.44f+1.05f*LoadNow));
    const Point LocalNormal=Shoe.UnrotateVector(Up);
    float Radius=BIG_NUMBER;
    for(const Point Pad:Sole.Support)Radius=FMath::Min(Radius,LocalNormal|Pad);
    auto& Plant=Plants[J];
    Point Rest[3],Axis[3],TurnStep[3],Momentum[3];
    Quat Prior[3],Solution[3];
    float Energy=0;
    // Shortest angular step in radians. The sign of a quaternion in the
    // recorded file is arbitrary, so always use its near hemisphere.
    auto Angular=[](Quat R)
    {
        const Point V(R.X,R.Y,R.Z);
        const float Magnitude=V.Size();
        const float Angle=2.f*FMath::Atan2(Magnitude,FMath::Abs(R.W));
        return V*((R.W<0.f?-Angle:Angle)/FMath::Max(1.e-8f,Magnitude));
    };
    auto Project=[&](int I,Point Value,float Budget)
    {
        const Point Clamped=Momentum[I]+(Value-Momentum[I]).GetClampedToMaxSize(Budget);
        TurnStep[I]=Clamped.GetClampedToMaxSize(Speed);
        const float Arc=TurnStep[I].Size();
        Solution[I]=Arc<1.e-7f?Prior[I]:Quat(TurnStep[I]/Arc,Arc)*Prior[I];
        Axis[I]=Solution[I].RotateVector(Rest[I]);
    };
    for(int I=0;I<Count;I++)
    {
        Rest[I]=Rig.Rest[Links[I+1]]-Rig.Rest[Links[I]];
        Energy+=Rest[I].SizeSquared();
        Prior[I]=Footing.Q[Links[I]];
        Momentum[I]=(Plant.Spin[I]*Dt).GetClampedToMaxSize(Speed);
        const Point Target=Angular(Body.Q[Links[I]]*Prior[I].Inverse());
        Project(I,FMath::Lerp(Momentum[I],Target,Blend),Accel);
    }
    const Point Origin=Body.P[Root];
    auto Endpoint=[&]()
    {
        Point Pos=Origin;
        for(int I=0;I<Count;I++)Pos+=Axis[I];
        return Pos;
    };
    Point Target=FMath::Lerp(Endpoint(),Goal,Share);
    const float Floor=Plane-Radius;
    Target+=Up*(FMath::Max(0.f,Floor-(Target|Up))*GroundFactor);
    for(int Sweep=0;Sweep<5;Sweep++)
    {
        const Point Offset=Target-Endpoint();
        if(Offset.SizeSquared()<.0001f)break;
        // Damped least squares in the three dimensions of the pad.
        // J J^T = sum(length^2 I - v v^T). The small diagonal term keeps
        // the problem well conditioned at full extension.
        const float D=1.0037f*Energy+.01f;
        Point X(D,0,0),Y(0,D,0),Z(0,0,D);
        for(int I=0;I<Count;I++)
        {
            X-=Axis[I]*Axis[I].X;
            Y-=Axis[I]*Axis[I].Y;
            Z-=Axis[I]*Axis[I].Z;
        }
        const Point YZ=Y^Z;
        const float Det=FMath::Max(.00001f,X|YZ);
        const Point StepTo=(YZ*Offset.X+(Z^X)*Offset.Y+(X^Y)*Offset.Z)/Det;
        for(int I=0;I<Count;I++)
        {
            const Point Add=(Axis[I]^StepTo).GetClampedToMaxSize(.29f);
            Project(I,TurnStep[I]+Add,Accel+FMath::DegreesToRadians(Sweep*1.9f)*Step*Step);
        }
    }
    // If a loaded pad has insufficient angular travel to make its
    // horizontal target, give the surface normal priority. The three
    // angular gradients are orthogonal to each link. This avoids lifting
    // the entire torso for one forepaw on a rising grade.
    if(GroundFactor>.923f)for(int Sweep=0;Sweep<4;Sweep++)
    {
        const float Thickness=Floor-(Endpoint()|Up);
        if(Thickness<.005f)break;
        float Available=0.f;
        Point Leverage[3];
        for(int I=0;I<Count;I++)
        {
            Leverage[I]=Axis[I]^Up;
            Available+=Leverage[I].SizeSquared();
        }
        const float Advance=Thickness*1.05f/FMath::Max(1.f,Available);
        for(int I=0;I<Count;I++)
            Project(I,TurnStep[I]+(Leverage[I]*Advance).GetClampedToMaxSize(.115f),2.f*Speed);
    }
    for(int I=0;I<Count;I++)
    {
        Plant.Spin[I]=TurnStep[I]/Dt;
        Body.PointJoint(Rig,Links[I],Solution[I],Out);
    }
    Body.PointJoint(Rig,End,Shoe,Out);
}

void FNightAnimator::Contacts(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out)
{
    // Stabilize the supporting body, not just the ankle. A dog or octopus
    // straddles much more of a ramp than an upright biped. A level pelvis
    // can leave almost no room for a folded rear leg on the uphill side.
    Point Normal=Unit(D.Floor,Point::UpVector);
    if(D.Ground && (Rig.IsHound() || Rig.IsCrawler() || Rig.IsOctopus() || Rig.IsSerpent()))
        Normal=D.Ground->Stance(Rig.Dimensions.X*.245f,Rig.Dimensions.Y*.275f);
    // The ordinary contact fade protects running legs as they leave a
    // ledge. A sliding animal is still supported on the steep snow below.
    const float BraceOnBank=D.Ground && D.Skid>=0.f && !Rig.IsHuman()?
        Ease(0.f,.27f,D.Skid)*(1.f-Ease(.69f,1.f,D.Skid)):0.f;
    const float UprightContact=D.Ground?Ease(.51f,.704f,Normal.Z):Ease(.53f,.8f,Normal.Z);
    const float GroundFactor=FMath::Lerp(UprightContact,1.f,BraceOnBank)*(1.f-Air);
    FloorUp=First?Normal:Unit(FMath::Lerp(FloorUp,Normal,Weight(Dt,33.f)),Point::UpVector);
    Point RelativeUp=Point::UpVector;
    // Let a hovering wing follow a steep hillside before its low tip
    // catches. Keep the centre of flight above the capsule. A slide still
    // pivots around ground level because the belly is in contact.
    const float Sweep=Rig.IsRay() && D.Ground ?
        (.68f+.16f*Ease(.17f,.29f,1.f-FloorUp.Z))*GroundFactor*Ease(.029f,.141f,1.f-FloorUp.Z):0.f;
    if(Rig.IsHound() || Rig.IsOctopus() || Rig.IsCrawler() || Rig.SideMount() || (Rig.IsRay() && (BraceOnBank>0.f || Sweep>0.f)))
    {
        const Quat Follow=Quat::FindBetweenNormals(Point::UpVector,FloorUp);
        // Let the mantle stay more upright than the supporting arms so a stock has room across the cheek.
        const float LoadLimit=1.f-.34f*BraceOnBank*Ease(.17f,.46f,1.f-FloorUp.Z);
        const float BankWeight=Rig.IsRay()?FMath::Max(.84f*BraceOnBank,Sweep):
            GroundFactor*(Rig.IsHound()?.96f:Rig.IsHover()?.73f:Rig.IsOctopus()?LoadLimit:1.f);
        const Quat Lean=NightMotion::Turn(Quat::Identity,Follow,BankWeight);
        const Quat Pivot=Rig.IsRay() && Sweep>0.f?NightMotion::Turn(Quat::Identity,Follow,.84f*BraceOnBank):Lean;
        Out.Root=Pivot.RotateVector(Out.Root);
        Out.Rotations[0]=Lean*Out.Rotations[0];
        RelativeUp=Lean.GetUpVector();
    }
    if(!Rig.Feet.Num())return;
    // Leave some hock travel in reserve as speed crosses into a gallop.
    // At full speed a planted paw travels nearly a third of a short leg
    // per frame. Anticipation avoids a hard stop at full extension.
    const float Gallop=Rig.IsHound()?Ease(369.f,542.f,Travel.Size2D())*Move*GroundFactor:0.f;
    Out.Root.Z-=Gallop*Rig.Dimensions.Z*.044f;
    const Quat Tilt=Quat::FindBetweenNormals(RelativeUp,Normal);
    const Quat CounterTurn=Yaw(-D.YawSpeed*Dt);
    const Point Step=FloorStep;
    const float Swivel=Rig.IsHuman()?Ease(63.f,405.f,FMath::Abs(D.YawSpeed)):
        Ease(31.f,215.f,FMath::Abs(D.YawSpeed));
    Body.From(Rig,Out);
    if(!First)Footing.From(Rig,Previous);
    float Lower=0;
    struct FFix
    {
        int Root=0,Bend=0,Ankle=0;
        Point Goal=Point::ZeroVector,Pole=Point::ZeroVector;
        Point Up=Point::UpVector;
        float Plane=0;
        Quat Sole=Quat::Identity,Foot=Quat::Identity;
        bool Active=false;
    } Fix[NightMaxFeet];
    for(int J=0;J<Rig.Feet.Num();++J)
    {
        auto& Lock=Plants[J];
        auto& F=Fix[J];
        const auto& Sole=Rig.Feet[J];
        const int End=Sole.Bone;
        F.Ankle=Rig.IsHound()?Rig.Parents[End]:End;
        F.Bend=Rig.Parents[F.Ankle];
        if(F.Bend<=0)continue;
        F.Root=Rig.Parents[F.Bend];
        Point At=Body.P[End]+Lengthen[J];
        if(Rig.IsCrawler())
        {
            // Reserve flexion for the end of a plant. On broad, flat
            // arthropods the measured rest pose can be only 3 cm short
            // of full reach. Set the row inward *before* taking weight.
            const Point Span=Rig.Rest[End]-Rig.Rest[F.Root];
            const float LengthCm=Length(Rig,F.Bend)+Length(Rig,F.Ankle);
            const float Setback=FMath::Clamp(Span.Size()-.867f*LengthCm,0.f,11.f);
            // A foot that plants far outside the shell must sweep a wide
            // arc around the moving hip. Bring the outer row in before a
            // turn, leaving enough spare flexion to reach the release.
            const float Tuck=FMath::Max(Swivel,PivotWeight*.92f)*FMath::Clamp(.224f*LengthCm,4.f,20.4f);
            At-=Span.GetSafeNormal2D()*GroundFactor*(Setback+Tuck);
        }
        Point Delta=Point::ZeroVector;
        const float Stance=Load[J];
        // Trace each stance pad at its planted XY, with its own slope.
        // A long dog can have its front paws and rear paws on different
        // triangles even while the capsule reports just one floor normal.
        F.Up=Normal;
        Quat TurnSole=Tilt;
        if(D.Ground && GroundFactor>.001f)
        {
            const Point Probe=At+CounterTurn.RotateVector(Lock.Correction);
            FNightGround::FPatch Patch;
            const bool Found=D.Ground->Sample(Probe,Patch);
            const Point Hit=Found?Patch.Up:Normal;
            const float PlaneZ=-(Probe.X*Normal.X+Probe.Y*Normal.Y)/Normal.Z;
            const float Desired=Found?Patch.Z-PlaneZ:0.f;
            const float Response=Weight(Dt,54.f);
            Lock.TerrainUp=Lock.HasGround?Unit(FMath::Lerp(CounterTurn.RotateVector(Lock.TerrainUp),Hit,Response),Hit):Hit;
            // Limit abrupt edge crossings while preserving exact height on
            // contiguous triangles. The motion filter can still bank above it.
            const float Reach=Rig.IsHuman()?21.f:Rig.IsCrawler()?24.f:19.f;
            const float Wanted=FMath::Clamp(Desired,-Reach,Reach);
            const float StepZ=FMath::Max(1.f,Dt*217.f);
            Lock.TerrainZ=Lock.HasGround?Lock.TerrainZ+FMath::Clamp(Wanted-Lock.TerrainZ,-StepZ,StepZ):Wanted;
            Lock.HasGround=true;
            F.Up=Lock.TerrainUp;
            F.Plane=F.Up|Point(Probe.X,Probe.Y,PlaneZ+Lock.TerrainZ);
            TurnSole=Quat::FindBetweenNormals(RelativeUp,F.Up);
        }
        else Lock.HasGround=false;
        const Quat Rotate=NightMotion::Turn(Quat::Identity,TurnSole,GroundFactor*Stance);
        F.Sole=Rotate*Yaw(PivotAngle[J])*Body.Q[End];
        if(F.Ankle!=End && !First && Dt>.0002f && Dt<.115f && D.Down<0.f && D.Win<0.f)
        {
            // Three-link legs have a separate pad orientation. A blended
            // stride can flip the pad even when Settle bounds all three
            // upstream links. Limit that turn before measuring the sole
            // support so the contact solve uses the actual displayed paw.
            const Quat Prior=Footing.Q[End];
            const float Gap=Prior.AngularDistance(F.Sole);
            const float Limit=FMath::DegreesToRadians(25.3f)*FMath::Min(2.75f,60.f*Dt);
            if(Gap>Limit)F.Sole=Quat::Slerp(Prior,F.Sole,Limit/Gap);
        }
        F.Foot=F.Ankle==End?F.Sole:Rotate*Body.Q[F.Ankle];
        const float ReachCm=Length(Rig,F.Bend)+Length(Rig,F.Ankle)+(F.Ankle!=End?Length(Rig,End):0.f);
        if(Rig.IsHuman() && Lock.HasSample && Stance>.08f && Dt<.115f)
        {
            // A rigid boot has a broad sole. Small amounts of captured ankle
            // roll can otherwise swap the contact from heel to toe every
            // frame. Carry part of the last world orientation through stance
            // and give the toe its freedom again before the swing.
            const Quat Prior=CounterTurn*Footing.Q[End];
            const float Distance=FMath::Max(.001f,F.Sole.AngularDistance(Prior));
            const float Range=FMath::DegreesToRadians(2.4f+10.1f*Ease(45.f,77.f,ReachCm)+19.4f*Swivel);
            const float Stay=Ease(.1f,.99f,Stance)*FMath::Exp(-Dt*3.15f);
            const float Share=FMath::Min(1.f,Range/Distance);
            F.Foot=F.Sole=NightMotion::Turn(F.Sole,Prior,Stay*Share);
            // Use the rotation the leg can realize in the current step.
            // A heel rotating around the capsule moves through a longer
            // arc than the ankle itself.
            const float Gap=FMath::Max(.001f,Footing.Q[End].AngularDistance(F.Sole));
            const float TravelLimit=FMath::DegreesToRadians(916.f)*Dt;
            if(Gap>TravelLimit)
                F.Foot=F.Sole=NightMotion::Turn(Footing.Q[End],F.Sole,TravelLimit/Gap);
        }
        // A long leg on a small body can come off a fast swing with
        // considerable horizontal motion. Reserve travel in proportion to
        // the leg's own reach while the pad transitions into a plant.
        // Blending a short walk with a long run can double the captured
        // stride while the uphill boot is carrying the full load. Give
        // longer legs room to absorb that pose change before toe-off.
        const float Reserve=Rig.IsHound()?Ease(29.f,43.f,ReachCm):Ease(36.f,71.f,ReachCm);
        // At the walk-to-run transition a long rear leg can still be
        // bearing weight when its filmed stride more than doubles. Reserve
        // correction travel for that extension until the paw actually lifts.
        const float LongLeg=Ease(42.f,58.f,ReachCm);
        const float LimitCm=Rig.IsHound()?11.4f+Reserve*6.1f+14.9f*LongLeg:FMath::Clamp(.68f*ReachCm,19.7f,58.f);
        if(Lock.HasSample && Dt<.115f && Stance>.1f)
        {
            // Match the floor velocity in local space during stance only.
            // During toe-off, bleed the small residual back into the swing.
            // The ankle moves during a planted toe roll. Constrain the same
            // vertex of the sole on both sides of this substep.
            Point Pivot=Point::ZeroVector;
            const Point Average=Lock.Contact.UnrotateVector(F.Up)+F.Sole.UnrotateVector(F.Up);
            float Bottom=BIG_NUMBER;
            for(auto Sample:Sole.Support)
            {
                float Projection=Sample|Average;
                if(Projection<Bottom){Pivot=Sample;Bottom=Projection;}
            }
            Delta=CounterTurn.RotateVector(Lock.Last+Lock.Contact.RotateVector(Pivot))-Step-At-F.Sole.RotateVector(Pivot);
            Delta.Z=0;
            // Include the arc about the capsule axis in the stride
            // budget. A boot far from centre sweeps much farther than
            // the hip in the same fraction of a second.
            const float Arc=FMath::DegreesToRadians(FMath::Abs(D.YawSpeed))*At.Size2D();
            Delta=Delta.GetClampedToMaxSize(4.f+Dt*(123.f+202.f*Reserve+Arc));
        }
        const bool Warm=Lock.HasSample;
        Lock.Last=At;
        Lock.Contact=F.Sole;
        Lock.HasSample=true;
        const float Drift=Rig.IsHound()?.72f:.21f;
        const float LoadEase=Rig.IsCrawler()?Ease(.41f,.98f,Stance)*.83f:0.f;
        const float Stepping=Ease(.001f,.511f,PivotWeight);
        float Fade=(1.f-Stance)*(1.f-LoadEase)*36.f+(Move<.05f?FMath::Lerp(1.43f,Drift,Stepping):Drift);
        const float Pivoting=Swivel*(1.f-Ease(16.f,119.f,D.Velocity.Size2D()))*(1.f-Stepping);
        // In a stationary turn let the outgoing step unwind before
        // gripping again. Otherwise a turn can pull a foot across the body.
        Fade+=Pivoting*19.f;
        // A turning paw swings out before accepting the next load. Applying
        // the ground lock before touchdown pulls it back towards the other
        // legs and leaves no reach to carry the latter half of the stance.
        // The landing layer extends the boot well before touchdown. It
        // must be free to swing into place while there is still air
        // under it. Taking horizontal load there drags the trailing foot
        // back by almost half a metre on a fast descent.
        const float AirGap=Rig.IsHuman() && D.Airborne && D.Velocity.Z<0.f?Ease(1.f,11.f,D.FloorDistance):0.f;
        const float Release=FMath::Max(AirGap,FMath::Max(Stepping,Rig.IsHuman()?0.f:Swivel)*
            (1.f-Ease(.31f,.935f,Lock.LastLoad)));
        const float PrevShift=Lock.Correction.Size();
        Lock.LastLoad=Stance;
        Fade+=Release*42.f;
        Lock.Correction=CounterTurn.RotateVector(Lock.Correction)*FMath::Exp(-Fade*Dt)+Delta*Stance*(1.f-Release);
        Lock.DisplayedLoad=FMath::Min(Stance*(1.f-AirGap),Lock.DisplayedLoad);
        if(Lock.DisplayedLoad>.25f)
        {
            // Integrate the contact from the last rendered frame. A change
            // from heel to toe between substeps must not turn the step into
            // a new plant with an unrelated point of support.
            Lock.Displayed=CounterTurn.RotateVector(Lock.Displayed)-Step;
            Lock.DisplayedRoll=CounterTurn*Lock.DisplayedRoll;
        }
        if(Warm && !First && Stance>.38f)
        {
            // Anchor the part of the boot taking the load to its actual
            // position last frame. The local IK target may have been out of
            // reach, particularly during the first step after landing.
            const Point Up=F.Sole.UnrotateVector(F.Up);
            float Lowest=BIG_NUMBER;
            Point Pad=Point::ZeroVector;
            for(Point P:Sole.Support)if((P|Up)<Lowest){Lowest=P|Up;Pad=P;}
            const Point Old=Footing.P[End]+Footing.Q[End].RotateVector(Pad);
            Point GoalPad=CounterTurn.RotateVector(Old)-Step;
            const float Stable=Ease(.67f,.98f,Lock.DisplayedLoad);
            GoalPad=FMath::Lerp(GoalPad,Lock.Displayed+Lock.DisplayedRoll.RotateVector(Pad),Stable);
            Point Extra=GoalPad-F.Sole.RotateVector(Pad)-At-Lock.Correction;
            Extra.Z=0;
            const float Grip=FMath::Max3(Stepping,Ease(8.f,104.f,D.Velocity.Size2D()),
                .95f*(1.f-Ease(.34f,.84f,Turn))*(1.f-Move));
            const float Plant=Ease(.39f,.994f,Stance)*Grip*(1.f-Pivoting*.68f)*(1.f-Release);
            // Changing from heel to toe during a turn can move the
            // loaded end of a long boot considerably farther than its ankle.
            const Quat PriorFoot=CounterTurn*Footing.Q[End];
            const float Angle=FMath::Max(F.Sole.AngularDistance(PriorFoot),
                Stable*F.Sole.AngularDistance(Lock.DisplayedRoll));
            const float RollArc=Angle*Pad.Size();
            Lock.Correction+=Plant*Extra.GetClampedToMaxSize(Dt*(352.f+426.f*Stable)+RollArc*1.2f);
        }
        // Give the outer boot room for its arc on a fast turn. The leg
        // reach solve below still constrains the actual ankle position.
        const float EdgeStep=Rig.IsHuman()?Ease(80.f,363.f,FMath::Abs(D.YawSpeed))*Ease(.51f,.95f,Stance):0.f;
        const float Unwind=Rig.IsHuman()?Stepping*Ease(.73f,.98f,Stance):0.f;
        const float TurnRoom=FMath::Max(Unwind*.96f,Swivel)*ReachCm*(Rig.IsCrawler()?.48f:.18f+.48f*EdgeStep+.17f*Unwind)+
            FMath::Max(Unwind,FMath::Min(1.f,Swivel*4.8f))*ReachCm*.095f;
        // The first grounded sole can already have travelled half of its
        // stance while unfolding from a glide. Retain that displacement
        // through toe-off. The leg reach limit below still applies.
        const float Recovery=D.Airborne?Arrival:1.f-Ease(.09f,.235f,Touchdown);
        const float LandRoom=Rig.IsHuman()?.51f*ReachCm*Recovery*Ease(125.f,310.f,-FlightZ):0.f;
        // Reserve the last two high-speed footfalls of a spring into a
        // run, while the filmed boot is still travelling forward.
        const float ExtraTravel=!D.Mallet && (Rig.IsHuman() || Rig.IsHound())?
            FMath::Min(.34f*ReachCm,17.f)*Ease(188.f,332.f,D.Velocity.Size2D())*Ease(.44f,.91f,Stance):0.f;
        // As a pivot ends keep the old arc available until the boot rolls
        // off the ground. Unwinding the correction with yaw alone can move
        // the loaded foot several centimetres in a single frame.
        const float SettleStep=Rig.IsHuman() && !D.Mallet?
            Ease(.68f,.97f,Stance)*FMath::Max(0.f,PrevShift-42.f*Dt):0.f;
        Lock.Correction=Lock.Correction.GetClampedToMaxSize(
            FMath::Max(SettleStep,LimitCm+TurnRoom+LandRoom+ExtraTravel));
        Point Goal=At+Lock.Correction;
        // Height of the lowest point of the *rotated* real boot above the plane.
        float Dist=BIG_NUMBER;
        const Point LocalNormal=F.Sole.UnrotateVector(F.Up);
        Point Toe=Point::ZeroVector;
        for(Point SupportPoint:Sole.Support)
        {
            const float Level=SupportPoint|LocalNormal;
            if(Level<Dist){Dist=Level;Toe=SupportPoint;}
        }
        // Aim the last height query at the edge of the boot which is
        // carrying weight. The surface is continuous even where the
        // capsule normal changes abruptly at a triangle boundary.
        if(D.Ground && Stance>.05f)
        {
            const Point Edge=Goal+F.Sole.RotateVector(Toe);
            FNightGround::FPatch Surface;
            if(D.Ground->Sample(Edge,Surface))
            {
                float Exact=F.Up|Point(Edge.X,Edge.Y,Surface.Z);
                if(Rig.IsHuman() && Stance>.37f)
                {
                    // A wide outsole can bridge a valley or an edge. Check
                    // the heel, toe and the two lateral edges against their
                    // actual triangles. Reuse contact for nearby points.
                    int Used=1;
                    Point Sites[5]={Toe};
                    for(const Point Dir:{Point(.28f,0,0),Point(-.28f,0,0),Point(0,.26f,0),Point(0,-.26f,0)})
                    {
                        const Point Bias=LocalNormal+Dir;
                        Point Rim=Toe;
                        float Best=Bias|Toe;
                        for(Point V:Sole.Support)if((Bias|V)<Best){Best=Bias|V;Rim=V;}
                        bool Seen=false;
                        for(int K=0;K<Used;++K)if((Sites[K]-Rim).SizeSquared()<8.f){Seen=true;break;}
                        if(Seen)continue;
                        Sites[Used++]=Rim;
                        const Point WorldPoint=Goal+F.Sole.RotateVector(Rim);
                        FNightGround::FPatch Patch;
                        if(D.Ground->Sample(WorldPoint,Patch))
                        {
                            const float Target=(F.Up|Point(WorldPoint.X,WorldPoint.Y,Patch.Z))-(LocalNormal|Rim)+Dist;
                            Exact=FMath::Max(Exact,Target);
                        }
                    }
                }
                F.Plane+=FMath::Clamp(Exact-F.Plane,-21.f,21.f)*Ease(.07f,.59f,Stance);
            }
        }
        const float Signed=(F.Up|Goal)+Dist-F.Plane;
        const float ReachZ=D.Ground?33.f:24.f;
        const float Dz=FMath::Clamp(-Signed/FMath::Max(.5f,F.Up.Z),-ReachZ,ReachZ);
        // Touch down before taking the full load. During a fast pivot
        // the two support forces cross while both soles meet the floor.
        const float Footfall=D.Ground?Ease(.16f,.89f,Stance):Stance;
        const float Contact=FMath::Lerp(Footfall,FMath::Max(Footfall,Ease(.04f,.55f,Stance)),PivotWeight);
        Goal.Z+=GroundFactor*Dz*(Dz>0?1.f:Contact);
        if(F.Ankle!=End)
        {
            // The metacarpal gives a short leg a third source of reach.
            // Roll it toward the line of support before fully extending the
            // elbow. The pad itself keeps the orientation from the video.
            const Point Pad=Rig.Rest[End]-Rig.Rest[F.Ankle];
            const Point From=F.Foot.RotateVector(Pad);
            const Point Toward=Goal-Body.P[F.Root];
            const float Demand=(Toward-From).Size()/(Length(Rig,F.Bend)+Length(Rig,F.Ankle));
            const float Adjust=.74f*Ease(.68f,1.035f,Demand)+
                .22f*Ease(.986f,1.22f,Demand)*Ease(.56f,.95f,Stance)*Swivel;
            const auto Swing=Quat::FindBetweenNormals(Unit(From),Unit(Toward));
            F.Foot=NightMotion::Turn(Quat::Identity,Swing,Adjust)*F.Foot;
            Goal-=F.Foot.RotateVector(Pad);
        }
        if(Rig.IsCrawler())
        {
            // A splayed leg can approach full reach almost parallel to the
            // ground. Make room during the step instead of pulling the whole
            // shell down when a single unweighted pad reaches its limit.
            const Point Hip=Body.P[F.Root];
            Point Toward=Goal-Hip;
            const float Zone=Ease(.56f,.98f,Stance);
            const float Radius=(Length(Rig,F.Bend)+Length(Rig,F.Ankle))*(.959f+.037f*Zone);
            const float Available=FMath::Sqrt(FMath::Max(16.f,FMath::Square(Radius)-FMath::Square(Toward.Z)));
            const float Extent=FMath::Max(.01f,Toward.Size2D());
            const float Excess=Extent-Available;
            const float Correction=.5f*(Excess+FMath::Sqrt(Excess*Excess+2.07f));
            const float Dependent=D.Mallet?0.f:Ease(.34f,.93f,Stance)*GroundFactor;
            Goal-=Point(Toward.X,Toward.Y,0)*FMath::Min(.61f,Correction/Extent)*(1.f-.94f*Dependent);
        }
        F.Goal=Goal;
        const Point Axis=Unit(Body.P[F.Ankle]-Body.P[F.Root]);
        const Point ToKnee=Body.P[F.Bend]-Body.P[F.Root];
        const float Sign=J%2?-1.f:1.f;
        Point Preferred(Rig.IsHound() && J<2?-1.f:1.f,.081f*Sign,0);
        if(Rig.IsCrawler())
        {
            const Point RestAxis=Unit(Rig.Rest[End]-Rig.Rest[F.Root]);
            const Point Leg=Rig.Rest[F.Bend]-Rig.Rest[F.Root];
            Preferred=Unit(Leg-RestAxis*(RestAxis|Leg)+Point::UpVector*1.5f,Point::UpVector);
        }
        F.Pole=ToKnee-Axis*(Axis|ToKnee);
        F.Pole+=Preferred*FMath::Max(0.f,2.7f-F.Pole.Size());
        if(Rig.IsHound() || Rig.IsCrawler())
        {
            // Follow the filmed swivel unless its lever shrinks to a line.
            // Keep front elbows and hind knees on their own side of that line.
            const Point Direction=Unit(Preferred-Axis*(Preferred|Axis),Preferred);
            const float SignedBend=F.Pole|Direction;
            F.Pole+=Direction*FMath::Max(0.f,2.68f-SignedBend);
            F.Pole=Unit(F.Pole,Direction)+(Rig.IsCrawler()?.26f:.49f)*Direction;
        }
        // Keep part of a runner's extension in reserve. Otherwise the
        // end of a fully loaded step straightens the knee just as the
        // foot begins to lift and the shin snaps through a straight line.
        const float ReachRatio=Rig.IsHound()?(D.Mallet?.962f:.93f):Rig.IsHuman()?.987f-.042f*Ease(202.f,526.f,Travel.Size2D()):.987f;
        const float Reach=(Length(Rig,F.Bend)+Length(Rig,F.Ankle))*ReachRatio;
        const Point Gap=Body.P[F.Root]-Goal;
        const float Over=Gap.Z-FMath::Sqrt(FMath::Max(0.f,FMath::Square(Reach)-Gap.SizeSquared2D()));
        if(D.Ground && Rig.IsHuman())
        {
            // Give the trailing leg room before the support point drops
            // behind the pelvis on an uphill sprint.
            const float Rise=FMath::Max(0.f,-(FloorUp|Point(Travel.X,Travel.Y,0)))/FMath::Max(.58f,FloorUp.Z);
            const float Slope=Ease(90.f,445.f,Rise)*Move*GroundFactor;
            const float Preload=FMath::Min(13.2f,.183f*Reach)*Slope;
            Lower=FMath::Max3(Lower,Preload,(Over+3.f*Slope)*Ease(.23f,.86f,Stance));
        }
        else Lower=FMath::Max(Lower,Over*Stance);
        F.Active=true;
    }
    Lower=FMath::Clamp(Lower,0.f,Rig.IsHound()?(D.Mallet?6.f:7.6f):Rig.IsCrawler()?(D.Mallet?4.7f:5.6f):D.Ground?24.f:18.f);
    const float Drop=Weight(Dt,Rig.IsCrawler()?18.f:Lower>PelvisAdjust?(Rig.IsHound()?42.f+44.f*Swivel:82.f):17.f)*(Lower-PelvisAdjust);
    // Share a large landing compression over several steps. Short legs
    // can ask for full extension in a single frame of a fast stride.
    PelvisAdjust+=Rig.IsHuman() && !First?FMath::Clamp(Drop,-Dt*321.f,Dt*315.f):Drop;
    // The mallet film contains a real weight transfer. Apply it after
    // reading the planted soles and before solving the hips and knees.
    // Suppress excess lowering on an already bent or fast-moving stance.
    Point LoadShift=Point::ZeroVector;
    if(Rig.IsHuman() && D.Mallet && D.Swing>0.f && D.Swing<1.f && !D.Gliding &&
        D.Heal<0 && D.Down<0 && D.Win<0 && Rig.Swing.Takes.Num())
    {
        const int Take=FMath::Max(0,D.Stroke)%Rig.Swing.Takes.Num();
        Rig.Swing.Takes[Take].Sample(D.Swing,HammerFrame);
        const float Share=(1.f-.64f*Move)*(1.f-.72f*Crouch)*GroundFactor;
        LoadShift=HammerFrame.Root*Share;
        LoadShift.Z=FMath::Max(LoadShift.Z,-.134f*Rig.Dimensions.Z);
    }
    // On a fast turn a weighted paw can drift out of reach in a single
    // step. Share the remaining stretch with the pelvis before solving
    // the two-bone chain. Test after lowering, so a normal stride keeps
    // the motion from the source film and both shoulders move together.
    if(Rig.IsHound() || Rig.IsHuman() || Rig.IsCrawler())
    {
        Point Wanted=Point::ZeroVector;
        float Sum=0.f;
        if(!D.Mallet && HammerBlend<=0.f && !D.Airborne && D.Down<0.f && D.Win<0.f)
        {
            for(int J=0;J<Rig.Feet.Num();++J)
            {
                const auto& F=Fix[J];
                if(!F.Active || Load[J]<.43f)continue;
                const float Span=Length(Rig,F.Bend)+Length(Rig,F.Ankle);
                const Point Target=F.Goal-Body.P[F.Root]+Point(0,0,PelvisAdjust);
                const float Over=Target.Size()-(Rig.IsCrawler()?.965f:Rig.IsHound()?.929f:.966f)*Span;
                if(Over<=0.f)continue;
                const float W=Ease(.49f,.975f,Load[J]);
                Wanted+=Unit(Target)*FMath::Min(Over,(.34f+.14f*Swivel)*Span)*W;
                Sum+=W;
            }
        }
        Wanted/=FMath::Max(1.f,Sum);
        const bool Entering=Wanted.SizeSquared()>ReachShift.SizeSquared() || (Wanted|ReachShift)<0.f;
        const Point From=CounterTurn.RotateVector(ReachShift);
        const Point Delta=(Wanted-From)*Weight(Dt,Entering?124.f:18.f);
        ReachShift=From+Delta.GetClampedToMaxSize((Entering?269.f+29.f*Swivel:178.f)*Dt);
        if(ReachShift.SizeSquared()<.00001f)ReachShift=Point::ZeroVector;
        LoadShift+=ReachShift;
    }
    if(PelvisAdjust>.001f || !LoadShift.IsNearlyZero())
    {
        Out.Root+=LoadShift;
        Out.Root.Z-=PelvisAdjust;
        Body.From(Rig,Out);
    }
    for(int J=0;J<Rig.Feet.Num();++J)
    {
        const FFix& F=Fix[J];
        if(!F.Active)continue;
        const int End=Rig.Feet[J].Bone;
        if((F.Goal-Body.P[F.Ankle]).SizeSquared()>.0001f)
            Body.TwoBones(Rig,F.Root,F.Bend,F.Ankle,F.Goal,F.Pole,Out);
        Body.PointJoint(Rig,F.Ankle,F.Foot,Out);
        if(End!=F.Ankle)Body.PointJoint(Rig,End,F.Sole,Out);
        if(First || Dt<.0002f || D.Down>=0 || D.Win>=0)continue;
        if(Rig.IsHound() || Rig.IsCrawler())
        {
            Settle(Rig,Out,J,F.Root,F.Bend,F.Ankle,F.Up,F.Plane,GroundFactor,Dt);
            continue;
        }
        // On the two-link human leg the ankle itself is the pivot.
        const Point OldFoot=Body.P[End];
        // Once the back foot is unloaded, the forward swing owns its
        // horizontal motion. Pulling it back to a fading ground target
        // forces the shin to reverse at toe-off, especially uphill.
        // When a plush body has very short legs, one strafe step can
        // touch down in two frames. Begin convergence before full load.
        const float ShortLeg=1.f-Ease(43.f,55.f,Length(Rig,F.Bend)+Length(Rig,F.Ankle));
        const float HoldPad=Ease(.543f-.4f*ShortLeg,.987f,Load[J]);
        const int Links[]={F.Root,F.Bend,F.Ankle};
        // Integrate angular velocity, keeping the recorded heel contact
        // at touchdown. Frame-rate independent critical damping reduces
        // changes of direction near full extension at the top of a slope.
        const float W=187.f+214.f*ShortLeg;
        const float U=FMath::Min(Dt*W,12.f);
        const float Decay=FMath::Exp(-U);
        const float Response=1.f-(1.f+U)*Decay;
        const float Lock=Ease(.065f,.85f,Load[J]);
        for(int I=0;I<3;I++)
        {
            const int Joint=Links[I];
            auto& Momentum=Plants[J].Travel[I];
            const Quat Prev=Footing.Q[Joint];
            const Quat Delta=Body.Q[Joint]*Prev.Inverse();
            Point V(Delta.X,Delta.Y,Delta.Z);
            const float Sin=V.Size();
            const float Angle=2.f*FMath::Atan2(Sin,FMath::Abs(Delta.W));
            V*=Delta.W<0?-Angle/FMath::Max(1.e-9f,Sin):Angle/FMath::Max(1.e-9f,Sin);
            const Point Smooth=V*Response+Momentum*(Dt*Decay);
            Point Applied=FMath::Lerp(Smooth,V,Lock);
            if(I<2 && Lock<.99f)
            {
                const float Budget=FMath::DegreesToRadians(20.f)*3600.f*Dt*Dt;
                const Point Prior=Plants[J].Spin[I]*Dt;
                const Point Bounded=Prior+(Applied-Prior).GetClampedToMaxSize(Budget);
                Applied=FMath::Lerp(Bounded,Applied,.17f+.83f*Lock);
            }
            const float LengthRad=Applied.Size();
            const float Limit=Dt*FMath::DegreesToRadians(I==2?1010.f:1080.f+674.f*ShortLeg);
            const float Soft=Limit*.68f;
            const float AngularStep=LengthRad>Soft?Soft+.32f*Limit*FMath::Tanh((LengthRad-Soft)/(.32f*Limit)):LengthRad;
            const Point Axis=Unit(Applied);
            const Quat Result=LengthRad>1.e-6f?Quat(Axis,AngularStep)*Prev:Prev;
            if(I<2)Plants[J].Spin[I]=Axis*(AngularStep/Dt);
            const Point Speed=(V*(W*U)+Momentum*(1.f-U))*Decay;
            Momentum=FMath::Lerp(Speed,V/Dt,Lock).GetClampedToMaxSize(19.1f);
            Body.PointJoint(Rig,Joint,Result,Out);
        }
        const Quat Roll=Body.Q[End];
        Point Correct=FMath::Lerp(Body.P[End],OldFoot,HoldPad);
        const Point Up=Roll.UnrotateVector(F.Up);
        float Gap=BIG_NUMBER;
        for(Point V:Rig.Feet[J].Support)Gap=FMath::Min(Gap,Up|V);
        const float Below=F.Plane-Gap-(F.Up|Correct);
        if(Below>0)Correct.Z+=GroundFactor*Below/FMath::Max(.5f,F.Up.Z);
        if((Correct-Body.P[End]).SizeSquared()<.0004f)continue;
        // The old thigh vector contains an axial component that can
        // reverse a shallow bend when the toe touches down. Preserve
        // swivel as the shin is steered onto the contact plane.
        const Point Upper=Body.P[F.Bend]-Body.P[F.Root];
        const Point From=Unit(Body.P[End]-Body.P[F.Root]);
        const Point To=Unit(Correct-Body.P[F.Root]);
        const Point Bend=Quat::FindBetweenNormals(From,To).RotateVector(Upper-From*(From|Upper));
        const Point Pole=FMath::Lerp(Upper-To*(To|Upper),Bend,ShortLeg);
        Body.TwoBones(Rig,F.Root,F.Bend,F.Ankle,Correct,Pole,Out);

        // The second ankle solve can undo all the damping above when a
        // heel touches down close to full extension. Share a fast bend
        // over the next frames. Then tilt the two links as a unit to meet
        // the same sole plane, without sliding the pole through the leg.
        const float BendBudget=FMath::DegreesToRadians(26.f)*60.f*Dt;
        const Quat A=Body.Q[F.Root],B=Body.Q[F.Bend];
        const float HipAngle=Footing.Q[F.Root].AngularDistance(A);
        const float KneeAngle=Footing.Q[F.Bend].AngularDistance(B);
        if(FMath::Max(HipAngle,KneeAngle)>BendBudget*.72f)
        {
            auto Smooth=[&](int Bone,Quat Goal,float Arc)
            {
                if(Arc<=BendBudget*.72f)return Goal;
                const float Limit=BendBudget*(.72f+.28f*FMath::Tanh((Arc/BendBudget-.72f)/.28f));
                return NightMotion::Turn(Footing.Q[Bone],Goal,FMath::Min(1.f,Limit/Arc));
            };
            const Quat Hip=Smooth(F.Root,A,HipAngle);
            const Quat Knee=Smooth(F.Bend,B,KneeAngle);
            const Point Leg=Hip.RotateVector(Rig.Rest[F.Bend]-Rig.Rest[F.Root])+
                Knee.RotateVector(Rig.Rest[F.Ankle]-Rig.Rest[F.Bend]);
            const float Span=FMath::Max(.1f,Leg.Size());
            const float Dot=Leg|F.Up;
            const float Elevation=FMath::Clamp((Body.P[End]-Body.P[F.Root])|F.Up,-Span,Span);
            const Point Side=Unit(Leg-F.Up*Dot,Point::ForwardVector);
            const Point Result=F.Up*Elevation+Side*FMath::Sqrt(FMath::Max(0.f,Span*Span-Elevation*Elevation));
            const Quat Adjust=Quat::FindBetweenNormals(Leg/Span,Result/Span);
            Body.PointJoint(Rig,F.Root,Adjust*Hip,Out);
            Body.PointJoint(Rig,F.Bend,Adjust*Knee,Out);
            Body.PointJoint(Rig,F.Ankle,Roll,Out);
        }
    }
}

void FNightAnimator::WrapSleeve(const FNightRig& Rig,FNightFrame& Out,float Release)
{
    const auto& A=Arms[1];
    UnbracedLead=Out.Rotations[A.Clavicle];
    if(Chest<0 || Rig.Stock.ChestPlanes.IsEmpty())return;
    // Start at the filmed bend. If the sleeve cuts into this particular
    // torso, first fold around it, then offer the collar for a long reach.
    const Point C=Body.P[A.Clavicle],S=Body.P[A.Shoulder];
    const Point E=Body.P[A.Elbow],W=Body.P[A.Wrist];
    const Point Origin=Body.P[Chest];
    const Quat Facing=Body.Q[Chest];
    const float Gap=Rig.Stock.SleeveGap(Facing.UnrotateVector(E-Origin),Facing.UnrotateVector(W-Origin));
    const float Link=FMath::Min((S-E).Size(),(W-E).Size());
    const float Room=FMath::Clamp(.15f*Link,2.4f,5.6f);
    // The empty hand follows a recorded path on reloads, but its elbow
    // still needs clearance. The fixed endpoint keeps the magazine seated.
    const float Wanted=FMath::Clamp((Room-Gap)/FMath::Max(4.f,.30f*Link),0.f,1.f)*(1.f-.13f*Release);
    // Place() can run several times for floor/face clearances. Only commit
    // once after the accepted pass, using the same clock as stock relief.
    const float Follow=FMath::Lerp(SupportArc,Wanted,Weight(MotionStep,29.f));
    NextSupportArc=First || !HasLead?Wanted:
        FMath::Clamp(Follow,SupportArc-3.2f*MotionStep,SupportArc+5.25f*MotionStep);
    if(NextSupportArc<.0001f || Link<1.f)return;
    const Point Along=Unit(W-S);
    const Point Pole=Unit(E-S-Along*(Along|(E-S)),-Facing.GetUpVector());
    const float Extension=(W-S).Size()/((S-E).Size()+(W-E).Size());
    const float Advance=NextSupportArc*(.248f+.121f*Ease(.78f,.96f,Extension));
    const Quat Roll=Quat::FindBetweenNormals(Unit(S-C),Unit(W-C));
    const Quat Swing=NightMotion::Turn(Quat::Identity,Roll,FMath::Min(.65f,Advance/FMath::Max(.001f,Roll.GetAngle())));
    const Point Shoulder=C+Swing.RotateVector(S-C);
    const Point Axis=Unit(W-Shoulder);
    const Point Guide=Facing.RotateVector(Point(1.f,-.68f,0));
    const Point Bend=Unit(Pole-Axis*(Axis|Pole),Pole);
    const float Side=(Bend^Guide)|Axis;
    const float TurnOut=FMath::Atan2(FMath::Min(0.f,Side),FMath::Max(.20f,Bend|Guide));
    const Point Feed=Quat(Axis,FMath::Max(TurnOut,-1.06f)*NextSupportArc).RotateVector(Bend);
    // The new position must preserve both bone lengths with exactly the
    // original wrist. Keep the filmed solution if the interval collapses.
    const float Span=(W-Shoulder).Size();
    const float Upper=Length(Rig,A.Elbow),Lower=Length(Rig,A.Wrist);
    if(Span<FMath::Abs(Upper-Lower)+.04f || Span>Upper+Lower-.03f)return;
    Body.PointJoint(Rig,A.Clavicle,Swing*Body.Q[A.Clavicle],Out);
    Body.Child(Rig,A.Shoulder,Out);
    Body.TwoBones(Rig,A.Shoulder,A.Elbow,A.Wrist,W,Feed,Out);
}

void FNightAnimator::Hands(const FNightRig& Rig,FNightFrame& Out,Quat Look,float Release,int Gun)
{
    if(!Arms[0].IsBound || !Arms[1].IsBound)return;
    const int Shoulder=Arms[0].Shoulder;
    const Point Reach=Layer.Prop-Hold.P[Shoulder];
    Out.Prop=Body.P[Shoulder]+Look.RotateVector(Reach);
    const float S=Out.PropScale;
    const float Width=(Rig.Rest[Shoulder]-Rig.Rest[Arms[1].Shoulder]).Size();
    const float Broad=Ease(56.f,88.f,Width);
    if(Arms[0].WideCuff)
    {
        // Keep the stock inside the span and lift it over the rigid forearm
        // when the support hand lets go. Blend at the same instant as
        // the sockets so the elbow cannot jump as the weapon changes.
        const float Stock=FMath::Lerp(PreviousGun>0?1.f:0.f,IncomingGrip>0?1.f:0.f,Reseat);
        const float Rifle=FMath::Lerp(PreviousGun==2?1.f:0.f,IncomingGrip==2?1.f:0.f,Reseat);
        const Point Shift=Point(-8.f,-7.25f,10.f)*Stock+
            Point::UpVector*(14.f*Rifle*Ease(.15f,.85f,Release))-
            Point::RightVector*(3.8f*(1.f-Stock)*Release);
        Out.Prop+=Out.PropRotation.RotateVector(Shift);
    }
    const float Short=1.f-Ease(.73f,.88f,S);
    const float Pocket=1.f-Ease(.506f,.671f,S);
    if(Pocket>0.f)
    {
        // The large chin of a miniature figure leaves very little space
        // over the gun. Rotate the grip around its own centre as it aims
        // down. Swinging the entire forearm can bury the pad in the waist.
        const float Dip=Ease(.04f,.71f,-Out.PropRotation.GetForwardVector().Z);
        const Point Lift=Yaw(Twist).RotateVector(Point(12.f,4.8f,4.4f));
        const float Care=FMath::Max(Gun>0?1.f:.49f,Envelope);
        Out.Prop+=Pocket*(Dip*Lift+Yaw(Twist).RotateVector(Point(2.7f,1.88f,-.1f))*Care);
        const float Scope=Gun==4?1.f:EnvelopeGun==4?Envelope:Gun==3?.64f:EnvelopeGun==3?.64f*Envelope:0.f;
        Out.Prop+=Yaw(Twist).RotateVector(Point(4.44f,1.96f,1.38f))*(Pocket*Scope);
        const float Across=Ease(21.f,49.f,-Twist)*Ease(9.f,33.f,Elevate);
        Out.Prop-=Yaw(Twist).GetRightVector()*(2.76f*Pocket*Care*Across);
        const float LongArc=Pocket*Ease(.64f,1.f,Scope)*Across*(1.f-Ease(.30f,.86f,Release));
        Out.Prop+=Out.PropRotation.RotateVector(Point(.64f,2.33f,-.95f))*LongArc;
    }
    const float RailLimit=Gun==0?0.f:Gun==1?5.f+2.f*Pocket:Gun==2?9.f+3.f*Pocket:12.f+3.96f*Pocket;
    const float Natural=FMath::Min(CarryRail,RailLimit)*(1.f-Ease(0.f,.24f,Release));
    OnRail=Natural*S;
    Point Offset[2],Goal[2];
    float Radius[2];
    Quat Hand[2];
    Quat Flex=Quat::Identity;
    for(int K=0;K<2;++K)
    {
        const auto& A=Arms[K];
        Point Seated=(K?Support(Gun):Point(0,1.75,-1.25))+A.Seat[Gun];
        // Use the overlap of the two dissolve envelopes to change handle
        // position and wrist roll. Neither mesh is full-size at handoff.
        const bool Transfer=K==0 && PreviousGun!=IncomingGrip && Reseat>0.f && Reseat<1.f &&
            A.Calibrated[PreviousGun] && A.Calibrated[IncomingGrip];
        if(Transfer)Seated=Point(0,1.75,-1.25)+FMath::Lerp(A.Seat[PreviousGun],A.Seat[IncomingGrip],Reseat);
        // Keep the support glove on the pistol and shotgun until it
        // reaches around the trigger guard for the next cartridge.
        if(K && Arms[0].WideCuff)
        {
            if(Gun==0)Seated.Y+=.14f*(1.f-Release);
            if(Gun==3)Seated.Y+=.36f*(1.f-Release)-1.15f*Release;
        }
        if(K)Seated.X-=Natural;
        if(K && FollowingReload)Seated+=ReloadShift;
        else if(K && Release>0.f)
        {
            const float Sweep=FMath::Sin(PI*Release);
            const float Pad=FMath::Clamp(Length(Rig,A.Palm)/S*.59f,2.3f,8.8f);
            Seated=FMath::Lerp(Seated,Point(9.f,-10.2f,-13.7f),Ease(0,1,Release))+
                   Point(0,-.84f,-.76f)*Pad*Sweep;
        }
        Goal[K]=Out.PropRotation.RotateVector(Seated*S);
        Hand[K]=Look*Hold.Q[A.Wrist];
        // Blend in the frame of the grip. Two absolute rotations can take
        // distinct shortest paths during a crossfade even if their end
        // frames have identical contact. Only the free hand rolls away.
        if(A.Calibrated[Gun])
        {
            const float Departure=K?Ease(.011f,.163f+.064f*Pocket,Release):0.f;
            Quat GripFrame=Transfer?NightMotion::Turn(A.Contact[PreviousGun],A.Contact[IncomingGrip],Reseat):A.Contact[Gun];
            if(A.WideCuff)
            {
                // The slide passes the inside of a large cuff on reload.
                // A pistol-to-stock exchange also crosses the heel of
                // the hand. Roll around the palm without letting go.
                float Cant=!Gun && FollowingReload?-.17f*Out.Mechanism.Y:0.f;
                if(Transfer && (!IncomingGrip || !PreviousGun))
                    Cant-=.36f*(4.f*Reseat*(1.f-Reseat));
                if(Cant!=0.f)GripFrame=Quat(Point::UpVector,Cant)*GripFrame;
            }
            Hand[K]=NightMotion::Turn(Out.PropRotation*GripFrame,Hand[K],Departure);
        }
        if(K && Broad>0 && Gun>=2 && A.Sleeve[1]>=0)
        {
            // Keep the fingers in the measured grip while a thick metal
            // cuff rolls outside the magazine. The palm is the pivot.
            const auto Across=Out.PropRotation.GetRightVector();
            const Point PalmLine=Unit(Hand[K].RotateVector(Rig.Rest[A.Palm]-Rig.Rest[A.Wrist]));
            // Roll an oversized sleeve outside the scope. Relax the
            // wrist before changing weapons so the angle fades with
            // the old hold. The palm keeps its calibrated contact.
            const float Guard=Gun==4 && Arms[0].WideCuff?.5f*(1.f-Ease(.05f,.83f,Release)):0.f;
            const float Shield=Broad*(.118f+Guard);
            // While the other hand holds the shotgun grip the receiving
            // wrist passes under its base before the cell snaps home.
            const float Under=Gun==3?Broad*(Arms[0].WideCuff?.141f:.241f)*Ease(.33f,.842f,Out.Mechanism.X):0.f;
            const auto Spread=Across*Shield+Out.PropRotation.GetUpVector()*Under;
            Flex=Quat::FindBetweenNormals(PalmLine,Unit(PalmLine+Spread));
            Hand[K]=Flex*Hand[K];
        }
        Offset[K]=Goal[K]-Hand[K].RotateVector(Rig.Rest[A.Palm]-Rig.Rest[A.Wrist]);
        Radius[K]=.983f*(Length(Rig,A.Elbow)+Length(Rig,A.Wrist));
    }
    // A steep sight on a compact frame exposes the underside of the
    // rear plate to the shoulder. Lead the whole two-hand grip up in
    // the sight plane before sharing the reach or testing cheek room.
    if(Short>0.f && Gun>=3)
    {
        const float High=Ease(.479f,.815f,Out.PropRotation.GetForwardVector().Z);
        Out.Prop+=Out.PropRotation.GetUpVector()*(Short*High*(2.68f+1.5f*Pocket));
    }
    Out.Prop+=ClearFace(Rig,Out,Gun,2.7f);
    // A clavicle can protract. Use its swing before moving a tightly
    // shouldered stock or stretching either forearm beyond reach.
    for(int K=0;K<2;++K)
    {
        const auto& A=Arms[K];
        const Point Rest=Body.P[A.Shoulder]-Body.P[A.Clavicle];
        const Point ToWrist=Out.Prop+Offset[K]-Body.P[A.Shoulder];
        float Deficit=ToWrist.Size()-Radius[K];
        if(Deficit<=-11.f)continue;
        const float Needed=Deficit>12.f?Deficit+1.f:1.87f*FMath::Loge(1.f+FMath::Exp((Deficit+1.f)/1.87f));
        float Arc=.742f*FMath::Tanh(1.46f*Needed/(.742f*FMath::Max(2.f,Rest.Size())));
        const Quat Full=Quat::FindBetweenNormals(Unit(Rest),Unit(ToWrist));
        const float Blend=FMath::Min(.77f,Arc/FMath::Max(.001f,Full.GetAngle()));
        Body.PointJoint(Rig,A.Clavicle,NightMotion::Turn(Quat::Identity,Full,Blend)*Body.Q[A.Clavicle],Out);
        Body.Child(Rig,A.Shoulder,Out);
        // Let the palm roll towards the line of reach, especially on short
        // forearms. The point inside the hand stays fixed on the handle.
        const Point From=Hand[K].RotateVector(Rig.Rest[A.Palm]-Rig.Rest[A.Wrist]);
        const Point To=Out.Prop+Goal[K]-Body.P[A.Shoulder];
        const float Extend=(To-From).Size()-Radius[K];
        const Quat Assist=Quat::FindBetweenNormals(Unit(From),Unit(To));
        float Palm=FMath::Max(4.f,From.Size()*.91f);
        const float ArcLimit=A.Calibrated[Gun]?.004f:K?.018f:.028f;
        const float Delta=FMath::Max(.001f,Assist.GetAngle());
        const float Angle=.72f*Ease(-Palm,1.2f*Palm,Extend)*Delta;
        Hand[K]=NightMotion::Turn(Quat::Identity,Assist,ArcLimit*FMath::Tanh(Angle/ArcLimit)/Delta)*Hand[K];
        Offset[K]=Goal[K]-Hand[K].RotateVector(Rig.Rest[A.Palm]-Rig.Rest[A.Wrist]);
    }
    // The active surface on a stock can change between a shoulder and a
    // cheek. Limit protraction in rib space, then re-fit both hands at the
    // new reach. Keep the preceding frame fixed across floor solve passes.
    auto GuideShoulder=[&]()
    {
        if(!HasLead)return;
        for(int K=0;K<2;++K)
        {
            const auto& Arm=Arms[K];
            auto& Local=Out.Rotations[Arm.Clavicle];
            const Quat Prev=K?LeadShoulder:TrailShoulder;
            const float Angle=Prev.AngularDistance(Local);
            const float Budget=FMath::Max(.012f,FMath::DegreesToRadians(K?13.f:12.3f)*60.f*MotionStep);
            const float Free=K?.43f:.704f;
            if(Angle<Free*Budget)continue;
            const float Step=Budget*(Free+(1.f-Free)*FMath::Tanh((Angle/Budget-Free)/(1.f-Free)));
            Local=NightMotion::Turn(Prev,Local,FMath::Min(Step/Angle,1.f));
            Body.Child(Rig,Arm.Clavicle,Out);
            Body.Child(Rig,Arm.Shoulder,Out);
        }
    };
    GuideShoulder();
    for(int Pass=0;Pass<6;++Pass)
        for(int K=1;K>=0;--K)
        {
            const Point Rel=Out.Prop+Offset[K]-Body.P[Arms[K].Shoulder];
            if(Rel.SizeSquared()>FMath::Square(Radius[K]))Out.Prop-=Unit(Rel)*(Rel.Size()-Radius[K]);
        }
    // In a high aim the stock can reach the cheek even after the shoulder
    // swing. Give at the neck and keep the sight line on target.
    if(Neck>=0 && Head>=0 && Rig.Parents[Head]==Neck)
    {
        const float Near=1.f-Ease(.24f,3.05f,HeadGap(Rig,Out,Gun));
        if(Near>.001f)
        {
            const Quat Rock=Pitch(11.f*Near)*Quat(Point::ForwardVector,.093f*Near);
            Body.PointJoint(Rig,Neck,Rock*Body.Q[Neck],Out);
            Body.PointJoint(Rig,Head,NightMotion::Turn(Quat::Identity,Rock,.51f)*Body.Q[Head],Out);
        }
    }
    // Recheck the stock after clamping reach. Slide the support palm along
    // the handguard and protract either shoulder only as far as still needed.
    // This moves the stock off a short character's cheek at high elevations.
    if(Gun>0 || Chest>=0)
    {
        // First solve the right sleeve in its projected pose. The final arm
        // solve below also includes the reach needed to clear that surface.
        const auto& Right=Arms[0];
        const Point Upper=Hold.P[Right.Elbow]-Hold.P[Right.Shoulder];
        const Point Spine=Unit(Hold.P[Right.Wrist]-Hold.P[Right.Shoulder]);
        const Point Pole=Look.RotateVector(Upper-Spine*(Upper|Spine));
        Body.PointJoint(Rig,Right.Shoulder,Look*Hold.Q[Right.Shoulder],Out);
        Body.PointJoint(Rig,Right.Elbow,Look*Hold.Q[Right.Elbow],Out);
        Body.TwoBones(Rig,Right.Shoulder,Right.Elbow,Right.Wrist,Out.Prop+Offset[0],Pole,Out);
        Body.PointJoint(Rig,Right.Wrist,Hand[0],Out);
        Body.PointJoint(Rig,Right.Palm,Hand[0],Out);
        const Point Forward=Gun?Unit(Out.PropRotation.GetForwardVector()+Pocket*.93f*Yaw(Twist).GetForwardVector()):
            Unit(Out.Prop-Body.P[Chest]+Body.Q[Chest].GetForwardVector()*12.f);
        float Pressure=Rig.Stock.Advance(Rig,Body.P,Body.Q,Out,Gun,false,Forward);
        if(Envelope>0.f && EnvelopeGun>Gun)
        {
            // Start giving the incoming stock room before the silhouette
            // changes. A switch may add an entire buttplate in one tick.
            const float Incoming=Rig.Stock.Advance(Rig,Body.P,Body.Q,Out,EnvelopeGun,false,Forward);
            Pressure=FMath::Lerp(Pressure,FMath::Max(Pressure,Incoming),Envelope);
        }
        PadRequest=Pressure;
        // Leave room for a wide chest during fast changes of yaw. A short
        // arm reaches the end of the rail earlier and needs a little more
        // clearance at the front of the shoulder.
        const float Push=FMath::Clamp(Pressure*(1.219f+.162f*Pocket)+(.136f+.34f*Short+.479f*Pocket+.153f*Ease(10.f,12.4f,Length(Rig,Right.Palm)))*
            Ease(0.f,.67f,Pressure),0.f,23.f+4.2f*Broad);
        NextPad=First?Push:FMath::Clamp(Push,ShoulderPad-129.f*MotionStep,ShoulderPad+(242.f+54.f*Broad+93.f*Pocket+(38.f+106.f*Envelope)*Ease(10.f,12.4f,Length(Rig,Right.Palm)))*MotionStep);
        // A short two-handed grip can return under the chin during
        // reach projection, even when there is no stock behind it.
        const float Need=1.f-Ease(.88f,3.3f,HeadGap(Rig,Out,Gun));
        if(Need>.0001f || NextPad>.001f)
        {
            Point Desired=Out.Prop+Forward*NextPad+ClearFace(Rig,Out,Gun,2.8f)*Need;
            Point Span=Desired+Offset[1]-Body.P[Arms[1].Shoulder];
            float Slide=FMath::Clamp(1.15f*(Span.Size()-Radius[1]+.45f),0.f,
                (RailLimit-Natural)*S)*(1.f-Release);
            if(Pocket>0.f && Gun==4)
            {
                // A small character must pull the support hand back under
                // the receiver before the stock can swing past the arm.
                const float Pull=Release*Ease(.129f,.48f,Release)*(1.f-Ease(.59f,.93f,Release));
                Slide+=Pocket*Pull*FMath::Clamp(Span.Size()-Radius[1],0.f,(RailLimit-Natural)*S)*.73f;
            }
            OnRail=Natural*S+Slide;
            // The pad moves away from the shoulder. A second hand can
            // slide only along the rail, even on a steep downhill aim.
            const Point Along=Out.PropRotation.GetForwardVector()*Slide;
            Goal[1]-=Along;
            Offset[1]-=Along;
            for(int K=0;K<2;++K)
            {
                const auto& A=Arms[K];
                Point Rel=Desired+Offset[K]-Body.P[A.Shoulder];
                Point Clav=Body.P[A.Shoulder]-Body.P[A.Clavicle];
                const float Error=Rel.Size()-Radius[K];
                if(Error<=0)continue;
                auto ReachMore=Quat::FindBetweenNormals(Unit(Clav),Unit(Rel));
                float Rotate=FMath::Min(K?.472f:.39f,(Error+.14f)*1.54f/FMath::Max(2.f,Clav.Size()));
                float Alpha=FMath::Min(.71f,Rotate/FMath::Max(.001f,ReachMore.GetAngle()));
                Body.PointJoint(Rig,A.Clavicle,NightMotion::Turn(Quat::Identity,ReachMore,Alpha)*Body.Q[A.Clavicle],Out);
                Body.Child(Rig,A.Shoulder,Out);
            }
            GuideShoulder();
            for(int Pass=0;Pass<7;++Pass)
            {
                for(int K=1;K>=0;--K)
                {
                    const Point Rel=Desired+Offset[K]-Body.P[Arms[K].Shoulder];
                    if(Rel.SizeSquared()>FMath::Square(Radius[K]))Desired-=Unit(Rel)*(Rel.Size()-Radius[K]);
                }
            }
            PadTravel=Forward|(Desired-Out.Prop);
            Out.Prop=Desired;
        }
    }
    // Keep only the protraction here. The cuff and stock clearance
    // offsets below carry their own state and should not accumulate.
    NextTrail=Out.Rotations[Arms[0].Clavicle];
    // A raised knee can reach the cell when the player aims down
    // across a slope. Lift in prop space, then solve the same wrist
    // limits again. The stage pose is unchanged if the legs are clear. Evaluate after
    // stock advance which can push the grip back into the knee.
    const float Request=Rig.Stock.Raise(Rig,Body.P,Body.Q,Out,Gun);
    NextRoom=First?Request:FMath::Clamp(Request,LegRoom-128.f*MotionStep,LegRoom+(277.f+78.f*Short+67.f*Pocket)*MotionStep);
    if(NextRoom>.001f)
    {
        Out.Prop+=Out.PropRotation.GetUpVector()*NextRoom;
        // A long optic can now approach the chin. Preserve the same
        // clearance target while sharing the residual with both arms.
        const float Near=1.f-Ease(-1.8f,2.6f,HeadGap(Rig,Out,Gun));
        if(Near>.001f)Out.Prop+=ClearFace(Rig,Out,Gun,2.66f)*Near*Ease(0.f,2.f,NextRoom);
        if(Pocket>0.f && Gun && Release<.24f)
        {
            const Point Guide=Out.PropRotation.GetForwardVector();
            const Point Span=Out.Prop+Offset[1]-Body.P[Arms[1].Shoulder];
            const float Leverage=Unit(Span)|Guide;
            const float Free=FMath::Max(0.f,RailLimit*S-OnRail);
            const float Shift=FMath::Clamp((Span.Size()-Radius[1]+.36f)/FMath::Max(.18f,Leverage),0.f,Free)*
                Ease(.05f,.31f,Leverage)*Pocket*Ease(.0f,1.17f,NextRoom)*(1.f-Ease(.01f,.24f,Release));
            OnRail+=Shift;
            Goal[1]-=Guide*Shift;
            Offset[1]-=Guide*Shift;
        }
        for(int Pass=0;Pass<6;++Pass)
        for(int K=1;K>=0;--K)
        {
            const Point Rel=Out.Prop+Offset[K]-Body.P[Arms[K].Shoulder];
            if(Rel.SizeSquared()>FMath::Square(Radius[K]))Out.Prop-=Unit(Rel)*(Rel.Size()-Radius[K]);
        }
    }
    for(int K=0;K<2;++K)
    {
        const auto& A=Arms[K];
        const Point ToElbow=Hold.P[A.Elbow]-Hold.P[A.Shoulder];
        const Point Axis=Unit(Hold.P[A.Wrist]-Hold.P[A.Shoulder]);
        Point Pole=Look.RotateVector(ToElbow-Axis*(Axis|ToElbow));
        if(!K && Gun && Pocket>0.f)
        {
            // Keep the inside of a short right forearm below the butt
            // while the shoulder turns and the off hand releases the rail.
            const Point Across=Out.PropRotation.RotateVector(Point(-.05f,.78f,-.62f));
            const float Share=Pocket*(.537f+.162f*Release);
            Pole=FMath::Lerp(Pole,Across*FMath::Max(2.f,Pole.Size()),Share);
        }
        if(K && Broad>0 && Gun>=2)
        {
            // The magazine lies under the elbow of a very broad support
            // arm. Keep the palm fixed and open the angle to the forearm.
            float Open=Gun==3?.238f:Gun==2?.256f:.174f;
            if(Gun==3 && Arms[0].WideCuff)Open+=.31f*Release;
            Pole-=Out.PropRotation.GetRightVector()*(Open*Broad*Pole.Size());
        }
        if(K && Exchanging && Release>.24f && Radius[K]>1.f && Chest>=0 && !Rig.Stock.ChestPlanes.IsEmpty())
        {
            // At the middle of a swap the hand has left both receivers.
            // A socket pitched down and to the right can now lie behind
            // the belly. Carry the free wrist around the front instead,
            // rejoining the filmed path before the new grip closes.
            const Point Pivot=Body.P[Chest];
            const Quat Facing=Body.Q[Chest];
            const Point Joint=Facing.UnrotateVector(Body.P[A.Shoulder]-Pivot);
            const Point Wrist=Facing.UnrotateVector(Out.Prop+Offset[K]-Pivot);
            const float RadiusCm=Radius[K];
            const float Front=Rig.Stock.ChestPlanes[0].W+.16f*RadiusCm;
            // If the arm already passes under the waist, preserve its low arc.
            const float Above=Rig.Stock.ChestPlanes.Last().W+FMath::Lerp(Joint.Z,Wrist.Z,.34f);
            const float Share=Ease(.24f,.85f,Release)*Ease(.23f*RadiusCm,.47f*RadiusCm,Above);
            const float Want=Front-Wrist.X;
            const float Margin=.16f*RadiusCm;
            const float Lift=Want>=Margin?Want:
                FMath::Square(FMath::Max(Want+Margin,0.f))/(4.f*Margin);
            Point Pass=Wrist;
            Pass.X+=Lift;
            Pass.Y-=FMath::Min(.59f*Lift,FMath::Max(Wrist.Y-.28f*Joint.Y,0.f));
            Pass=Joint+(Pass-Joint).GetClampedToMaxSize(.975f*RadiusCm);
            const Point MoveAway=Facing.RotateVector(Pass-Wrist)*Share;
            Offset[K]+=MoveAway;
            Goal[K]+=MoveAway;
        }
        Body.PointJoint(Rig,A.Shoulder,Look*Hold.Q[A.Shoulder],Out);
        Body.PointJoint(Rig,A.Elbow,Look*Hold.Q[A.Elbow],Out);
        Body.TwoBones(Rig,A.Shoulder,A.Elbow,A.Wrist,Out.Prop+Offset[K],Pole,Out);
        if(K==1)WrapSleeve(Rig,Out,Release);
        Body.PointJoint(Rig,A.Wrist,Hand[K],Out);
        Body.PointJoint(Rig,A.Palm,A.Calibrated[Gun]?(K?Flex.Inverse()*Hand[K]:Hand[K]):Look*Hold.Q[A.Palm],Out);
        // When a long gun yields to the pistol, let the right arm
        // unwind over the remaining draw. Dropping its previous pad
        // correction in a single frame dislocates the collar.
        if(K==0 && (Gun>0 || CuffAngle>.0001f || EaseArm!=FVector4f(0,0,0,0)))
        {
            A.Pronation(Out);
            SetSleeve(A,Out,MotionStep,0.f);
            for(int J:A.Sleeve)if(J>=0)Body.Child(Rig,J,Out);
            const float Depth=Gun?Rig.Stock.Advance(Rig,Body.P,Body.Q,Out,Gun,true):0.f;
            const float Wanted=FMath::Min(.335f,Depth*.157f);
            NextAngle=First?Wanted:FMath::Clamp(Wanted,CuffAngle-1.64f*MotionStep,CuffAngle+2.91f*MotionStep);
            if(NextAngle>.001f)
            {
                // A short upper arm can carry its entire sleeve into the
                // stock. Lead from the shoulder to bend the arm, keeping
                // the wrist and palm at the exact same contact points.
                const Point Socket=Body.P[A.Shoulder]-Body.P[A.Clavicle];
                const Point To=Out.PropRotation.RotateVector(Unit(Point(-.12f,.53f,-1.f)));
                const Quat Arc=Quat::FindBetweenNormals(Unit(Socket),To);
                const float Scale=FMath::Min(.74f,NextAngle/FMath::Max(.001f,Arc.GetAngle()));
                const Point Target=Out.Prop+Offset[K];
                const Point Relative=Target-Body.P[A.Clavicle];
                Quat Swing=NightMotion::Turn(Quat::Identity,Arc,Scale);
                const float Limit=FMath::Square(Radius[K]*1.006f);
                if((Relative-Swing.RotateVector(Socket)).SizeSquared()>Limit)
                {
                    // Find the last feasible point on the cuff's arc.
                    // Dropping the whole bend at full reach causes a pop.
                    float Lo=0.f,Hi=Scale;
                    for(int I=0;I<9;++I)
                    {
                        const float Mid=(Lo+Hi)*.5f;
                        const Quat Trial=NightMotion::Turn(Quat::Identity,Arc,Mid);
                        if((Relative-Trial.RotateVector(Socket)).SizeSquared()<=Limit)Lo=Mid;
                        else Hi=Mid;
                    }
                    Swing=NightMotion::Turn(Quat::Identity,Arc,Lo);
                }
                if(!Swing.IsIdentity(1.e-6f))
                {
                    Body.PointJoint(Rig,A.Clavicle,Swing*Body.Q[A.Clavicle],Out);
                    Body.PointJoint(Rig,A.Shoulder,Body.Q[A.Shoulder],Out);
                    Body.PointJoint(Rig,A.Elbow,Body.Q[A.Elbow],Out);
                    Body.TwoBones(Rig,A.Shoulder,A.Elbow,A.Wrist,Target,Pole,Out);
                    Body.PointJoint(Rig,A.Wrist,Hand[K],Out);
                    Body.PointJoint(Rig,A.Palm,Hand[K],Out);
                }
            }
            // At the end of the support rail, the forward clearance can
            // still be limited by the far wrist. Use the remaining bend.
            A.Pronation(Out);
            SetSleeve(A,Out,MotionStep,0.f);
            for(int J:A.Sleeve)if(J>=0)Body.Child(Rig,J,Out);
            const Point To=Out.Prop+Offset[K];
            const Point JointStart=Body.P[A.Shoulder];
            const Point Pivot=JointStart-Body.P[A.Clavicle];
            const Point Hinge=Unit(To-JointStart);
            const Point Stem=Unit(Body.P[A.Elbow]-JointStart-Hinge*((Body.P[A.Elbow]-JointStart)|Hinge),Pole);
            const Quat Q0=Body.Q[A.Clavicle],Q1=Body.Q[A.Shoulder],Q2=Body.Q[A.Elbow];
            auto FitArm=[&](FVector4f Correction)
            {
                const Point Rotate(Correction.X,Correction.Y,Correction.Z);
                const Point Feed=Quat(Hinge,Correction.W).RotateVector(Stem);
                const Quat Swing(Unit(Rotate),Rotate.Size());
                const Point End=Body.P[A.Clavicle]+Swing.RotateVector(Pivot);
                const float Extra=(To-End).Size()-(To-JointStart).Size();
                const float Safety=FMath::Max(0.f,Radius[K]*(1.009f+.006f*Short)-(To-JointStart).Size());
                const float Share=Extra<.001f?1.f:FMath::Min(1.f,Safety/Extra);
                Body.PointJoint(Rig,A.Clavicle,NightMotion::Turn(Quat::Identity,Swing,Share)*Q0,Out);
                Body.PointJoint(Rig,A.Shoulder,Q1,Out);
                Body.PointJoint(Rig,A.Elbow,Q2,Out);
                Body.TwoBones(Rig,A.Shoulder,A.Elbow,A.Wrist,To,Feed,Out);
                Body.PointJoint(Rig,A.Wrist,Hand[K],Out);
                Body.PointJoint(Rig,A.Palm,Hand[K],Out);
                A.Pronation(Out);
                SetSleeve(A,Out,MotionStep,0.f);
                for(int J:A.Sleeve)if(J>=0)Body.Child(Rig,J,Out);
            };
            // At the crossing the new stock can reach the cuff in a
            // single rendered frame. Give the elbow a little extra speed
            // through that part of the draw, easing out with the grip.
            const float Cross=PreviousGun!=IncomingGrip?4.f*Reseat*(1.f-Reseat):0.f;
            const float Speed=7.68f+4.45f*Short+2.41f*Pocket+4.48f*Cross;
            // Wide mitts already have a fitted stock. On an overlong
            // collar, alternating corrections on opposite faces of the
            // buttplate can throw the shoulder several centimetres.
            if(!A.WideCuff)
                NextEaseArm=Rig.Stock.Relief(Rig,Body.P,Body.Q,Out,Gun,EaseArm,First?1.f:MotionStep*Speed,FitArm,NextPad);
        }
        GripResidual=FMath::Max(GripResidual,(Body.P[A.Palm]-Out.Prop-Goal[K]).Size());
    }
    if(Neck<0 || Head<0 || Rig.Parents[Head]!=Neck || Rig.Face.IsEmpty())return;
    // The combined arm reach can still oppose the desired offset at the
    // top of a sight. Use the actual closest part of the face to guide a
    // final small neck turn. Recheck before accepting every increment.
    float Gap=HeadGap(Rig,Out,Gun);
    float Reserve=.203f;
    for(int Pass=0;Pass<3 && Gap<1.72f && Reserve>.001f;++Pass)
    {
        const Quat BaseNeck=Body.Q[Neck],BaseHead=Body.Q[Head];
        const Point Rise=Body.P[Head]-Body.P[Neck];
        auto Trial=[&](const Point& Axis,float Angle)
        {
            Body.P[Head]=Body.P[Neck]+Quat(Axis,Angle).RotateVector(Rise);
            Body.Q[Head]=Quat(Axis,Angle*.71f)*BaseHead;
            return HeadGap(Rig,Out,Gun);
        };
        Point Gradient(0);
        for(int I=0;I<3;++I)
        {
            Point Axis(0);Axis[I]=1.f;
            const float Plus=Trial(Axis,.013f);
            const float Minus=Trial(Axis,-.013f);
            Gradient[I]=(Plus-Minus)/.026f;
        }
        const Point Axis=Unit(Gradient,Point::RightVector);
        float Angle=FMath::Clamp(1.12f*(1.79f-Gap)/FMath::Max(.44f,Gradient.Size()),0.f,Reserve);
        float Gain=Trial(Axis,Angle);
        for(int Step=0;Step<2 && Gain<Gap;++Step)
        {
            Angle*=.5f;
            Gain=Trial(Axis,Angle);
        }
        if(Gain<=Gap)Angle=0.f;
        Body.PointJoint(Rig,Neck,Quat(Axis,Angle)*BaseNeck,Out);
        Body.PointJoint(Rig,Head,Quat(Axis,.71f*Angle)*BaseHead,Out);
        if(Angle<.0001f)break;
        Reserve-=Angle;
        Gap=Gain;
    }
}

void FNightAnimator::Coils(const FNightRig& Rig,FNightFrame& Out,Quat Look,float Release,int Gun,float SkidPhase)
{
    if(!Arms[0].IsBound || !Arms[1].IsBound)return;
    Point Balance(0,0,.074f*Rig.Dimensions.Z);
    // Aim from the two occupied arms. Swinging the grip as far as the
    // barrel would sweep the outer free arm on a steep downhill shot,
    // or pin a long stock against the mantle on the return.
    const float Right=Ease(4.f,38.f,Twist);
    const float Slope=Look.GetForwardVector().Z;
    const float Dip=Ease(.04f,.65f,-Slope);
    const float Uphill=Ease(.18f,.65f,Slope);
    const Quat Lift=Yaw(-Twist*Right*(.147f+.591f*Dip+.264f*Uphill))*
        NightMotion::Turn(Quat::Identity,Look,.63f);
    Out.Prop=Body.P[0]+Balance+Lift.RotateVector(Layer.Prop-Hold.P[0]-Balance);
    // Our camera rides over the right shoulder. Bring the fore-end out
    // from under the mantle during sighted shots, within the measured reach
    // of both tentacles. Ease back in for magazine changes.
    const float Shoulder=Aim*(1.f-Release)*Rig.Dimensions.Z;
    Out.Prop+=Lift.RotateVector(Point(-.019f+.049f*Dip*Right,.153f-.078f*Dip*Right,.057f)*Shoulder);
    // When banking into a slide the closest part of the face can move
    // from cheek to forehead in one frame. Blend the candidate planes
    // more broadly before solving the grip, then use a tighter envelope
    // to verify the reachable position against the actual stock.
    constexpr float FaceMix=.25f,FaceRepeat=.47f;
    const float Lower=Ease(0.f,.25f,SkidPhase)*(1.f-Ease(.7f,1.f,SkidPhase));
    Out.Prop+=ClearFace(Rig,Out,Gun,3.f,FMath::Lerp(1.f,FaceMix,Lower));
    Out.Prop+=Rig.Belly.Extend(Rig,Body.P,Body.Q,Out,Gun,EnvelopeGun,Envelope);
    Point Offset[2],Root[2];
    float Len[2][8]={},Radius[2]={};
    for(int K=0;K<2;++K)
    {
        const auto* Bones=Arms[K].Links;
        const Point Grip=K?FMath::Lerp(Support(Gun),Point(8,-12,-9),Release):Point(0,.5,-.8);
        const Point Seated=K && FollowingReload?Support(Gun)+Arms[K].Seat[Gun]+ReloadShift:
                           Grip+Arms[K].Seat[Gun]*(K?1.f-Release:1.f);
        // With a long gun crossing the mantle the outer arm reaches
        // full extension first. Allow its curl to travel a short way
        // back along the fore-end, before the stock meets the eye.
        const float Slide=K && Gun==4?4.6f*Ease(23.f,44.f,Twist)*Ease(.5f,19.f,Elevate)*(1.f-Release):0.f;
        Offset[K]=Out.PropRotation.RotateVector((Seated-Point(Slide,0,0))*Out.PropScale+Point(0,K?-3.65f:3.65f,0));
        Root[K]=Body.P[Bones[0]];
        for(int I=1;I<=7;++I)
        {
            Len[K][I]=Length(Rig,Bones[I]);
            Radius[K]+=Len[K][I];
        }
    }
    for(int Pass=0;Pass<6;++Pass)
        for(int K=1;K>=0;--K)
        {
            Point Rel=Out.Prop+Offset[K]-Root[K];
            float Max=.969f*Radius[K];
            if(Rel.SizeSquared()>Max*Max)Out.Prop-=Unit(Rel)*(Rel.Size()-Max);
        }
    // At high elevation the reach constraint can pull the stock back
    // against one eye. Slide the grasp along the tangent plane to the
    // head. Each arm cuts a disk out of that plane. Stay inside both.
    const float Face=HeadGap(Rig,Out,Gun);
    if(Face<3.4f)
    {
        const Point Clear=ClearFace(Rig,Out,Gun,2.72f,FMath::Lerp(1.f,FaceRepeat,Lower));
        const Point N=Unit(Clear);
        const Point StartGrip=Out.Prop;
        const Point Plane=StartGrip+Clear;
        Point Candidate=Plane;
        for(int Pass=0;Pass<3;++Pass)for(int K=1;K>=0;--K)
        {
            const Point Center=Root[K]-Offset[K];
            const float Height=(Plane-Center)|N;
            const float RadiusHere=.969f*Radius[K];
            const float Free=FMath::Sqrt(FMath::Max(0.f,RadiusHere*RadiusHere-Height*Height));
            const Point Radial=Candidate-(Center+N*Height);
            Candidate=Center+N*Height+Radial.GetClampedToMaxSize(Free);
        }
        const float Need=1.f-Ease(1.41f,3.4f,Face);
        const float ArcLimit=12.f+8.9f*Ease(24.f,43.f,Twist)*Ease(3.f,23.f,Elevate);
        Out.Prop=StartGrip+Need*(Candidate-StartGrip).GetClampedToMaxSize(ArcLimit);
        for(int Pass=0;Pass<3;++Pass)for(int K=1;K>=0;--K)
        {
            const Point Center=Root[K]-Offset[K];
            Out.Prop=Center+(Out.Prop-Center).GetClampedToMaxSize(.969f*Radius[K]);
        }
    }
    // Transport the observed shoulder-to-grip curve. Warm-start FABRIK with
    // that curve and retain both distal curls around the moving handle.
    for(int K=0;K<2;++K)
    {
        const auto* Bones=Arms[K].Links;
        const Point Goal=Out.Prop+Offset[K];
        Point Arc[8];
        const Quat Swing=Quat::FindBetweenNormals(Unit(Hold.P[Bones[7]]-Hold.P[Bones[0]]),Unit(Goal-Root[K]));
        for(int I=0;I<8;++I)Arc[I]=Root[K]+Swing.RotateVector(Hold.P[Bones[I]]-Hold.P[Bones[0]]);
        // Place the incoming link in the same frame as the wrapped tip.
        // Following only the pin would let this link cut across the receiver
        // on steep shots. Limit the tangent to what the other six links
        // can reach from the current mantle, reserving a small amount of bend.
        const float End=Len[K][7],Free=(Radius[K]-End)*.973f;
        const float Distance=(Root[K]-Goal).Size();
        const Point Along=Unit(Root[K]-Goal);
        const float Minimum=(Distance*Distance+End*End-Free*Free)/FMath::Max(.01f,2.f*Distance*End);
        Point Tangent=Look.RotateVector(Unit(Hold.P[Bones[6]]-Hold.P[Bones[7]]));
        const float Dot=Along|Tangent;
        // Ease from the tracked direction onto the planar reach cone.
        // A hard maximum makes a fully extended wrist flick when the
        // support arm returns to the stock during a high reload.
        const float Band=K?.286f:.19f;
        if(Dot<Minimum+Band)
        {
            const Point Side=Unit(Tangent-Along*Dot);
            const float Blend=FMath::Max(0.f,Band+Dot-Minimum);
            const float Bound=FMath::Clamp(Minimum+.25f*Blend*Blend/Band,-1.f,1.f);
            Tangent=Along*Bound+Side*FMath::Sqrt(1.f-Bound*Bound);
        }
        const Point Pin=Goal+Tangent*End;
        const Point Stretch=Pin-Arc[6];
        for(int I=1;I<=6;++I)Arc[I]+=Stretch*(float(I)/6.f);
        Arc[7]=Goal;
        auto PinWrist=[&]()
        {
            for(int Pass=0;Pass<96 && (Pass==0 || (Pin-Arc[6]).SizeSquared()>.000025f);++Pass)
            {
                Arc[6]=Pin;
                for(int I=5;I>=0;--I)Arc[I]=Arc[I+1]+Unit(Arc[I]-Arc[I+1])*Len[K][I+1];
                Arc[0]=Root[K];
                for(int I=1;I<=6;++I)Arc[I]=Arc[I-1]+Unit(Arc[I]-Arc[I-1])*Len[K][I];
            }
            for(int I=0;I<7;++I)
            {
                const Quat Transport=I==6?Look:Swing;
                Body.PointJoint(Rig,Bones[I],Transport*Hold.Q[Bones[I]],Out);
                Body.AimJoint(Rig,Bones[I],Bones[I+1],Arc[I+1],Out);
            }
            for(int I=7;I<10;++I)Body.PointJoint(Rig,Bones[I],Look*Hold.Q[Bones[I]],Out);
        };
        // With a rapidly shifting pole the shortest bend can jump to
        // either side of the fore-end. Continue the previous curvature
        // relative to this frame's shoulder, then solve to the new pin.
        auto& Arm=Arms[K];
        if(Arm.Bent && K==1 && MotionStep>0 && FollowingReload)
        {
            const float Keep=FMath::Exp(-MotionStep*34.f)*Ease(.035f,.53f,Release);
            for(int I=1;I<=5;++I)
            {
                const Point Prior=Root[K]+Arm.Curve[I-1];
                Arc[I]=FMath::Lerp(Arc[I],Prior,Keep*(1.f-.36f*Ease(3.f,6.f,I)));
            }
        }
        PinWrist();
        // Keeping a grip does not clear the whole arm. When aiming down,
        // the inside of a loop can touch the stage long before the muzzle.
        // Lift the affected links with a tent profile, anchored at the web
        // and the wrist. Project back onto the measured segment lengths.
        const float Pad=1.56f*(1.f-Ease(.03f,.3f,Air));
        // The active arm curves under the butt as the stock comes up
        // on a reload. Reserve the space on the underside of the stock
        // while keeping the filmed wrap at each end of the chain.
        const float Butt=Gun==4?32.f:Gun==3?30.f:Gun==2?28.f:17.f;
        const float Scale=FMath::Max(.01f,Out.PropScale);
        const Point Under=-Out.PropRotation.GetUpVector();
        const bool CheckButt=K==0 && Gun!=0;
        for(int Pass=0;Pass<4 && (Pad>.001f || CheckButt);++Pass)
        {
            float Raised[6]={},Bowed[6]={};
            for(const auto& Sample:Rig.Belly.Wrap[K])
            {
                if(Sample.Zone>5)continue;
                const auto& V=Rig.Surface.Vertices[Sample.Vertex];
                Point At(0);
                for(int L=0;L<4;++L)if(V.Weight[L])
                {
                    const int J=V.Joint[L];
                    At+=float(V.Weight[L])*(Body.P[J]+Body.Q[J].RotateVector(V.Bind-Rig.Rest[J]));
                }
                At/=255.f;
                const float Push=Pad>.001f?FMath::Max(0.f,Pad-(FloorUp|At)):0.f;
                float Depth=0;
                if(CheckButt && Sample.Zone<5)
                {
                    const Point Position=Out.PropRotation.UnrotateVector(At-Out.Prop)/Scale;
                    const float Range=FMath::Min(9.5f-FMath::Abs(Position.X+Butt-1.83f),9.5f-FMath::Abs(Position.Y));
                    Depth=Scale*FMath::Max(0.f,FMath::Min3(Range*1.57f,Position.Z+6.9f,17.f-Position.Z));
                    // Leave room under the rear grip for the unwrapped
                    // portion of the arm on the way to the fore-end.
                    const float Handle=FMath::Min(8.14f-FMath::Abs(Position.X+1.31f),7.57f-FMath::Abs(Position.Y));
                    Depth=FMath::Max(Depth,Scale*FMath::Max(0.f,FMath::Min3(Handle*1.67f,Position.Z+15.25f,-1.f-Position.Z)));
                }
                if(Push+Depth<=0.f)continue;
                const int J=Sample.Zone;
                // A moment arm close to the base has limited leverage.
                const float R=FMath::Clamp(((At-Arc[J])|(Arc[J+1]-Arc[J]))/
                                        FMath::Max(1.f,Len[K][J+1]*Len[K][J+1]),0.f,1.f);
                const float Apex=FMath::Clamp(J+R,1.f,5.f);
                const float Amount=FMath::Min(Push*1.16f,4.f);
                for(int L=1;L<=5;++L)
                {
                    const float Factor=FMath::Min(L/Apex,(6.f-L)/(6.f-Apex));
                    Raised[L]=FMath::Max(Raised[L],Amount*Factor);
                    Bowed[L]=FMath::Max(Bowed[L],FMath::Min(4.f,Depth*1.25f)*Factor);
                }
            }
            float Rise=0;
            for(int I=1;I<=5;++I)
            {
                Rise+=Raised[I]+Bowed[I];
                Arc[I]+=FloorUp*Raised[I]+Under*Bowed[I];
            }
            if(Rise<.05f)break;
            PinWrist();
        }
        for(int I=1;I<=5;++I)Arm.Curve[I-1]=Arc[I]-Root[K];
        Arm.Bent=true;
        GripResidual=FMath::Max(GripResidual,(Body.P[Bones[7]]-Goal).Size());
    }
}

void FNightAnimator::UpperBody(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out)
{
    static const TCHAR* Labels[]={TEXT("pistol"),TEXT("smg"),TEXT("rifle"),TEXT("shotgun"),TEXT("sniper")};
    const int Gun=D.Gun;
    const FString Tag(Labels[Gun]);
    const auto* Rest=Rig.Find(FName(*(TEXT("ready_")+Tag)));
    if(!Rest)Rest=Rig.Find(FName(*Tag));
    if(!Rest)return;
    Rest->Sample(Clock/Rest->Duration,Layer);
    auto Blend=[&](FString Key,float T,float Amount,bool Seconds=false)
    {
        if(Amount<.001f)return;
        const auto* Take=Rig.Find(FName(*Key));
        if(!Take)return;
        Take->Sample(Seconds?T/Take->Duration:T,Temp);
        Layer.Blend(Temp,Amount);
    };
    const float CarryWeight=Move*(1.f-.55f*Air);
    CarryRail=0.f;
    const auto CarryKey=TEXT("carry_")+Tag;
    Blend(CarryKey,Cycle,CarryWeight);
    // Read the support palm on its own captured fore-end. A short arm
    // can slide back on the rail under a running gait. Retain the contact
    // measured in that frame before blending any torso rotations.
    if(CarryWeight>=.001f && Rig.IsHuman() && Gun>=2 && Arms[1].IsBound &&
        Temp.PropScale>.01f && Rig.Find(FName(*CarryKey)))
    {
        Hold.From(Rig,Temp);
        const Point OnGun=Temp.PropRotation.UnrotateVector(Hold.P[Arms[1].Palm]-Temp.Prop)/Temp.PropScale;
        const float ReturnAlongRail=(Support(Gun)+Arms[1].Seat[Gun]).X-OnGun.X;
        if(ReturnAlongRail>.031f)CarryRail=ReturnAlongRail*CarryWeight*(1.f-Aim);
    }
    Blend(TEXT("aim_")+Tag,Clock,Aim,true);
    const float Shot=FMath::Clamp(D.ShotAge/.28f,0.f,1.f);
    if(Shot<1.f)
    {
        // Give a folded pistol grip enough time to leave the hip before
        // both arms straighten. The recorded slide still fires on cue.
        const float Rise=Rig.IsHuman() && Gun==0?.14f+.104f*Move*(1.f-Aim):.14f;
        const float Firing=EaseInOut(Shot,Rise,.61f);
        Blend(TEXT("fire_")+Tag,Shot,Firing);
        if(Rise>.14f && Shot<Rise && Firing>=.001f)
            Layer.Mechanism.Y=FMath::Max(Layer.Mechanism.Y,Temp.Mechanism.Y*Ease(0.f,.14f,Shot));
        CarryRail*=1.f-Firing;
    }
    float Release=0;
    bool TracedSwap=false;
    float TracedWeight=0.f;
    Quat TracedPose[3]={Quat::Identity,Quat::Identity,Quat::Identity};
    Point MagazinePath=Point::ZeroVector;
    // A cancelled reload has no more network samples. Finish the shortest
    // path along the same captured take, including the cuff's clearance
    // arc and the latch. A straight return through the fore-end cuts the
    // fingers across the barrel. Only the presentation has a tail.
    const bool Recall=D.Reload<0.f && ReloadPhase>=0.f && ReloadGun==Gun && D.Swap<0.f;
    if(Recall)
    {
        const float Direction=ReloadPhase<.48f?-1.f:1.f;
        ReloadPhase=FMath::Clamp(ReloadPhase+Direction*MotionStep*1.29f,0.f,1.f);
    }
    else
    {
        ReloadPhase=D.Swap<0.f?D.Reload:-1.f;
        ReloadGun=Gun;
    }
    if(ReloadPhase>=0.f)
    {
        float Amount=EaseInOut(ReloadPhase,.15f,.15f);
        const auto ServiceKey=Gun==2?FString(TEXT("reload")):TEXT("reload_")+Tag;
        const float Kick=Layer.Mechanism.Y;
        Blend(ServiceKey,ReloadPhase,Amount);
        if(Recall && Shot<1.f)
        {
            Layer.Mechanism.Y=FMath::Max(Kick,Layer.Mechanism.Y);
            Layer.Prop+=Layer.PropRotation.RotateVector(Point(-2.6f,0,.44f))*Kick*Amount;
        }
        Release=Amount*FMath::Pow(FMath::Max(0.f,FMath::Sin(PI*ReloadPhase)),1.5f);
        if(Rig.IsHuman() && Gun>0)
        {
            // Take the receiver around the outside of the wrist on
            // compact arms before rolling the magazine into view.
            const float Low=1.f-Ease(.505f,.662f,Layer.PropScale);
            const float Arc=Gun==2?.485f:Gun==1?.127f:Gun==3?.139f:.238f;
            const float Swing=Low*Arc*EaseInOut(ReloadPhase,.173f,.248f);
            // On a wide rigid mitt, let the rifle stock swing inside
            // the right cuff as it comes off the shoulder. Use the same
            // blend for interrupted reloads and the magazine return.
            if(Gun==2 && Arms[0].WideCuff)
                Layer.PropRotation=Layer.PropRotation*Quat(Point::UpVector,.21f*Amount);
            Layer.PropRotation=(Layer.PropRotation*Quat(Unit(Point(0,.72f,1)),Swing)).GetNormalized();
        }
        if(Amount>=.001f && Arms[1].IsBound && (Rig.IsHuman() || Rig.IsOctopus()) && Temp.PropScale>.01f)
        {
            // Read the filmed, surface-fitted path relative to this gun.
            // Blending the absolute joint positions first would pull the
            // glove through a moving receiver during crouches and turns.
            Hold.From(Rig,Temp);
            const int Pivot=Rig.IsHuman()?Arms[1].Palm:Arms[1].Links[7];
            Point Seat=Temp.PropRotation.UnrotateVector(Hold.P[Pivot]-Temp.Prop);
            if(Rig.IsOctopus())Seat.Y+=3.65f;
            const Point Recorded=Seat/Temp.PropScale;
            MagazinePath=(Recorded-Support(Gun)-Arms[1].Seat[Gun]).GetClampedToMaxSize(66.f)*Amount;
            if(Rig.IsHuman())MagazinePath*=Ease(.001f,.025f,Release);
        }
    }
    if(D.Swap>=0.f)
    {
        // Bring every grip to the same low pose. The support hand lets go
        // at the midpoint, where the old and new fore-ends need not align.
        // Leave room on both sides of the exchange for the elbow to
        // swing into the new stock. The two grips still agree at halfway.
        const float Ramp=Rig.IsHuman()?.49f:.42f;
        const float Low=EaseInOut(D.Swap,Ramp,Ramp);
        Blend(TEXT("swap"),D.Swap,Low);
        // The switch film follows one receiver. The fingers of a fitted
        // hand should still close around the actual handle in each half.
        // Match its roll and translation blend in Hands().
        if(Rig.IsHuman() && Arms[0].IsBound)
        {
            const auto& Trigger=Arms[0];
            if(IncomingGrip==1 || PreviousGun==1)
            {
                // The compact stock ends over the forearm. On a broad
                // gauntlet, lead the turn around the elbow as the support
                // hand lets go. Keep the same grip through the exchange.
                const float Wide=Ease(9.36f,12.24f,Length(Rig,Trigger.Palm));
                const float Arc=.508f*Wide*EaseInOut(D.Swap,.333f,.333f);
                Layer.PropRotation=(Layer.PropRotation*Quat(Unit(Point(0,.87f,1)),Arc)).GetNormalized();
            }
            const auto& From=Trigger.FingerHold[PreviousGun];
            const auto& To=Trigger.FingerHold[IncomingGrip];
            if(From.Num()==Trigger.Digits.Num() && From.Num()==To.Num())
                for(int I=0;I<From.Num();++I)
                {
                    const int J=Trigger.Digits[I];
                    if(J>=0)Layer.Rotations[J]=NightMotion::Turn(From[I],To[I],Reseat);
                }
        }
        Release=EaseInOut(D.Swap,.43f,.43f);
        if(Arms[1].IsBound && (Rig.IsHuman() || Rig.IsOctopus()))
        {
            // Use the clearance arc recorded for *this* fore-end to let
            // go, then meet the incoming weapon below the stock. The
            // torso and primary hand still play the actual switch take.
            const auto ServiceKey=Gun==2?FString(TEXT("reload")):TEXT("reload_")+Tag;
            if(const auto* Reach=Rig.Find(FName(*ServiceKey)))
            {
                const float U=FMath::Clamp(FMath::Min(D.Swap,1.f-D.Swap),0.f,.5f);
                const float Cross=Ease(.176f,.486f,U);
                const float Phase=.192f*FMath::Min(U/.286f,1.f);
                Reach->Sample(D.Swap<.5f?Phase:1.f-Phase,Temp);
                Hold.From(Rig,Temp);
                const auto& Arm=Arms[1];
                Point Seat=Temp.PropRotation.UnrotateVector(Hold.P[Rig.IsHuman()?Arm.Palm:Arm.Links[7]]-Temp.Prop);
                if(Rig.IsOctopus())Seat.Y+=3.65f;
                const Point From=Seat/FMath::Max(.3f,Temp.PropScale);
                const Point Common=Rig.IsOctopus()?Point(11.8f,-18.9f,-20.4f):Point(12.f,-18.f,-21.2f);
                MagazinePath=(FMath::Lerp(From,Common,Cross)-Support(Gun)-Arm.Seat[Gun]).GetClampedToMaxSize(71.f);
                for(int I=0;I<(Rig.IsHuman()?2:3);++I)
                {
                    const int J=Rig.IsHuman()?(I?Arm.Palm:Arm.Wrist):Arm.Links[I+7];
                    TracedPose[I]=Temp.PropRotation.Inverse()*Hold.Q[J];
                }
                TracedSwap=true;
                // A support hand can turn from a supinated cradle into
                // a palm-down release. Spread that roll over the whole
                // interval the fingers are off the rail.
                const float Off=Rig.IsHuman()?Ease(.197f,.486f,U):Ease(.241f,.459f,U);
                TracedWeight=Ease(0.f,.052f,U)*(1.f-Off);
                if(Rig.IsHuman())for(int J:Arm.Digits)
                    if(J>=0)Layer.Rotations[J]=NightMotion::Turn(Layer.Rotations[J],Temp.Rotations[J],TracedWeight);
            }
        }
    }
    // Preserve the remainder of a short swap if its last packet was lost.
    if(D.Swap>=0.f || ReloadPhase>=0.f)
    {
        FollowRelease=Release;
        RecoveryTime=0;
        Exchanging=D.Swap>=0.f;
        FollowingReload=(ReloadPhase>=0.f && D.Swap<0.f) || TracedSwap;
        ReloadShift=MagazinePath;
        if(Recall && (ReloadPhase<=0.f || ReloadPhase>=1.f))ReloadPhase=-1.f;
    }
    else if(RecoveryTime<.2f)
    {
        if(RecoveryTime==0)Interrupted=SmoothedHold;
        RecoveryTime+=MotionStep;
        const float Recovery=1.f-Ease(0,.19f,RecoveryTime);
        Release=FollowRelease*Recovery;
        const float Before=1.f-Ease(0,.19f,RecoveryTime-MotionStep);
        ReloadShift*=Recovery/FMath::Max(.0001f,Before);
        if(FilterGrip && FollowRelease>.026f)
            Layer.Blend(Interrupted,Recovery*Ease(.026f,.146f,FollowRelease));
    }
    const float LimitStep=MotionStep*(Rig.IsOctopus()?6.66f:7.85f);
    FreeHand=First?Release:FMath::Clamp(Release,FreeHand-LimitStep,FreeHand+LimitStep);
    Release=FreeHand;
    // Blend only the high-speed tail of the hold-layer velocity before
    // solving the wrists and arm tips. Ordinary filmed motion and recoil
    // keep their timing. This also covers interrupted reloads on clients.
    if(FilterGrip && MotionStep>0.f)
    {
        const auto& Old=SmoothedHold;
        auto Smooth=[&](Quat From,Quat To,float Degrees)
        {
            const float Budget=FMath::DegreesToRadians(Degrees)*(MotionStep*60.f);
            const float Distance=From.AngularDistance(To);
            if(Distance<Budget*.43f)return To;
            const float Applied=Budget*(.43f+.57f*FMath::Tanh((Distance/Budget-.43f)/.57f));
            return NightMotion::Turn(From,To,FMath::Min(1.f,Applied/Distance));
        };
        for(int I=0;I<Layer.Rotations.Num();++I)
            Layer.Rotations[I]=Smooth(Old.Rotations[I],Layer.Rotations[I],Rig.IsOctopus()?11.85f:11.7f);
        if(Rig.IsOctopus() && Arms[1].IsBound && (TracedSwap || FollowingReload))
        {
            // The support arm changes direction during an exchange.
            // Spread the bend over the chain before pinning the tip.
            // Damping the tip itself would let it slip off the gun.
            for(int I=0;I<5;++I)
            {
                const int J=Arms[1].Links[I];
                Layer.Rotations[J]=Smooth(Old.Rotations[J],Layer.Rotations[J],7.7f+I*.47f);
            }
        }
        if(Rig.IsHuman() && Arms[1].IsBound)
        {
            // Three knuckles in series can accumulate the full angular
            // change of the wrist again when the support grip opens.
            // Share that movement while the fingers are off the rail.
            const float Curl=FMath::Lerp(6.86f,4.96f,Ease(.161f,.61f,Release));
            for(int J:Arms[1].Digits)
                if(J>=0)Layer.Rotations[J]=Smooth(Old.Rotations[J],Layer.Rotations[J],Curl);
        }
        Layer.PropRotation=Smooth(Old.PropRotation,Layer.PropRotation,8.1f);
        Point Offset=Layer.Prop-Layer.Root,PriorOffset=Old.Prop-Old.Root;
        const float Limit=MotionStep*(Rig.IsHuman()?332.f:280.f);
        Layer.Prop=Layer.Root+PriorOffset+(Offset-PriorOffset).GetClampedToMaxSize(Limit);
    }
    FilterGrip=true;
    SmoothedHold=Layer;
    Hold.From(Rig,Layer);
    if(TracedSwap)
    {
        for(int I=0;I<(Rig.IsHuman()?2:3);++I)
        {
            const auto& Arm=Arms[1];
            const int J=Rig.IsHuman()?(I?Arm.Palm:Arm.Wrist):Arm.Links[I+7];
            Hold.Q[J]=NightMotion::Turn(Hold.Q[J],Layer.PropRotation*TracedPose[I],TracedWeight);
        }
    }
    const Quat Look=Yaw(Twist)*Pitch(Elevate);
    const float Focus=FMath::Max(Aim,(1.f-Move)*.46f);
    const float Upper=FMath::Lerp(.46f,.87f,Focus)*(1.f-.43f*Air);
    auto Borrow=[&](int I,float Amount,float Follow)
    {
        if(I<0)return;
        const Quat Mixed=NightMotion::Turn(Out.Rotations[I],Layer.Rotations[I],Amount);
        Out.Rotations[I]=NightMotion::Turn(Quat::Identity,Look,Follow)*Mixed;
    };
    if(Rig.IsHuman())
    {
        const float Pocket=1.f-Ease(.506f,.671f,Layer.PropScale);
        const float Dip=Ease(2.f,54.f,-Elevate);
        Borrow(Waist,.57f*Upper,.16f);
        // Turn from the ribs. The support shoulder comes forward when
        // sighting across the body, leaving room for a long stock at the
        // opposite shoulder. Preserve the filmed roll and foot plants.
        Borrow(Chest,Upper,0.f);
        if(Chest>=0)
            Out.Rotations[Chest]=Yaw(Twist*(.55f+.147f*Ease(0.f,25.f,Twist)+(Gun==4?Pocket*.107f*Ease(14.f,37.f,-Twist)*(1.f-Ease(.43f,.95f,Release)):0.f)))*Pitch(Elevate*.437f)*Out.Rotations[Chest];
        Borrow(Neck,.81f*Upper,.21f);
        Borrow(Head,Upper,.16f);
        if(Pocket>0.f && Head>=0 && Neck>=0)
        {
            const float Lift=Pocket*(11.75f+Dip*28.f);
            Out.Rotations[Neck]=Pitch(.67f*Lift)*Out.Rotations[Neck];
            Out.Rotations[Head]=Pitch(.33f*Lift)*Out.Rotations[Head];
        }
        // The lock moves with the filmed head even while the hips are
        // following the gait clip. Keep the motion relative to the tie.
        for(int J:Locks)Borrow(J,Upper,0.f);
        for(auto& A:Arms)if(A.IsBound)
        {
            Borrow(A.Clavicle,.95f,.015f);
            // Knuckle angles are relative to the palm. Keep their filmed
            // trigger and magazine timing as IK turns the parent wrist.
            for(int J:A.Digits)if(J>=0)Out.Rotations[J]=Layer.Rotations[J];
        }
    }
    else if(Rig.IsOctopus())
    {
        Borrow(Waist,Upper*.69f,.23f);
        Borrow(Head,Upper*.81f,.28f);
        // On a steep cross-body shot a long butt travels back towards the
        // right eye. Make some room by tilting the mantle from its base,
        // while both supporting arms still pivot about their planted roots.
        if(Waist>=0)
        {
            const float Long=Gun>=2?1.f:EnvelopeGun>=2?Envelope:0.f;
            const float Give=Long*Ease(15.f,42.f,Twist)*Ease(-2.f,23.f,Elevate);
            const Quat Lean(Unit(Point(1.f,-.37f,0.f)),.258f*Give);
            Out.Rotations[Waist]=(Lean*Out.Rotations[Waist]).GetNormalized();
        }
    }
    else if(Rig.IsHound())
    {
        Borrow(Neck,Upper*.68f,.27f);
        Borrow(Head,Upper*.77f,.28f);
    }
    else if(Rig.IsSerpent())
    {
        Borrow(Neck,Upper*.57f,.23f);
        Borrow(Head,Upper*.68f,.23f);
    }
    else if(!Rig.IsRigid())Borrow(Head,Upper*.79f,.25f);
    if(Rig.IsCrawler())for(int Joint:UpperJoints)
        if(Joint!=Head && Joint!=Neck)Borrow(Joint,Rig.Harness.Paired()?.87f+.13f*Upper:Upper,0.f);
    if(Rig.Harness.Paired())
    {
        // Only carry the outer shoulder through a fraction of the aiming
        // arc. The hinge at the center of the yoke supplies the rest.
        const float Rise=.247f*FMath::Max(0.f,Elevate)+.068f*FMath::Min(0.f,Elevate);
        const Quat Steer=Yaw(.19f*Twist)*Pitch(Rise);
        for(auto& Jaw:Rig.Harness.Jaw)
            Out.Rotations[Jaw.Bone-2]=(Steer*Out.Rotations[Jaw.Bone-2]).GetNormalized();
    }
    Point Normal=Unit(D.Floor,Point::UpVector);
    if(D.Ground && (Rig.IsHound() || Rig.IsCrawler() || Rig.IsOctopus() || Rig.IsSerpent()))
        Normal=D.Ground->Stance(Rig.Dimensions.X*.245f,Rig.Dimensions.Y*.275f);
    const bool Wing=Rig.IsRay(),Dog=Rig.IsHound();
    // Long props can hit sloping land while crouched. Give the support
    // mechanism a little travel, then re-solve the arms with only the
    // required upward deflection. The crosshair still determines the target.
    const float LiftBudget=First?BIG_NUMBER:Hover+MotionStep*207.f;
    const float Budget=Wing?FMath::Min(LiftBudget,Rig.Dimensions.Y*.131f):Dog?Rig.Dimensions.Z*.104f:Rig.SideMount()?14.f:Rig.Harness.Paired()?.158f*Rig.Dimensions.Z:0.f;
    // A belly-mounted barrel needs room before the landing frame. Begin
    // reserving that travel on descent, even when grounded state arrives
    // one tick after CharacterMovement has zeroed the vertical velocity.
    const float Descent=Wing?Ease(-413.f,-64.f,FlightZ):1.f;
    const float Margin=2.35f-(D.Airborne?63.f*Air*Descent:0.f);
    const Point Axis=Yaw(Twist).RotateVector(-Point::RightVector);
    Base=Out;
    auto Measure=[&]
    {
        float Now=PropGap(Rig,Out,Gun,Normal);
        if(Envelope>0.f)
        {
            const float Next=PropGap(Rig,Out,EnvelopeGun,Normal);
            Now=FMath::Lerp(Now,FMath::Min(Now,Next),Envelope);
        }
        return Now;
    };
    auto Place=[&](float Radians)
    {
        const Quat Pivot(Axis,Radians);
        const Quat AimAt=Pivot*Look;
        Body.From(Rig,Out);
        GripResidual=0;
        Out.PropRotation=AimAt*Layer.PropRotation;
        if(Rig.IsHuman() && Layer.PropScale<.665f)
        {
            // Angle the sight slightly across the body as a high aim
            // brings a short arm back alongside the shoulder pad.
            const float Long=Gun>0?1.f:EnvelopeGun>0?Envelope:0.f;
            const float Bank=(1.f-Ease(.5f,.665f,Layer.PropScale))*Long*Ease(32.f,59.f,Elevate);
            const float Over=Ease(23.f,48.f,-Twist);
            Out.PropRotation*=Quat(Point::ForwardVector,((Gun==4?.357f:.387f)+Over*.162f)*Bank);
        }
        Out.PropScale=Layer.PropScale;
        Out.Mechanism=Layer.Mechanism;
        Out.Prop=Body.P[0]+AimAt.RotateVector(Layer.Prop-Hold.P[0]);
        if(Rig.IsHuman())Hands(Rig,Out,AimAt,Release,Gun);
        else if(Rig.IsOctopus())Coils(Rig,Out,AimAt,Release,Gun,D.Skid);
        else
        {
            const int BaseJoint=Dog && Chest>=0?Chest:Rig.IsSerpent()?Neck:0;
            const Point Offset=Hold.Q[BaseJoint].UnrotateVector(Layer.Prop-Hold.P[BaseJoint]);
            Out.Prop=Body.P[BaseJoint]+Body.Q[BaseJoint].RotateVector(Offset);
            const Quat Sway=Body.Q[BaseJoint]*Hold.Q[BaseJoint].Inverse();
            Out.PropRotation=NightMotion::Turn(Quat::Identity,Sway,.24f*(1.f-Aim))*Out.PropRotation;
            if(Rig.Harness.Paired())
            {
                // The measured offset runs from the midpoint between the
                // two grips to the pivot on the receiver. Preserve it even
                // through a deep stance or an interrupted reload.
                Point Current(0),Original(0);
                for(const auto& Jaw:Rig.Harness.Jaw)
                {
                    Current+=Body.P[Jaw.Bone]+Body.Q[Jaw.Bone].RotateVector(Jaw.Offset);
                    Original+=Hold.P[Jaw.Bone]+Hold.Q[Jaw.Bone].RotateVector(Jaw.Offset);
                }
                Out.Prop=.5f*Current+Sway.RotateVector(Layer.Prop-.5f*Original);
            }
            else if(Rig.IsCrawler())
            {
                // Slide along the right side of the curved shell. Swing out
                // before the muzzle reaches an eye on a steep downhill shot.
                const float Angle=-(Out.PropRotation.GetForwardVector()|Body.Q[0].GetUpVector());
                const float Drop=Ease(.097f,.805f,Angle);
                Out.Prop+=Body.Q[0].RotateVector(Point(.034f,.052f+.178f*Drop,.028f*Drop)*Rig.Dimensions.Z);
            }
            if(Wing)
            {
                const Point Lever=Out.Prop-Body.P[Head];
                const Quat Arc=Quat(Axis,.81f*Radians)*Yaw(Twist)*Pitch(Elevate*.81f);
                Out.Prop+=Arc.RotateVector(Lever)-Lever;
                Out.Prop+=Rig.Harness.Balance(Rig,Body.P,Body.Q,Out,Gun,EnvelopeGun,Envelope);
            }
            Out.Prop+=ClearFace(Rig,Out,Gun,1.8f);
            Out.Prop+=Rig.Harness.Extension(Rig,Body.P,Body.Q,Out,Gun,EnvelopeGun,Envelope);
            if(Rig.IsCrawler() && !Rig.Harness.Paired())
            {
                // A steep slope can roll the end of the dorsal slide
                // toward a wide crown. Measure again at full extension,
                // then use the last few centimetres of the swivel.
                const float Distance=HeadGap(Rig,Out,Gun);
                const float Lift=1.f-Ease(.94f,3.4f,Distance);
                if(Lift>.001f)
                {
                    const Point At=Out.Prop;
                    Out.Prop=At+Body.Q[0].RotateVector(Point(0,1.41f,2.39f))*Lift;
                    if(HeadGap(Rig,Out,Gun)<Distance)Out.Prop=At;
                }
            }
        }
        return Measure();
    };
    NextEaseArm=FVector4f(0,0,0,0);
    PadRequest=PadTravel=OnRail=NextPad=NextAngle=NextRoom=NextSupportArc=0;
    // During a deep crouch the boot can sit halfway up a very short
    // torso. Give the low-ready position an uphill arc as the wrists
    // pass over the toes. The ordinary floor clearance follows below.
    const float Small=Rig.IsHuman()?1.f-Ease(.508f,.665f,Layer.PropScale):0.f;
    float AimSafety=Small*Ease(28.f,60.f,-Elevate)*(.082f+.322f*Crouch);
    float Gap=Place(AimSafety);
    const float Reach[5]={22,37,59,64,82};
    const float ReachCm=FMath::Lerp(Reach[Gun],Reach[EnvelopeGun],Envelope);
    const float Radius=ReachCm*Layer.PropScale+(Rig.IsHuman()?.14f*Rig.Dimensions.Z:Rig.IsOctopus()?.204f*Rig.Dimensions.Z:0.f);
    const float Comfort=Margin-Budget;
    // An octopus raises the grip on a long arc about the web. When
    // aiming down a slope, yaw and elevation both contribute to that
    // lever. Solve against the actual rise of the whole barrel. Using
    // only the muzzle radius can turn a 2 cm shortfall into a 10 cm jerk.
    if(Rig.IsOctopus() && Gap<Comfort+8.f)
    {
        const float Headroom=Gap-Comfort;
        // Round off the transition into clearance over a short band.
        const float Ramp=FMath::Max(0.f,8.f+Headroom);
        const float Target=Comfort+Ramp*Ramp/32.f;
        float LowGap=Gap,Low=0.f,HighGap=0.f,High=0.f;
        float Arm=FMath::Max(27.f,.58f*(Layer.Prop-Hold.P[0]).Size()+.46f*ReachCm*Layer.PropScale);
        for(int Pass=0;Pass<4 && FMath::Abs(Gap-Target)>.17f;++Pass)
        {
            if(Gap<Target){LowGap=Gap;Low=AimSafety;}
            else{HighGap=Gap;High=AimSafety;}
            const float Prior=AimSafety;
            const float OldGap=Gap;
            AimSafety=High>Low ? Low+(High-Low)*(Target-LowGap)/FMath::Max(.01f,HighGap-LowGap)
                               : Low+FMath::Clamp((Target-Gap)/Arm,.001f,.76f);
            if(AimSafety>1.72f || FMath::Abs(AimSafety-Prior)<.0001f)break;
            Out=Base;
            Gap=Place(AimSafety);
            Arm=FMath::Clamp((Gap-OldGap)/(AimSafety-Prior),22.f,175.f);
        }
    }
    for(int Attempt=0;Attempt<4 && Gap<Comfort-.1f;++Attempt)
    {
        const float PitchNow=FMath::Clamp(Out.PropRotation.GetForwardVector()|Normal,-.997f,.997f);
        const float Goal=FMath::Min(.985f,PitchNow+(Comfort-Gap)/FMath::Max(Radius,25.f));
        if(Goal<=PitchNow || PitchNow>.26f)break;
        // When a seated shooter turns back uphill, a short grip can
        // reach the cheek long before the barrel clears the bank. Stop
        // rotating at the shoulder. The final slide support solve takes
        // the rest as body lift and replants both feet on that plane.
        const float Added=FMath::Clamp(FMath::Asin(Goal)-FMath::Asin(PitchNow),.001f,.91f);
        const float LowCarry=Rig.IsHuman() && D.Ground && D.Skid>=0.f ?
            Small*(1.f-Ease(.64f,.87f,D.Floor.Z)):0.f;
        if(AimSafety+Added>1.72f)break;
        const float Limit=FMath::Lerp(1.72f,.925f,LowCarry);
        if(AimSafety>=Limit-.0001f)break;
        AimSafety=FMath::Min(AimSafety+Added,Limit);
        Out=Base;
        Gap=Place(AimSafety);
    }
    // A rifle can cross the cheek twice as it rises past the face.
    // In that narrow band, back off the deflection, not the grip. Solve
    // from the unmodified take on each trial. The remaining height is
    // handled in the slide support pass, after the pose has settled.
    if(D.Skid>=0.f && D.Ground && Rig.IsHuman() && AimSafety>.001f && Head>=0 && !Rig.Face.IsEmpty())
    {
        for(int I=0;I<5;++I)
        {
            const float Room=HeadGap(Rig,Out,Gun);
            if(Room>=1.15f || AimSafety<=.001f)break;
            AimSafety=FMath::Max(0.f,AimSafety-FMath::Clamp((1.27f-Room)*.056f,.011f,.27f));
            Out=Base;
            Gap=Place(AimSafety);
        }
    }
    TrailShoulder=NextTrail;
    ShoulderPad=NextPad;
    CuffAngle=NextAngle;
    EaseArm=NextEaseArm;
    LegRoom=NextRoom;
    SupportArc=NextSupportArc;
    if((Dog || Rig.SideMount() || Rig.Harness.Paired()) && Gap<Margin)
    {
        // A steep uphill sight can bring the stock close to the head again.
        // Raise the gimbal along the hull and recheck the face.
        for(int I=0;I<3 && Gap<Margin-.1f;++I)
        {
            Out.Prop.Z+=(Margin-Gap)/FMath::Max(.54f,Normal.Z);
            Out.Prop+=ClearFace(Rig,Out,Gun,1.8f);
            Out.Prop+=Rig.Harness.Extension(Rig,Body.P,Body.Q,Out,Gun,EnvelopeGun,Envelope);
            Gap=Measure();
        }
    }
    if(Wing)
    {
        const float Raise=FMath::Max(0.f,(Margin-Gap)/FMath::Max(.54f,Normal.Z));
        // A long sight would strike the floor if it dipped as low as the
        // unarmed crouch. Anticipate the equipment sweep through the bend.
        const float Service=FMath::Max(EaseInOut(D.Swap,.31f,.31f),EaseInOut(D.Reload,.21f,.21f));
        const float Long=Ease(21.f,77.f,FMath::Max(Reach[EnvelopeGun],Reach[Gun]));
        const float TiltUp=Ease(3.f,33.f,Elevate);
        const float Dip=Ease(3.f,52.f,-Elevate);
        // The back of a long sight drops during recoil. Lift into an
        // aiming stance before the shot, while the weapon comes up.
        const float Scope=Ease(63.f,80.f,FMath::Max(Reach[Gun],Reach[EnvelopeGun]));
        const float Ready=Scope*Aim*(.042f+.035f*TiltUp)*(1.f-.7f*Service);
        const float LiftTarget=(.071f*Crouch+(.11f+.063f*TiltUp)*Service*Long+
            (.023f+.064f*Dip)*Long+Ready)*Rig.Dimensions.Y;
        const float Spring=FMath::Lerp(Hover,LiftTarget,Weight(MotionStep,LiftTarget>Hover?11.f:6.5f));
        // Keep the solved belly gap. Retracting into the body just before
        // touchdown could drive the long stock into the base of the tail.
        // During a draw the full weapon is not yet present. Reserve its
        // eventual size progressively while the visible case extends.
        const float DrawTime=First?1.f:(WasHolding?HandoffTime:0.f)+MotionStep;
        const float Required=Raise*Ease(.003f,.19f,DrawTime);
        Hover=FMath::Max(Required,Spring);
        Out.Root.Z+=Hover;
        Out.Prop.Z+=Hover;
        for(auto& Pt:Body.P)Pt.Z+=Hover;
    }
    Clearance=HeadGap(Rig,Out,Gun);
}

// Reduce the fitted hair and jacket to the two opposing surfaces. Retain
// vertex indices so each probe still follows its four actual influences.
void FNightAnimator::FitCollar(const FNightRig& Rig)
{
    if(Chest<0 || Locks.Num()<3 || Rig.Surface.Vertices.IsEmpty())return;
    const float H=FMath::Max(20.f,Rig.Dimensions.Z);
    // The outer edge of a short, fanned lock sweeps toward the raised
    // shoulder on a turn. Measure its width on the skin, never from a
    // prompt or the distance between the two centreline bones.
    float Radius=0;
    for(const auto& V:Rig.Surface.Vertices)
        if(Locks.Contains(V.Joint[0]))Radius=FMath::Max(Radius,FMath::Abs(V.Bind.Y-Rig.Rest[Head].Y)/H);
    BroadHair=Radius>.041f;
    const int Height=BroadHair?57:42,Width=BroadHair?46:18;
    const float Edge=BroadHair?.196f:.104f;
    const int Cells=Width*Height;
    TArray<int> Front,Rear;
    Front.Init(-1,Cells);Rear.Init(-1,Cells);
    const auto& V=Rig.Surface.Vertices;
    const Point BaseAt=Rig.Rest[Head];
    for(int I=0;I<V.Num();++I)
    {
        const auto& Sample=V[I];
        const Point N=(Sample.Bind-BaseAt)/H;
        if(N.Z<-.392f || N.Z>.12f || FMath::Abs(N.Y)>Edge || N.X>(BroadHair?.051f:.013f))continue;
        int Pull=0;
        for(int J=0;J<4;++J)if(Locks.Contains(Sample.Joint[J]))Pull+=Sample.Weight[J];
        if(Pull>0 && Pull<123)continue;
        const int Bone=Sample.Joint[0];
        const bool Cloth=Bone==Chest || Bone==Neck || Bone==Waist || Bone==Arms[0].Clavicle ||
            Bone==Arms[1].Clavicle || Bone==Arms[0].Shoulder || Bone==Arms[1].Shoulder;
        if(!Pull && (!Cloth || N.Z>(BroadHair?.062f:.019f)))continue;
        const int Cell=Width*FMath::Clamp(int((N.Z+.392f)*Height/.512f),0,Height-1)+
            FMath::Clamp(int((N.Y+Edge)*Width/(2.f*Edge)),0,Width-1);
        int& Chosen=Pull?Front[Cell]:Rear[Cell];
        if(Chosen<0 || (Pull?V[Chosen].Bind.X<Sample.Bind.X:V[Chosen].Bind.X>Sample.Bind.X))Chosen=I;
    }
    for(int I:Front)if(I>=0)Fringe.Add(I);
    for(int I:Rear)if(I>=0)Collar.Add(I);
    Fabric.SetNumUninitialized(Collar.Num());
}

void FNightAnimator::Comb(const FNightRig& Rig,FNightFrame& Out,float Dt)
{
    // Aim, grip and arm transfers can each move a different part of the
    // back of the jacket after capture. Measure in its current torso frame.
    Body.From(Rig,Out);
    auto At=[&](int I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        Point Sum=Point::ZeroVector;
        for(int J=0;J<4;++J)if(V.Weight[J])
        {
            const int B=V.Joint[J];
            Sum+=(Body.Q[B].RotateVector(V.Bind-Rig.Rest[B])+Body.P[B])*float(V.Weight[J]);
        }
        return Body.Q[Chest].UnrotateVector(Sum*(1.f/255.f)-Body.P[Chest]);
    };
    for(int I=0;I<Collar.Num();++I)Fabric[I]=At(Collar[I]);
    const float Scale=Rig.Dimensions.Z/180.f;
    const float Top=Body.Q[Chest].UnrotateVector(Body.P[Locks[0]]-Body.P[Chest]).Z;
    const float Cushion=BroadHair?2.54f:.87f;
    float Need=-1.f;
    for(int I:Fringe)
    {
        const Point P=At(I);
        const float Lever=Top-P.Z;
        if(Lever<6.f*Scale)continue;
        float Gap=10.f;
        for(const Point& C:Fabric)
        {
            // A continuous envelope, including between sparse samples.
            const float DZ=FMath::Abs(P.Z-C.Z),DY=FMath::Abs(P.Y-C.Y);
            const float D=C.X-P.X+1.12f*FMath::Max(0.f,DZ-1.03f*Scale)+.79f*FMath::Max(0.f,DY-1.35f*Scale);
            Gap=FMath::Min(Gap,D);
        }
        Need=FMath::Max(Need,(Cushion*Scale-Gap)/Lever);
    }
    // Light anticipatory lift within a centimetre. Release gradually.
    Need=FMath::Min(BroadHair?.842f:.237f,.5f*(Need+FMath::Sqrt(Need*Need+.0012f)));
    Deflect=First?Need:FMath::Max(Need-.019f,FMath::Lerp(Deflect,Need,Weight(Dt,Need>Deflect?49.f:11.f)));
    if(Deflect<.0001f)return;
    const Point Axis=Body.Q[Chest].RotateVector(Point::RightVector);
    constexpr float Bend[]={.789f,1.12f,1.324f,1.39f,1.405f};
    for(int K=0;K<Locks.Num();++K)
    {
        const int J=Locks[K];
        Body.PointJoint(Rig,J,Quat(Axis,Bend[K]*Deflect)*Body.Q[J],Out);
    }
}

// A spherical interpolation of the complete shoulder frame can take the
// elbow behind the head when the two end poses differ by a large roll.
// Guide the limb directions in chest space, then transport the sleeve
// frames along that path. Their remaining difference is pure axial twist.
void FNightAnimator::Bridge(const FNightRig& Rig,FNightFrame& Out,float Alpha,bool Cross)
{
    const Quat From=Departing.Q[Chest].Inverse(),To=Arriving.Q[Chest].Inverse();
    const Quat Axes=Body.Q[Chest];
    for(int K=0;K<2;++K)
    {
        auto& Arm=Arms[K];
        if(!Arm.IsBound)continue;
        const float Side=K?-1.f:1.f;
        for(int I=0;I<2;++I)
        {
            const int Joint=I?Arm.Elbow:Arm.Shoulder,Child=I?Arm.Wrist:Arm.Elbow;
            const Point Axis=Unit(Rig.Rest[Child]-Rig.Rest[Joint]);
            const Quat L=From*Departing.Q[Joint],R=To*Arriving.Q[Joint];
            const Point A=L.RotateVector(Axis),B=R.RotateVector(Axis);
            const float Span=1.f-FMath::Clamp(A|B,-1.f,1.f);
            const Point Toward=I?Point(.91f,.22f*Side,.125f):Point(.62f,.75f*Side,-.18f);
            const Point Pole=Unit(A+B+Toward*(Span*.73f),Toward.GetSafeNormal());
            if(Cross)Arm.Middle[I]=Pole;
            const Point Guide=Unit(FMath::Lerp(Arm.Middle[I],Pole,Ease(.64f,1.f,Alpha)),Pole);
            auto Part=[](Point X,Point Y,float T)
            {
                return Quat::Slerp(Quat::Identity,Quat::FindBetweenNormals(X,Y),T);
            };
            const Quat Left=Part(A,Guide,Alpha)*L;
            const Quat Right=Part(B,Guide,1.f-Alpha)*R;
            const Point U=Left.RotateVector(Axis),V=Right.RotateVector(Axis);
            // Compare joint rolls at a common tangent plane. The area
            // spanned by the two endpoint arcs can grow very quickly
            // around a 180-degree turn. Transport via the same pole on
            // both sides and return to the interpolated limb only once.
            const Point Direction=Part(U,V,Alpha).RotateVector(U);
            const Quat In=Part(A,Guide,1.f)*L;
            const Quat Exit=Part(B,Guide,1.f)*R;
            const Quat Arc=Part(Guide,Direction,1.f)*In;
            const Quat Spin=In.Inverse()*Exit;
            const float Target=FMath::UnwindRadians(2.f*FMath::Atan2(Point(Spin.X,Spin.Y,Spin.Z)|Axis,Spin.W));
            Arm.Roll[I]=Cross?Target:Arm.Roll[I]+FMath::UnwindRadians(Target-Arm.Roll[I]);
            Body.PointJoint(Rig,Joint,Axes*Arc*Quat(Axis,Alpha*Arm.Roll[I]),Out);
        }
        // Rebuild the wrist position but retain the absolute orientation
        // selected by the draw, so the socket remains on the visible hand.
        Body.PointJoint(Rig,Arm.Wrist,Body.Q[Arm.Wrist],Out);
        Body.PointJoint(Rig,Arm.Palm,Body.Q[Arm.Palm],Out);
    }
}

// Predict the same limited sleeve rotation in the clearance solver
// and the delivered frame. A cuff can still be winding around the wrist
// after the hand has already come to rest on the trigger.
void FNightAnimator::SetSleeve(const FArm& A,FNightFrame& Out,float Dt,float Duration) const
{
    if(First || !A.IsBound || A.Sleeve[0]<0 || A.Sleeve[1]<0)return;
    const int J=A.Sleeve[1];
    auto Read=[&](const Quat& V)
    {
        const float Y=Point(V.X,V.Y,V.Z)|A.Along;
        return 2.f*FMath::Atan2(V.W<0.f?-Y:Y,FMath::Abs(V.W));
    };
    float Target=Read(Out.Rotations[J]);
    if(HandoffTime<Duration)
    {
        const Quat StartPose=Departing.Q[A.Elbow].Inverse()*Departing.Q[J];
        Target=FMath::Lerp(Read(StartPose),Target,Ease(0.f,Duration,HandoffTime));
    }
    // The outer gauntlet and mid-sleeve turn together. Let a small
    // residual wind up over the next few frames during fast switches.
    const float Past=Read(Previous.Rotations[J]);
    const float Gap=Target-Past;
    const float Span=FMath::Max(.001f,11.25f*Dt);
    const float Step=FMath::Abs(Gap)<.55f*Span?Gap:
        FMath::Sign(Gap)*Span*(.55f+.45f*FMath::Tanh((FMath::Abs(Gap)/Span-.55f)/.45f));
    Out.Rotations[J]=Quat(A.Along,Past+Step);
    Out.Rotations[A.Sleeve[0]]=Quat(A.Along,(Past+Step)*(.408f/.817f));
}

int FNightAnimator::Equip(const FNightRig& Rig,FNightFrame& Out,float Dt)
{
    // A glider release can put a wrist on the opposite side of its full
    // angular range. Carry the outgoing component-space orientation through
    // the next pose. Keep a continuous sign on the incoming quaternion as
    // it rotates through 180°, so we can bridge to the moving target without
    // inheriting its full angular speed on the first frame of the draw.
    // Project in each complete pose. During a draw the hand and elbow
    // travel along different arcs. The temporary relative orientation can
    // pass straight through the singularity of a swing/twist projection.
    if(Rig.IsHuman())for(const auto& A:Arms)A.Pronation(Out);
    const bool Armed=Shown>=0;
    const bool Cross=!First && WasHolding!=Armed;
    if(Cross)
    {
        HandoffTime=0;
        Departing.From(Rig,Previous);
        Body.From(Rig,Out);
        for(int I=0;I<UpperJoints.Num();++I)
        {
            const int J=UpperJoints[I];
            TransferTarget[I]=Handoff[I]=Departing.Q[J];
        }
        if(Rig.IsHuman())for(auto& A:Arms)for(int I=0;I<A.Digits.Num();++I)
            if(A.Digits[I]>=0)A.Depart[I]=Previous.Rotations[A.Digits[I]];
        // The two shoulder frames can be almost opposite when lowering a
        // raised weapon for a heal. Reserve more of the transition for
        // that wider sweep. Choose once so the phase cannot run backwards.
        HandoffArc=0.f;
        if(Rig.IsHuman() && Chest>=0)
            for(auto& A:Arms)if(A.IsBound)
            {
                auto TurnSize=[&](int StartJoint,int EndJoint)
                {
                    const Point Old=Departing.Q[Chest].UnrotateVector(Departing.P[EndJoint]-Departing.P[StartJoint]);
                    const Point Now=Body.Q[Chest].UnrotateVector(Body.P[EndJoint]-Body.P[StartJoint]);
                    return 1.f-(Unit(Old)|Unit(Now));
                };
                const float Drag=FMath::Max(TurnSize(A.Shoulder,A.Elbow),TurnSize(A.Elbow,A.Wrist)*.83f);
                HandoffArc=FMath::Max(HandoffArc,Ease(.78f,1.89f,Drag));
            }
        OutgoingSize=Previous.PropScale;
        OutgoingAim=Previous.PropRotation;
        OutgoingMount=Previous.Prop-Previous.Root;
        OutgoingParts=Previous.Mechanism;
    }
    const float Duration=Armed?.274f+.085f*HandoffArc:.225f+.152f*HandoffArc;
    int Draw=Shown;
    if(HandoffTime<Duration)
    {
        HandoffTime+=Dt;
        if(!Cross)Body.From(Rig,Out);
        const float Alpha=Ease(0,Duration,HandoffTime);
        if(Rig.IsHuman())Arriving=Body;
        const auto& Grip=Arms[0];
        const int Pivot=Grip.IsBound?(Rig.IsHuman()?Grip.Wrist:Grip.Links[7]):INDEX_NONE;
        const Quat Anchor=Pivot>=0?(Armed?Body.Q[Pivot]:Departing.Q[Pivot]):Quat::Identity;
        // The grippers sweep over the floor on the way into a hold. Keep
        // the clearance arc at zero value and velocity at both endpoints.
        int Gripper=-1;
        Quat Arch=Quat::Identity;
        for(int I=0;I<UpperJoints.Num();++I)
        {
            const int J=UpperJoints[I];
            if(Rig.IsOctopus())
            {
                for(int K=0;K<2;++K)if(Arms[K].IsBound && J==Arms[K].Links[0])
                {
                    Gripper=K;
                    const Point Outward=Unit(Rig.Rest[Arms[K].Links[1]]-Rig.Rest[J]);
                    const float Pulse=4.f*Alpha*(1.f-Alpha);
                    Arch=Quat(Unit(Outward^FloorUp),.264f*Pulse);
                }
            }
            auto Incoming=Body.Q[J];
            Incoming.EnforceShortestArcWith(TransferTarget[I]);
            TransferTarget[I]=Incoming;
            const Quat Absolute=Quat::SlerpFullPath(Handoff[I],Incoming,Alpha);
            Body.PointJoint(Rig,J,Gripper<0?Absolute:Arch*Absolute,Out);
            if(Gripper>=0 && J==Arms[Gripper].Links[9])Gripper=-1;
        }
        if(Rig.IsHuman() && Chest>=0)Bridge(Rig,Out,Alpha,Cross);
        // Never interpolate finger rotations in world space. They must
        // follow even a large change of wrist roll during a handoff.
        if(Rig.IsHuman())for(auto& A:Arms)for(int I=0;I<A.Digits.Num();++I)
        {
            const int J=A.Digits[I];
            if(J<0)continue;
            const float Closure=Armed?Ease(.13f,.86f,HandoffTime/Duration):Ease(.20f,.95f,HandoffTime/Duration);
            Out.Rotations[J]=NightMotion::Turn(A.Depart[I],Out.Rotations[J],Closure);
        }
        // Close the grasp before the last quarter of a draw. On the way
        // out keep the grip anchored to the same hand until it disappears.
        if(!Armed && HandoffTime<.09f)
        {
            Draw=Outgoing;
            Out.Prop=Out.Root+OutgoingMount;
            Out.PropRotation=OutgoingAim;
            Out.PropScale=OutgoingSize;
            Out.Mechanism=OutgoingParts;
        }
        if(Draw>=0)
        {
            const bool Stock=Rig.IsHuman() && Draw>0;
            // On a tentacle draw the support curl still crosses the end of
            // a long barrel as the primary arm returns to its grip.
            const float Begin=Stock?.574f:Rig.IsOctopus() && Draw>=2?.588f:.48f;
            const float Fold=Armed?Ease(Begin,.988f,HandoffTime/Duration):1.f-Ease(0.f,.09f,HandoffTime);
            Out.PropScale*=FMath::Max(.002f,Fold);
            if(Pivot>=0)
            {
                // Keep the fitted seat through the last sample of the draw.
                // The hand is still crossing over from the outgoing pose and
                // the weapon must follow its remaining turn at full scale.
                const Quat Carry=Body.Q[Pivot]*Anchor.Inverse();
                Out.PropRotation=(NightMotion::Turn(Quat::Identity,Carry,Ease(.51f,.96f,Fold))*Out.PropRotation).GetNormalized();
                const bool Biped=Rig.IsHuman();
                const Point Seat=(Biped?Point(0,1.75,-1.25):Point(0,.5,-.8))+Grip.Seat[Draw];
                // The gauntlet stays full size while the equipment folds.
                // Clear the inner forearm, then seat the grip as the pad
                // passes the elbow. Preserve the final palm constraint.
                const float Free=1.f-Ease(.26f,.945f,Fold);
                // Clear the sleeve before the end plate passes the elbow.
                // This outward arc vanishes with zero slope at full scale.
                const float Sweep=Draw>0?Ease(.25f,.64f,Fold)*(1.f-Ease(.704f,.934f,Fold)):0.f;
                const float Lift=(!Armed && Biped && Draw>0)?(1.f-Ease(.859f,1.205f,OutgoingSize))*Ease(.374f,.613f,Fold)*(1.f-Ease(.849f,.991f,Fold)):0.f;
                // Lead the end of a long stock around the full-size cuff
                // while the hand opens. The palm is still crossing the
                // receiver at this stage, particularly after a quick heal.
                const float Cushion=Biped?Ease(9.36f,12.24f,Length(Rig,Grip.Palm)):0.f;
                const float Swing=Biped && Draw>0?1.f-Ease(.253f,.738f+Cushion*.089f,Fold):0.f;
                if(Swing>.0001f)
                {
                    // Turn about the grip as the stock clears the forearm.
                    const Point Arc=Unit(Point(0,.74f,1.f));
                    Out.PropRotation=(Out.PropRotation*Quat(Arc,(.423f+Cushion*.104f)*Swing)).GetNormalized();
                }
                const float Compact=Biped && Armed?1.f-Ease(.501f,.665f,Layer.PropScale):0.f;
                const Point Offset=Biped?Point(-.28f*Free,2.48f*Free+(1.113f+1.26f*Compact)*Sweep+1.45f*Lift+.48f*Swing,-3.35f*Free-.83f*Lift):Point(0,3.65f,0);
                Out.Prop=Body.P[Biped?Grip.Palm:Pivot]-Out.PropRotation.RotateVector(Seat*Out.PropScale+Offset);
            }
            Clearance=HeadGap(Rig,Out,Draw);
        }
    }
    if(Rig.IsHuman() && !First)for(const auto& A:Arms)SetSleeve(A,Out,Dt,Duration);
    if(Armed)Outgoing=Shown;
    WasHolding=Armed;
    Previous=Out;
    return Draw;
}

void FNightAnimator::SettleWrap(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float VisibleStep,float Phase)
{
    // Swivel the two long sections together about the line
    // connecting the web to the first grip link. This leaves
    // every grip sample (including its roll) stationary.
    Body.From(Rig,Out);
    for(int K=0;K<2;++K)
    {
        const auto* Nodes=Arms[K].Links;
        const Point BaseAt=Body.P[Nodes[0]];
        const Point Axis=Unit(Body.P[Nodes[7]]-BaseAt);
        const Quat Wrist=Body.Q[Nodes[7]];
        struct FRim { float Height,Cos,Sin; };
        TArray<FRim,TInlineAllocator<192>> Rims;
        // A skinned vertex may belong partly to the moving
        // elbow and partly to the fixed mantle or wrap. Its
        // elevation for any swivel is a single sinusoid.
        auto Include=[&](const FNightBelly::FProbe& Test)
        {
            const auto& SampleVertex=Rig.Surface.Vertices[Test.Vertex];
            Point SkinAt=Point::ZeroVector,Moving=Point::ZeroVector;
            for(int J=0;J<4;++J)if(SampleVertex.Weight[J])
            {
                const int I=SampleVertex.Joint[J];
                const Point P=Body.P[I]+Body.Q[I].RotateVector(SampleVertex.Bind-Rig.Rest[I]);
                const float Part=SampleVertex.Weight[J]/255.f;
                SkinAt+=P*Part;
                for(int N=0;N<7;++N)if(I==Nodes[N]){Moving+=(P-BaseAt)*Part;break;}
            }
            const float H=(SkinAt|FloorUp);
            const Point Sweep=Axis^Moving;
            const float A=((Sweep^Axis)|FloorUp),B=(Sweep|FloorUp);
            if(H-A-FMath::Sqrt(A*A+B*B)>.67f)return;
            Rims.Add({H,A,B});
        };
        for(const auto& T:Rig.Belly.Wrap[K])if(T.Zone<=7)Include(T);
        for(const auto& T:Rig.Belly.Rims[K])Include(T);
        auto Cost=[&](float Radians)
        {
            float S,C;
            FMath::SinCos(&S,&C,Radians);
            float Below=0.f;
            for(const auto& Rim:Rims)
                Below=FMath::Max(Below,.62f-(Rim.Height+Rim.Cos*(C-1.f)+Rim.Sin*S));
            // Two nearly equal floor clearances can alternate signs on
            // adjacent frames. Prefer a consistent, mirrored curl direction.
            const float Curl=K==0?-Radians:Radians;
            return Below*Below+.126f*Radians*Radians+.23f*FMath::Max(0.f,Curl);
        };
        float Best=Cost(0.f);
        if(Best<.00001f)continue;
        float Angle=0.f;
        auto TestTurn=[&](float Radians)
        {
            const float Score=Cost(Radians);
            if(Score<Best){Best=Score;Angle=Radians;}
        };
        for(int J=1;J<=24;++J){TestTurn(.085f*J);TestTurn(-.085f*J);}
        for(float Step:{.0425f,.02125f,.010625f,.0053125f,.00265625f})
        {
            const float Last=Angle;
            TestTurn(Last-Step);
            TestTurn(Last+Step);
        }
        if(FMath::Abs(Angle)<.001f)continue;
        Body.PointJoint(Rig,Nodes[0],Quat(Axis,Angle)*Body.Q[Nodes[0]],Out);
        for(int I=1;I<7;++I)Body.Child(Rig,Nodes[I],Out);
        Body.PointJoint(Rig,Nodes[7],Wrist,Out);
    }
    if(VisibleStep>=0.f)for(int K=0;K<2;++K)
    {
        // Let the last three links share a wrist turn. Twisting
        // a joint about its outgoing bone holds both endpoints
        // fixed. The final wrap keeps its full recorded frame.
        auto& Arm=Arms[K];
        const auto* Nodes=Arm.Links;
        const int Pin=Nodes[7];
        const Quat WrapFrame=Body.Q[Pin];
        const Quat Now=Out.Rotations[Pin];
        if(Arm.TwistStroke!=D.Stroke || Phase<=Arm.TwistPhase || Phase-Arm.TwistPhase>.19f)
            Arm.TwistLag=0.f;
        else
        {
            const Point Axis=Unit(Rig.Rest[Pin]-Rig.Rest[Nodes[6]]);
            Quat Diff=(Now*Arm.LastGrip.Inverse()).GetNormalized();
            if(Diff.W<0.f)Diff=Diff*-1.f;
            const float Spin=2.f*FMath::Atan2(Axis|Point(Diff.X,Diff.Y,Diff.Z),Diff.W);
            const float Drag=FMath::Exp(-VisibleStep*8.1f);
            const float TwistPortion=FMath::Clamp(Arm.TwistLag*Drag+.72f*Spin,-1.24f,1.24f);
            Arm.TwistLag=TwistPortion*(1.f-Ease(.68f,.911f,Phase));
        }
        Arm.LastGrip=Now;
        Arm.TwistPhase=Phase;
        Arm.TwistStroke=D.Stroke;
        for(int J=4;J<7;++J)
        {
            const int Id=Nodes[J];
            const Point Axis=Unit(Body.P[Nodes[J+1]]-Body.P[Id]);
            const float TwistPortion=Arm.TwistLag*(J==6?1.f:J==5?.62f:.27f);
            Body.PointJoint(Rig,Id,Quat(Axis,TwistPortion)*Body.Q[Id],Out);
        }
        Body.PointJoint(Rig,Pin,WrapFrame,Out);
    }
}

void FNightAnimator::SightBlow(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,
                               float Phase,float Dt,float Piston)
{
    // Solve in the panel plane after seating the head of the mallet.
    // Nothing here changes the player's aim ray, hit time or hit result.
    const float WeightAt=Ease(.15f,.386f,Phase)*(1.f-Ease(.478f,.684f,Phase));
#if !UE_BUILD_SHIPPING
    static const bool RawBlow=FParse::Param(FCommandLine::Get(),TEXT("NightPlainGrip"));
    if(RawBlow)return;
#endif
    if(WeightAt<.0001f || !D.ToolPoint.IsSet())
    {
        WallDraw=Point::ZeroVector;
        return;
    }
    Body.From(Rig,Out);
    const Point Normal=D.ToolNormal;
    const Point Tip=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
    const Point Miss=Point::VectorPlaneProject(D.ToolPoint.GetValue()-Tip,Normal);
    const Point Center=.5f*(Body.P[Arms[0].Shoulder]+Body.P[Arms[1].Shoulder]);
    const Point FirstGrip=Body.P[Arms[0].Wrist],SecondGrip=Body.P[Arms[1].Wrist];
    const Point Held=.5f*(FirstGrip+SecondGrip);
    const Point Across=Body.P[Arms[0].Shoulder]-Body.P[Arms[1].Shoulder];
    Point Ahead=(Across^Point::UpVector).GetSafeNormal(1.e-5f,Point::ForwardVector);
    if(((Held-Center)|Ahead)<0.f)Ahead=-Ahead;
    const float Height=Tip.Z-Out.PropScale*NightMalletAim::Support(Out.PropRotation.UnrotateVector(Point::UpVector));
    NightMalletAim::FSlide Guide(Normal,Ahead,((Held-Center)|Ahead)-15.f,D.Airborne?1000.f:Height-2.f);
    for(int K=0;K<2;++K)
    {
        const auto& A=Arms[K];
        Guide.Arm(K,Body.P[A.Elbow]-Body.P[A.Shoulder],Body.P[A.Wrist]-Body.P[A.Elbow]);
    }
    const bool Preview=HammerStroke==D.Stroke && HammerDepth>0.f;
    const float Align=Preview?Ease(.377f,.428f,Phase)*(1.f-Ease(.486f,.577f,Phase)):1.f;
    const float Angle=Preview?WallTwist*Ease(.17f,.415f,Phase)*(1.f-Ease(.472f,.683f,Phase)):0.f;
    const Point Radius=FirstGrip-Held;
    Point Shift=Point::ZeroVector,Delta=Point::ZeroVector;
    Quat Swivel=Quat::Identity;
    const float Fade=1.f-Ease(.596f,.687f,Phase);
    auto Follow=[&](Point Where)
    {
        // Once the blow is seated, release the correction already
        // applied. Following the bell back down can pull the elbows
        // straight at the bottom of the recovery.
        if(Phase>.485f)
        {
            auto Release=WallDraw*(FMath::Exp(-Dt*21.f)*Fade);
            // The telescoping shaft can hit its mechanical stop during
            // recoil. Finish the last centimetres by lifting both hands.
            if(!D.Airborne)Release.Z=FMath::Max(Release.Z,1.f-Height);
            return Release;
        }
        const Point Target=FMath::Lerp(WallPlan,Miss-Where,Align)*WeightAt;
        const Point Step=(Target-WallDraw).GetClampedToMaxSize(Dt*700.f);
        return (WallDraw+Step*Weight(Dt,49.f))*Fade;
    };
    auto Fit=[&](float Alpha)
    {
        const Quat Turn(Normal,Alpha*Angle);
        const Point Rotation=Turn.RotateVector(Radius)-Radius;
        const Point End=Held+Turn.RotateVector(Tip-Held);
        const float Floor=D.Airborne?1000.f:End.Z-Out.PropScale*NightMalletAim::Support(
            (Turn*Out.PropRotation).UnrotateVector(Point::UpVector))-2.f;
        const Point Wanted=Follow(End-Tip);
        Point Move;
        if(!Guide.Swivel(Wanted,Rotation,Floor,Move))return false;
        Shift=Move;
        Delta=Rotation;
        Swivel=Turn;
        return true;
    };
    if(FMath::Abs(Angle)<.0001f || !Fit(1.f))
    {
        Shift=Guide.Solve(Follow(Point::ZeroVector));
        if(FMath::Abs(Angle)>.0001f)
        {
            float Lo=0.f,Hi=1.f;
            for(int K=0;K<8;++K)
            {
                const float Mid=(Hi+Lo)*.5f;
                if(Fit(Mid))Lo=Mid;
                else Hi=Mid;
            }
        }
    }
    WallDraw=Shift;
    if(Shift.SizeSquared()+Delta.SizeSquared()<.000004f && FMath::Abs(Angle)<.0001f)return;
    ImpactBody=Out;
    for(const auto& A:Arms)
    {
        const Point Upper=Body.P[A.Elbow]-Body.P[A.Shoulder];
        const Point Lower=Body.P[A.Wrist]-Body.P[A.Elbow];
        const Point Motion=Shift+(&A==&Arms[0]?Delta:-Delta);
        const Point To=Body.P[A.Wrist]+Motion;
        Quat Above,Below;
        NightMalletAim::FDeck::Bend(Upper,Lower,Upper+Lower+Motion,Above,Below);
        const Quat Wrist=Swivel*Body.Q[A.Wrist];
        Body.PointJoint(Rig,A.Shoulder,Above*Body.Q[A.Shoulder],Out);
        Body.PointJoint(Rig,A.Elbow,Below*Body.Q[A.Elbow],Out);
        Body.PointJoint(Rig,A.Wrist,Wrist,Out);
        if((Body.P[A.Wrist]-To).SizeSquared()>.0004f)
        {
            Out=ImpactBody;
            return;
        }
        if(A.Sleeve[0]>=0 && A.Sleeve[1]>=0)
        {
            A.Pronation(Out);
            for(int J:A.Sleeve)Out.Rotations[J]=NightMotion::Turn(ImpactBody.Rotations[J],Out.Rotations[J],WeightAt);
        }
    }
    Out.Prop=Held+Swivel.RotateVector(Out.Prop-Held)+Shift;
    Out.PropRotation=(Swivel*Out.PropRotation).GetNormalized();
}

// For a side strike the shaft can graze an inner link. Roll the
// tentacle about the line from its base to the first grip link. The last three links still grip the
// painted wrap and neither the bell nor the two wrist frames move.
void FNightAnimator::OpenCoils(const FNightRig& Rig,FNightFrame& Out,float Piston)
{
    const auto Inv=Out.PropRotation.Inverse();
    const float Scale=Out.PropScale;
    const float End=(65.f+Piston)*Scale;
    for(int K=0;K<2;++K)
    {
        const auto* Nodes=Arms[K].Links;
        struct FPoint { int32 Id; Point Pos; float Gap,Height; };
        TArray<FPoint,TInlineAllocator<196>> Points;
        struct FArc { Point Pos,Cos,Sin; };
        struct FGroundLimit {float Room,Cos,Sin;};
        TArray<FArc,TInlineAllocator<128>> Near;
        TArray<FGroundLimit,TInlineAllocator<128>> Sole;
        const auto Surface=Inv.RotateVector(FloorUp);
        auto Distance=[&](Point P)
        {
            const float Depth=End-P.Z;
            const float Rail=P.Z<35.8f*Scale?2.9f:(Depth>23.55f*Scale?2.19f:2.6f);
            const float Edge=Depth<16.1f*Scale?
                FMath::Lerp(3.5f,6.65f,FMath::SmoothStep(-16.1f,-7.1f,-Depth/Scale)):Rail;
            float Free=FMath::Max3(P.Size2D()-Edge*Scale,26.f*Scale-P.Z,7.1f*Scale-Depth);
            // The inside elbow can meet the wide end of the bell as
            // the handle shortens. Include the rounded brass rim too.
            if(FMath::Abs(Depth)<12.f*Scale+12.f && FMath::Abs(P.Y)<12.5f*Scale+12.f &&
               FMath::Abs(P.X)<21.f*Scale+12.f)
            {
                const float X=FMath::Abs(P.X)/Scale,Y=FMath::Abs(P.Y)/Scale,Z=FMath::Abs(Depth)/(.96f*Scale);
                const float Radius=FMath::Pow(Y*Y*Y+Z*Z*Z,1.f/3.f);
                const float Width=FMath::Lerp(9.55f+.006f*X*X,12.35f,FMath::SmoothStep(12.25f,16.55f,X));
                Free=FMath::Min(Free,FMath::Max(X-20.78f,Radius-Width)*Scale);
            }
            return Free;
        };
        // Select sites on this arm once, then compare several pivots.
        // A single axis can point along the handle, in which case that
        // swivel cannot make room. The base, the middle of the arm and
        // the last free links give different arcs around the same grip.
        auto Position=[&](const auto& V,int Slot)
        {
            const int Bone=V.Joint[Slot];
            return Body.P[Bone]+Body.Q[Bone].RotateVector(V.Bind-Rig.Rest[Bone]);
        };
        for(int Pass=0;Pass<3;++Pass)
        {
            Points.Reset();
            float Gap=BIG_NUMBER;
            for(int Id:Rig.SwingHull.Coil[K])
            {
                const auto& V=Rig.Surface.Vertices[Id];
                Point Total=Point::ZeroVector;
                for(int J=0;J<4;++J)if(V.Weight[J])Total+=Position(V,J)*float(V.Weight[J]);
                Total*=1.f/255.f;
                const Point Pos=Inv.RotateVector(Total-Out.Prop);
                const float Depth=Distance(Pos),Height=Total|FloorUp;
                Gap=FMath::Min(Gap,Depth);
                if(Depth<11.f || Height<11.f)Points.Add({Id,Pos,Depth,Height});
            }
            if(Gap>(Pass?.01f:.31f))break;
            float Best=FMath::Square(.31f-Gap);
            int Pivot=INDEX_NONE,Pin=7;
            Quat Fit=Quat::Identity;
            for(int LastLink:{7,6,5})
            for(int StartLink:{3,0,1,2,4,5,6})
            {
                if(StartLink>=LastLink)continue;
                const Point FixedEnd=Body.P[Nodes[StartLink]];
                const Point Axis=Unit(Body.P[Nodes[LastLink]]-FixedEnd);
                const Point Local=Inv.RotateVector(Axis);
                Near.Reset();
                Sole.Reset();
                bool FixedConflict=false;
                for(const auto& Site:Points)
                {
                    const auto& V=Rig.Surface.Vertices[Site.Id];
                    Point Part=Point::ZeroVector;
                    for(int J=0;J<4;++J)if(V.Weight[J])
                    {
                        for(int I=StartLink;I<LastLink;++I)if(Nodes[I]==V.Joint[J])
                        {
                            Part+=(Position(V,J)-FixedEnd)*(V.Weight[J]*(1.f/255.f));
                            break;
                        }
                    }
                    const auto Sine=Local^Inv.RotateVector(Part);
                    const auto Cosine=Sine^Local;
                    if(Site.Gap+.286f*Sine.Size()<.31f-FMath::Sqrt(Best))
                    {
                        FixedConflict=true;
                        break;
                    }
                    if(Site.Height<11.f)Sole.Add({FMath::Max(0.f,Site.Height-.14f),Surface|Cosine,Surface|Sine});
                    if(Site.Gap<11.f)Near.Add({Site.Pos,Cosine,Sine});
                }
                if(FixedConflict)continue;
                auto Check=[&](float Angle)
                {
                    float S,C;
                    FMath::SinCos(&S,&C,Angle);
                    const float Charge=(1.06f+.15f*(LastLink-StartLink))*Angle*Angle;
                    if(Charge>=Best)return;
                    for(const auto& Test:Sole)if(Test.Room+Test.Cos*(C-1.f)+Test.Sin*S<-.065f)return;
                    float Free=0.f;
                    for(const auto& Test:Near)
                    {
                        Free=FMath::Max(Free,.31f-Distance(Test.Pos+(C-1.f)*Test.Cos+S*Test.Sin));
                        if(Free*Free+Charge>=Best)return;
                    }
                    Best=Free*Free+Charge;
                    Pivot=StartLink;
                    Pin=LastLink;
                    Fit=Quat(Axis,Angle);
                };
                const int Steps=Pass?6:12;
                for(int J=1;J<=Steps;++J){Check(.022f*J);Check(-.022f*J);}
            }
            if(Pivot==INDEX_NONE)break;
            const auto Wrist=Body.Q[Nodes[Pin]];
            Body.PointJoint(Rig,Nodes[Pivot],Fit*Body.Q[Nodes[Pivot]],Out);
            for(int I=Pivot+1;I<Pin;++I)Body.Child(Rig,Nodes[I],Out);
            Body.PointJoint(Rig,Nodes[Pin],Wrist,Out);
        }
    }
}

// A small head with a long reach usually has space once the grips have
// moved. With a large head and short arms the far wrist can reach its
// limit first. Roll away from the remaining contact at the neck, keeping
// the shoulders, the camera aim and both grips fixed.
void FNightAnimator::TuckChin(const FNightRig& Rig,FNightFrame& Out,float Piston,float Dt)
{
    if(Neck<=0 || Head<=0 || Rig.Parents[Head]!=Neck)return;
    const Quat Inv=Out.PropRotation.Inverse();
    const Point BasePoint=Body.P[Neck];
    const Point Hinge=Inv.RotateVector(BasePoint-Out.Prop);
    const float Scale=Out.PropScale;
    const float End=(65.f+Piston)*Scale;
    TArray<Point,TInlineAllocator<96>> Nearby;
    auto Gap=[&](Point V)
    {
        const float Bell=FMath::Max(FMath::Abs(V.X)-21.25f*Scale,
            FMath::Sqrt(V.Y*V.Y+FMath::Square(V.Z-End))-14.18f*Scale);
        const float Shaft=FMath::Max3(24.f*Scale-V.Z,V.Z-End+7.f*Scale,V.Size2D()-3.21f*Scale);
        return FMath::Min(Bell,Shaft);
    };
    float Space=BIG_NUMBER;
    if((Hinge.Z>=-54.f && Hinge.Z<=End+67.f && Hinge.SizeSquared2D()<FMath::Square(96.f)) ||
        MountOffset.SizeSquared()>.01f || Chin.SizeSquared()>.000001f)
    {
        for(int I:Rig.SwingHull.HeadSites)
        {
            const auto& Vertex=Rig.Surface.Vertices[I];
            Point Site=Point::ZeroVector;
            for(int J=0;J<4 && Vertex.Weight[J];++J)
            {
                const int Bone=Vertex.Joint[J];
                Site+=(Body.P[Bone]+Body.Q[Bone].RotateVector(Vertex.Bind-Rig.Rest[Bone]))*float(Vertex.Weight[J]);
            }
            const auto Tip=Inv.RotateVector(Site*(1.f/255.f)-Out.Prop);
            const float Depth=Gap(Tip);
            if(Depth>10.f)continue;
            Space=FMath::Min(Space,Depth);
            Nearby.Add(Tip-Hinge);
        }
    }
    Point Wanted=Point::ZeroVector;
    if(Space<2.92f)
    {
        const auto Sweep=Inv.RotateVector(Chin);
        float Cost=BIG_NUMBER;
        auto Try=[&](Point Test)
        {
            const float Angle=Test.Size();
            if(Angle>.526f)return;
            const Quat BendChin(Test.GetSafeNormal(.0000001f,Point::UpVector),Angle);
            float Penalty=22.f*Angle*Angle+14.f*(Sweep-Test).SizeSquared();
            float Depth=BIG_NUMBER;
            if(Penalty>Cost)return;
            for(const auto& Site:Nearby)
            {
                Depth=FMath::Min(Depth,Gap(Hinge+BendChin.RotateVector(Site)));
                if(Depth<2.61f && Penalty+7.5f*FMath::Square(2.61f-Depth)>=Cost)return;
            }
            Penalty+=7.5f*FMath::Square(FMath::Max(0.f,2.61f-Depth));
            if(Penalty<Cost){Cost=Penalty;Wanted=Test;}
        };
        Try(Point::ZeroVector);
        Try(Sweep);
        const auto PitchAxis=Inv.RotateVector(Point::RightVector);
        const auto RollAxis=Inv.RotateVector(Point::ForwardVector);
        const auto YawAxis=Inv.RotateVector(Point::UpVector);
        for(float Step:{.179f,.116f,.067f,.033f,.015f})
        {
            const auto CenterTilt=Wanted;
            for(int I=0;I<8;++I)
            {
                float S,C;
                FMath::SinCos(&S,&C,I*UE_PI/4.f);
                Try(CenterTilt+(C*PitchAxis+S*RollAxis)*Step);
                Try(CenterTilt+(C*PitchAxis+S*YawAxis)*Step);
                Try(CenterTilt+(C*RollAxis+S*YawAxis)*Step);
            }
        }
        Wanted=Out.PropRotation.RotateVector(Wanted);
    }
    const float Speed=Wanted.SizeSquared()>.001f?16.25f:4.6f;
    Chin+=(Wanted-Chin).GetClampedToMaxSize(Speed*Dt);
    if(Chin.SizeSquared()<.000001f)return;
    const auto Tilt=Quat(Chin.GetSafeNormal(),Chin.Size());
    Body.PointJoint(Rig,Neck,Tilt*Body.Q[Neck],Out);
    Body.PointJoint(Rig,Head,Tilt*Body.Q[Head],Out);
}

// Preserve the filmed relative pose of both grips. The only allowed
// extra rotation here is about the panel normal. The pressure distance
// and support radius are invariant under this rigid motion.
void FNightAnimator::WheelHands(const FNightRig& Rig,FNightFrame& Out,Point Normal,float Piston,
                               Point Relief,float Dt,bool InAir)
{
    if(Relief.SizeSquared()<.0009f || !Arms[0].IsBound || !Arms[1].IsBound)
    {
        HandTurn=0.f;
        return;
    }
    if(Normal.IsNearlyZero())Normal=Point::ForwardVector;
    const bool Gloves=Rig.IsHuman();
    int PivotJoint[2],Elbow[2],Hand[2];
    Point Upper[2],Lower[2];
    for(int K=0;K<2;++K)
    {
        const auto& Arm=Arms[K];
        PivotJoint[K]=Gloves?Arm.Shoulder:Arm.Links[0];
        Elbow[K]=Gloves?Arm.Elbow:Arm.Links[3];
        Hand[K]=Gloves?Arm.Wrist:Arm.Links[7];
        Upper[K]=Body.P[Elbow[K]]-Body.P[PivotJoint[K]];
        Lower[K]=Body.P[Hand[K]]-Body.P[Elbow[K]];
    }
    const Point Center=.5f*(Body.P[Hand[0]]+Body.P[Hand[1]]);
    const Point Radius=Body.P[Hand[0]]-Center;
    const Point End=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
    const Point Lever=End-Center;
    const Point Ahead=(Upper[0]+Upper[1]+Lower[0]+Lower[1]).GetSafeNormal();
    NightMalletAim::FSlide Guide(Normal,Ahead,48.f,0.f);
    for(int K=0;K<2;++K)Guide.Arm(K,Upper[K],Lower[K]);
    // A long stride can put the lead boot directly under the rim.
    // Test the *turned* end against the moving foot. Translating the
    // centre alone misses what happens at the far corner of the bell.
    TArray<Point,TInlineAllocator<96>> FeetNear;
    if(Gloves && Normal.Z<-.72f && End.Z<55.f)
    {
        for(int Id:Rig.SwingHull.BootSites)
        {
            const auto& Site=Rig.Surface.Vertices[Id];
            Point World=Point::ZeroVector;
            for(int J=0;J<4;++J)if(Site.Weight[J])
            {
                const int I=Site.Joint[J];
                World+=(Body.P[I]+Body.Q[I].RotateVector(Site.Bind-Rig.Rest[I]))*float(Site.Weight[J]);
            }
            World*=1.f/255.f;
            if((World-End-Relief).SizeSquared()<FMath::Square(29.f*Out.PropScale+11.f))
                FeetNear.Add(World-End);
        }
    }
    float Best=BIG_NUMBER,BestAngle=0.f;
    Point Shift=Point::ZeroVector;
    Quat SpinFit=Quat::Identity;
    auto Trial=[&](float Angle)
    {
        const Quat Spin(Normal,Angle);
        const Point Change=Spin.RotateVector(Radius)-Radius;
        const Point Offset=Spin.RotateVector(Lever)-Lever;
        const float FloorBound=InAir?1000.f:(End.Z+Offset.Z)-Out.PropScale*NightMalletAim::Support(
            (Spin*Out.PropRotation).UnrotateVector(Point::UpVector));
        Point Translation;
        if(!Guide.Swivel(Relief-Offset,Change,FMath::Max(0.f,FloorBound-1.f),Translation))return;
        if(!InAir && FloorBound+Translation.Z<-.04f)return;
        float Cost=(Relief-Translation-Offset).SizeSquared()+.037f*Translation.SizeSquared()+
            29.f*FMath::Square(Angle-HandTurn)+2.f*Angle*Angle;
        if(!FeetNear.IsEmpty())
        {
            const auto Back=(Spin*Out.PropRotation).Inverse();
            float Penalty=0.f;
            for(const auto& Shoe:FeetNear)
            {
                const auto P=Back.RotateVector(Shoe-Translation-Offset);
                const auto Gap=FMath::Max(FMath::Abs(P.X)-20.8f*Out.PropScale,
                    FMath::Sqrt(P.Y*P.Y+P.Z*P.Z)-13.35f*Out.PropScale);
                Penalty=FMath::Max(Penalty,2.3f-Gap);
            }
            Cost+=19.f*Penalty*Penalty;
        }
        if(Cost<Best)
        {
            Best=Cost;
            BestAngle=Angle;
            Shift=Translation;
            SpinFit=Spin;
        }
    };
    Trial(0.f);
    Trial(HandTurn);
    for(int J=-13;J<=13;++J)Trial(FMath::Clamp(HandTurn+.058f*J,-.91f,.91f));
    if(!FeetNear.IsEmpty())
    {
        const float CenterTurn=BestAngle;
        for(int J=1;J<=3;++J){Trial(CenterTurn-.0145f*J);Trial(CenterTurn+.0145f*J);}
    }
    ImpactBody=Out;
    for(int K=0;K<2;++K)
    {
        const auto& Arm=Arms[K];
        const auto Goal=Center+Shift+SpinFit.RotateVector(Body.P[Hand[K]]-Center);
        const auto Grip=SpinFit*Body.Q[Hand[K]];
        Quat Above,Below;
        NightMalletAim::FDeck::Bend(Upper[K],Lower[K],Goal-Body.P[PivotJoint[K]],Above,Below);
        Body.PointJoint(Rig,PivotJoint[K],Above*Body.Q[PivotJoint[K]],Out);
        if(!Gloves)for(int J=1;J<3;++J)Body.Child(Rig,Arm.Links[J],Out);
        Body.PointJoint(Rig,Elbow[K],Below*Body.Q[Elbow[K]],Out);
        if(!Gloves)for(int J=4;J<7;++J)Body.Child(Rig,Arm.Links[J],Out);
        Body.PointJoint(Rig,Hand[K],Grip,Out);
        if((Body.P[Hand[K]]-Goal).SizeSquared()>.000016f)
        {
            Out=ImpactBody;
            HandTurn=0.f;
            return;
        }
        // Retain the recorded sleeve wind. Immediate re-pronation can
        // jump across the seam in the recorded roll during recovery.
    }
    HandTurn=BestAngle;
    Out.Prop=Center+SpinFit.RotateVector(Out.Prop-Center)+Shift;
    Out.PropRotation=(SpinFit*Out.PropRotation).GetNormalized();
}

// Look about one tenth of a second ahead along the current wind-up.
// On a wide carapace this gives the mount time to pass AROUND the
// shell, before the head starts its rapid descent. A change of surface,
// aim or direction invalidates the projection. It never predicts damage.
FNightAnimator::Point FNightAnimator::LookAhead(const FNightRig& Rig,const FNightDrive& D,
                                               const FNightFrame& Out,int Visual,float Phase)
{
    if(PreviewMount || Phase<.08f || Phase>.78f || (Rig.IsHuman() || Rig.IsOctopus()))return Point::ZeroVector;
    constexpr float Span=.033333333f;
    constexpr float Step=Span/FNightSwing::Seconds;
    const bool Changed=PlanStroke!=D.Stroke || Phase<PlannedAt ||
        (PlanNormal-D.ToolNormal).SizeSquared()>.034f || FMath::Abs(D.ToolDepth-PlanDepth)>11.f;
    if(Changed || Phase>PlannedAt+Step*2.45f)
    {
        // Keep the same side of the saddle as impact approaches. Replanning
        // every sample can send a wide head across the body at full speed.
        if(Changed)ImpactRoute.Reset();
        PlanNormal=D.ToolNormal;
        PlannedAt=Phase;
        PlanDepth=D.ToolDepth;
        PlanStroke=D.Stroke;
        auto Prediction=*this;
        Prediction.PreviewMount=true;
        FNightDrive Key=D;
        FNightFrame Ghost;
        for(int I=0;I<UE_ARRAY_COUNT(Plan);++I)
        {
            Ghost=Out;
            Key.Swing=Phase+Step*(I+1);
            float Support=-1.f;
            Prediction.MalletPose(Rig,Key,Span,Ghost,Visual,Support);
            Plan[I]=Prediction.MountOffset;
            if(!ImpactRoute.IsSet() && PlanStroke>=0 && Key.Swing>=FNightSwing::Impact-.016f &&
                Key.Swing<=FNightSwing::Impact+.032f && D.ToolNormal.Z>-.1f && D.ToolPoint.IsSet() &&
                D.AimPitch< -12.f && D.ToolNormal.X>.92f)
                ImpactRoute=Plan[I];
        }
    }
    Point Bias=Point::ZeroVector;
    for(int I=0;I<UE_ARRAY_COUNT(Plan);++I)
    {
        const float Lead=PlannedAt+Step*(I+1)-Phase;
        if(Lead<0.f)continue;
        const Point Pull=Plan[I]*(1.f-Ease(.015f,.162f,Lead));
        if(Pull.SizeSquared()>Bias.SizeSquared())Bias=Pull;
    }
    if(ImpactRoute.IsSet() && D.ToolPoint.IsSet() && D.ToolNormal.Z>-.1f && D.ToolDepth>0.f)
    {
        const float Lead=Ease(.142f,.28f,Phase)*(1.f-Ease(.485f,.642f,Phase))*Ease(12.f,24.f,-D.AimPitch)*Ease(.92f,.99f,D.ToolNormal.X);
        return FMath::Lerp(Bias,ImpactRoute.GetValue(),Lead);
    }
    return Bias;
}

// When a low follow-through passes the lead shin, pivot the whole
// leg about the hip-ankle line. This preserves the ankle position,
// foot direction, grip, contact patch and the angle of the knee.
void FNightAnimator::GuardKnees(const FNightRig& Rig,FNightFrame& Out,float Dt,bool Armed)
{
    const float Scale=Out.PropScale;
    Armed=Armed && Scale>.01f;
    const Point End=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Out.Mechanism.X)*Scale);
    const bool Near=Armed && End.Z<110.f;
    if((!Near && KneeTurn[0]==0.f && KneeTurn[1]==0.f) || Rig.Feet.Num()!=2)return;
    Body.From(Rig,Out);
    const auto Back=Out.PropRotation.Inverse();
    for(int J=0;J<2;++J)
    {
        const int Ankle=Rig.Feet[J].Bone,Knee=Rig.Parents[Ankle];
        if(Knee<=0 || Rig.Parents[Knee]<=0)continue;
        const int Hip=Rig.Parents[Knee];
        const Point Axis=Unit(Body.P[Ankle]-Body.P[Hip]);
        const auto LocalAxis=Back.RotateVector(Axis);
        struct FSample { Point Fixed,Moving; };
        TArray<FSample,TInlineAllocator<80>> Sites;
        float Want=0.f;
        if(Near && (Body.P[Knee]-End).SizeSquared()<FMath::Square(32.f*Scale+40.f))
        {
            for(int Id:Rig.SwingHull.BootSites)
            {
                const auto& V=Rig.Surface.Vertices[Id];
                if(V.Joint[0]!=Knee && V.Joint[0]!=Hip)continue;
                Point Fixed=Point::ZeroVector,Moving=Point::ZeroVector;
                for(int K=0;K<4;++K)if(V.Weight[K])
                {
                    const int I=V.Joint[K];
                    const auto P=Body.P[I]+Body.Q[I].RotateVector(V.Bind-Rig.Rest[I]);
                    const float W=float(V.Weight[K])/255.f;
                    if(I==Knee || I==Hip)Moving+=(P-Body.P[Hip])*W;
                    else Fixed+=(P-Body.P[Hip])*W;
                }
                Fixed+=Body.P[Hip]-End;
                if((Fixed+Moving).SizeSquared()<FMath::Square(26.f*Scale+11.f))
                    Sites.Add({Back.RotateVector(Fixed),Back.RotateVector(Moving)});
            }
        }
        if(!Sites.IsEmpty())
        {
            float Best=BIG_NUMBER;
            auto Try=[&](float BendAngle)
            {
                if(FMath::Abs(BendAngle)>.51f)return;
                const Quat Rotate(LocalAxis,BendAngle);
                float Cost=2.5f*BendAngle*BendAngle+1.7f*FMath::Square(BendAngle-KneeTurn[J]);
                if(Cost>=Best)return;
                float Risk=0.f;
                for(const auto& Site:Sites)
                {
                    const Point P=Site.Fixed+Rotate.RotateVector(Site.Moving);
                    const float Gap=FMath::Max(FMath::Abs(P.X)-21.f*Scale,
                        FMath::Sqrt(P.Y*P.Y+P.Z*P.Z)-14.05f*Scale);
                    Risk=FMath::Max(Risk,2.6f-Gap);
                    if(Cost+Risk*Risk>=Best)return;
                }
                Want=BendAngle;
                Best=Cost+Risk*Risk;
            };
            Try(0.f);
            if(Best>0.f)
            {
                Try(KneeTurn[J]);
                for(int I=1;I<=8;++I){Try(.062f*I);Try(-.062f*I);}
                const float Middle=Want;
                for(int I=1;I<=3;++I){Try(Middle+.0155f*I);Try(Middle-.0155f*I);}
            }
        }
        const float MaxStep=Dt*(FMath::Abs(Want)>FMath::Abs(KneeTurn[J])?13.6f:4.45f);
        KneeTurn[J]+=FMath::Clamp(Want-KneeTurn[J],-MaxStep,MaxStep);
        if(FMath::Abs(KneeTurn[J])<.0001f){KneeTurn[J]=0.f;continue;}
        const Quat Rotation(Axis,KneeTurn[J]);
        const auto OldFoot=Body.Q[Ankle];
        Body.PointJoint(Rig,Hip,Rotation*Body.Q[Hip],Out);
        Body.PointJoint(Rig,Knee,Rotation*Body.Q[Knee],Out);
        Body.PointJoint(Rig,Ankle,OldFoot,Out);
    }
}

// Transfer weight into a strike in tight quarters. Move the pelvis
// and the entire grip as a unit along the wall, bending the
// legs around their existing ankle frames. Keep this out of Previous
// so that a deep knee bend cannot feed back into ordinary locomotion.
void FNightAnimator::PressBlow(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Dt,int Visual)
{
#if !UE_BUILD_SHIPPING
    HammerPlant=0.f;
#endif
    const bool Armed=Visual==FNightSwing::VisualId && D.ToolPoint.IsSet() &&
        FMath::Abs(D.ToolNormal.Z)<.07f && D.ToolNormal.X>.43f && D.ToolDepth>0.f &&
        !D.Airborne && !D.Gliding && D.Down<0.f && D.Win<0.f && D.Heal<0.f;
    if(!Armed && WeightShift<=.001f && FMath::Abs(WallLean)<=.001f)return;
    for(const auto& Foot:Rig.Feet)
    {
        const int Knee=Rig.Parents[Foot.Bone];
        if(Knee<=0 || Rig.Parents[Knee]<=0){WeightShift=WallLean=0.f;return;}
    }
    float Amount=0.f,Lean=0.f;
    const auto Across=Armed?Unit(Point::UpVector^D.ToolNormal):Point::RightVector;
    if(!Armed || D.Swing<=0.f || D.Swing>.62f)LastWallPhase=0.f;
    if(Armed && D.Swing>0.f && D.Swing<1.f)
    {
        const Point End=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Out.Mechanism.X)*Out.PropScale);
        const float Delta=End.Z-D.ToolPoint.GetValue().Z;
        const float Profile=Ease(.171f,.394f,D.Swing)*(1.f-Ease(.492f,.771f,D.Swing));
        const float Tight=1.f-Ease(43.f,89.f,D.ToolDepth);
        const float Above=FMath::Max(0.f,Delta-1.8f);
        constexpr float Depth=.238f;
        float Room=100.f;
        for(const auto& Foot:Rig.Feet)
        {
            const auto Hip=Rig.Parents[Rig.Parents[Foot.Bone]];
            Room=FMath::Min(Room,Depth*(Rig.Rest[Hip].Z-Rig.Rest[Foot.Bone].Z));
        }
        Amount=FMath::Clamp(.93f*Above,0.f,FMath::Max(0.f,Room))*Profile*Tight*
            Ease(155.f,182.f,Rig.Dimensions.Z)*(1.f-.7f*Crouch);
        // Travel along the face while both hands stay on the tool. Keep
        // a smaller range when reaching down from a crouch.
        // A swing already falling through the aiming point needs much
        // less help than a horizontal stroke high over the reticle.
        const auto ToSpot=D.ToolPoint.GetValue()-End;
        const float Tick=D.Swing-LastWallPhase;
        const float Horizon=FMath::Clamp(FNightSwing::Impact-D.Swing,0.f,.10f);
        const float Lead=(LastWallPhase>0.f && Tick>.0001f && Tick<.062f)?Horizon/Tick:0.f;
        const Point Forecast=ToSpot+((ToSpot-LastWallDelta)*Lead).GetClampedToMaxSize(42.f);
        LastWallPhase=D.Swing;
        LastWallDelta=ToSpot;
        const float Cut=Ease(.251f,.396f,D.Swing)*(1.f-Ease(.478f,.694f,D.Swing));
        // Keep the descending bell ahead of the lead leg. For a
        // downward blow, the knee and the bell share the same space
        // during recovery. Leave the lower stance to the filmed crouch.
        const float High=Ease(-23.f,-7.f,D.AimPitch);
        const float Range=High*FMath::Max(0.f,Room*(1.f-.45f*Crouch));
        const float Extra=FMath::Clamp((-Forecast.Z-1.8f)*.94f,0.f,1.72f*Range);
        Amount=FMath::Max(Amount,Extra*Cut*Ease(10.f,25.f,-Forecast.Z));
        const float Reach=1.26f*Range;
        const float Miss=FMath::Lerp(ToSpot,Forecast,.66f)|Across;
        const float Drift=FMath::Clamp(Miss,-Reach,Reach);
        const float Share=Ease(.264f,.383f,D.Swing)*(1.f-Ease(.455f,.64f,D.Swing));
        Lean=Drift*Share*Ease(9.f,23.f,FMath::Abs(Miss));
        Amount=FMath::Max(Amount,.158f*FMath::Abs(Lean));
        // Reserve room for the feet under a low, broad belly. The filmed
        // crouch has already moved the root. Only limit the extra dip we
        // add when transferring weight into a near-vertical panel.
        if(Amount>0.f && Rig.SwingHull.PelvisDepth>0.f)
        {
            FNightGround::FPatch Patch;
            const float Floor=D.Ground && D.Ground->Sample(Out.Root,Patch)?Patch.Z:0.f;
            const float RoomLeft=Out.Root.Z-Floor-Rig.SwingHull.PelvisDepth-.047f*Rig.Dimensions.Z;
            Amount=FMath::Min(Amount,FMath::Max(0.f,RoomLeft));
        }
    }
    WallLean+=FMath::Clamp((Lean-WallLean)*Weight(Dt,45.f),-242.f*Dt,242.f*Dt);
    if(FMath::Abs(WallLean)<.036f)WallLean=0.f;
    WeightShift+=FMath::Clamp((Amount-WeightShift)*Weight(Dt,33.f),-192.f*Dt,205.f*Dt);
    if(WeightShift<.018f){WeightShift=0.f;if(!WallLean)return;}
    const auto Down=Armed?Point::VectorPlaneProject(-Point::UpVector,D.ToolNormal):-Point::UpVector;
    Body.From(Rig,Out);
    auto Shift=Down*WeightShift;
    if(WallLean)
    {
        const auto Side=WallLean>0.f?Across:-Across;
        float Limit=FMath::Abs(WallLean);
        for(const auto& Foot:Rig.Feet)
        {
            const int Ankle=Foot.Bone,Knee=Rig.Parents[Ankle],Hip=Rig.Parents[Knee];
            const auto Rest=Body.P[Ankle]-Body.P[Hip];
            const auto Span=Rest-Shift;
            const float Radius=Length(Rig,Knee)+Length(Rig,Ankle)-.12f;
            // The ankle must stay within reach at either end of an
            // airborne-to-planted blend. The sphere is convex.
            const float Along=Span|Side;
            const float GapSq=FMath::Square(Radius)-Span.SizeSquared();
            Limit=FMath::Min(Limit,FMath::Max(0.f,Along+FMath::Sqrt(FMath::Max(0.f,Along*Along+GapSq))));
        }
        Shift+=Side*Limit;
    }
    Out.Root+=Shift;
    Out.Prop+=Shift;
    for(auto& At:Body.P)At+=Shift;
    for(const auto& Foot:Rig.Feet)
    {
        const int Ankle=Foot.Bone,Knee=Rig.Parents[Ankle],Hip=Rig.Parents[Knee];
        const auto Upper=Body.P[Knee]-Body.P[Hip];
        const auto Lower=Body.P[Ankle]-Body.P[Knee];
        // Keep each planted ankle in place. A raised trailing foot
        // should travel with the hips while the shin is tucked up,
        // otherwise a deep dip can push it through the knee hinge.
        const auto At=Body.P[Ankle]-Shift;
        FNightGround::FPatch Patch;
        if(!D.Ground || !D.Ground->Sample(At,Patch))
        {
            Patch.Up=FloorUp;
            Patch.Z=-(At.X*Patch.Up.X+At.Y*Patch.Up.Y)/FMath::Max(.35f,Patch.Up.Z);
        }
        const auto LiftAxis=Body.Q[Ankle].UnrotateVector(Patch.Up);
        float Sole=BIG_NUMBER;
        for(const auto& Site:Foot.Support)Sole=FMath::Min(Sole,LiftAxis|Site);
        const float AirGap=FMath::Max(0.f,Sole+(At.Z-Patch.Z)*Patch.Up.Z-.65f);
        const float Drop=FMath::Max(.001f,-(Shift|Patch.Up));
        const float Extension=-(Upper.Z+Lower.Z)/FMath::Max(1.f,Upper.Size()+Lower.Size());
        const float SwingFoot=FMath::Min(AirGap/Drop,1.f-Ease(.54f,.90f,Extension));
        const auto Keep=Shift*(1.f-SwingFoot);
        if(Keep.SizeSquared()<.0001f)continue;
        const auto Line=Upper+Lower-Keep;
        const auto From=Unit(Upper+Lower);
        auto PoleAt=Upper-From*(From|Upper);
        // When the running leg straightens its filmed knee can briefly
        // pass to either side of the hip-ankle line. Use the facing of
        // the thigh to keep the hinge pointing forward during the dip.
        const auto Front=Body.Q[Hip].GetAxisX();
        const auto Direction=Unit(Front-From*(From|Front),Point::ForwardVector);
        const float Spare=FMath::Max(0.f,.16f*Upper.Size()-(Direction|PoleAt));
        PoleAt+=Direction*(Spare*Ease(.015f,1.46f,Shift.Size()));
        const auto Pole=Quat::FindBetweenNormals(From,Unit(Line)).RotateVector(PoleAt);
        const auto Want=Body.P[Ankle]-Keep;
        Body.TwoBones(Rig,Hip,Knee,Ankle,Want,Pole,Out);
#if !UE_BUILD_SHIPPING
        HammerPlant=FMath::Max(HammerPlant,(Body.P[Ankle]-Want).Size());
#endif
    }
}

int FNightAnimator::MalletPose(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out,int Visual,float& SupportStep)
{
    const bool Ready=D.Mallet && Visual>=0 && D.Heal<0 && !D.Gliding && D.Down<0 && D.Win<0;
    const float Target=Ready?1.f:0.f;
    if(First)HammerBlend=Target;
    else HammerBlend=FMath::FInterpConstantTo(HammerBlend,Target,Dt,7.5f);
    if(Visual<0 || HammerBlend<=0.f)
    {
        if(PlanStroke>=0 || HandTurn!=0.f || !MountOffset.IsZero() || !Chin.IsZero())
        {
            PlanStroke=-1;
            MountOffset=Chin=Point::ZeroVector;
            HandTurn=0.f;
        }
        return Visual;
    }
    const float ToolWeight=Ease(0.f,1.f,HammerBlend);
    const float Phase=FMath::Clamp(D.Swing,0.f,1.f);
    const float Drive=EaseInOut(Phase,.198f,.255f);
    const auto& Motion=Rig.Swing;
    const Point Hint=Ready && ToolWeight>.5f && !Motion.Takes.IsEmpty()?
        LookAhead(Rig,D,Out,Visual,Phase):Point::ZeroVector;
    auto RestorePads=[&]()
    {
        // The filmed chest pitch moves the shoulder roots of a quadruped
        // after gait IK. Carry the solved pads through that upper-body layer
        // while retaining the harness, head movement and stride phase.
        if(!PreviewMount && HammerBlend>.001f && (Rig.IsHound() || Rig.IsCrawler()) && D.Ground && D.Down<0.f && D.Win<0.f)
        {
            Footing.From(Rig,Previous);
            Body.From(Rig,Out);
            for(const auto& Foot:Rig.Feet)
            {
                const int End=Foot.Bone;
                const int Ankle=Rig.IsHound()?Rig.Parents[End]:End;
                const int Bend=Rig.Parents[Ankle];
                if(Bend<=0)continue;
                const int Hip=Rig.Parents[Bend];
                if(Hip<=0 || (Body.P[End]-Footing.P[End]).SizeSquared()<.00001f)continue;
                const Point Goal=Footing.P[Ankle];
                const Point Pole=Footing.P[Bend]-Footing.P[Hip];
                Body.TwoBones(Rig,Hip,Bend,Ankle,Goal,Pole,Out);
                Body.PointJoint(Rig,Ankle,Footing.Q[Ankle],Out);
                if(Ankle!=End)Body.PointJoint(Rig,End,Footing.Q[End],Out);
            }
        }
    };
    float Piston=0.f;
    if(Motion.Takes.IsEmpty())
    {
        // Pre-MAL1 workshop packages retain their old calibrated wrist or
        // mounting point. Only the tool turns at that pivot during a strike.
        const float Tilt=13.f-62.f*Ease(0.f,.25f,Phase)+174.f*Ease(.25f,.53f,Phase)-112.f*Ease(.56f,1.f,Phase);
        Out.PropRotation=(Out.PropRotation*Pitch(-Tilt*ToolWeight)).GetNormalized();
        RestorePads();
    }
    else
    {
        const int Take=FMath::Max(0,D.Stroke)%Motion.Takes.Num();
        const int Anchor=Motion.Anchor;
        const float PitchLimit=Rig.IsHuman()?27.f:Rig.IsOctopus()?8.f:14.f;
        // A sight line drops only a few centimetres across a doorway.
        // Pitching an entire arm and shaft by the full look angle can
        // drive the shoulder through the low part of the swing instead.
        float PitchGoal=FMath::Clamp(D.AimPitch,-PitchLimit,PitchLimit);
        if(Rig.IsHuman() && D.ToolPoint.IsSet() && D.ToolNormal.Z>-.72f && D.ToolDepth>0.f)
            PitchGoal*=FMath::Lerp(.55f,1.f,Ease(25.f,78.f,D.ToolDepth));
        // Release the downhill chest tilt as soon as a wall strike is
        // unloaded. The filmed follow-through is already a low sweep.
        const float Recover=Rig.IsHuman() && D.ToolPoint.IsSet() && D.ToolNormal.Z>-.72f?
            Ease(.476f,.608f,Phase)*Ease(4.f,22.f,-D.AimPitch):0.f;
        const float Shift=Drive*(1.f-Recover)*PitchGoal;
        // A floor contact has a signed plane distance near zero. Keep it
        // separate from the standing wall guard (which assumes a vertical
        // face in front of the player).
        const bool DownPlane=D.ToolPoint.IsSet() && D.ToolNormal.Z<-.72f &&
            (Rig.IsHuman() || Rig.IsOctopus()?Arms[0].IsBound && Arms[1].IsBound:true);
        const bool DownStroke=DownPlane && Phase>0.f && Phase<1.f;
        const bool Against=!DownPlane && D.ToolDepth>0.f && !D.ToolNormal.IsNearlyZero();
        const bool Contact=Phase>0.f && Phase<1.f && Against;
        // How much exposed shaft would seat the rounded striking head
        // against this plane? Units are centimetres along the grip, before
        // the prop's own scale. Negative travel retracts the ferrule.
        auto Seat=[&](Point Hand,Quat Turn,float Scale)
        {
            const Point N=Turn.UnrotateVector(D.ToolNormal);
            const float Support=20.8f*FMath::Abs(N.X)+12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z);
            const float Gap=(D.ToolDepth-(Hand|D.ToolNormal))/FMath::Max(.28f,Scale)-65.f*N.Z-Support;
            return Gap/FMath::Max(.23f,N.Z);
        };
        // Turn sideways in a cramped room. Plan the guard on the carried
        // pose, independent of the wind-up, so it doesn't steer the fighter
        // back and forth with every sweep of the handle.
        if(!Against){GuardGoal=GuardRange=0.f;}
        else if(GuardRange==0.f || FMath::Abs(GuardRange-D.ToolDepth)>2.f || (GuardAxis|D.ToolNormal)<.985f)
        {
            GuardGoal=0.f;
            GuardRange=D.ToolDepth;
            GuardAxis=D.ToolNormal;
            Motion.Takes[Take].Sample(0.f,ImpactFrame);
            ImpactBody=Out;
            for(int I=0;I<Motion.Mask.Num();++I)
            {
                const auto& Link=Motion.Mask[I];
                auto& R=ImpactBody.Rotations[Link.Bone];
                R=NightMotion::Turn(R,ImpactFrame.Rotations[I],Link.Carry);
            }
            StrikeSpace.From(Rig,ImpactBody);
            const auto GuardAnchor=StrikeSpace.P[Anchor];
            const auto Pivot=Rig.IsHuman()?GuardAnchor:Point::ZeroVector;
            const auto Hand=StrikeSpace.Q[Anchor];
            const auto Bell=Hand*ImpactFrame.PropRotation;
            const auto Held=GuardAnchor+Hand.RotateVector(ImpactFrame.Prop);
            const auto Spot=Held+Bell.GetAxisZ()*(65.f*ImpactFrame.PropScale);
            const Point Across=Point::UpVector^D.ToolNormal;
            if(GuardRange>0.f)GuardSide=((Spot-Pivot)|Across)<-7.f?-1.f:1.f;
            auto Fits=[&](float Deg)
            {
                const Quat S(Point::UpVector,FMath::DegreesToRadians(Deg)*GuardSide);
                const auto RT=S*Bell;
                const auto X=Pivot+S.RotateVector(Held-Pivot);
                const auto F=RT.UnrotateVector(D.ToolNormal);
                const float Span=20.8f*FMath::Abs(F.X)+12.25f*FMath::Sqrt(F.Y*F.Y+F.Z*F.Z);
                return (X|D.ToolNormal)+ImpactFrame.PropScale*(65.f*F.Z+Span)+4.f<D.ToolDepth;
            };
            if(!Fits(0.f))
            {
                float Lo=0.f,Hi=78.f;
                for(int K=0;K<9;++K)
                {
                    const float Mid=(Lo+Hi)*.5f;
                    if(Fits(Mid))Hi=Mid;
                    else Lo=Mid;
                }
                GuardGoal=GuardSide*Hi;
            }
        }
        HammerGuard=First?GuardGoal:FMath::FInterpConstantTo(HammerGuard,GuardGoal,Dt,366.f);
        // At an oblique approach the tip can be almost parallel to the
        // wall. Turn into the blow instead of stretching a sideways shaft.
        // On a saddle the hinge can do most of the steering independently.
        const bool Saddle=!Rig.IsHuman() && !Rig.IsOctopus();
        const float Approach=Contact?FMath::Atan2(D.ToolNormal.Y,D.ToolNormal.X):0.f;
        // A two-handed weapon can reach along an oblique panel. Leave
        // the chest facing the actual aim point, with a small allowance
        // for the width of the striking face. Turning square to the wall
        // would move contact to a neighbouring panel.
        const float FaceBias=Rig.IsHuman() && D.ToolPoint.IsSet()?.38f:1.f;
        const float Steer=FaceBias*FMath::Clamp(Approach,-.95f,.95f)*Ease(.10f,.86f,FMath::Abs(Approach))*Ease(59.f,126.f,D.ToolDepth);
        const float Guided=Steer*ToolWeight*Ease(.016f,.365f,Phase)*(1.f-Ease(.5f,.94f,Phase));
        const float Share=Saddle?.19f:1.f;
        const float ReadyGuard=FMath::DegreesToRadians(HammerGuard*ToolWeight);
        const Quat Stance(Point::UpVector,ReadyGuard+Share*Guided);
        const Quat SeatTurn(Point::UpVector,ReadyGuard+Share*Steer);
        const Quat ToolTurn(Point::UpVector,ReadyGuard+Steer);
        float At=Phase;
        constexpr float Event=FNightSwing::Impact;
        const float ThrowAt=Rig.IsHuman() && Contact && D.ToolPoint.IsSet()?
            .244f+.047f*Ease(110.f,178.f,D.ToolPoint.GetValue().Size2D()):.244f;
        const float Pressure=Ease(ThrowAt,.421f,Phase)*(1.f-Ease(.48f,Rig.IsOctopus()?.65f:.613f,Phase));
        const int RightGrip=Rig.IsHuman()?Arms[0].Shoulder:Arms[0].Links[0];
        const int LeftGrip=Rig.IsHuman()?Arms[1].Shoulder:Arms[1].Links[0];
        if((!DownStroke && !Contact) || (DownStroke && HammerDepth>0.f) || (Contact && HammerDepth<=0.f))
            HammerStroke=-1;
        auto FoldLine=[&](const FRigSpace& Space)
        {
            NightMalletAim::FFold Fold;
            auto Join=[&](int A,int B,float Weight)
            {
                Fold.Add(A,B,Space.P[A],Space.P[B],Weight);
            };
            if(Rig.IsHuman())
            {
                Join(Arms[0].Wrist,Arms[1].Wrist,.29f);
                Join(Arms[0].Elbow,Arms[1].Elbow,.81f);
            }
            else
                for(int I=6;I>1;--I)Join(Arms[0].Links[I],Arms[1].Links[I],.21f);
            return Fold;
        };
        if(DownStroke && Phase>.107f && D.Stroke!=HammerStroke)
        {
            // Compare the actual loaded frames on either side of the film's
            // contact. Pick one descent for the whole blow. The exact same
            // sample drives both limbs, the bell and its moving grip.
            float BestCost=BIG_NUMBER;
            HammerStroke=D.Stroke;
            HammerDepth=0.f;
            HammerRebound=true;
            HammerAim=Quat::Identity;
            HammerContact=Event;
            HammerThrow=HammerLift=HammerFold=0.f;
            const float DrivePitch=FMath::Clamp(D.AimPitch,-PitchLimit,PitchLimit);
            for(int Sample=18;Sample<=27;++Sample)
            {
                const float Moment=Sample/60.f;
                Motion.Takes[Take].Sample(Moment,ImpactFrame);
                ImpactBody=Out;
                for(int I=0;I<Motion.Mask.Num();++I)
                {
                    const auto& Link=Motion.Mask[I];
                    auto& R=ImpactBody.Rotations[Link.Bone];
                    R=NightMotion::Turn(R,ImpactFrame.Rotations[I],Link.Drive);
                }
                StrikeSpace.From(Rig,ImpactBody);
                if(Rig.IsHuman())
                {
                    StrikeSpace.PointJoint(Rig,Anchor,(Pitch(DrivePitch)*StrikeSpace.Q[Anchor]).GetNormalized(),ImpactBody);
                    StrikeSpace.From(Rig,ImpactBody);
                }
                const auto AtGrip=StrikeSpace.Q[Anchor];
                const auto Hand=StrikeSpace.P[Anchor]+AtGrip.RotateVector(ImpactFrame.Prop);
                const auto Bell=((Saddle?Pitch(DrivePitch)*AtGrip:AtGrip)*ImpactFrame.PropRotation).GetNormalized();
                const NightMalletAim::FDeck Deck{D.ToolPoint.GetValue(),D.ToolNormal,ImpactFrame.PropScale};
                NightMalletAim::FWrap Choice;
                float Bend=0.f;
                if(Saddle)Choice=Deck.Harness(Hand,Bell);
                else
                {
                    const Point Hinge=StrikeSpace.P[RightGrip];
                    const Point Axis=(StrikeSpace.P[LeftGrip]-Hinge).GetSafeNormal(1.e-6f,Point::RightVector);
                    const Point Center=Rig.IsHuman()?StrikeSpace.P[Anchor]:Point::ZeroVector;
                    Choice=Deck.Pair(Center,Axis,Hinge,Hand,Bell,Rig.IsOctopus(),FloorUp);
                    if(Choice.Cost>145.f)
                    {
                        const auto Fold=FoldLine(StrikeSpace);
                        auto Curl=[&](float Amount)
                        {
                            Point P=Hand;
                            Quat Q=Bell;
                            Fold.Apply(Amount,P,Q,[](int,int,Quat){});
                            auto Trial=Deck.Pair(Center,Axis,Hinge,P,Q,Rig.IsOctopus(),FloorUp);
                            Trial.Cost+=FMath::Square(Amount*(Rig.IsHuman()?14.f:12.f));
                            if(Trial.Cost<Choice.Cost)
                            {
                                Choice=Trial;
                                Bend=Amount;
                            }
                        };
                        const float Limit=Rig.IsHuman()?1.07f:1.67f;
                        for(float W:{-.82f,-.39f,.23f,.49f,.76f,1.f})Curl(W*Limit);
                        const float Best=Bend;
                        Curl(Best-.096f*Limit);
                        Curl(Best+.096f*Limit);
                    }
                }
                const float Score=Choice.Cost+FMath::Square(136.f*(Moment-.384f));
                if(Score<BestCost)
                {
                    BestCost=Score;
                    HammerAim=Choice.Seat.Turn;
                    HammerLift=Choice.Lift;
                    HammerFold=Bend;
                    HammerContact=Moment;
                    HammerThrow=Choice.Seat.Slide;
                    if(Saddle)HammerSet=(HammerAim*Bell).GetNormalized();
                    else
                    {
                        // Solve at the photographed contact, never from
                        // the backswing. Near vertical the shortest turn
                        // could otherwise change sign from frame to frame.
                        const Point PivotAt=StrikeSpace.P[RightGrip];
                        const Point Axis=(StrikeSpace.P[LeftGrip]-PivotAt).GetSafeNormal(1.e-6f,Point::RightVector);
                        const Point Center=Rig.IsHuman()?StrikeSpace.P[Anchor]:Point::ZeroVector;
                        Point AtHand=Hand;
                        Quat Orientation=Bell;
                        const auto Line=FoldLine(StrikeSpace);
                        Line.Apply(HammerFold,AtHand,Orientation,[](int,int,Quat){});
                        const Quat CurlUp(Axis,HammerLift);
                        AtHand=PivotAt+CurlUp.RotateVector(AtHand-PivotAt);
                        AtHand=Center+HammerAim.RotateVector(AtHand-Center);
                        Orientation=(HammerAim*CurlUp*Orientation).GetNormalized();
                        const auto Locked=Deck.Decide(Rig.IsOctopus(),AtHand,Orientation);
                        HammerEnd=Locked.Hand;
                        // The mantle moves between support contacts. A
                        // relative pitch there would get counted a second
                        // time by the telescoping shaft. Remember the
                        // bell orientation at the planned impact instead.
                        HammerSet=Locked.Turn;
                        HammerOrientation=Orientation;
                        HammerReach=Locked.Travel;
                    }
                }
            }
        }
        if(Contact && Phase>.155f && D.Stroke!=HammerStroke)
        {
            // Predict contact on the actual body over this frame's gait.
            // Hold the piston through the blow. Do not chase the plane
            // every frame on either side, which would flatten the arc.
            const auto AtBlow=Pitch(PitchGoal);
            float WrapCost=BIG_NUMBER;
            auto Need=[&](float T,float* FloorAtHit=nullptr,bool Place=false,bool Refine=false)
            {
                Motion.Takes[Take].Sample(T,ImpactFrame);
                ImpactBody=Out;
                if(Rig.IsHuman())ImpactBody.Root+=ImpactFrame.Root-HammerFrame.Root;
                for(int I=0;I<Motion.Mask.Num();++I)
                {
                    const auto& Link=Motion.Mask[I];
                    auto& R=ImpactBody.Rotations[Link.Bone];
                    R=NightMotion::Turn(R,ImpactFrame.Rotations[I],Link.Drive);
                }
                StrikeSpace.From(Rig,ImpactBody);
                auto Q=StrikeSpace.Q[Anchor];
                if(Rig.IsHuman())Q=AtBlow*Q;
                const Point Hand=StrikeSpace.P[Anchor]+Q.RotateVector(ImpactFrame.Prop);
                if(!Rig.IsHuman() && !Rig.IsOctopus())Q=Pitch(Shift)*Q;
                const auto Center=Rig.IsHuman()?StrikeSpace.P[Anchor]:Point::ZeroVector;
                const Point Pivot=Center+SeatTurn.RotateVector(Hand-Center);
                const Quat Striker=(ToolTurn*Q*ImpactFrame.PropRotation).GetNormalized();
                const float Extension=Seat(Pivot,Striker,ImpactFrame.PropScale);
                if(FloorAtHit)
                {
                    const Point Up=Striker.UnrotateVector(Point::UpVector);
                    const float Edge=20.8f*FMath::Abs(Up.X)+12.25f*FMath::Sqrt(Up.Y*Up.Y+Up.Z*Up.Z);
                    *FloorAtHit=Hand.Z+ImpactFrame.PropScale*((65.f+FMath::Max(-14.f,Extension))*Up.Z-Edge);
                }
                if(Place && D.ToolPoint.IsSet())
                {
                    if(Rig.IsOctopus() && Arms[0].IsBound && Arms[1].IsBound)
                    {
                        const auto AimA=SeatTurn.RotateVector(StrikeSpace.P[Arms[0].Links[0]]);
                        const auto AimB=SeatTurn.RotateVector(StrikeSpace.P[Arms[1].Links[0]]);
                        auto Wrap=NightMalletAim::Wrap(AimA,AimB,Pivot,Striker,ImpactFrame.PropScale,
                            D.ToolPoint.GetValue(),D.ToolNormal,D.Airborne);
                        // A short reach may require the shaft to point
                        // back towards the mantle. Curl both load-bearing
                        // arms at matching points and re-fit the same
                        // recorded instant. Do this once per strike.
                        HammerFold=0.f;
                        if(Refine && Wrap.Cost>160.f)
                        {
                            auto Bend=FoldLine(StrikeSpace);
                            for(int I=0;I<Bend.Count;++I)
                            {
                                auto& Bar=Bend.Bars[I];
                                Bar.Origin=SeatTurn.RotateVector(Bar.Origin);
                                Bar.Axis=SeatTurn.RotateVector(Bar.Axis);
                                Bar.Weight=.21f*Bar.Axis.Y;
                            }
                            auto TestBend=[&](float Candidate)
                            {
                                Point Shifted=Pivot;
                                Quat Facing=Striker;
                                Bend.Apply(Candidate,Shifted,Facing,[](int,int,Quat){});
                                auto Test=NightMalletAim::Wrap(AimA,AimB,Shifted,Facing,ImpactFrame.PropScale,
                                    D.ToolPoint.GetValue(),D.ToolNormal,D.Airborne);
                                Test.Cost+=FMath::Square(11.f*Candidate);
                                if(Test.Cost<Wrap.Cost)
                                {
                                    Wrap=Test;
                                    HammerFold=Candidate;
                                }
                            };
                            for(float Angle:{-.45f,.45f,-.95f,.95f,-1.38f,1.38f})TestBend(Angle);
                            const float Best=HammerFold;
                            TestBend(Best-.18f);
                            TestBend(Best+.18f);
                        }
                        if(Wrap.Cost<BIG_NUMBER)
                        {
                            HammerAim=Wrap.Seat.Turn;
                            WrapCost=Wrap.Cost;
                            HammerLift=Wrap.Lift;
                            return Wrap.Seat.Slide;
                        }
                    }
                    const auto Result=NightMalletAim::Place(Saddle?Pivot:Center,Pivot,Striker,ImpactFrame.PropScale,
                        D.ToolPoint.GetValue(),D.ToolNormal,Saddle,Rig.IsOctopus(),Extension,D.Airborne);
                    HammerAim=Result.Turn;
                    if(Rig.IsHuman() && Arms[0].IsBound && Arms[1].IsBound)
                    {
                        // Use the filmed impact as a reach preview. During
                        // load the hands should already be travelling to
                        // the grip they will use, not chasing the high bell
                        // on every frame of a fast downswing.
                        const auto Wrists=.5f*(StrikeSpace.P[Arms[0].Wrist]+StrikeSpace.P[Arms[1].Wrist]);
                        const Point Held=Center+(HammerAim*SeatTurn*AtBlow).RotateVector(Wrists-Center);
                        const Point End=Center+HammerAim.RotateVector(Pivot-Center+
                                Striker.GetAxisZ()*((65.f+Result.Slide)*ImpactFrame.PropScale));
                        const Point Normal=D.ToolNormal;
                        const Point From=Point::VectorPlaneProject(End-Held,Normal);
                        const Point To=Point::VectorPlaneProject(D.ToolPoint.GetValue()-Held,Normal);
                        const float Direction=FMath::Atan2(Normal|(From^To),From|To);
                        const float Cramped=1.f-Ease(60.f,127.f,D.ToolDepth);
                        // With a wall on the lead shoulder a full inward roll
                        // brings the metal back through the brow. Reserve the
                        // inside of that arc for the head and collar.
                        const float ReachTurn=1.f-.55f*Ease(.025f,.41f,Normal.Y);
                        WallTwist=FMath::Clamp(Direction,-1.04f,1.04f)*.91f*Cramped*ReachTurn*
                            Ease(10.f,34.f,From.Size())*Ease(5.f,18.f,To.Size());
                        WallPlan=To-Quat(Normal,WallTwist).RotateVector(From);
                        const Quat Facing=HammerAim*Striker;
                        const float BelowDeck=D.Airborne?0.f:FMath::Min(0.f,End.Z-4.f-ImpactFrame.PropScale*
                            NightMalletAim::Support(Facing.UnrotateVector(Point::UpVector)));
                        const float Face=NightMalletAim::Support(Facing.UnrotateVector(Normal));
                        const float Short=D.ToolDepth-(End|Normal)-ImpactFrame.PropScale*Face;
                        WrapCost=WallPlan.SizeSquared()+FMath::Square(4.f*Short)+FMath::Square(10.f*BelowDeck)+
                            FMath::Square(20.f*HammerAim.GetAngle())+FMath::Square(.068f*Result.Slide);
                    }
                    if(Saddle)HammerArc.Aim(D.ToolNormal,(HammerAim*Striker).GetNormalized(),
                        (D.ToolDepth-(Pivot|D.ToolNormal))/FMath::Max(.28f,ImpactFrame.PropScale));
                    return Result.Slide;
                }
                return Extension;
            };
            // Find the deepest point of the descent. On an animal that
            // plants its paws and dips its shoulder, or a long coil, the
            // shaft can still be advancing after the speed peak. Solve the
            // actual turning point once and keep it for the entire swing.
            HammerStroke=D.Stroke;
            HammerDepth=D.ToolDepth;
            HammerArc.Weight=WallTwist=0.f;
            WallPlan=Point::ZeroVector;
            HammerContact=Event;
            float Requested=Need(Event);
            for(int K=21;K<=34;++K)
            {
                const float T=K/60.f;
                const float Value=Need(T);
                if(Value<Requested){Requested=Value;HammerContact=T;}
            }
            float GroundGap=1000.f;
            Need(HammerContact,&GroundGap);
            float FollowGap=1000.f;
            Need(HammerContact+.04f,&FollowGap);
            const bool Low=FMath::Min(GroundGap,FollowGap)<12.f && !D.Airborne;
            HammerRebound=Requested<-4.5f || Low;
            if(HammerRebound)
            {
                // Stop at the first point the bell can touch. A rebound
                // follows the recorded wind-up backwards, with the prop
                // and both grip chains still on the exact same sample.
                float Lo=.238f,Hi=HammerContact;
                for(int K=0;K<9;++K)
                {
                    const float Mid=(Lo+Hi)*.5f;
                    const float TravelAt=Need(Mid,&GroundGap);
                    if(TravelAt>-2.f && (D.Airborne || GroundGap>15.f))Lo=Mid;
                    else Hi=Mid;
                }
                HammerContact=Lo;
                Requested=Need(Lo);
            }
            HammerAim=Quat::Identity;
            HammerLift=HammerFold=0.f;
            if(D.ToolPoint.IsSet())
            {
                if(Rig.IsOctopus() && Arms[0].IsBound && Arms[1].IsBound)
                {
                    // A soft shoulder can reach a high or low target at
                    // different times in the same recording. Select a pose
                    // on the downswing, then play it at the actual impact.
                    const float Preferred=HammerContact;
                    auto Cost=[&](float T)
                    {
                        WrapCost=BIG_NUMBER;
                        Need(T,nullptr,true);
                        return WrapCost+FMath::Square(127.f*(T-Preferred))+
                            FMath::Square(160.f*FMath::Max(0.f,T-Event));
                    };
                    float Best=Cost(HammerContact);
                    for(int I=18;I<=26;++I)
                    {
                        const float T=I/60.f;
                        const float Score=Cost(T);
                        if(Score<Best){HammerContact=T;Best=Score;}
                    }
                }
                else if(Rig.IsHuman() && Arms[0].IsBound && Arms[1].IsBound &&
                        (D.AimPitch>=-6.f || D.ToolDepth>=104.f) &&
                        (D.ToolDepth>=55.f || (D.ToolDepth>=28.f && Rig.Dimensions.Z<167.f)))
                {
                    // The first point on the uncorrected downswing can
                    // put the head high above a low sight. Compare later
                    // moments of that same strike before rotating the arms.
                    const float Preferred=HammerContact;
                    auto Cost=[&](float T)
                    {
                        Need(T,nullptr,true);
                        return WrapCost+FMath::Square(146.f*(T-Preferred))+
                            FMath::Square(220.f*FMath::Max(0.f,T-Event));
                    };
                    float Best=Cost(Preferred);
                    if(Best>160.f)
                    {
                        for(int I=18;I<=30;++I)
                        {
                            const float T=I/60.f;
                            const float Score=Cost(T);
                            if(Score<Best){Best=Score;HammerContact=T;}
                        }
                    }
                }
                Requested=Need(HammerContact,nullptr,true,true);
            }
            HammerThrow=FMath::Clamp(Requested,-14.f,288.f);
            if(Rig.IsOctopus() && D.ToolPoint.IsSet())HammerRebound=true;
        }
        if((Contact || DownStroke) && HammerStroke==D.Stroke)
        {
            if(HammerRebound)
            {
                // Reach zero velocity against the wall, remain seated over
                // the damage frame, then unload without skating down to
                // the floor. Keep a continuous clock across the wind-up.
                const float Push=DownStroke?.127f:.169f,Touch=Event-.009f;
                const float Pull=FMath::Clamp((Phase-Push)/(Touch-Push),0.f,1.f);
                const float Arrive=Pull+Pull*Pull*(1.f-Pull);
                if(DownStroke && Phase>=Push)
                {
                    // Slow the recorded turn of the wrists approaching a
                    // horizontal surface. A glancing blow needs a longer
                    // recovery arc than a board at chest height.
                    const float Back=Ease(Event+.045f,.997f,Phase);
                    const float Descent=Pull+.965f*Pull*Pull*(1.f-Pull);
                    At=Phase<Event?FMath::Lerp(Push,HammerContact,Descent):HammerContact*(1.f-Back);
                }
                else if(Rig.IsOctopus() && Phase>=Push)
                {
                    // A tentacle clamp can have a long lever. Recover
                    // along the loaded arc instead of letting the tips
                    // drop through a second, unplanned low swing.
                    const float Go=Ease(Push,.426f,Phase);
                    const float Back=Ease(.484f,.993f,Phase);
                    At=Phase<Event?FMath::Lerp(Push,HammerContact,Go):HammerContact*(1.f-Back);
                }
                else if(Phase>=Push)At=Phase<Event?FMath::Lerp(Push,HammerContact,Arrive)
                     :HammerContact*(1.f-Ease(Event+.034f,.965f,Phase));
            }
            else
            {
                // Ease the fastest part of long swings into the earlier
                // approach without changing the impact or the recovery.
                if(Rig.IsHuman() && Phase<Event)
                {
                    // Grazing rays can reach almost twice as far along
                    // the swing as the perpendicular distance to the panel.
                    const float Run=D.ToolPoint.IsSet()?D.ToolPoint.GetValue().Size2D():HammerDepth;
                    const float Far=Ease(72.f,142.f,Run);
                    At+=.027f*Far*Ease(.145f,.290f,Phase)*(1.f-Ease(.29f,.423f,Phase));
                }
                const float ReachPhase=At;
                At+=(HammerContact-Event)*Ease(.185f,Event,ReachPhase)*(1.f-Ease(Event,.734f,Phase));
                // Keep a little motion in the held pose. Even a 24 fps
                // display must show the touch before the shaft releases.
                // Bring the filmed wrists into contact over several source
                // samples. A late clamp compresses the fastest elbow bend
                // into the last two display frames on a high refresh screen.
                const float Rest=Ease(Rig.IsHuman()?.336f:.401f,.434f,ReachPhase)*(1.f-Ease(.477f,.641f,Phase));
                At=FMath::Lerp(At,HammerContact,.92f*Rest);
            }
            const float LowGuide=Ease(.133f,.414f,Phase)*(1.f-Ease(.486f,.792f,Phase));
            Piston=DownStroke?LowGuide*HammerThrow:Pressure*FMath::Clamp(HammerThrow+(D.ToolDepth-HammerDepth)/FMath::Max(.45f,HammerFrame.PropScale),-14.f,288.f);
        }
        Motion.Takes[Take].Sample(At,HammerFrame);
        // Retain the original stride, feet, floor normals and blink timer.
        // Grip chains run at full influence even during carry. Their common
        // parent is also the reference frame for the rigid shaft.
        for(int I=0;I<Motion.Mask.Num();++I)
        {
            const auto& Link=Motion.Mask[I];
            const float Amount=ToolWeight*FMath::Lerp(Link.Carry,Link.Drive,Drive);
            auto& R=Out.Rotations[Link.Bone];
            R=NightMotion::Turn(R,HammerFrame.Rotations[I],Amount);
        }
        if(Rig.IsHuman())
        {
            // Recent clips contain opposing thumb and finger poses solved
            // against this exact shaft. Older films need the fallback grip.
            for(const auto& A:Arms)
                for(int I=0;I<A.Digits.Num();++I)
                {
                    const int J=A.Digits[I];
                    if(J<0 || !A.FingerHold[0].IsValidIndex(I))continue;
                    if(Motion.Mask.ContainsByPredicate([J](const FNightSwing::FLink& Part){return Part.Bone==J;}))continue;
                    Out.Rotations[J]=NightMotion::Turn(Out.Rotations[J],A.FingerHold[0][I],ToolWeight);
                }
        }
        Body.From(Rig,Out);
        // Applying the same rotation to the chest and the tool keeps both
        // hands on the handle even when aiming up at a lintel.
        if(Rig.IsHuman() && FMath::Abs(Shift)>.01f)
        {
            const FQuat4f Elevation=Pitch(Shift*ToolWeight);
            Body.PointJoint(Rig,Anchor,(Elevation*Body.Q[Anchor]).GetNormalized(),Out);
        }
        FQuat4f Grip=Body.Q[Anchor];
        const FVector3f Goal=Body.P[Anchor]+Grip.RotateVector(HammerFrame.Prop);
        if(!Rig.IsHuman() && !Rig.IsOctopus())Grip=Pitch(Shift)*Grip;
        const auto TurnTo=(Grip*HammerFrame.PropRotation).GetNormalized();
        Out.Prop=FMath::Lerp(Out.Prop,Goal,ToolWeight);
        Out.PropRotation=NightMotion::Turn(Out.PropRotation,TurnTo,ToolWeight);
        Out.PropScale=FMath::Lerp(Out.PropScale,HammerFrame.PropScale,ToolWeight);
#if !UE_BUILD_SHIPPING
        // Compare the fitted palm frames, not the elbow endpoints. A
        // centre that stays put can still let the fingers peel off when
        // the wrist twists. Also check an offset on each local axis.
        static const bool WatchGrip=FParse::Param(FCommandLine::Get(),TEXT("NightHammers"));
        const bool GripCheck=WatchGrip && !Saddle && ToolWeight>.98f && Arms[0].IsBound && Arms[1].IsBound;
        Point BeforeGrip[16];
        // A probe must never rebuild Body mid-solve. Reconstructing its
        // quaternion chain here rounded the wrists before contact planning
        // and made one tested arc differ from its rendered counterpart.
        FRigSpace Observed;
        auto GripFrame=[&](bool Reference)
        {
            Observed.From(Rig,Out);
            int I=0;
            for(const auto& Arm:Arms)for(int J:{Rig.IsHuman()?Arm.Wrist:Arm.Links[7],Rig.IsHuman()?Arm.Palm:Arm.Links[8]})
            {
                for(Point P:{Point::ZeroVector,Point::ForwardVector*6.f,Point::RightVector*6.f,Point::UpVector*6.f})
                {
                    const Point Seat=Out.PropRotation.UnrotateVector(Observed.P[J]+Observed.Q[J].RotateVector(P)-Out.Prop);
                    if(Reference)BeforeGrip[I]=Seat;
                    else HammerSlip=FMath::Max(HammerSlip,(BeforeGrip[I]-Seat).Size());
                    ++I;
                }
            }
        };
        if(GripCheck)GripFrame(true);
#endif
        if(FMath::Abs(HammerGuard)>.001f || Guided!=0.f)
        {
            const auto Center=Rig.IsHuman()?Body.P[Anchor]:Point::ZeroVector;
            if(Rig.IsHuman())
            {
                Body.PointJoint(Rig,Anchor,(Stance*Body.Q[Anchor]).GetNormalized(),Out);
                if(Head>=0 && Head!=Anchor)
                    Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(Quat::Identity,Stance.Inverse(),.46f)).GetNormalized();
            }
            else
            {
                Out.Root=Stance.RotateVector(Out.Root);
                Out.Rotations[0]=(Stance*Out.Rotations[0]).GetNormalized();
            }
            Out.Prop=Center+Stance.RotateVector(Out.Prop-Center);
            Out.PropRotation=(Quat(Point::UpVector,ReadyGuard+Guided)*Out.PropRotation).GetNormalized();
        }
        if(Contact && HammerStroke==D.Stroke && D.ToolPoint.IsSet())
        {
            // Ease the filmed descent onto the aimed panel. The head of the
            // tool, its base and the grip share the same correction. Saddle
            // pivots swivel freely while their mounting point stays fixed.
            const float Blend=Ease(.164f,.408f,Phase)*(1.f-Ease(.486f,.806f,Phase))*ToolWeight;
            if(Rig.IsOctopus() && FMath::Abs(HammerFold)*Blend>.0001f)
            {
                Body.From(Rig,Out);
                const auto Fold=FoldLine(Body);
                Fold.Apply(HammerFold*Blend,Out.Prop,Out.PropRotation,[&](int A,int B,Quat Q)
                {
                    for(int Node:{A,B})Body.PointJoint(Rig,Node,(Q*Body.Q[Node]).GetNormalized(),Out);
                });
            }
            if(Rig.IsOctopus() && FMath::Abs(HammerLift)*Blend>.0001f)
            {
                // Pitch about the line shared by the two tentacle bases.
                // Every point farther down each chain follows one rigid arc.
                Body.From(Rig,Out);
                const int LeftBase=Arms[0].Links[0],RightBase=Arms[1].Links[0];
                const auto P=Body.P[LeftBase];
                const auto Axis=(Body.P[RightBase]-P).GetSafeNormal(1.e-5f,Point::RightVector);
                const Quat RollUp(Axis,HammerLift*Blend);
                for(int Node:{LeftBase,RightBase})
                    Body.PointJoint(Rig,Node,(RollUp*Body.Q[Node]).GetNormalized(),Out);
                Out.Prop=P+RollUp.RotateVector(Out.Prop-P);
                Out.PropRotation=(RollUp*Out.PropRotation).GetNormalized();
            }
            const auto Correction=NightMotion::Turn(Quat::Identity,HammerAim,Blend);
            const auto Pivot=Saddle?Out.Prop:Rig.IsHuman()?Body.P[Anchor]:Point::ZeroVector;
            if(Rig.IsHuman())
            {
                Body.PointJoint(Rig,Anchor,(Correction*Body.Q[Anchor]).GetNormalized(),Out);
                if(Head>=0 && Head!=Anchor)
                    Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(Quat::Identity,Correction.Inverse(),.54f)).GetNormalized();
            }
            else if(!Saddle)
            {
                Out.Root=Correction.RotateVector(Out.Root);
                Out.Rotations[0]=(Correction*Out.Rotations[0]).GetNormalized();
            }
            Out.Prop=Pivot+Correction.RotateVector(Out.Prop-Pivot);
            Out.PropRotation=(Correction*Out.PropRotation).GetNormalized();
        }
        if(Contact && D.ToolDepth<117.f && !Rig.IsOctopus())
        {
            // In a tight corner the film may reach the wall before the bell
            // gets above the shoulder. Load the hinge on the backswing and
            // let it kick back after contact. The filmed contact, trigger and
            // both hand positions share the same pivot throughout the turn.
            const float DrawBack=Ease(.015f,.217f,Phase)*(1.f-Ease(.222f,.419f,Phase));
            const float Kick=Ease(.486f,.661f,Phase)*(1.f-Ease(.661f,.972f,Phase));
            const float Tight=1.f-Ease(49.f,117.f,D.ToolDepth);
            const Point Normal=Point(D.ToolNormal.X,D.ToolNormal.Y,0.f).GetSafeNormal();
            const Point Hinge=Normal^Point::UpVector;
            const bool Mounted=!Rig.IsHuman();
            const Point Pivot=Mounted?Out.Prop:Body.P[Anchor];
            const float Rise=(Out.Prop-Pivot).Z+Out.PropRotation.GetAxisZ().Z*65.f*Out.PropScale;
            const float Limit=Mounted?.53f:.206f;
            const float Pull=Limit*Tight*ToolWeight*(DrawBack+.61f*Kick)*Ease(7.f,34.f,Rise);
            if(Pull>.0001f)
            {
                // A small outward cant keeps the head visible from behind.
                const float Cant=Mounted?-.28f*FMath::Clamp((Out.Prop|(Point::UpVector^Normal))/18.f,-1.f,1.f):0.f;
                const auto Wind=Quat((Hinge+Normal*Cant).GetSafeNormal(),Pull);
                if(!Mounted)
                {
                    Body.PointJoint(Rig,Anchor,(Wind*Body.Q[Anchor]).GetNormalized(),Out);
                    if(Head>=0 && Head!=Anchor)
                        Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(Quat::Identity,Wind.Inverse(),.64f)).GetNormalized();
                }
                Out.Prop=Pivot+Wind.RotateVector(Out.Prop-Pivot);
                Out.PropRotation=(Wind*Out.PropRotation).GetNormalized();
            }
        }
        if(Contact && Rig.IsOctopus() && D.ToolPoint.IsSet() && Arms[0].IsBound && Arms[1].IsBound)
        {
            const Point Mark=D.ToolPoint.GetValue();
            const float Reach=Ease(79.f,122.f,D.ToolDepth)*Ease(145.f,182.f,Mark.Z)*
                    Ease(.84f,.968f,D.ToolNormal.X);
            const float Follow=Reach*ToolWeight*Ease(.271f,.422f,Phase)*(1.f-Ease(.482f,.601f,Phase));
            if(Follow>.0001f)
            {
                Body.From(Rig,Out);
                const int L=Arms[0].Links[0],R=Arms[1].Links[0];
                const Point BaseAt=.5f*(Body.P[L]+Body.P[R]);
                const Point Axis=(Body.P[R]-Body.P[L]).GetSafeNormal(1.e-6f,Point::RightVector);
                const float Angle=NightMalletAim::FollowHigh(BaseAt,Axis,Out.Prop,Out.PropRotation,
                    Out.PropScale,D.ToolNormal,Mark);
                const Quat Adjust(Axis,Angle*Follow);
                for(int Link:{L,R})Body.PointJoint(Rig,Link,(Adjust*Body.Q[Link]).GetNormalized(),Out);
                Out.Prop=BaseAt+Adjust.RotateVector(Out.Prop-BaseAt);
                Out.PropRotation=(Adjust*Out.PropRotation).GetNormalized();
            }
        }
        if(Saddle && Contact && D.Stroke==HammerStroke && D.ToolPoint.IsSet())
            Out.PropRotation=HammerArc.Carry(Out.PropRotation,Phase,ToolWeight);
        if(Against)
        {
            // At this point in the recorded swing the bell can be travelling
            // backwards, especially in a tight stairwell. Use the signed
            // direction of the shaft, with a separate fix for grazing angles.
            const Point N=Out.PropRotation.UnrotateVector(D.ToolNormal);
            const float Reach=20.8f*FMath::Abs(N.X)+12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z);
            const float Left=D.ToolDepth-(Out.Prop|D.ToolNormal)-Out.PropScale*((65.f+Piston)*N.Z+Reach);
            const float Along=N.Z*Out.PropScale;
            // When the saddle strikes at a grazing angle the lever has
            // almost no travel along the normal. A sub-centimetre change
            // in the gap must not pull the entire shaft into its sleeve.
            // Taper the slide into the swivel correction below.
            if(Left<0.f && Along>.015f)
            {
                const float Slide=FMath::Max(-14.f,Piston+Left/Along);
                const float SeatWeight=Saddle?Ease(.12f,.48f,Along):Rig.IsOctopus()?Ease(.015f,.21f,Along):1.f;
                Piston=FMath::Lerp(Piston,Slide,SeatWeight);
            }
            else if(Left<0.f && Along<-.08f)
                Piston=FMath::Min(FMath::Max(8.f,Piston),Piston+Left/Along);
            else if(Left>0.f && Along>.12f && Contact && Left<24.f)
            {
                const float SeatTime=Ease(.366f,.422f,Phase)*(1.f-Ease(.482f,.542f,Phase));
                const float Fine=FMath::Min(17.f,Left/Along)*(1.f-Ease(16.f,24.f,Left));
                Piston=FMath::Min(288.f,Piston+SeatTime*Fine);
            }
        }
        if(DownStroke && ToolWeight>.98f)
        {
            const NightMalletAim::FDeck Deck{D.ToolPoint.GetValue(),D.ToolNormal,Out.PropScale};
            const float Blend=HammerStroke==D.Stroke?Ease(.135f,.411f,Phase)*(1.f-Ease(.486f,.837f,Phase)):0.f;
            Quat Bent[2]={Quat::Identity,Quat::Identity};
            if(!Saddle && Rig.IsHuman())
                for(int K=0;K<2;++K)Bent[K]=Out.Rotations[Arms[K].Elbow];
            auto PitchPair=[&](float Angle)
            {
                if(FMath::Abs(Angle)<.00001f)return;
                Body.From(Rig,Out);
                const Point Hinge=Body.P[RightGrip];
                const Point Axis=(Body.P[LeftGrip]-Hinge).GetSafeNormal(1.e-6f,Point::RightVector);
                const Quat Adjust(Axis,Angle);
                for(int Link:{RightGrip,LeftGrip})Body.PointJoint(Rig,Link,(Adjust*Body.Q[Link]).GetNormalized(),Out);
                Out.Prop=Hinge+Adjust.RotateVector(Out.Prop-Hinge);
                Out.PropRotation=(Adjust*Out.PropRotation).GetNormalized();
            };
            if(Blend>0.f)
            {
                const Quat Adjust=NightMotion::Turn(Quat::Identity,HammerAim,Blend);
                if(!Saddle)
                {
                    if(FMath::Abs(HammerFold)*Blend>.0001f)
                    {
                        Body.From(Rig,Out);
                        const auto Fold=FoldLine(Body);
                        Fold.Apply(HammerFold*Blend,Out.Prop,Out.PropRotation,[&](int A,int B,Quat Q)
                        {
                            for(int Node:{A,B})Body.PointJoint(Rig,Node,(Q*Body.Q[Node]).GetNormalized(),Out);
                        });
                    }
                    PitchPair(HammerLift*Blend);
                    const Point Pivot=Rig.IsHuman()?Body.P[Anchor]:Point::ZeroVector;
                    if(Rig.IsHuman())
                    {
                        Body.PointJoint(Rig,Anchor,(Adjust*Body.Q[Anchor]).GetNormalized(),Out);
                        if(Head>=0 && Head!=Anchor)
                            Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(Quat::Identity,Adjust.Inverse(),.54f)).GetNormalized();
                    }
                    else
                    {
                        Out.Root=Adjust.RotateVector(Out.Root);
                        Out.Rotations[0]=(Adjust*Out.Rotations[0]).GetNormalized();
                    }
                    Out.Prop=Pivot+Adjust.RotateVector(Out.Prop-Pivot);
                }
                Out.PropRotation=(Adjust*Out.PropRotation).GetNormalized();
            }
            const float VisibleStep=SupportStep;
            // Seat the load-bearing strands before aiming the last few
            // centimetres. Otherwise a late mantle correction drives the
            // bell through the floor or lifts it away again.
            if(SupportStep>=0.f)
            {
                SupportBody(Rig,D,Out,SupportStep);
                SupportStep=-1.f;
            }
            // A planted step, moving saddle or bobbing mantle can change
            // height between wind-up and contact. Absorb the last few cm
            // on the guide first. Keep the bell out of the surface during
            // recovery too, with no extra movement or damage to the player.
            if(Saddle && HammerStroke==D.Stroke)
            {
                const float TakeUp=Ease(.161f,.424f,Phase)*(1.f-Ease(.486f,.805f,Phase));
                if(TakeUp>0.f)
                {
                    // Carry the mount's correction through the approach.
                    // Chasing the sight with the live shaft at the top
                    // of the arc would erase the photographed wind-up.
                    const float Locked=Ease(.363f,.427f,Phase)*(1.f-Ease(.482f,.608f,Phase));
                    const Quat Reference=NightMotion::Turn(HammerSet,Out.PropRotation,Locked);
                    Deck.Cradle(Out.Prop,Out.PropRotation,Piston,TakeUp,Reference);
                    // Stay compact while the head crosses the shoulders.
                    // Pay out the remaining length on the way down.
                    if(Piston>0.f)
                        Piston*=Ease(.284f,.414f,Phase)*(1.f-Ease(.485f,.648f,Phase));
                }
            }
            const float Latch=Ease(.368f,.424f,Phase)*(1.f-Ease(.487f,.564f,Phase));
            const float Space=Deck.Space(Out.Prop,Out.PropRotation,Piston);
            const float AimGap=FMath::Max(0.f,Space)*(1.f-Latch);
            const float Rate=(Out.PropRotation.GetAxisZ()|D.ToolNormal)*Out.PropScale;
            if(Rate>.075f && (Space<0.f || (Latch>0.f && (Saddle || Space<27.f))))
                Piston=FMath::Clamp(Piston+FMath::Min(Saddle?15.f:24.f,(Space-AimGap)/Rate),-14.f,288.f);
            const float Left=Deck.Space(Out.Prop,Out.PropRotation,Piston)-AimGap;
            if(Left<-.002f || (Left>.002f && Latch>0.f && (Saddle || Left<24.f)))
            {
                Point Hinge=Out.Prop;
                Point Axis=(Out.PropRotation.GetAxisZ()^D.ToolNormal).GetSafeNormal(1.e-6f,Point::RightVector);
                if(!Saddle)
                {
                    Body.From(Rig,Out);
                    Hinge=Body.P[RightGrip];
                    Axis=(Body.P[LeftGrip]-Hinge).GetSafeNormal(1.e-6f,Point::RightVector);
                }
                auto Gap=[&](float Angle)
                {
                    const Quat TurnBy(Axis,Angle);
                    const Point GripAt=Hinge+TurnBy.RotateVector(Out.Prop-Hinge);
                    return Deck.Space(GripAt,TurnBy*Out.PropRotation,Piston)-AimGap;
                };
                float Sense=(Gap(.015f)-Gap(-.015f))*Left<0.f?1.f:-1.f;
                if(Left<0.f && !Saddle && Rig.IsHuman())
                {
                    // Lift forward on recovery even if a projected corner
                    // of the bell is momentarily closer on the other side.
                    Sense=Axis.Y<=0.f?1.f:-1.f;
                }
                float Lo=0.f,Hi=0.f;
                const float Limit=Left<0.f?1.87f:Saddle?.64f:.21f;
                // Locate the first contact. At grazing incidence the root
                // may be followed by another crossing before the limit.
                for(int K=1;K<=18;++K)
                {
                    const float SampleAngle=Limit*K/18.f;
                    if(Gap(SampleAngle*Sense)*Left<=0.f){Hi=SampleAngle;break;}
                }
                for(int K=0;K<14;++K)
                {
                    const float Mid=(Lo+Hi)*.5f;
                    if(Gap(Mid*Sense)*Left>0.f)Lo=Mid;
                    else Hi=Mid;
                }
                if(Saddle)Out.PropRotation=(Quat(Axis,Hi*Sense)*Out.PropRotation).GetNormalized();
                else PitchPair(Hi*Sense);
            }
            const float Close=Ease(.133f,.409f,Phase)*(1.f-Ease(.48f,.806f,Phase));
            if(!Saddle && Close>0.f && HammerStroke==D.Stroke)
            {
                using FDeck=NightMalletAim::FDeck;
                Body.From(Rig,Out);
                FDeck::FGrip Pins[2];
                FDeck::FFit SeatFit;
                for(int K=0;K<2;++K)
                {
                    const auto& Arm=Arms[K];
                    const int PivotAt=Rig.IsHuman()?Arm.Shoulder:Arm.Links[0];
                    const int Joint=Rig.IsHuman()?Arm.Wrist:Arm.Links[7];
                    const Point Middle=Body.P[Rig.IsHuman()?Arm.Elbow:Arm.Links[3]];
                    const float Upper=(Middle-Body.P[PivotAt]).Size();
                    const float Lower=(Body.P[Joint]-Middle).Size();
                    const float Span=(Body.P[PivotAt]-Body.P[Joint]).Size();
                    const float Minimum=FMath::Min(Span,FMath::Max(FMath::Abs(Upper-Lower)+1.f,.38f*(Upper+Lower)));
                    const float Radius=FMath::Max(Minimum,Upper+Lower-FMath::Max(.45f,.034f*(Upper+Lower)));
                    Pins[K]={Body.P[PivotAt],Body.P[Joint],Radius,Minimum};
                }
                Quat LastTurn=HammerSet;
                if(Rig.IsOctopus())
                {
                    // Carry a small difference in pitch through the hit.
                    // Don't ask the grip to follow the shortest rotation
                    // across a half-turn in the wind-up or recovery.
                    const Quat Correct=(HammerOrientation*Out.PropRotation.Inverse()).GetNormalized();
                    const float Near=Ease(.295f,.407f,Phase)*(1.f-Ease(.517f,.637f,Phase));
                    const float Aligned=Ease(.725f,.908f,FMath::Abs(Correct.W));
                    LastTurn=(HammerSet*NightMotion::Turn(Quat::Identity,Correct,Near*Aligned)).GetNormalized();
                }
                if(Deck.Settle(Pins,Rig.IsOctopus(),Out.Prop,Out.PropRotation,Piston,Close,Latch,
                               {HammerEnd,LastTurn,HammerReach},SeatFit))
                {
                    ImpactBody=Out;
                    bool Reached=true;
                    for(int K=0;K<2;++K)
                    {
                        const auto& Arm=Arms[K];
                        const Point PivotAt=Pins[K].Base;
                        const Point Before=Pins[K].Pin;
                        const Point TargetPin=SeatFit.Hand+SeatFit.Turn.RotateVector(Before-Out.Prop);
                        const Point Mid=Body.P[Rig.IsHuman()?Arm.Elbow:Arm.Links[3]];
                        Quat Above,Below;
                        if(Rig.IsHuman())
                        {
                            // A fold around the two elbows changes their
                            // apparent hinge planes. Carry the original
                            // bend with the shoulder, so a near-straight
                            // elbow keeps its filmed roll as it closes.
                            const Quat Forearm=Body.Q[Arm.Shoulder]*Bent[K];
                            const Point Lower=Forearm.RotateVector(Rig.Rest[Arm.Wrist]-Rig.Rest[Arm.Elbow]);
                            FDeck::Bend(Mid-PivotAt,Lower,TargetPin-PivotAt,Above,Below);
                            const Quat Wrist=SeatFit.Turn*Body.Q[Arm.Wrist];
                            Body.PointJoint(Rig,Arm.Shoulder,Above*Body.Q[Arm.Shoulder],Out);
                            Body.PointJoint(Rig,Arm.Elbow,Below*Forearm,Out);
                            Body.PointJoint(Rig,Arm.Wrist,Wrist,Out);
                            if(Arm.Sleeve[0]>=0 && Arm.Sleeve[1]>=0)
                            {
                                Arm.Pronation(Out);
                                for(int J:Arm.Sleeve)
                                    Out.Rotations[J]=NightMotion::Turn(ImpactBody.Rotations[J],Out.Rotations[J],Close);
                            }
                            Reached&=(Body.P[Arm.Wrist]-TargetPin).SizeSquared()<.0004f;
                        }
                        else
                        {
                            // Follow the filmed bend as the pin comes in,
                            // leaving all three wrapped links rigid.
                            const auto* Nodes=Arm.Links;
                            FDeck::Bend(Mid-PivotAt,Before-Mid,TargetPin-PivotAt,Above,Below);
                            Body.PointJoint(Rig,Nodes[0],Above*Body.Q[Nodes[0]],Out);
                            for(int I=1;I<3;++I)Body.Child(Rig,Nodes[I],Out);
                            Body.PointJoint(Rig,Nodes[3],Below*Body.Q[Nodes[3]],Out);
                            for(int I=4;I<7;++I)Body.Child(Rig,Nodes[I],Out);
                            Body.PointJoint(Rig,Nodes[7],SeatFit.Turn*Body.Q[Nodes[7]],Out);
                            Reached&=(Body.P[Nodes[7]]-TargetPin).SizeSquared()<.0004f;
                        }
                    }
                    if(Reached)
                    {
                        Out.Prop=SeatFit.Hand;
                        Out.PropRotation=(SeatFit.Turn*Out.PropRotation).GetNormalized();
                        Piston=SeatFit.Travel;
                    }
                    else Out=ImpactBody;
                }
            }
            if(Rig.IsOctopus() && D.Ground && !D.Airborne)
                SettleWrap(Rig,D,Out,VisibleStep,Phase);
        }
        if(!DownStroke && Rig.IsOctopus() && Arms[0].IsBound && Arms[1].IsBound && Phase>0.f && ToolWeight>.98f)
        {
            // The prediction was made on the wind-up pose. On a soft mantle
            // the loaded shoulders can settle a few centimetres lower on
            // the contact frame. Correct small misses around the SAME pair
            // of sockets. This leaves both tentacle wraps exactly attached.
            const float AtWall=Contact?Ease(.344f,.42f,Phase)*(1.f-Ease(.485f,.56f,Phase)):0.f;
            const Point End=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
            const float OverFloor=D.Airborne?1000.f:End.Z-Out.PropScale*
                NightMalletAim::Support(Out.PropRotation.UnrotateVector(Point::UpVector));
            const float Gap=AtWall>0.f?D.ToolDepth-(End|D.ToolNormal)-Out.PropScale*
                NightMalletAim::Support(Out.PropRotation.UnrotateVector(D.ToolNormal)):0.f;
            const float Reserve=2.5f;
            const float SeatAmount=AtWall*(1.f-Ease(15.f,29.f,Gap));
            if(OverFloor<Reserve || (Gap>.004f && SeatAmount>0.f))
            {
                Body.From(Rig,Out);
                const int L=Arms[0].Links[0],R=Arms[1].Links[0];
                const Point BaseAt=Body.P[L];
                const Point Axis=(Body.P[R]-BaseAt).GetSafeNormal(1.e-6f,Point::RightVector);
                const bool Ground=OverFloor<Reserve;
                const float Nudge=Ground?Reserve:Gap*SeatAmount;
                auto Short=[&](float Angle)
                {
                    const Quat Delta(Axis,Angle);
                    const Point NewEnd=BaseAt+Delta.RotateVector(End-BaseAt);
                    const Quat Facing=Delta*Out.PropRotation;
                    if(Ground)return Nudge-NewEnd.Z+Out.PropScale*
                        NightMalletAim::Support(Facing.UnrotateVector(Point::UpVector));
                    return D.ToolDepth-(NewEnd|D.ToolNormal)-Out.PropScale*
                        NightMalletAim::Support(Facing.UnrotateVector(D.ToolNormal))-Gap+Nudge;
                };
                const float Sense=Short(.012f)<Short(-.012f)?1.f:-1.f;
                // Near the top of a reach the hinge can begin to pull
                // away again. Keep the first solution, easing the permitted
                // rotation back down as the tool comes away from the wall.
                // When the line through the arms is nearly tangent to
                // the target, either turn can move the head by almost
                // nothing. Transfer this part of the correction to yaw.
                const float Leverage=FMath::Abs(Short(.012f)-Short(-.012f))/
                    (.024f*FMath::Max(1.f,(End-BaseAt).Size()));
                const float Cap=Ground?.53f:.227f*AtWall*Ease(.025f,.32f,Leverage);
                float Lo=0.f,Hi=0.f;
                for(int I=1;I<=8;++I)
                {
                    const float Next=Cap*(I/8.f);
                    const float Value=Short(Next*Sense);
                    if(Value>=Short(Hi*Sense))break;
                    Lo=Hi;Hi=Next;
                    if(Value<0.f)break;
                }
                for(int J=0;J<12;++J)
                {
                    const float Mid=.5f*(Lo+Hi);
                    if(Short(Mid*Sense)>0.f)Lo=Mid;
                    else Hi=Mid;
                }
                if(!D.Airborne && !Ground)
                {
                    // A glancing wall correction can rotate the head into
                    // the ground. Shorten the arc before this happens. A
                    // separate rotation about the handle would slip both
                    // tentacle sockets.
                    auto Clear=[&](float Angle)
                    {
                        const Quat Rigid(Axis,Sense*Angle);
                        const Point Center=BaseAt+Rigid.RotateVector(End-BaseAt);
                        return Center.Z-Out.PropScale*NightMalletAim::Support(
                            (Rigid*Out.PropRotation).UnrotateVector(Point::UpVector))>=1.5f;
                    };
                    if(!Clear(Lo))
                    {
                        Hi=Lo;Lo=0.f;
                        for(int I=0;I<10;++I)
                        {
                            const float Mid=(Lo+Hi)*.5f;
                            if(Clear(Mid))Lo=Mid;
                            else Hi=Mid;
                        }
                    }
                }
                const Quat Sweep(Axis,Sense*Lo);
                for(int Link:{L,R})Body.PointJoint(Rig,Link,(Sweep*Body.Q[Link]).GetNormalized(),Out);
                Out.Prop=BaseAt+Sweep.RotateVector(Out.Prop-BaseAt);
                Out.PropRotation=(Sweep*Out.PropRotation).GetNormalized();
            }
        }
        if(Contact && Rig.IsOctopus() && ToolWeight>.98f)
        {
            // The mantle keeps breathing at impact. Take up any residual
            // slack along the shaft, leaving the two grips where they are.
            const Point Normal=Out.PropRotation.UnrotateVector(D.ToolNormal);
            if(Normal.Z>.12f)
            {
                const float Missing=(D.ToolDepth-(Out.Prop|D.ToolNormal))/Out.PropScale-
                    NightMalletAim::Support(Normal)-(65.f+Piston)*Normal.Z;
                const float TakeUp=Ease(.382f,.421f,Phase)*(1.f-Ease(.481f,.565f,Phase));
                const float Reach=15.f+65.f*Ease(87.f,130.f,D.ToolDepth);
                Piston+=TakeUp*FMath::Clamp(Missing/Normal.Z,0.f,FMath::Min(Reach,288.f-Piston));
            }
        }
        if(!DownStroke && Phase>0.f && !D.Airborne)
        {
            // Retraction on the downstroke leaves space under the lower
            // striking face, including very short characters and paw rigs.
            const Point Up=Out.PropRotation.UnrotateVector(Point::UpVector);
            const float Reach=20.8f*FMath::Abs(Up.X)+12.25f*FMath::Sqrt(Up.Y*Up.Y+Up.Z*Up.Z);
            const float Stock=(Out.Prop.Z-1.f)/FMath::Max(.28f,Out.PropScale)-Reach;
            if(Up.Z<-.025f)
                Piston=FMath::Max(-14.f,FMath::Min(Piston,Stock/-Up.Z-65.f));
            if(Rig.IsHuman() && Stock+Up.Z*(65.f+Piston)<0.f)
            {
                // At minimum shaft length the tool and both hands must
                // rise together. The chest supplies the remaining lift.
                Body.From(Rig,Out);
                const Point From=Body.P[Anchor];
                const Point Arm=Out.Prop-From+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
                const Point Axis=(Arm^Point::UpVector).GetSafeNormal(1.e-6f,Point::RightVector);
                float Lo=0.f,Hi=.48f;
                for(int I=0;I<11;++I)
                {
                    const float Mid=(Lo+Hi)*.5f;
                    const Quat TestLift(Axis,Mid);
                    const Point N=(TestLift*Out.PropRotation).UnrotateVector(Point::UpVector);
                    if(From.Z+TestLift.RotateVector(Arm).Z-Out.PropScale*NightMalletAim::Support(N)<1.f)Lo=Mid;
                    else Hi=Mid;
                }
                const Quat Raise(Axis,Hi);
                Body.PointJoint(Rig,Anchor,(Raise*Body.Q[Anchor]).GetNormalized(),Out);
                Out.Prop=From+Raise.RotateVector(Out.Prop-From);
                Out.PropRotation=(Raise*Out.PropRotation).GetNormalized();
            }
            // A low grip on a soft-bodied rig can settle a few cm lower
            // over moving terrain. Pivot only the last few degrees about
            // the hand, keeping the lower face out of the floor.
            if(!Rig.IsHuman() && Stock+Up.Z*(65.f+Piston)<0.f)
            {
                const Point Dir=Out.PropRotation.GetAxisZ();
                const Point Plane=Dir^Point::UpVector;
                if(!Plane.IsNearlyZero())
                {
                    const Point Axis=Plane.GetSafeNormal();
                    const auto GripTurn=Out.PropRotation;
                    float Lo=0.f,Hi=.34f;
                    for(int I=0;I<9;++I)
                    {
                        const float Mid=(Lo+Hi)*.5f;
                        const Point N=(Quat(Axis,Mid)*GripTurn).UnrotateVector(Point::UpVector);
                        const float ClearanceZ=Out.Prop.Z-1.f+Out.PropScale*(N.Z*(65.f+Piston)-20.8f*FMath::Abs(N.X)-
                            12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z));
                        if(ClearanceZ<0)Lo=Mid;
                        else Hi=Mid;
                    }
                    Out.PropRotation=(Quat(Axis,Hi)*GripTurn).GetNormalized();
                }
            }
        }
        // A side-mounted tool can end up pointing back past its hinge
        // when striking a nearby face. Swivelling around the fighter's
        // feet then moves the head by almost nothing, or turns the whole
        // animal around. Close the final centimetres at the hinge instead.
        // On a biped allow a small adjustment of the loaded shoulder.
        if((Contact || (Saddle && Against)) && ToolWeight>.98f && !Rig.IsOctopus())
        {
            const Point Pivot=Saddle?Out.Prop:Body.P[Anchor];
            const Point Lever=Out.Prop-Pivot+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
            const float Plane=D.ToolDepth-(Pivot|D.ToolNormal);
            auto Residue=[&](Quat HingeCorrection)
            {
                const Point Inward=HingeCorrection.UnrotateVector(D.ToolNormal);
                return Plane-(Lever|Inward)-Out.PropScale*NightMalletAim::Support(Out.PropRotation.UnrotateVector(Inward));
            };
            const float Gap=Residue(Quat::Identity);
            // At full extension, trying to close a shrinking gap by
            // rotating the hinge can drag a long shaft across the panel.
            // Ease into the reachable part of the arc on either side of
            // the damage sample. Leave the rebound free of that pull.
            const float SeatWeight=Saddle?
                Ease(.385f,.425f,Phase)*(1.f-Ease(.487f,.512f,Phase)):
                Ease(.345f,.42f,Phase)*(1.f-Ease(.49f,.576f,Phase));
            const float Near=Saddle?0.f:1.f-Ease(133.f,169.f,D.ToolDepth);
            const float Cushion=Saddle?17.f:5.f+25.f*Near;
            const float Release=Saddle?30.f:10.f+39.f*Near;
            if((Saddle && Gap<-.005f) || (Gap>.005f && SeatWeight>0.f && Gap<Release))
            {
                const float Sense=Gap<0.f?-1.f:1.f;
                const Point Axis=(Lever^D.ToolNormal).GetSafeNormal(1.e-5f,Point::UpVector)*Sense;
                // On a short, fully compressed saddle strike the head
                // can cross the wall normal. The free hinge can carry
                // the bend, even when yaw about the root has no leverage.
                float Lo=0.f,Hi=Saddle?(Sense<0.f?1.69f:.43f):(.114f+Near*.34f);
                if(Sense>0.f)
                {
                    Hi=FMath::Min(Hi,FMath::Acos(FMath::Clamp(Lever.GetSafeNormal()|D.ToolNormal,-1.f,1.f)));
                    // As the shaft extends, the wall can still be beyond
                    // the entire arc. Don't spend the whole swivel in one
                    // frame trying to close a gap the hinge cannot reach.
                    Hi*=SeatWeight*(1.f-Ease(Cushion,Release,Gap));
                }
                auto Safe=[&](float TurnAngle)
                {
                    const auto HingeCorrection=Quat(Axis,TurnAngle);
                    const float FloorZ=Pivot.Z+HingeCorrection.RotateVector(Lever).Z-Out.PropScale*
                        NightMalletAim::Support((HingeCorrection*Out.PropRotation).UnrotateVector(Point::UpVector));
                    return D.Airborne || FloorZ>=1.f;
                };
                const float DesiredGap=Gap<0.f?0.f:Gap*(1.f-SeatWeight*(1.f-Ease(Cushion,Release,Gap)));
                // Leave less than a tenth of a millimetre before deciding
                // a correction of the entire body is still necessary.
                for(int I=0;I<19;++I)
                {
                    const float Mid=(Hi+Lo)*.5f;
                    if(!Safe(Mid) || (Residue(Quat(Axis,Mid))-DesiredGap)*Sense<=0.f)Hi=Mid;
                    else Lo=Mid;
                }
                const Quat HingeCorrection(Axis,Lo);
                if((Residue(HingeCorrection)-Gap)*Sense<0.f)
                {
                    if(!Saddle)
                    {
                        Body.PointJoint(Rig,Anchor,(HingeCorrection*Body.Q[Anchor]).GetNormalized(),Out);
                        if(Head>=0 && Head!=Anchor)
                            Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(Quat::Identity,HingeCorrection.Inverse(),.46f)).GetNormalized();
                        Out.Prop=Pivot+HingeCorrection.RotateVector(Out.Prop-Pivot);
                    }
                    Out.PropRotation=(HingeCorrection*Out.PropRotation).GetNormalized();
                }
            }
        }
        if(Contact && D.ToolDepth>120.f && D.ToolPoint.IsSet() && D.ToolPoint.GetValue().Z<87.f && !Rig.IsOctopus() && ToolWeight>.98f)
        {
            const float TakeUp=Ease(.372f,.424f,Phase)*(1.f-Ease(.479f,.566f,Phase));
            const Point Pivot=Saddle?Out.Prop:Body.P[Anchor];
            auto SeatAt=NightMalletAim::LowSeat(Pivot,Out.Prop,Out.PropRotation,Out.PropScale,
                Piston,D.ToolNormal,D.ToolDepth,TakeUp,D.Airborne);
            Piston=SeatAt.Slide;
            if(SeatAt.Turn.W<1.f)
            {
                if(!Saddle)
                {
                    Body.PointJoint(Rig,Anchor,(SeatAt.Turn*Body.Q[Anchor]).GetNormalized(),Out);
                    if(Head>=0 && Head!=Anchor)
                        Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(
                            Quat::Identity,SeatAt.Turn.Inverse(),.46f)).GetNormalized();
                    Out.Prop=Pivot+SeatAt.Turn.RotateVector(Out.Prop-Pivot);
                }
                Out.PropRotation=(SeatAt.Turn*Out.PropRotation).GetNormalized();
            }
        }
        if(!Against || ToolWeight<=.98f)ContactSide=0.f;
        if(Against && ToolWeight>.98f)
        {
            // A fully retracted sleeve can still leave the corner of
            // the bell catching the wall. Turn the whole grip assembly
            // around the upper body. This also preserves floor clearance.
            const auto Center=Rig.IsHuman()?Body.P[Anchor]:Point::ZeroVector;
            const auto Lever=Out.Prop-Center+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
            const float Space=D.ToolDepth-(Center|D.ToolNormal);
            auto Remaining=[&](Quat Yaw)
            {
                const Point N=Yaw.UnrotateVector(D.ToolNormal);
                const Point Local=Out.PropRotation.UnrotateVector(N);
                return Space-(Lever|N)-Out.PropScale*(20.8f*FMath::Abs(Local.X)+12.25f*FMath::Sqrt(Local.Y*Local.Y+Local.Z*Local.Z));
            };
            const float Gap=Remaining(Quat::Identity);
            if(Gap>1.f)ContactSide=0.f;
            const float Align=Contact && D.ToolDepth<145.f?Ease(.366f,.423f,Phase)*(1.f-Ease(.482f,.555f,Phase)):0.f;
            if(Gap<-.008f || (Align>0.f && Gap>.008f && Gap<38.f))
            {
                float Side=(Lever|(Point::UpVector^D.ToolNormal))<0.f?-1.f:1.f;
                if(Gap<0.f)
                {
                    // Hold the chosen side until contact really breaks. A
                    // suspended tool can cross the centre twice per take.
                    if(ContactSide==0.f)
                    {
                        if((Rig.IsHuman() || (Rig.IsOctopus() && D.ToolDepth>80.f)) && Contact && D.ToolPoint.IsSet())
                        {
                            // Crossing the wall normal at the top of the
                            // swing is ambiguous. Prefer the side that the
                            // aimed point lies on while the chest can still
                            // turn freely above the load.
                            const Point Tangent=Point::UpVector^D.ToolNormal;
                            const float Offset=(D.ToolPoint.GetValue()-Center)|Tangent;
                            if(FMath::Abs(Offset)>24.f && Lever.Z>10.f && FMath::Abs(Lever|Tangent)<(Rig.IsOctopus()?28.f:12.f))
                                Side=FMath::Sign(Offset);
                        }
                        ContactSide=Side;
                    }
                    Side=ContactSide;
                }
                const float Sense=Gap<0.f?1.f:-1.f;
                const float GoalGap=Gap<0.f?0.f:Gap*(1.f-Align*(1.f-Ease(26.f,38.f,Gap)));
                // Near a door jamb the lever can pass straight over the
                // wall normal. Pure yaw then reverses sign in one frame.
                // When this happens let the elevated chest hinge share
                // the turn, in the direction that increases clearance.
                Point Axis=Point::UpVector*Side;
                float Lo=0.f,Hi=Rig.IsHuman()?.78f:1.43f;
                if(Gap<0.f && Rig.IsHuman() && (Lever.Z>0.f || (D.ToolDepth<50.f && Lever.Z<0.f)))
                {
                    const Point Right=(Point::UpVector^D.ToolNormal).GetSafeNormal();
                    const float Across=Lever|Right;
                    const float Tilt=.77f*Lever.Z*Ease(0.f,24.f,FMath::Abs(Lever.Z));
                    const float Lead=Side*(FMath::Max(0.f,Across*Side)+FMath::Max(0.f,4.f-FMath::Abs(Tilt)));
                    Axis=(Point::UpVector*Lead-Right*Tilt).GetSafeNormal();
                    Hi=1.26f;
                }
                if(Gap>0.f)
                {
                    // In close quarters even the shortest shaft may be
                    // pointing over the shoulder. Close any residual gap by
                    // opening the guard a little, then settle back into it.
                    const float Across=FMath::Abs(Lever|(Point::UpVector^D.ToolNormal));
                    Hi=FMath::Min(.31f,FMath::Atan2(Across,FMath::Max(1.f,Lever|D.ToolNormal)));
                    // The bell can point beyond the wall normal before
                    // arriving. Bound the *angle* as well as the gap to
                    // prevent a full yaw to either side on an early frame.
                    Hi*=Align*(1.f-Ease(26.f,38.f,Gap));
                    if(Remaining(Quat(Point::UpVector,-Side*Hi))>=Gap)Hi=0.f;
                }
                if(Gap<0.f)NightMalletAim::ClearGuard(Remaining,D.ToolNormal,Rig.IsHuman(),Axis,Hi,ContactSide);
                for(int K=0;K<11;++K)
                {
                    const float Mid=.5f*(Lo+Hi);
                    if((Remaining(Quat(Axis,Sense*Mid))-GoalGap)*Sense<0.f)Lo=Mid;
                    else Hi=Mid;
                }
                const auto Correct=Quat(Axis,Sense*Hi);
                // Remaining uses the pre-turn bell orientation.
                const float Missing=Remaining(Correct);
                if(Rig.IsHuman())
                {
                    Body.PointJoint(Rig,Anchor,(Correct*Body.Q[Anchor]).GetNormalized(),Out);
                    if(Head>=0 && Head!=Anchor)
                        Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(Quat::Identity,Correct.Inverse(),.46f)).GetNormalized();
                }
                else
                {
                    Out.Root=Correct.RotateVector(Out.Root);
                    Out.Rotations[0]=(Correct*Out.Rotations[0]).GetNormalized();
                }
                Out.Prop=Center+Correct.RotateVector(Out.Prop-Center);
                Out.PropRotation=(Correct*Out.PropRotation).GetNormalized();
                // An upright bell can reach the limit of the guard turn with
                // a narrow line of daylight still showing. Settle the ferrule
                // along its new axis. Only extend upwards, clear of the floor.
                const Point Shaft=Out.PropRotation.GetAxisZ();
                const float IntoWall=Shaft|D.ToolNormal;
                if(Gap>0.f && Shaft.Z>0.f && IntoWall>.08f)
                {
                    const float GlancingWeight=Align*(1.f-Ease(7.f,15.f,Missing));
                    const float FineStroke=FMath::Clamp(Missing/(Out.PropScale*IntoWall),0.f,24.f);
                    Piston=FMath::Min(288.f,Piston+GlancingWeight*FineStroke);
                }
            }
        }
        // A mounted shaft can graze a wall almost parallel to the face.
        // Extension then has no leverage and chest yaw runs out when the
        // head is centred. Close a small remaining gap on the free pivot
        // before the usual swept body-clearance pass. Keep the photographed
        // pivot, floor strikes, slopes and all two-handed grips unchanged.
        if(Saddle && Contact && ToolWeight>.98f && D.ToolPoint.IsSet() &&
           FMath::Abs(D.ToolNormal.Z)<.08f && Phase>.315f && Phase<.58f)
        {
            const Point Shaft=Out.PropRotation.GetAxisZ();
            float LeverLength=(65.f+Piston)*Out.PropScale;
            const float Across=FMath::Abs(Shaft|D.ToolNormal);
            const float Plane=D.ToolDepth-(Out.Prop|D.ToolNormal);
            auto Shortfall=[&](const Quat& Facing)
            {
                return Plane-LeverLength*(Facing.GetAxisZ()|D.ToolNormal)-
                    Out.PropScale*NightMalletAim::Support(Facing.UnrotateVector(D.ToolNormal));
            };
            const float Gap=Shortfall(Out.PropRotation);
            // On a moving coil the tool pivot can pass the wall normal
            // during the lunge. Swing around the same free hinge for a
            // little longer. Bound both the angle and tip displacement,
            // even on a very short or fully extended shaft.
            const float Rush=Rig.IsSerpent()?Ease(88.f,300.f,D.Velocity.Size2D()):0.f;
            const float MaxGap=19.f+19.f*Rush,MaxBearing=.42f+.34f*Rush;
            if(Phase>.37f-.055f*Rush && Phase<.53f+.05f*Rush && LeverLength>35.f && Across<MaxBearing && Gap>.03f && Gap<MaxGap)
            {
                const float Close=Ease(.37f-.055f*Rush,.416f,Phase)*(1.f-Ease(.466f,.53f+.05f*Rush,Phase))*
                    Ease(.03f,.4f,Gap)*(1.f-Ease(9.f+17.f*Rush,MaxGap,Gap))*
                    (1.f-Ease(.20f+.36f*Rush,MaxBearing,Across));
                // Take up the telescoping travel first when it will
                // lift the crown. This avoids turning against a shaft
                // which is already extending into contact on the next tick.
                const float FacingWall=Shaft|D.ToolNormal;
                if(Rush>0.f && Shaft.Z>0.f && FacingWall>.22f)
                {
                    const float AxialShift=Rush*Ease(.22f,.39f,FacingWall)*Close*
                        FMath::Min(30.f,Gap/FacingWall);
                    Piston=FMath::Min(288.f,Piston+AxialShift/Out.PropScale);
                    LeverLength=(65.f+Piston)*Out.PropScale;
                }
                const Point Axis=(Shaft^D.ToolNormal).GetSafeNormal();
                float Lo=0.f,Hi=Close*FMath::Min(.09f+.32f*Rush,(10.f+22.f*Rush)/LeverLength);
                for(int K=0;K<15;++K)
                {
                    const float Mid=.5f*(Lo+Hi);
                    const Quat Facing=(Quat(Axis,Mid)*Out.PropRotation).GetNormalized();
                    const float FloorZ=Out.Prop.Z+LeverLength*Facing.GetAxisZ().Z-
                        Out.PropScale*NightMalletAim::Support(Facing.UnrotateVector(Point::UpVector));
                    if(FloorZ<2.f || Shortfall(Facing)<Gap*(1.f-Close))Hi=Mid;
                    else Lo=Mid;
                }
                const Quat Seated=(Quat(Axis,Lo)*Out.PropRotation).GetNormalized();
                if(Shortfall(Seated)<Gap)Out.PropRotation=Seated;
            }
        }
        if(Contact && Rig.IsHuman() && ToolWeight>.98f)
        {
            const Quat Here=Body.Q[Anchor];
            if(Phase>.485f && ReleaseChest.IsSet())
            {
                const Point Center=Body.P[Anchor];
                const Point Lever=Out.Prop-Center+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
                const Quat Smooth=NightMalletAim::Recover(ReleaseChest.GetValue(),Here,Lever,
                    Out.PropRotation,Out.PropScale,D.ToolNormal,D.ToolDepth-(Center|D.ToolNormal),
                    D.Airborne?1000.f:Center.Z,Dt);
                if(FMath::Abs(Smooth.W)<1.f)
                {
                    Body.PointJoint(Rig,Anchor,Smooth*Here,Out);
                    if(Head>=0 && Head!=Anchor)
                        Out.Rotations[Head]=(Out.Rotations[Head]*NightMotion::Turn(
                            Quat::Identity,Smooth.Inverse(),.46f)).GetNormalized();
                    Out.Prop=Center+Smooth.RotateVector(Out.Prop-Center);
                    Out.PropRotation=(Smooth*Out.PropRotation).GetNormalized();
                }
            }
            ReleaseChest=Body.Q[Anchor];
        }
        else ReleaseChest.Reset();
        if(Contact && Rig.IsOctopus() && ToolWeight>.98f)
        {
            // During recovery the two possible directions around a jamb
            // meet again. Release the accumulated body turn over several
            // frames without sending the mallet back into the panel.
            const Point Axis=Out.Rotations[0].GetAxisX();
            const float Now=FMath::Atan2(Axis.Y,Axis.X);
            float Carry=0.f;
            if(Phase>.483f && ReleaseYaw.IsSet())
            {
                const float Diff=FMath::UnwindRadians(ReleaseYaw.GetValue()-Now);
                const float Rate=10.f*Dt;
                const float Want=(Diff-FMath::Clamp(Diff,-Rate,Rate))*(1.f-Ease(.815f,.970f,Phase));
                if(FMath::Abs(Want)>1.e-5f)
                {
                    const Point End=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
                    for(int I=8;I>=1;--I)
                    {
                        const float Offset=Want*(I/8.f);
                        const Quat Sweep(Point::UpVector,Offset);
                        const Point Normal=Sweep.UnrotateVector(D.ToolNormal);
                        const auto GapFor=[&](Point Tip,Quat Facing)
                        {
                            return D.ToolDepth-(Tip|Normal)-Out.PropScale*NightMalletAim::Support(
                                Facing.UnrotateVector(Normal));
                        };
                        if(GapFor(End,Out.PropRotation)<-.003f)
                        {
                            if(!Arms[0].IsBound || !Arms[1].IsBound)continue;
                            // A small upward curl of both arms can open a
                            // continuous route between the two possible
                            // yaw angles. Keep the same lever and sockets.
                            Body.From(Rig,Out);
                            const int L=Arms[0].Links[0],R=Arms[1].Links[0];
                            const Point HingeOrigin=Body.P[L];
                            const Point Across=(Body.P[R]-HingeOrigin).GetSafeNormal(1.e-6f,Point::RightVector);
                            const float Sign=(Across^(End-HingeOrigin)).Z>0.f?1.f:-1.f;
                            auto Clear=[&](float Lift)
                            {
                                const Quat Test(Across,Sign*Lift);
                                const Point Tip=HingeOrigin+Test.RotateVector(End-HingeOrigin);
                                const Quat Facing=Test*Out.PropRotation;
                                return GapFor(Tip,Facing)>=0.f && (D.Airborne || Tip.Z>Out.PropScale*
                                    NightMalletAim::Support(Facing.UnrotateVector(Point::UpVector)));
                            };
                            float Lo=0.f,Hi=.315f;
                            if(!Clear(Hi))continue;
                            for(int K=0;K<10;++K)
                            {
                                const float Mid=.5f*(Lo+Hi);
                                if(Clear(Mid))Hi=Mid;
                                else Lo=Mid;
                            }
                            const Quat Bend(Across,Sign*Hi);
                            for(int Link:{L,R})
                                Body.PointJoint(Rig,Link,(Bend*Body.Q[Link]).GetNormalized(),Out);
                            Out.Prop=HingeOrigin+Bend.RotateVector(Out.Prop-HingeOrigin);
                            Out.PropRotation=(Bend*Out.PropRotation).GetNormalized();
                        }
                        Out.Root=Sweep.RotateVector(Out.Root);
                        Out.Rotations[0]=(Sweep*Out.Rotations[0]).GetNormalized();
                        Out.Prop=Sweep.RotateVector(Out.Prop);
                        Out.PropRotation=(Sweep*Out.PropRotation).GetNormalized();
                        Carry=Offset;
                        break;
                    }
                }
            }
            ReleaseYaw=Now+Carry;
        }
        else ReleaseYaw.Reset();
        if(Contact && ToolWeight>.98f && Rig.IsHuman() && Arms[0].IsBound && Arms[1].IsBound)
            SightBlow(Rig,D,Out,Phase,Dt,Piston);
        else if(Contact && ToolWeight>.98f && Rig.IsOctopus() && Arms[0].IsBound && Arms[1].IsBound && D.ToolPoint.IsSet())
        {
            // The two terminal wraps are rigid. Slide them together on
            // the panel by flexing the two longer sections above each
            // wrap. Preserve the filmed curl within those sections.
            const float Pull=Ease(.198f,.429f,Phase)*(1.f-Ease(.483f,.682f,Phase));
            const Point N=D.ToolNormal;
            const Point End=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
            const float Shortfall=D.ToolDepth-(N|End)-Out.PropScale*
                NightMalletAim::Support(Out.PropRotation.UnrotateVector(N));
            const float Room=D.Airborne?1000.f:End.Z-Out.PropScale*
                NightMalletAim::Support(Out.PropRotation.UnrotateVector(Point::UpVector))-1.f;
            const Point Wanted=Point::VectorPlaneProject(D.ToolPoint.GetValue()-End,N).GetClampedToMaxSize(47.f);
            WallDraw+=(Wanted*Pull-WallDraw).GetClampedToMaxSize(450.f*Dt);
            const float TouchWeight=Ease(.394f,.418f,Phase)*(1.f-Ease(.483f,.557f,Phase));
            const float Press=TouchWeight*FMath::Max(0.f,Shortfall)*(1.f-Ease(25.f,47.f,Shortfall));
            if(Pull>0.f)
            {
                Body.From(Rig,Out);
                NightMalletAim::FSlide Guide(N,Point::ForwardVector,Out.Prop.X-19.f,Room);
                Point Upper[2],Lower[2];
                for(int K=0;K<2;++K)
                {
                    const auto* Nodes=Arms[K].Links;
                    Upper[K]=Body.P[Nodes[3]]-Body.P[Nodes[0]];
                    Lower[K]=Body.P[Nodes[7]]-Body.P[Nodes[3]];
                    Guide.Arm(K,Upper[K],Lower[K]);
                }
                // A running stance can take the shoulders away from
                // the wall after the wind-up. Reserve that much reach
                // along the normal before solving the tangential shift.
                const auto Initial=Guide;
                for(int K=0;K<2;++K)
                {
                    auto& Limb=Guide.Pair[K];
                    Limb.Spare+=Press*(Limb.Axis|N);
                    const float Depth=(Upper[K]+Lower[K])|N;
                    Limb.Outer=FMath::Sqrt(FMath::Max(0.f,FMath::Square(Limb.Outer)-Press*(Press+2.f*Depth)));
                }
                Point WrapShift;
                const Point Request=WallDraw*(1.f-Ease(.557f,.682f,Phase));
                if(Guide.Swivel(Request,Point::ZeroVector,Room,WrapShift))WrapShift+=N*Press;
                else WrapShift=Initial.Solve(Request);
                ImpactBody=Out;
                bool Reached=true;
                for(int K=0;K<2;++K)
                {
                    const auto* Nodes=Arms[K].Links;
                    const auto WrapPin=Body.P[Nodes[7]]+WrapShift;
                    Quat Above,Below;
                    NightMalletAim::FDeck::Bend(Upper[K],Lower[K],Upper[K]+Lower[K]+WrapShift,Above,Below);
                    Body.PointJoint(Rig,Nodes[0],Above*Body.Q[Nodes[0]],Out);
                    for(int I=1;I<3;++I)Body.Child(Rig,Nodes[I],Out);
                    Body.PointJoint(Rig,Nodes[3],Below*Body.Q[Nodes[3]],Out);
                    for(int I=4;I<7;++I)Body.Child(Rig,Nodes[I],Out);
                    Body.PointJoint(Rig,Nodes[7],Body.Q[Nodes[7]],Out);
                    Reached&=(Body.P[Nodes[7]]-WrapPin).SizeSquared()<.000036f;
                }
                if(Reached)Out.Prop+=WrapShift;
                else Out=ImpactBody;
            }
        }
        else WallDraw=Point::ZeroVector;
        // Measure the final planted legs, including the front pads under the harness.
        RestorePads();
        bool ProvideSpace=ToolWeight>.5f;
#if !UE_BUILD_SHIPPING
        static const bool DirectSwing=FParse::Param(FCommandLine::Get(),TEXT("NightDirectSwing"));
        if(DirectSwing)ProvideSpace=false;
#endif
        if(ProvideSpace)
        {
            Body.From(Rig,Out);
            // A very large crown can occupy the entire path between
            // the shoulder and the raised guard. Start the counterweight
            // motion with the wind-up, before the wrists hit full reach.
            if(Rig.IsHuman() && Neck>0 && Head>0 && Arms[0].IsBound)
            {
                const auto& A=Arms[0];
                const float Span=(Rig.Rest[A.Wrist]-Rig.Rest[A.Elbow]).Size()+
                    (Rig.Rest[A.Elbow]-Rig.Rest[A.Shoulder]).Size();
                const float Crown=Rig.Dimensions.Z-Rig.Rest[Neck].Z;
                const float Shape=Ease(1.34f,2.4f,Crown/FMath::Max(1.f,Span));
                const float Tight=Against?1.f-Ease(46.f,79.f,D.ToolDepth):0.f;
                const float Timing=FMath::Lerp(
                    Ease(.061f,.235f,Phase)*(1.f-Ease(.347f,.502f,Phase))+
                    Ease(.523f,.644f,Phase)*(1.f-Ease(.665f,.821f,Phase)),
                    Ease(.051f,.204f,Phase)*(1.f-Ease(.701f,.882f,Phase)),Tight);
                if(Timing*Shape>.001f)
                {
                    const Point Axis=Point(1.f,-.42f+.55f*Tight,0.f).GetSafeNormal();
                    const float Lean=.34f+.164f*Tight;
                    const Quat Tilt(Axis,Lean*Shape*Timing*ToolWeight);
                    Body.PointJoint(Rig,Neck,Tilt*Body.Q[Neck],Out);
                    Body.From(Rig,Out);
                }
            }
            // For a deck strike the correction runs in the slope's
            // tangent plane. The bottom of the bell can be below the
            // avatar's world Z on a downhill stroke.
            const bool FreeHeight=D.Airborne || DownPlane;
            Point Request=Hint;
            // During prediction, steer the centre of the head toward the
            // reticle in the plane of a low wall. The live pose still has
            // to pass the swept clearance check and reach that surface.
            if(PreviewMount && Saddle && Contact && D.ToolPoint.IsSet() &&
                D.AimPitch< -12.f && D.ToolNormal.X>.92f && Phase>=.35f && Phase<.54f)
            {
                const Point Crown=Out.Prop+Out.PropRotation.GetAxisZ()*((65.f+Piston)*Out.PropScale);
                Request=MountOffset=Point::VectorPlaneProject(D.ToolPoint.GetValue()-Crown,D.ToolNormal).GetClampedToMaxSize(30.f);
            }
            MountOffset=Rig.SwingHull.Clearance(Rig,Body.P,Body.Q,Out,Piston,D.ToolNormal,MountOffset,Dt,FreeHeight,Request);
            if(Saddle)Out.Prop+=MountOffset;
            else WheelHands(Rig,Out,D.ToolNormal,Piston,MountOffset,Dt,FreeHeight);
            if(Rig.IsHuman())TuckChin(Rig,Out,Piston,Dt);
            if(Rig.IsOctopus() && DownStroke && Phase>.19f && Phase<.72f && Arms[0].IsBound && Arms[1].IsBound)
            {
                // The hands can swivel after we originally settled the
                // wrap. Recheck the moving links in that final pose,
                // preserving the single recorded roll update per tick.
                if(D.Ground && !D.Airborne && MountOffset.SizeSquared()>.0009f)
                    SettleWrap(Rig,D,Out,-1.f,Phase);
                Body.From(Rig,Out);
                OpenCoils(Rig,Out,Piston);
            }
        }
        else {Chin=MountOffset=Point::ZeroVector;HandTurn=0.f;PlanStroke=-1;}
        if(Contact && ToolWeight>.5f && Rig.IsHuman())for(const auto& A:Arms)SetSleeve(A,Out,Dt,0.f);
#if !UE_BUILD_SHIPPING
        if(GripCheck)GripFrame(false);
#endif
    }
    if(ToolWeight>=.5f)
    {
        Out.Mechanism=FVector2f(Piston,0.f);
        return FNightSwing::VisualId;
    }
    return Visual;
}


int FNightAnimator::Evaluate(const FNightRig& Rig,const FNightDrive& D,float Delta,FNightFrame& Out)
{
    const float Elapsed=FMath::Clamp(Delta,0.f,.16f);
    // Recover the support phase and the in-between grip positions on a
    // long game tick. Evaluate only the final pose on the skeletal mesh.
    int Count=First?1:FMath::Clamp(FMath::RoundToInt(Elapsed*60.f),1,10);
#if !UE_BUILD_SHIPPING
    static const bool SingleTick=FParse::Param(FCommandLine::Get(),TEXT("NightSingleTick"));
    if(SingleTick)Count=1;
#endif
    const float Dt=Elapsed/Count;
    Point Segment=D.Displacement.IsSet()?D.Displacement.GetValue()/float(Count):D.Velocity*Dt;
    Segment.Z=0;
    if(Rig.Feet.Num() && !First)
    {
        if(Count>1)Footing.From(Rig,Previous);
        for(int J=0;J<Rig.Feet.Num();++J)
        {
            auto& Plant=Plants[J];
            Plant.DisplayedLoad=Count>1?Load[J]:0.f;
            if(Count>1)
            {
                const int Bone=Rig.Feet[J].Bone;
                Plant.Displayed=Footing.P[Bone];
                Plant.DisplayedRoll=Footing.Q[Bone];
            }
        }
    }
    if(Count>1)
    {
        for(int I=1;I<Count;++I)
        {
            const float L=float(I)/Count;
            FNightDrive Key=D;
            const float Before=Elapsed-I*Dt;
            auto Cursor=[&](float Old,float Latest)
            {
                return Old>=0 && Latest>=Old?FMath::Lerp(Old,Latest,L):Latest;
            };
            Key.Swing=LastInput.Stroke==D.Stroke?Cursor(LastInput.Swing,D.Swing):FMath::Max(0.f,D.Swing-Before/FNightSwing::Seconds);
            Key.Reload=Cursor(LastInput.Reload,D.Reload);
            Key.Swap=Cursor(LastInput.Swap,D.Swap);
            Key.Heal=Cursor(LastInput.Heal,D.Heal);
            Key.Down=Cursor(LastInput.Down,D.Down);
            Key.Win=Cursor(LastInput.Win,D.Win);
            Key.Skid=Cursor(LastInput.Skid,D.Skid);
            Key.Climb=Cursor(LastInput.Climb,D.Climb);
            if(D.Climb>=0 && LastInput.Climb>=0)Key.Ledge=FMath::Lerp(LastInput.Ledge,D.Ledge,L);
            Key.Wheel=FMath::Lerp(LastInput.Wheel,D.Wheel,L);
            Key.ShotAge=D.ShotAge<Before?LastInput.ShotAge+L*Elapsed:D.ShotAge-Before;
            Key.HitAge=D.HitAge<Before?LastInput.HitAge+L*Elapsed:D.HitAge-Before;
            Key.AimPitch=FMath::Lerp(LastInput.AimPitch,D.AimPitch,L);
            Key.AimYaw=FMath::Lerp(LastInput.AimYaw,D.AimYaw,L);
            Key.Floor=NightMotion::Unit(FMath::Lerp(LastInput.Floor,D.Floor,L),Point::UpVector);
            // The displacement vector is in the final facing frame.
            // Express it in the local frame at each intermediate contact.
            FloorStep=Yaw(D.YawSpeed*Before).RotateVector(Segment);
            if(!LastInput.Airborne && D.Airborne && !D.Gliding && D.Velocity.Z>0)
            {
                // Earlier substeps predate the launch. Keep a resting tail
                // there until we have the actual first airborne sample.
                Key.Airborne=false;
                Key.Velocity.Z=0;
            }
            if(LastInput.Airborne==D.Airborne)
            {
                Key.Velocity.Z=FMath::Lerp(LastInput.Velocity.Z,D.Velocity.Z,L);
                if(D.FloorDistance<300 && LastInput.FloorDistance<300)
                    Key.FloorDistance=FMath::Lerp(LastInput.FloorDistance,D.FloorDistance,L);
            }
            Advance(Rig,Key,Dt,Out);
        }
    }
    LastInput=D;
    LastInput.Ground=nullptr;
    FloorStep=Segment;
    return Advance(Rig,D,Dt,Out,Elapsed);
}

// Evaluate support once per displayed frame, after gait and equipment
// blends. Hidden substeps never advance the contact filter.
void FNightAnimator::SupportBody(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Elapsed)
{
    if(!Rig.Belly.Probes.IsEmpty())
    {
        bool Flex=Rig.IsOctopus();
#if !UE_BUILD_SHIPPING
        static const bool Rigid=FParse::Param(FCommandLine::Get(),TEXT("NightFixedStrands"));
        if(Rigid)Flex=false;
#endif
        if(Flex)Bends(Rig,D,Out,Elapsed);
        float Target=0;
        if(D.Ground && D.Win<0 && D.Down<0)
        {
            Body.From(Rig,Out);
            const float Gap=Rig.Belly.Height(Rig,*D.Ground,Body.P,Body.Q,FloorUp,nullptr,
                Flex && D.Mallet && D.ToolPoint.IsSet() && D.ToolNormal.Z<-.72f && D.Swing>0.f && D.Swing<1.f);
#if !UE_BUILD_SHIPPING
            SupportEstimate=Gap;
#endif
            if(Gap<24.f)
                Target=FMath::Clamp(.12f-Gap,Flex?-5.5f:-2.87f,15.f)*(1.f-Ease(.04f,.62f,Air));
        }
        // A sudden loss of support at a ledge must not snap the mantle
        // downward. Recover faster uphill, allowing the next arm to land.
        const float Speed=Flex?(Target>BellyOffset?196.f:80.f):(Target>BellyOffset?181.f:101.f);
        const float Limit=FMath::Max(.31f,Speed*Elapsed);
        BellyOffset+=FMath::Clamp(Target-BellyOffset,-Limit,Limit);
#if !UE_BUILD_SHIPPING
        SupportEstimate+=BellyOffset;
#endif
        Out.Root.Z+=BellyOffset;
        Out.Prop.Z+=BellyOffset;
    }
    if(D.Win>=0 && !Rig.Feet.IsEmpty())
    {
        // A blend between two grounded poses can push a boot through the
        // platform as its ankle rotates. Only add clearance. A positive
        // distance may be the intentional jump in the recorded gesture.
        Body.From(Rig,Out);
        float Floor=0;
        for(auto& Foot:Rig.Feet)
        {
            const int I=Foot.Bone;
            const Point Axis=Body.Q[I].UnrotateVector(Point::UpVector);
            for(auto P:Foot.Support)Floor=FMath::Min(Floor,Body.P[I].Z+(Axis|P));
        }
        Out.Root.Z-=Floor;
        Out.Prop.Z-=Floor;
    }
}

// Bend free arms along the actual ground. The source of the pose remains
// the recorded curl. Each strand can take or release load independently.
// The differential of a contact's height for a small rotation about an
// upstream joint is the cross product of its lever with the surface normal.
void FNightAnimator::Bends(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Out,float Dt)
{
    FNightBelly::FSupport Tips[8];
    const bool Grounded=D.Ground && D.Win<0 && D.Down<0;
    Body.From(Rig,Out);
    const float Low=Grounded?Rig.Belly.Height(Rig,*D.Ground,Body.P,Body.Q,FloorUp,Tips,
        D.Mallet && D.ToolPoint.IsSet() && D.ToolNormal.Z<-.72f && D.Swing>0.f && D.Swing<1.f):BIG_NUMBER;
    const float MixIn=1.f-Ease(.04f,.62f,Air);
    const float Lean=FMath::Clamp(-Low*.28f,-1.9f,2.5f);
    for(int K=0;K<8;++K)
    {
        const auto& Strand=Rig.Belly.Free[K];
        if(!Strand.Valid)continue;
        const auto& Tip=Tips[K];
        Point Bend[3]={Point::ZeroVector,Point::ZeroVector,Point::ZeroVector};
        if(Tip.Gap<14.f && MixIn>.001f)
        {
            float Mass=100.f;
            const Point Normal=Tip.Up/FMath::Max(.63f,Tip.Up.Z);
            const float Shift=.12f-Tip.Gap-Lean;
            // Release tips as they lift. A free-moving arm at the crest of
            // a stroke should retain its arc even near an inclined surface.
            const float Pressure=Shift>0?1.f:1.f-Ease(.11f,5.5f,Tip.Gap-Low);
            const float Desired=Pressure*MixIn*FMath::Clamp(Shift,-6.1f,8.8f);
            for(int J=0;J<3;++J)
            {
                Bend[J]=(Tip.At-Body.P[Strand.Bones[J]])^Normal;
                Mass+=Bend[J].SizeSquared();
            }
            for(Point& B:Bend)B=(B*(Desired/Mass)).GetClampedToMaxSize(.098f);
        }
        Quat ChainTurn=Quat::Identity;
        for(int J=0;J<3;++J)
        {
            Point& State=StrandBend[K][J];
            State+=(Bend[J]-State)*Weight(Dt,43.f);
            const float Angle=State.Size();
            if(Angle>.00001f)ChainTurn=Quat(State/Angle,Angle)*ChainTurn;
            const int Joint=Strand.Bones[J];
            Body.PointJoint(Rig,Joint,ChainTurn*Body.Q[Joint],Out);
        }
    }
}

namespace
{
    // Find the lowest rendered point that can enter the floor. The same
    // groups that accelerate shots already enclose every bone influence
    // of every triangle. When all of those lie above the current plane,
    // their weighted skin cannot be lower, even on a curled tail.
    float SlideSupport(const FNightRig& Rig,TConstArrayView<FVector3f> Positions,
                       TConstArrayView<FQuat4f> Rotations,FVector3f Normal,float Target,TBitArray<>& Seen,int* Contact=nullptr)
    {
        using V=FVector3f;
        struct FPlaneAtBone {V Axis;float Origin,Offset;};
        TArray<FPlaneAtBone,TInlineAllocator<128>> Planes;
        Planes.Reserve(Rig.Rest.Num());
        for(int I=0;I<Rig.Rest.Num();++I)
        {
            const V Axis=Rotations[I].UnrotateVector(Normal);
            const float Origin=Positions[I]|Normal;
            Planes.Add({Axis,Origin,Origin-(Axis|Rig.Rest[I])});
        }
        const FNightSurface& Skin=Rig.Surface;
        for(const auto& Patch:Skin.Groups)
        {
            bool NearFloor=false;
            for(int J=Patch.From;J<Patch.From+Patch.Links;++J)
            {
                const auto& Bound=Skin.Bounds[J];
                const auto& Plane=Planes[Bound.Joint];
                if(Plane.Origin+(Plane.Axis|Bound.Offset)-Bound.Radius<Target)
                {
                    NearFloor=true;
                    break;
                }
            }
            if(!NearFloor)continue;
            for(int J=Patch.Start;J<Patch.Start+Patch.Count;++J)
            {
                const int I=Skin.Indices[J];
                if(Seen[I])continue;
                Seen[I]=true;
                const auto& Vertex=Skin.Vertices[I];
                float Distance=0;
                for(int K=0;K<4 && Vertex.Weight[K];++K)
                {
                    const auto& Plane=Planes[Vertex.Joint[K]];
                    Distance+=((Plane.Axis|Vertex.Bind)+Plane.Offset)*float(Vertex.Weight[K]);
                }
                const float Height=Distance*(1.f/255.f);
                if(Height<Target)
                {
                    Target=Height;
                    if(Contact)*Contact=I;
                }
            }
        }
        return Target;
    }
}

// A recoverable fall holds its last frame for much longer than the raw
// knockout. Ease high necks down while the player waits. Leave paws,
// coiled tails and the bases of planted tentacles where the take put them.
void FNightAnimator::RestHead(const FNightRig& Rig,FNightFrame& Frame,float Amount)
{
    if(Amount<=0.f || Head<=0 || !(Rig.IsSerpent() || Rig.IsHound() || Rig.IsCrawler() || Rig.IsOctopus()))return;
    auto& S=StuntSpace;
    S.From(Rig,Frame);
    const Quat Facing=S.Q[Head];
    const Point Forward=Facing.GetForwardVector();
    const Point Side=Unit(Point::UpVector^Forward,Point::RightVector);
    if(Rig.IsOctopus() && Waist>0 && Rig.Parents[Head]==Waist && Rig.Parents[Waist]==0)
    {
        // A short mantle can lose almost no height even as all eight
        // arms go limp. Let its mass tip to the side of the original
        // lean, away from the face. The arm roots stay attached to the
        // pelvis. Use the last sample to avoid switching sides mid-fall.
        const auto* Take=Rig.Find("down");
        if(!Take || Take->Frames.IsEmpty())return;
        const auto& End=Take->Frames.Last().Rotations;
        const Quat Rest=End[0]*End[Waist]*End[Head];
        const float Bank=FMath::Asin(FMath::Clamp(Rest.GetRightVector().Z,-1.f,1.f));
        const float Lean=FMath::Clamp((.97f-FMath::Abs(Bank))/.97f,0.f,1.f)*Amount;
        // Low, flat crowns have much less room before the eyes disappear
        // behind the arms. Fold them sideways and keep the chin forward.
        const float Room=Ease(.34f,.47f,Rig.Dimensions.Z/FMath::Max(1.f,Rig.Dimensions.GetMax()));
        const float Tip=(Bank>.05f?1.f:-1.f)*Lean;
        const Point Along=Unit(Side^Point::UpVector,Point::ForwardVector);
        const Quat Roll(Along,(.64f+.32f*Room)*Tip);
        S.PointJoint(Rig,Waist,Roll*Quat(Side,(.12f-.43f*Room)*Lean)*S.Q[Waist],Frame);
        S.PointJoint(Rig,Head,Roll*Quat(Side,.38f*(1.f-Room)*Lean)*Facing,Frame);
        return;
    }
    if(Rig.IsHound() && Neck>0 && Rig.Parents[Head]==Neck)
    {
        // Long ears make a dog with a raised chin read as standing even
        // when its belly and all four paws have already hit the ground.
        const Point Reach=S.P[Head]-S.P[Neck];
        const float Nod=FMath::Clamp(FMath::Atan2(Reach.Z,Reach.Size2D())-.24f,0.f,.61f);
        S.PointJoint(Rig,Neck,Quat(Side,Nod*Amount)*S.Q[Neck],Frame);
    }
    else if(Rig.IsSerpent() && Chest>0 && Neck>Chest && Rig.Parents[Head]==Neck)
    {
        // A cobra can fall to either side. Continue its filmed lean,
        // distributing the bend through the hood instead of tipping its tail.
        const int FirstRise=Rig.Parents[Chest];
        if(FirstRise>0)
        {
            const Point Span=S.P[Head]-S.P[FirstRise];
            const Point Axis=Unit(Point::UpVector^Span,Side);
            const float Tilt=FMath::Clamp(FMath::Atan2(Span.Z,Span.Size2D())-.28f,0.f,.78f)*Amount;
            S.PointJoint(Rig,FirstRise,Quat(Axis,.57f*Tilt)*S.Q[FirstRise],Frame);
            S.PointJoint(Rig,Chest,Quat(Axis,Tilt)*S.Q[Chest],Frame);
            // Carry the new chest orientation through the existing joints.
            for(int I=Chest+1;I<Head;++I)S.Child(Rig,I,Frame);
        }
    }
    const float PitchDown=FMath::Clamp(FMath::Atan2(Forward.Z,Forward.Size2D())+(Rig.IsCrawler()?.32f:.39f),0.f,.47f);
    S.PointJoint(Rig,Head,Quat(Side,PitchDown*Amount)*Facing,Frame);
}

int FNightAnimator::Advance(const FNightRig& Rig,const FNightDrive& D,float Dt,FNightFrame& Out,float SupportStep)
{
    auto Approach=[&](float& V,float Target,float Speed)
    {
        V=First?Target:FMath::Lerp(V,Target,Weight(Dt,Speed));
    };
    Clock=FMath::Fmod(Clock+Dt,3600.f);
    const Point Horizontal(D.Velocity.X,D.Velocity.Y,0);
    const float Speed=Horizontal.Size();
    Travel=First?Horizontal:FMath::Lerp(Travel,Horizontal,Weight(Dt,20.f));
    bool Going=Speed>(WasMoving?11.f:32.f);
    if(Going!=WasMoving && !First)
    {
        // Let the other weight shift finish. Cutting it to zero on a
        // quick change of direction displaces the pelvis in one frame.
        if(Going)Start=0.f;
        else Stop=0.f;
    }
    if(!Going && FMath::Abs(D.YawSpeed)>117 && Turn>.86f)Turn=0;
    if(D.Airborne && !Flying)Loft=0;
    if(!D.Airborne && Flying)Touchdown=0;
    if(D.Airborne)
    {
        Touchdown=10;
        // The last few centimetres of a mantle lower the capsule onto
        // the deck. Treating this as a new fall flings the hands apart
        // and back in the two or three frames before the feet take weight.
        FlightZ=D.Climb>=0.f?FMath::Max(0.f,D.Velocity.Z):D.Velocity.Z;
    }
    Approach(Glide,D.Gliding?1.f:0.f,9.4f);
    Flying=D.Airborne;
    WasMoving=Going;
    const bool Engaged=D.Aiming || D.ShotAge<.42f;
    Approach(Move,Ease(4,81,Speed),Going?19.f:17.f);
    // Cascaded easing keeps the first standing frame from popping when
    // a deep crouch is released. Damp the target and then the visible pose.
    Approach(CrouchIntent,D.Crouching?1.f:0.f,17.f);
    Approach(Crouch,CrouchIntent,17.f);
    Approach(FlightMix,D.Airborne?1.f:0.f,D.Gliding?13.f:11.f);
    // Release the entire flight layer as a unit. Fading each of jump,
    // fall and glide separately would replay a tucked jump on descent.
    if(D.Airborne)
    {
        const float Descent=FMath::Max(0.f,-FlightZ);
        const float Window=FMath::Clamp(Descent*.205f,79.f,219.f);
        const float Prepare=Ease(0.f,140.f,Descent)*(1.f-Ease(.115f*Window,Window,D.FloorDistance));
        Approach(Arrival,Prepare,Prepare>Arrival?55.f:17.f);
    }
    else if(FlightMix<.0005f)Arrival=0;
    // Wait for the mover to create clearance before letting a long
    // chain dangle. The first jumping tick may still be at floor height.
    if(D.Airborne && !D.Gliding && FlightZ>0 && Rig.IsSerpent())
        Arrival=1.f-Ease(0.f,.131f,Loft);
    // The mover stays airborne while we clear the rim. Unwind the tucked
    // jump before boots and trailing limbs take weight. Carry the blend
    // through the first steps, just as we do when landing after a jump.
    if(D.Climb>0.f)Arrival=FMath::Max(Arrival,Ease(.54f,.91f,D.Climb));
    Air=FlightMix*(1.f-Arrival);
    // A sighted shot made while folding the long arms into a skid can
    // otherwise move the grip most of its travel in a single frame.
    // Ease the visible pose only. Firing and camera input stay immediate.
    const float AimRate=Rig.IsOctopus() && D.Skid>=0.f?11.75f:21.f;
    Approach(Aim,Engaged?1.f:0.f,Engaged?AimRate:9.f);
    const float Service=FMath::Max(EaseInOut(D.Reload,.21f,.265f),EaseInOut(D.Swap,.39f,.39f));
    const float Return=FollowRelease*(1.f-Ease(0,.19f,RecoveryTime));
    const float Attention=FMath::Lerp(FMath::Lerp(.63f,1.f,Aim),.29f,FMath::Max(Service,Return));
    // Settle the visible upper body with a critically damped rotation.
    // A dropped view sample, a sharp flick or a cancelled zoom can change
    // the incoming sight angle by a whole quadrant at once. Bound the
    // motion of the target, leaving aim input and shot selection alone.
    constexpr float Frequency=47.f;
    const float Decay=FMath::Exp(-Frequency*Dt);
    auto Sight=[&](float& V,float& Rate,float Target,float Speed)
    {
        if(First){V=Target;Rate=0;return;}
        const float Error=FMath::Clamp(V-Target,-Speed/Frequency,Speed/Frequency);
        const float Drift=Rate+Error*Frequency;
        V+=(Error+Drift*Dt)*Decay-Error;
        Rate=(Rate-Drift*Frequency*Dt)*Decay;
    };
    Sight(Elevate,ElevationRate,Attention*FMath::Clamp(D.AimPitch,-61.f,66.f),726.f);
    Sight(Twist,TwistRate,Attention*FMath::Clamp(D.AimYaw,-56.f,56.f),665.f);
    LowerBody(Rig,D,Dt,Out);
    // In free flight an octopus trails its arms below the pelvis. Flare
    // above the contact plane until the tentacles have curled around the
    // handles. This also preserves the filmed lower arc on landing.
    if(Rig.IsOctopus() && Glide>0)
        Out.Root.Z+=Rig.Dimensions.Z*.262f*Ease(.031f,.531f,Glide)*(1.f-Arrival);
    bool Holds=D.Gun>=0 && D.Gun<5 && !D.Gliding && D.Heal<0 && D.Down<0 && D.Win<0;
    Contacts(Rig,D,Dt,Out);
    GripResidual=0;
    if(Holds)
    {
        if(D.Swap<0.f || Shown<0)PreviousGun=D.Gun;
        else if(D.Swap<.5f)PreviousGun=Shown;
        if(D.Swap<0.f || D.Swap>=.5f || Shown<0)Shown=D.Gun;
        IncomingGrip=D.Gun;
        Reseat=D.Swap<0.f?1.f:Ease(.402f,.598f,D.Swap);
        EnvelopeGun=FMath::Max(PreviousGun,D.Gun);
        Envelope=EnvelopeGun!=Shown?EaseInOut(D.Swap,.485f,.485f):0.f;
        MotionStep=Dt;
        FNightDrive Gear=D;
        Gear.Gun=Shown;
        UpperBody(Rig,Gear,Out);
        if(Rig.IsHuman() && Arms[0].IsBound && Arms[1].IsBound)
        {
            // The recorded shoulder limiter must not feed back the posture
            // correction into the next frame's reach and move the weapon.
            LeadShoulder=UnbracedLead;
            HasLead=true;
        }
    }
    else
    {
        HasLead=false;
        Shown=-1;
        FollowRelease=FreeHand=0;
        Exchanging=false;
        ShoulderPad=CuffAngle=LegRoom=SupportArc=0;
        EaseArm=FVector4f(0,0,0,0);
        FollowingReload=false;
        ReloadPhase=-1.f;
        ReloadGun=-1;
        ReloadShift=Point::ZeroVector;
        RecoveryTime=1.f;
        FilterGrip=false;
        for(auto& Arm:Arms)Arm.Bent=false;
        // A healing ray still carries the folded rail along its belly.
        // Reserve its clearance while the player might cancel, including
        // the very first visible sample of a re-draw. Keep both the hull
        // and its fixtures in the same moving frame through the release.
        const float Rail=Rig.IsRay() && D.Heal>=0.f && !D.Gliding && D.Win<0.f && D.Down<0.f?
            Rig.Dimensions.Y*.079f:0.f;
        Hover=FMath::Lerp(Hover,Rail,Weight(Dt,7.5f));
        if(Rig.IsRay())Out.Root.Z+=Hover;
    }
    if(D.Down>=0 || D.Win>=0)
    {
        const auto* End=Rig.Find(D.Down>=0?"down":"win");
        if(End)
        {
            const float Age=D.Down>=0?D.Down:D.Win;
            End->Sample(Age/End->Duration,Temp);
            const float Settle=D.Down>=0?1.f:1.f-Ease(.86f,1.f,Age/End->Duration);
            Out.Blend(Temp,Ease(0,.18f,Age)*Settle);
        }
    }
    Start+=Dt; Stop+=Dt; Turn+=Dt; Loft+=Dt; Touchdown+=Dt;
    const int Visual=MalletPose(Rig,D,Dt,Out,Equip(Rig,Out,Dt),SupportStep);
    // A creature turns around its support to make space for the handle.
    // Its gait is solved in the frame *before* that turn. Feeding a
    // turned foot back as the next local plant can fold a crab's hips.
    if(HammerBlend>0.f && (Rig.IsHuman() || Rig.Feet.IsEmpty()))Previous=Out;
    if(Rig.IsHuman())
    {
        PressBlow(Rig,D,Out,Dt,Visual);
        GuardKnees(Rig,Out,Dt,Visual==FNightSwing::VisualId && D.ToolPoint.IsSet() &&
            FMath::Abs(D.ToolNormal.Z)<.07f && D.Swing>.01f && D.Swing<.965f);
    }
    if(!Fringe.IsEmpty() && !Collar.IsEmpty())Comb(Rig,Out,Dt);
    if(SupportStep>=0.f)SupportBody(Rig,D,Out,SupportStep);
    if(SupportStep>=0.f)
    {
        if(D.Passenger && D.Seated && Visual>=0)
        {
            // Seat only the supporting limbs. The original weapon pose
            // (including the reload hand, wrists and both grips) swivels
            // as a unit above it. Offset outside the adjacent seat.
            FNightFrame Seat=Out;
            StuntPose(Rig,D,Seat,SupportStep);
            NightSeat::Gunner(Rig,D,Seat,Visual,Out,StuntSpace);
        }
        else StuntPose(Rig,D,Out,SupportStep);
        if(Rig.IsOctopus() && D.Climb<0.f && !D.Seated)ShapeCoils(Rig,D,Out,SupportStep);
        // At the two ends of a slide the take has zero weight. The actual
        // skin, including late grip roll, still has to clear the bank.
        if(D.Skid>=0.f && D.Ground && !D.Seated && D.Climb<0.f && D.Down<0.f && D.Win<0.f)
        {
            FRigSpace& S=StuntSpace;
            S.From(Rig,Out);
            // Skin and barrel distances are along the surface normal.
            // Convert to vertical displacement using the actual incline.
            const float Vertical=FMath::Max(NightSlide::MinTerrainZ,D.Floor.Z);
            const float BarrelLift=D.Mallet?0.f:(2.5f-PropGap(Rig,Out,D.Gun,D.Floor))/Vertical;
            auto BankLift=[&]()
            {
                float Shift=FMath::Max(0.f,BarrelLift);
                for(const auto& Foot:Rig.Feet)
                {
                    FNightGround::FPatch Patch;
                    if(!D.Ground->Sample(S.P[Foot.Bone],Patch))continue;
                    for(Point Sole:Foot.Support)
                    {
                        const Point Offset=S.Q[Foot.Bone].RotateVector(Sole);
                        const float Surface=Patch.Z-(Offset.X*Patch.Up.X+Offset.Y*Patch.Up.Y)/FMath::Max(.42f,Patch.Up.Z);
                        Shift=FMath::Max(Shift,Surface-S.P[Foot.Bone].Z-Offset.Z);
                    }
                }
                const float Low=SlideSupport(Rig,S.P,S.Q,D.Floor,.95f,ClearSurfaceMask(Rig.Surface.Vertices.Num()));
                return FMath::Max(Shift,(.95f-Low)/Vertical);
            };
            float Need=BankLift();
            // A broad chest, pack or hip can touch the bank before either
            // boot. Use the resulting height to reach the ground, retaining
            // the bend plane and the orientation of the planted shoe.
            const float Contact=Ease(.001f,.038f,1.f-D.Floor.Z)*Ease(.12f,.31f,D.Skid)*(1.f-Ease(.64f,.86f,D.Skid));
            bool Planted=false;
            if(Rig.IsHuman() && Contact>.001f)for(const auto& Foot:Rig.Feet)
            {
                const int Ankle=Foot.Bone,Knee=Rig.Parents[Ankle];
                if(Knee<=0 || Rig.Parents[Knee]<=0)continue;
                const int Hip=Rig.Parents[Knee];
                const Quat Shoe=S.Q[Ankle];
                const Point N=D.Floor;
                const Point Axis=Shoe.UnrotateVector(N);
                float Gap=MAX_flt;
                for(Point Pad:Foot.Support)Gap=FMath::Min(Gap,Pad|Axis);
                Gap+=(S.P[Ankle]|N)+Need*Vertical-.95f;
                if(Gap<.15f)continue;
                const Point Leg=S.P[Ankle]-S.P[Hip];
                const float Span=.971f*((Rig.Rest[Hip]-Rig.Rest[Knee]).Size()+(Rig.Rest[Knee]-Rig.Rest[Ankle]).Size());
                const float Down=FMath::Min(Span,Gap*Contact-(Leg|N));
                const Point Along=Leg-N*(Leg|N);
                const float Room=FMath::Sqrt(FMath::Max(0.f,Span*Span-Down*Down));
                const Point Want=S.P[Hip]-N*Down+Along.GetClampedToMaxSize(Room);
                const Point Pole=S.P[Knee]-S.P[Hip];
                S.TwoBones(Rig,Hip,Knee,Ankle,Want,Pole,Out);
                S.PointJoint(Rig,Ankle,Shoe,Out);
                Planted=true;
            }
            if(Planted)
            {
                S.From(Rig,Out);
                Need=BankLift();
            }
            Out.Root.Z+=Need;
            Out.Prop.Z+=Need;
        }
    }
    // Apply the recoverable knock after the gait and equipment updates.
    // Planted feet and the next weapon draw must never learn a collapsed
    // stance. Ease out over a live, fully solved standing pose on revival.
    if(D.Knocked || KnockTime>0.f)
    {
        KnockBlend=FMath::Clamp(KnockBlend+(D.Knocked?Dt/.25f:-Dt/.44f),0.f,1.f);
        if(D.Knocked)KnockTime=FMath::Min(60.f,KnockTime+Dt);
        CrawlWeight+=FMath::Clamp(Move-CrawlWeight,-Dt*2.6f,Dt*2.6f);
        bool CatchUp=false;
        if(const auto* Fall=Rig.Find("down");Fall && SupportStep>=0.f)
        {
            const float Time=KnockTime/FMath::Max(.001f,Fall->Duration);
            Fall->Sample(FMath::Min(Time,1.f),Temp);
            const float Breath=.5f-.5f*FMath::Cos(3.4f*Clock);
            const float Shift=Ease(.58f,1.f,Time)*((Rig.IsHuman()?.016f:.033f)*Breath+(Rig.IsHuman()?.092f:.29f)*CrawlWeight);
            const float Collapse=Ease(0.f,1.f,KnockBlend);
            const float Blend=Collapse*(1.f-Shift);
            RestHead(Rig,Temp,Ease(.46f,1.f,Time)*(1.f-.38f*CrawlWeight-.04f*Breath));
            if(Rig.IsRay())Rig.WingRest.Apply(Temp,Ease(.36f,1.f,Time));
            if(Rig.IsHover())
            {
                // Rigid hovering bodies can carry the entire gait on
                // their root. Rock the settled shell from edge to edge
                // on the filmed stride, without lifting it back to flight.
                const float Drive=Ease(.62f,1.f,Time);
                const float Rock=.044f*CrawlWeight*FMath::Sin(UE_TWO_PI*Cycle);
                const float Pull=.022f*CrawlWeight*FMath::Sin(2.f*UE_TWO_PI*Cycle)+.011f*Breath;
                Temp.Rotations[0]=(Quat(Point::ForwardVector,Drive*Rock)*
                    Quat(Point::RightVector,Drive*Pull)*Temp.Rotations[0]).GetNormalized();
            }
            if(D.Ground && !D.Airborne)
            {
                // Rotate the authored floor, including the root offset, onto
                // the support plane. A simple vertical lift leaves long bodies
                // hanging away from the downhill side of a bank.
                const Quat Bank=Quat::FindBetweenNormals(Point::UpVector,Unit(D.Floor,Point::UpVector));
                Temp.Rotations[0]=(Bank*Temp.Rotations[0]).GetNormalized();
                Temp.Root=Bank.RotateVector(Temp.Root);
            }
            const int Anchor=Rig.IsHuman() && Arms[0].IsBound?Arms[0].Palm:
                Rig.IsOctopus() && Arms[0].IsBound?Arms[0].Links[7]:0;
            Point Local=Point::ZeroVector;
            Quat Roll=Quat::Identity;
            if(Visual>=0 && !D.Knocked)
            {
                StuntSpace.From(Rig,Out);
                Local=StuntSpace.Q[Anchor].UnrotateVector(Out.Prop-StuntSpace.P[Anchor]);
                Roll=StuntSpace.Q[Anchor].Inverse()*Out.PropRotation;
            }
            // When a wrist or tentacle rolls past half a turn, choosing the
            // shortest arc independently on each frame can throw it across
            // the body. Continue on the side nearest the last visible pose.
            const bool Starting=KnockPrevious.Num()!=Out.Rotations.Num();
            if(Starting)KnockPrevious.SetNumUninitialized(Out.Rotations.Num());
            const float Limit=FMath::Max(.032f,SupportStep*(KnockBlend>0.f?18.f:25.f));
            for(int J=0;J<Out.Rotations.Num();++J)
            {
                const int Parent=Rig.Parents[J];
                const Quat Up=Parent<0?Quat::Identity:KnockPrevious[Parent];
                const Quat A=Out.Rotations[J];
                const Quat B=Temp.Rotations[J];
                // Preserve the resting root on the slope while the limbs
                // crawl. Even a small fraction of a standing turn can lift
                // a long body when it pivots on an elbow or wingtip.
                const float Motion=Parent<0?Collapse:Blend;
                Quat Q=Up*Quat::Slerp(A,B,Motion);
                if(!Starting)
                {
                    const Quat Prior=KnockPrevious[J];
                    const float Dot=A|B;
                    if(Motion>.005f && Motion<.995f && FMath::Abs(Dot)<.94f)
                    {
                        const Quat Other=Up*Quat::SlerpFullPath(A,B*(Dot<0.f?1.f:-1.f),Motion);
                        if(FMath::Abs(Other|Prior)>FMath::Abs(Q|Prior))Q=Other;
                    }
                    const float Arc=Prior.AngularDistance(Q);
                    if(Arc>Limit)
                    {
                        Q=Quat::Slerp(Prior,Q,Limit/Arc);
                        CatchUp=true;
                    }
                }
                KnockPrevious[J]=Q.GetNormalized();
                Out.Rotations[J]=(Up.Inverse()*Q).GetNormalized();
            }
            Out.Root=FMath::Lerp(Out.Root,Temp.Root,Collapse);
            Out.Shutter=FMath::Lerp(Out.Shutter,Temp.Shutter,Blend);
            StuntSpace.From(Rig,Out);
            if(Visual>=0 && !D.Knocked)
            {
                Out.Prop=StuntSpace.P[Anchor]+StuntSpace.Q[Anchor].RotateVector(Local);
                Out.PropRotation=(StuntSpace.Q[Anchor]*Roll).GetNormalized();
            }
            if(D.Ground && !D.Airborne)
            {
                // Some early flying rigs finish the fall with their entire
                // span still above ground. Settle that clearance gradually,
                // releasing it again as the real hover or flap returns.
                const float Settle=(Rig.IsRay() || Rig.IsHover())?
                    Ease(.32f,1.f,Time)*Ease(.05f,.95f,KnockBlend):0.f;
                const float Low=SlideSupport(Rig,StuntSpace.P,StuntSpace.Q,D.Floor,.6f+62.f*Settle,ClearSurfaceMask(Rig.Surface.Vertices.Num()));
                const float Lift=(.6f-Low)*(Low<.6f?Ease(0.f,.18f,KnockBlend):Settle)/FMath::Max(.42f,D.Floor.Z);
                Out.Root.Z+=Lift;
                Out.Prop.Z+=Lift;
            }
        }
        if(KnockBlend<=0.f && !CatchUp && SupportStep>=0.f)
        {
            KnockTime=CrawlWeight=0.f;
            KnockPrevious.Reset();
        }
    }
    First=false;
    // A wing, tentacle or knee can sweep below the uphill side when
    // entering or leaving a downed pose. Verify the actual surface at
    // that point so a ledge cannot lift the body over empty space.
    if(SupportStep>=0.f && D.Ground && !D.Airborne && !D.Seated && D.Climb<0.f && D.Skid<0.f &&
        D.Floor.Z<.98f && KnockBlend<.2f && Visual!=FNightSwing::VisualId &&
        (Rig.IsRay() || Rig.IsOctopus() || (Rig.IsHuman() && D.Floor.Z<.88f)))
    {
        StuntSpace.From(Rig,Out);
        int Contact=INDEX_NONE;
        const float Gap=SlideSupport(Rig,StuntSpace.P,StuntSpace.Q,D.Floor,0.f,
            ClearSurfaceMask(Rig.Surface.Vertices.Num()),&Contact);
        if(Contact>=0)
        {
            const auto& Vertex=Rig.Surface.Vertices[Contact];
            Point At=Point::ZeroVector;
            for(int I=0;I<4 && Vertex.Weight[I];++I)
            {
                const int J=Vertex.Joint[I];
                At+=(StuntSpace.P[J]+StuntSpace.Q[J].RotateVector(Vertex.Bind-Rig.Rest[J]))*(Vertex.Weight[I]/255.f);
            }
            FNightGround::FPatch Patch;
            if(D.Ground->Sample(At,Patch))
            {
                const float Need=FMath::Min(Patch.Z-At.Z,-Gap/FMath::Max(.42f,D.Floor.Z));
                const float Nudge=Rig.IsHuman()?FMath::Clamp(Need,0.f,9.f)*Ease(.12f,.20f,1.f-D.Floor.Z):
                    FMath::Clamp(Need,0.f,24.f)*Ease(.02f,.05f,1.f-D.Floor.Z);
                Out.Root.Z+=Nudge;
                Out.Prop.Z+=Nudge;
            }
        }
    }
    return D.Knocked || (D.Seated && !D.Passenger) || D.Climb>=0?INDEX_NONE:Visual;
}

const TCHAR* FNightDrive::MalletLabel(int Index)
{
    static constexpr const TCHAR* Labels[]={
        TEXT("Free swing"),TEXT("Wall"),TEXT("Doorway"),TEXT("Angled wall"),
        TEXT("Upper wall"),TEXT("Low wall"),TEXT("Floorboards")};
    static_assert(UE_ARRAY_COUNT(Labels)==MalletTargets);
    return Labels[FMath::Clamp(Index,0,MalletTargets-1)];
}

FNightDrive FNightDrive::Rehearsal(float At,int Gun,int Profile)
{
    if(NightTravelLab::Has(Profile))return NightTravelLab::At(Profile,At,Gun).Pose;
    // Repeatable inputs for an in-engine stress test. Shared with the playable studio.
    float T=FMath::Fmod(At,12.f);
    FNightDrive D;
    D.Gun=Gun;
    if(Profile>=MalletPractice && Profile<MalletPractice+MalletTargets)
    {
        D.Gun=0;
        D.Mallet=true;
        const float Local=FMath::Max(0.f,T-MalletLead);
        // Finish the last recovery before the 12-second preview loops.
        D.Stroke=FMath::Min(11,FMath::FloorToInt(Local/MalletStep));
        D.Swing=FMath::Clamp((Local-D.Stroke*MalletStep)/FNightSwing::Seconds,0.f,1.f);
        D.Velocity.X=378.f*Ease(2.4f,2.82f,T)*(1.f-Ease(5.2f,5.87f,T));
        if(Profile>MalletPractice)
        {
            // Mirror the wall and deck probes. A rehearsed surface is in
            // performer space, with no colliders or hit events in the lab.
            struct FMark { float Depth,Bearing,Elevation; };
            static constexpr FMark Cases[]={
                {90.f,0.f,0.f},{38.f,0.f,0.f},{90.f,34.f,0.f},
                {132.f,0.f,24.f},{132.f,0.f,-31.f},{65.f,0.f,0.f}};
            static_assert(UE_ARRAY_COUNT(Cases)+1==MalletTargets);
            const auto& Spot=Cases[Profile-MalletPractice-1];
            if(Profile==MalletPractice+MalletTargets-1)
            {
                D.ToolNormal=-FVector3f::UpVector;
                D.ToolPoint=FVector3f(Spot.Depth,0.f,0.f);
                D.AimPitch=FMath::RadiansToDegrees(FMath::Atan2(-136.f,Spot.Depth));
            }
            else
            {
                D.ToolNormal=FVector3f::ForwardVector.RotateAngleAxis(Spot.Bearing,FVector3f::UpVector);
                D.ToolDepth=Spot.Depth;
                D.AimPitch=Spot.Elevation;
                const float X=Spot.Depth/D.ToolNormal.X;
                D.ToolPoint=FVector3f(X,0.f,136.f+X*FMath::Tan(FMath::DegreesToRadians(D.AimPitch)));
            }
            // Keep the rushing stance for the moving strike marker.
            return D;
        }
        D.AimPitch=24.f*FMath::Sin(2.97f*T)*Ease(1.95f,2.8f,T);
        return D;
    }
    D.Velocity.X=387.f*Ease(.38f,.88f,T)*(1.f-Ease(3.72f,4.17f,T));
    D.Velocity.Y=191.f*Ease(3.86f,4.27f,T)*(1.f-Ease(5.13f,5.62f,T));
    D.Aiming=T>=1.77f && T<5.45f;
    D.AimPitch=24.f*Ease(1.34f,2.63f,T)-45.f*Ease(2.71f,4.24f,T)+21.f*Ease(4.28f,5.46f,T);
    D.AimYaw=18.f*Ease(2.98f,3.6f,T)-31.f*Ease(3.85f,4.84f,T)+13.f*Ease(4.88f,5.4f,T);
    if(T>=2.25f && T<=3.41f)D.ShotAge=FMath::Fmod(T-2.25f,.29f);
    if(T>=4.4f && T<4.87f)D.ShotAge=T-4.4f;
    if(T>=5.7f && T<7.26f)D.Reload=(T-5.7f)/1.56f;
    D.Crouching=T>=5.04f && T<7.43f;
    D.Airborne=T>=7.97f && T<8.77f;
    if(D.Airborne)
    {
        const float Since=T-7.97f;
        D.Velocity.Z=473.f-1182.f*Since;
        if(D.Velocity.Z<0)D.FloorDistance=FMath::Max(0.f,Since*(473.f-591.f*Since));
    }
    D.Velocity.X+=565.f*Ease(7.63f,8.14f,T)*(1.f-Ease(9.4f,9.96f,T));
    if(T>=10.f && T<10.47f)D.HitAge=T-10.f;
    if(T>=10.62f && T<11.26f)D.Swap=(T-10.62f)/.64f;
    if(Profile>0)
    {
        D.Aiming=true;
        D.AimPitch=62.f*FMath::Sin(T*3.28f);
        D.AimYaw=34.f*FMath::Sin(T*2.35f);
    }
    if(Profile==2)
    {
        D.Floor=FVector3f(-.274f*FMath::Sin(T*1.038f),.23f*FMath::Cos(T*2.17f),1).GetSafeNormal();
        D.YawSpeed=76.f*FMath::Sin(2.38f*T);
        // Raise the floor toward the muzzle and look down at the same time.
        D.AimPitch=-34.f+31.f*FMath::Cos(T*3.82f);
    }
    if(Profile==3)
    {
        // Equip out of a running, crouched, overhead or reloading pose.
        D.Reload=-1;
        D.AimPitch*=.74f;
        const int Pass=FMath::FloorToInt(T/1.2f+.00001f);
        float Phase=T-1.2f*Pass;
        D.Swap=Phase>=.43f && Phase<.92f?(Phase-.43f)/.49f:-1.f;
        D.Gun=(Gun+Pass+(Phase>=.43f?1:0))%5;
    }
    if(Profile==4 || Profile==6)
    {
        // Follow a player from the glider through a heal to the result.
        // Include a cancelled heal so the handoff can be interrupted.
        D=FNightDrive();
        D.Gun=Gun;
        D.Gliding=T<1.4f;
        D.Airborne=D.Gliding;
        if(D.Airborne)D.FloorDistance=320.f*(1.4f-T);
        D.Velocity=FVector3f(306.f*(1.f-FMath::SmoothStep(2.1f,2.39f,T)),0,D.Gliding?-320.f:0.f);
        D.Aiming=(T>=1.4f && T<2.6f) || (T>=5.87f && T<7.33f);
        D.AimPitch=D.Aiming?-28.f+14.f*FMath::Sin(4.f*T):0;
        if(T>=2.85f && T<4.96f)D.Heal=(T-2.85f)/2.11f;
        if(T>=5.8f && T<5.94f)D.Heal=(T-5.8f)/2.11f;
        if(T>=6.52f && T<7.23f)D.Reload=(T-6.52f)/1.4f;
        if(T>=7.27f)
        {
            if(Profile==4)D.Win=T-7.27f;
            else D.Down=T-7.27f;
        }
    }
    if(Profile==5)
    {
        D=FNightDrive();
        D.Gun=Gun;
        D.Aiming=T>=7;
        D.Crouching=T>=9;
        float V=T<7?397.f:T<9?237.f:136.f;
        float Direction=HALF_PI*(1.f+FMath::SmoothStep(2.17f,3.f,T)+FMath::SmoothStep(4.3f,5.f,T)+
                                  FMath::SmoothStep(6.1f,7.f,T)+FMath::SmoothStep(8.f,9.f,T));
        D.Velocity=FVector3f(V*FMath::Cos(Direction),V*FMath::Sin(Direction),0.f);
        D.YawSpeed=42.f*FMath::Sin(4.f*T);
    }
#if !UE_BUILD_SHIPPING
    if(Profile>=8 && Profile<=11)
    {
        // Deliberately decouple the view from the gait and recording clock.
        // Include fast changes in view between successive replicated inputs.
        const float Phase=FMath::Fmod(T,.93f);
        D.Aiming=true;
        D.AimPitch=65.f*FMath::Cos(2.21f*T+.27f*Gun);
        D.AimYaw=54.f*FMath::Sin(3.13f*T-.83f*Gun);
        D.YawSpeed=242.f*FMath::Sin(3.13f*T);
        if(Profile==9)
        {
            D.AimPitch=(Phase>.38f?54.f:-54.f)+6.f*FMath::Sin(T);
            D.AimYaw=31.f*FMath::Cos(5.27f*T);
            D.Aiming=FMath::Fmod(T,2.37f)<1.84f;
        }
        if(Profile==10)
        {
            D.AimPitch=51.f+13.f*FMath::Sin(1.94f*T);
            D.AimYaw=52.f*FMath::Cos(2.18f*T);
            D.Crouching=FMath::Fmod(T,2.89f)>.91f;
            D.Reload=-1.f;
            const float Action=FMath::Fmod(T,3.45f);
            if(Action>=.92f && Action<1.33f)D.Heal=(Action-.92f)/2.11f;
            if(Action>=2.41f && Action<3.35f)D.Reload=(Action-2.41f)/1.46f;
        }
        if(Profile==11)
        {
            D.Aiming=Phase<.46f;
            D.AimPitch=43.f*FMath::Sin(T*4.92f);
            D.AimYaw=FMath::Fmod(T,2.12f)<1.06f?-36.f:36.f;
            D.YawSpeed=630.f*FMath::Cos(4.3f*T);
            D.Velocity.X=0;
            D.Velocity.Y=234.f*FMath::Sin(T*2.2f);
            D.ShotAge=FMath::Fmod(T,.48f);
        }
    }
    if(Profile==12)
    {
        // Check both directions from a dead stop. Each pivot winds up,
        // traverses the arc and comes to rest before the next one.
        D=FNightDrive();
        D.Gun=Gun;
        const int Pass=FMath::Clamp(int(T/2.f),0,5);
        const float Spin[]={80.f,-135.f,248.f,-360.f,540.f,-675.f};
        const float Phase=T-2.f*Pass;
        D.YawSpeed=Spin[Pass]*Ease(.16f,.46f,Phase)*(1.f-Ease(1.31f,1.76f,Phase));
        D.Crouching=Pass==2 || Pass==4;
        D.Aiming=(Pass%2)!=0;
        D.AimPitch=28.f*FMath::Cos(T*2.1f);
        D.AimYaw=22.f*FMath::Sin(T*3.05f);
    }
#endif
    if(Profile==7)
    {
        D=FNightDrive();
        D.Gun=Gun;
        D.Aiming=true;
        // Interrupt a reach, an extraction, a held cartridge, its return
        // and the final movement back to the fore-end while changing pitch.
        const int Attempt=FMath::Clamp(FMath::FloorToInt(T/2.4f),0,4);
        const float Cuts[]={.214f,.398f,.493f,.643f,.839f};
        const float Time=T-Attempt*2.4f-.265f;
        const float StopAt=Cuts[Attempt]*1.46f;
        if(Time>=0 && Time<StopAt)D.Reload=Time/1.46f;
        if(Time>=StopAt && Time<StopAt+.325f)D.ShotAge=Time-StopAt;
        D.Crouching=T>4.7f && T<7.3f;
        D.AimPitch=38.f*FMath::Sin(T*3.1f);
        D.AimYaw=22.f*FMath::Cos(T*2.78f);
        D.Velocity=FVector3f(110.f+95.f*FMath::Sin(2.f*T),0,0);
    }
    return D;
}

float FNightAnimator::PropGap(const FNightRig& Rig,const FNightFrame& Out,int Gun,FVector3f Normal)
{
    if(Gun<0 || Gun>=5 || Rig.Equipment[Gun].IsEmpty())return BIG_NUMBER;
    const Point Local=Out.PropRotation.UnrotateVector(Normal);
    float Lowest=BIG_NUMBER;
    for(const auto& P:Rig.Equipment[Gun])Lowest=FMath::Min(Lowest,Local|P);
    return (Normal|Out.Prop)+Out.PropScale*Lowest;
}

float FNightAnimator::HeadGap(const FNightRig& Rig,const FNightFrame& Out,int Gun) const
{
    return GunHeadGap(Rig,Out,Gun,Body.P[Head],Body.Q[Head]);
}

float FNightAnimator::GunHeadGap(const FNightRig& Rig,const FNightFrame& Out,int Gun,FVector3f Center,FQuat4f Facing)
{
    // Conservative bounds in prop coordinates for the stock, receiver, optic
    // and barrel. Positive values indicate separation from the sampled face.
    static const float Stocks[5]={0,17,28,30,32};
    static const float Muzzles[5]={22,37,59,64,82};
    const float Stock=Stocks[Gun],Tip=Muzzles[Gun];
    const Quat Inv=Out.PropRotation.Inverse();
    const Quat TurnToProp=Inv*Facing;
    const Point ToProp=Inv.RotateVector(Center-Out.Prop);
    float Best=MAX_flt;
    const float Scale=FMath::Max(.01f,Out.PropScale);
    auto Box=[](Point P,float X0,float X1,float Y,float Z0,float Z1)
    {
        return FMath::Max3(FMath::Max(X0-P.X,P.X-X1),FMath::Abs(P.Y)-Y,FMath::Max(Z0-P.Z,P.Z-Z1));
    };
    for(const Point& V:Rig.Face)
    {
        const Point P=(ToProp+TurnToProp.RotateVector(V))/Scale;
        float D=Box(P,-6,18,4,2,Gun==0?13.55f:16.4f);
        if(Gun)
        {
            D=FMath::Min(D,Box(P,-Stock-2.1f,0,3.7f,-1,12.6f));
            D=FMath::Min(D,Box(P,17,Tip,4.3f,4,14));
            if(Gun==4)D=FMath::Min(D,Box(P,-18,21,5.15f,16,26.1f));
            else D=FMath::Min(D,Box(P,-2.4f,2.4f,3.24f,16,20.9f));
        }
        Best=FMath::Min(Best,D);
    }
    return Best*Scale;
}

FVector3f FNightAnimator::ClearFace(const FNightRig& Rig,const FNightFrame& Out,int Gun,float Margin,float Softness) const
{
    // Support planes of the actual head versus compound prop bounds.
    // Blend near-equal planes to avoid an abrupt change from "in front"
    // to "at the side" as a player tilts the sights through eye height.
    if(Rig.Face.IsEmpty())return Point::ZeroVector;
    static const float Stocks[5]={0,17,28,30,32};
    static const float Muzzles[5]={22,37,59,64,82};
    const float Stock=Stocks[Gun],Tip=Muzzles[Gun];
    auto Gap=[&](Point Normal)
    {
        const Point Axis=Body.Q[Head].UnrotateVector(Normal);
        float Outer=-BIG_NUMBER;
        for(const Point& V:Rig.Face)Outer=FMath::Max(Outer,Axis|V);
        const Point U=Out.PropRotation.UnrotateVector(Normal);
        auto Closest=[&](float X0,float X1,float Y,float Z0,float Z1)
        {
            return FMath::Min(X0*U.X,X1*U.X)-FMath::Abs(U.Y)*Y+FMath::Min(Z0*U.Z,Z1*U.Z);
        };
        float Inner=Closest(-6,18,4,2,Gun==0?13.55f:16.4f);
        if(Gun)
        {
            Inner=FMath::Min(Inner,Closest(-Stock-2.1f,0,3.7f,-1,12.6f));
            Inner=FMath::Min(Inner,Closest(17,Tip,4.3f,4,14));
            Inner=FMath::Min(Inner,Gun==4?Closest(-18,21,5.15f,16,26.1f):Closest(-2.4f,2.4f,3.24f,16,20.9f));
        }
        if(Envelope>0.f)
        {
            // Make room for the next shape before the mesh changes. Once
            // hands overlap, both props share the more conservative limits.
            float Other=Closest(-6,18,4,2,16.4f);
            Other=FMath::Min(Other,Closest(-Stocks[EnvelopeGun]-2.1f,0,3.7f,-1,12.6f));
            Other=FMath::Min(Other,Closest(17,Muzzles[EnvelopeGun],4.3f,4,14));
            Other=FMath::Min(Other,EnvelopeGun==4?Closest(-18,21,5.15f,16,26.1f):Closest(-2.4f,2.4f,3.24f,16,20.9f));
            Inner=FMath::Lerp(Inner,FMath::Min(Inner,Other),Envelope);
        }
        return (Normal|(Out.Prop-Body.P[Head]))+Inner*Out.PropScale-Outer;
    };
    float Best=-1.e6f;
    Point Combined=Point::ZeroVector;
    // A dorsal rail has a long lever. Cross-fade eligible support planes
    // over an appreciable distance as elevation swings past the shoulder.
    const float Pocket=Rig.IsHuman()?1.f-Ease(.506f,.671f,Out.PropScale):0.f;
    const float Bias=Rig.Harness.Paired()?.38f:Rig.IsCrawler()?.069f:Rig.SideMount()?.17f:
        Rig.IsOctopus()?Softness*(1.23f-.93f*Ease(17.f,43.f,Twist)*Ease(2.f,18.f,Elevate)):1.23f-(Gun?.907f:.707f)*Pocket;
    auto Test=[&](Point Normal)
    {
        const float D=Gap(Normal);
        if(D>Best)
        {
            Combined=Normal+Combined*FMath::Exp((Best-D)*Bias);
            Best=D;
        }
        else Combined+=Normal*FMath::Exp((D-Best)*Bias);
    };
    if(Rig.IsHound())
    {
        for(float V:{-.78f,-.37f,0.f,.42f})Test(Unit(Point(0,1,V)));
    }
    else if(Rig.SideMount())
    {
        const Point Right=Body.Q[Rig.IsSerpent()?Neck:0].GetRightVector();
        const Point Arm=Out.PropRotation.GetRightVector();
        Test(Right);
        Test(Arm);
        for(float V:{-.85f,-.45f,-.24f,.24f,.45f,.85f})Test(Unit(Arm+V*Point::UpVector));
    }
    else if(Rig.Harness.Paired())
    {
        for(float Y:{0.f,-.38f,.38f})for(float Z:{0.f,-.5f,.45f})
            Test(Body.Q[0].RotateVector(Unit(Point(1.f,Y,Z))));
    }
    else if(Rig.IsCrawler())
    {
        Test(Point::UpVector);
        const Point Right=Out.PropRotation.GetRightVector();
        const Point Lift=Body.Q[0].GetUpVector();
        for(float V:{.35f,.75f,1.22f,2.6f})Test(Unit(Lift+V*Right));
        Test(Right);
        Test(Unit(Lift-.36f*Point::ForwardVector));
    }
    else if(Rig.IsRay())
    {
        Point Keel=-Out.PropRotation.GetUpVector();
        Test(Keel);
        Test(-Point::UpVector);
        for (float X:{-.86f,-.52f,-.26f,.26f,.52f,.86f})
            Test(Unit(Point(X,0,-1)));
    }
    else
    {
        for(float A:{0.f,.42f,.83f,1.2f,1.57f})
        {
            for(float Z:{-.92f,-.42f,0.f,.37f})
                Test(Unit(Point(FMath::Cos(A),FMath::Sin(A),Z)));
        }
        Test(Point(0,0,-1));
    }
    const Point Axis=Unit(Combined);
    const float Push=FMath::Clamp(Margin-Gap(Axis),0.f,Rig.IsHuman()?23.f:Rig.IsRay()?52.f:(Rig.IsCrawler() || Rig.SideMount())?64.f:34.f);
    return Push*Axis;
}
