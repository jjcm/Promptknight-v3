#include "NightAnimator.h"
#include "NightSupport.h"
#include "NightGround.h"
#include "NightCabin.h"
#include "NightSeat.h"
#include "NightSeatFold.h"
#include "NightSlide.h"

namespace
{
    float ActionWeight(float Phase,float Start,float End)
    {
        return FMath::SmoothStep(0.f,Start,Phase)*(1.f-FMath::SmoothStep(End,1.f,Phase));
    }
}

// Extracted performances are additive. The capsule, lip, steering column,
// firearm sockets and floor still have to agree in this particular frame.
void FNightAnimator::StuntPose(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Frame,float Dt)
{
    const bool Seat=D.Seated,Climb=D.Climb>=0,Skid=D.Skid>=0;
    if(!Seat && !Climb && Rig.IsHound())HasCoilPose=false;
    const bool Brace=D.Wall>0 && (D.Airborne || Rig.IsHuman()) && !Climb && !Seat && !Skid;
    if(!Brace && !Climb)
    {
        // The player can stop or turn away before jumping. Release the
        // last stride's setback in world space instead of snapping forward.
        if(Rig.IsHuman() && !HasLip && !LastEdgeOffset.IsNearlyZero() && !Seat && !Skid &&
           !D.Gliding &&
           D.Win<0.f && D.Down<0.f && Dt>0.f)
        {
            float Left=FMath::Max(0.f,LastEdgeOffset.Size()-575.f*Dt);
            // Ease out while drawing a weapon too. Finish before impact
            // even if a network update arrives midway through the wind-up.
            if(D.Swing>=0.f)
            {
                const float Remaining=FMath::Max(0.f,FNightSwing::Impact-.075f-D.Swing);
                Left=FMath::Min(Left,575.f*FNightSwing::Seconds*Remaining);
            }
            const Quat TurnBack(Point::UpVector,FMath::DegreesToRadians(-D.YawSpeed*Dt));
            LastEdgeOffset=TurnBack.RotateVector(LastEdgeOffset.GetSafeNormal()*Left);
            Frame.Root+=LastEdgeOffset;
            Frame.Prop+=LastEdgeOffset;
        }
        else LastEdgeOffset=Point::ZeroVector;
        OnEdge=HasLip=false;
    }
    const bool Kneel=Rig.IsHuman() && Crouch>.39f && D.Ground && !D.Airborne &&
                     D.Swing<0.f && !Seat && !Climb && !Brace;
    if((!Kneel && !Seat && !Climb && !Skid && !Brace) || D.Win>=0 || D.Down>=0)return;
    FRigSpace& S=StuntSpace;
    const Point Approach=D.Approach.GetSafeNormal2D(1.e-6f,Point::ForwardVector);
    const auto Place=[&](int I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        Point A=Point::ZeroVector;
        for(int J=0;J<4 && V.Weight[J]>0;++J)
        {
            const int Bone=V.Joint[J];
            A+=(S.P[Bone]+S.Q[Bone].RotateVector(V.Bind-Rig.Rest[Bone]))*float(V.Weight[J]);
        }
        return A*(1.f/255.f);
    };
    auto SettleKnees=[&]()
    {
        // Rotate the folded knee around the axis joining hip to planted
        // ankle. This keeps both feet and the weapon fixed. The crouch
        // following a slide shares the same pose at its first frame.
        if(!Kneel || Rig.Feet.Num()!=2)return;
        S.From(Rig,Frame);
        for(const auto& Foot:Rig.Feet)
        {
            const int Ankle=Foot.Bone,Knee=Rig.Parents[Ankle];
            if(Knee<=0 || Rig.Parents[Knee]<=0)continue;
            const int Hip=Rig.Parents[Knee];
            FNightGround::FPatch Patch;
            if(!D.Ground->Sample(S.P[Ankle],Patch))continue;
            const Point Spot(S.P[Ankle].X,S.P[Ankle].Y,Patch.Z);
            const Point Axis=(S.P[Ankle]-S.P[Hip]).GetSafeNormal();
            if(Axis.IsNearlyZero())continue;
            const Quat Shoe=S.Q[Ankle];
            float Turned=0.f;
            for(int Attempt=0;Attempt<3;++Attempt)
            {
                float Minimum=.08f;
                int Index=INDEX_NONE;
                for(int I:Shins)
                {
                    if(Rig.Surface.Vertices[I].Joint[0]!=Knee)continue;
                    const float Gap=(Place(I)-Spot)|Patch.Up;
                    if(Gap<Minimum){Minimum=Gap;Index=I;}
                }
                if(Index==INDEX_NONE)break;
                const auto& V=Rig.Surface.Vertices[Index];
                Point Lever=Point::ZeroVector;
                for(int K=0;K<4 && V.Weight[K];++K)
                {
                    const int B=V.Joint[K];
                    if(B!=Knee && B!=Hip)continue;
                    const Point Offset=S.P[B]-S.P[Hip]+S.Q[B].RotateVector(V.Bind-Rig.Rest[B]);
                    Lever+=Offset*(V.Weight[K]/255.f);
                }
                const float Rise=(Axis^Lever)|Patch.Up;
                if(FMath::Abs(Rise)<.4f)break;
                const float Step=FMath::Clamp((.16f-Minimum)/Rise,-.39f-Turned,.39f-Turned);
                if(FMath::Abs(Step)<.0001f)break;
                Turned+=Step;
                const Quat Rotate(Axis,Step);
                S.PointJoint(Rig,Hip,Rotate*S.Q[Hip],Frame);
                S.PointJoint(Rig,Knee,Rotate*S.Q[Knee],Frame);
                S.PointJoint(Rig,Ankle,Shoe,Frame);
            }
        }
    };
    if(!Seat && !Climb && !Skid && !Brace){SettleKnees();return;}
    if(Brace)
    {
        S.From(Rig,Frame);
        float Outer=0;
        for(int I:Rig.SwingHull.Sites)Outer=FMath::Max(Outer,Place(I)|Approach);
        if(Rig.IsHuman())
        {
            Outer+=6.f;
            const int Rib=Rig.Bone("chest");
            if(Rib>0)Outer=FMath::Max(Outer,(S.P[Rib]|Approach)+50.f);
            // Match the six cm inset of a real traversal lip. Until the
            // grab we only know the wall plane, so carry its normal here.
            LastLip=Approach*(6.f+FMath::Min(Outer+1.f,D.Wall));
        }
        LastEdgeOffset=-Approach*FMath::Max(0.f,Outer+1.f-D.Wall);
        Frame.Root+=LastEdgeOffset;
        Frame.Prop+=LastEdgeOffset;
        EdgePose.From(Rig,Frame);
        OnEdge=true;
        HasLip=false;
        return;
    }
    const float H=Rig.Dimensions.Z;
    const float Scale=FMath::Max(.35f,D.SeatScale);
    if(Seat)
    {
        WheelTime=FMath::Fmod(WheelTime+Dt*(.174f+.121f*D.Throttle),1.f);
    }
    const auto& Source=Seat?Rig.SteerTake:Climb?Rig.ClimbTake:Rig.SkidTake;
    const bool Captured=!Source.Frames.IsEmpty();
    const float T=Seat?WheelTime:FMath::Clamp(Climb?D.Climb:D.Skid,0.f,1.f);
    const float W=Seat?1.f:Climb?ActionWeight(T,.16f,.727f):Rig.IsHound()?ActionWeight(T,.291f,.634f):
        ActionWeight(T,Rig.IsOctopus()?.321f:.228f,.644f);
    if(W<.0001f && !Climb){SettleKnees();return;}
    if(Captured)Source.Sample(T,TakePose);
    const Point RootDelta=Captured?TakePose.Root:Point::ZeroVector;
    const Point Up=Point::UpVector,X=Point::ForwardVector,Y=Point::RightVector;
    const auto Lean=[](Point Axis,float Deg){return Quat(Axis,FMath::DegreesToRadians(Deg));};
    const auto Sample=[&](int I,float Amplitude)
    {
        if(!Captured || !TakePose.Rotations.IsValidIndex(I))return Quat::Identity;
        return Quat::Slerp(Quat::Identity,TakePose.Rotations[I],W*Amplitude).GetNormalized();
    };
    auto BodyMove=[&](Point Target,Quat Turn)
    {
        Frame.Prop=Target+Turn.RotateVector(Frame.Prop-Frame.Root);
        Frame.Root=Target;
        Frame.PropRotation=(Turn*Frame.PropRotation).GetNormalized();
        Frame.Rotations[0]=(Turn*Frame.Rotations[0]).GetNormalized();
    };
    constexpr float CoilLean=16.3f;
    if(Skid)
    {
        if(Captured)
        {
            // The harness is fitted on the moving rib cage. The slide
            // take can still turn that cage under a settled head, so keep
            // the prop in the same chest frame as the neck and muzzle.
            const bool Harness=Rig.IsHound() && !D.Mallet && Chest>0;
            Point Rail=Point::ZeroVector;
            Quat Mount=Quat::Identity;
            if(Harness)
            {
                S.From(Rig,Frame);
                Rail=S.Q[Chest].UnrotateVector(Frame.Prop-S.P[Chest]);
                Mount=S.Q[Chest].Inverse()*Frame.PropRotation;
            }
            // Preserve a complete optical pass down the unloaded arms, wings,
            // hind legs and tail. Equipment chains stay with their grip solver.
            for(int I=1;I<Frame.Rotations.Num();++I)
            {
                if(UpperJoints.Contains(I) || Rig.IsHuman() || Rig.IsRigid())continue;
                float Gain=Rig.IsOctopus()?.259f:Rig.IsRay()?.244f:Rig.IsSerpent()?.197f:.18f;
                if(D.Mallet)Gain*=.41f;
                Frame.Rotations[I]=(Frame.Rotations[I]*Sample(I,Gain)).GetNormalized();
            }
            if(Harness)
            {
                S.From(Rig,Frame);
                Frame.Prop=S.P[Chest]+S.Q[Chest].RotateVector(Rail);
                Frame.PropRotation=(S.Q[Chest]*Mount).GetNormalized();
            }
        }
        if(Rig.IsHuman())
        {
            // Leave the upper-body and prop in a single frame while the
            // lead skate and folded shin slide independently underneath.
            const float Back=W*FMath::Clamp(18.f-16.f*RootDelta.Z,13.f,25.f);
            const Quat Bank=Lean(Y,-Back)*Lean(X,4.f*W)*Sample(0,.121f);
            Point Low=Frame.Root;
            Low.X-=7.8f*W;
            Low.Z=FMath::Lerp(Low.Z,Rig.Rest[0].Z*(.365f+RootDelta.Z*.116f),W);
            BodyMove(Low,Bank);
            if(Chest>0 && !D.Mallet)
            {
                // Bank the pelvis and lower back, never the sight line. Carry
                // both equipment sockets through the exact thorax transform.
                S.From(Rig,Frame);
                const Point Pivot=S.P[Chest];
                const Quat Recover=Bank.Inverse();
                S.PointJoint(Rig,Chest,Recover*S.Q[Chest],Frame);
                Frame.Prop=Pivot+Recover.RotateVector(Frame.Prop-Pivot);
                Frame.PropRotation=(Recover*Frame.PropRotation).GetNormalized();
            }
            const float Gap=PropGap(Rig,Frame,D.Gun,D.Floor);
            if(Gap<2.5f)
            {
                const Point Shift=Up*FMath::Min(32.f*W,(2.5f-Gap)/FMath::Max(.61f,D.Floor.Z));
                BodyMove(Frame.Root+Shift,Quat::Identity);
            }
        }
        else
        {
            const float Roll=Rig.IsRay()?9.4f:Rig.IsOctopus()?CoilLean:Rig.IsHound()?.3f:Rig.IsSerpent()?1.2f:3.6f;
            const float Lift=Rig.IsOctopus()?-H*.182f:Rig.IsHound()?-H*.18f:Rig.IsCrawler()?-H*.087f:1.f;
            const Quat Tilt=Lean(Y,-Roll*W)*Sample(0,.075f);
            BodyMove(Frame.Root+Up*(Lift*W),Tilt);
        }
    }
    else
    {
        // Apply the measured counter-rotation of the neck, spine, leg
        // chains and distal links before solving the contact constraints.
        for(int I=1;I<Frame.Rotations.Num();++I)
        {
            float Gain=I==Head?.31f:I==Waist || I==Chest?.23f:Rig.IsHuman()?.37f:.469f;
            if(Seat)Gain*=.72f;
            Frame.Rotations[I]=(Frame.Rotations[I]*Sample(I,Gain)).GetNormalized();
        }
        if(Seat)
        {
            const float Pelvis=Rig.IsHuman()?88.f:Rig.IsHound()?117.f:Rig.IsCrawler()?110.f:Rig.IsRay()?134.f:
                Rig.IsOctopus()?119.f:121.f;
            const Point At=Point(Rig.IsHound()?-12.f:0.f,-D.Wheel*2.f,Pelvis)/Scale+RootDelta*(H*.038f);
            const float Tip=Rig.IsHound()?-18.f:Rig.IsHuman()?3.f:Rig.IsRay()?-6.f:0.f;
            Frame.Root=At;
            if(Rig.IsSerpent())
            {
                Frame.Root.X=11.f;
                Frame.Root.Z=79.f+FMath::Clamp(Rig.Rest[0].Z,11.f,18.f);
                Frame.Root.Y-=3.f;
            }
            Frame.Rotations[0]=(Lean(X,D.Wheel*4.5f)*Lean(Y,Tip+(Rig.IsCrawler()?Rig.Seat.Tilt:0.f))*Sample(0,.17f)).GetNormalized();
            if(Rig.IsHuman() && Waist>0 && Chest>0)
            {
                Frame.Rotations[Waist]=Lean(Y,5.7f)*Sample(Waist,.157f);
                Frame.Rotations[Chest]=Lean(Y,1.1f)*Sample(Chest,.15f);
            }
        }
        else
        {
            const float Rise=ActionWeight(T,.407f,.54f);
            const float Tip=Rig.IsHound()?-33.f+54.f*Rise:Rig.IsHuman()?40.f*Rise-2.f:
                Rig.IsRay()?-12.f+32.f*Rise:-11.f+21.f*Rise;
            const float Reach=Rig.IsHuman()?2.5f+17.f*Rise:Rig.IsRay()?6.f:11.f;
            const Point Toward=D.Ledge.GetSafeNormal2D(1.e-5f);
            const Point Lead=(D.Ledge.X>0.f && T<.57f)?Toward:X;
            Frame.Root+=W*(Lead*Reach+RootDelta*H*.08f);
            if(Rig.IsHuman())
            {
                const float Tuck=ActionWeight(T,.493f,.68f);
                Frame.Root.Z-=Tuck*FMath::Min(H*.211f,39.f);
            }
            Frame.Rotations[0]=(Lean(Y,Tip*W)*Sample(0,.235f)*Frame.Rotations[0]).GetNormalized();
        }
    }
    // Keep isolated gait prediction and foot locks out of a sliding stance.
    for(int J=0;J<Rig.Feet.Num();++J)Load[J]*=1.f-W;
    S.From(Rig,Frame);

    if(Skid && Rig.IsOctopus() && Head>0 && W>0.f)
    {
        // Tipping a tall mantle back while looking uphill can land the
        // back of the head on the slope and lever all six arms off it.
        // Give back just enough of the slide lean to keep the crown
        // clear. Face samples stop at the eyes, so use the full crown
        // from the melee hull, skinned with its original weights.
        // Turn both grips with it before the other arms settle below.
        const Point Rate=D.Floor^Y;
        const float RequiredDepth=4.f-Rig.Rest[0].Z;
        float Lift=0.f;
        for(int I:Rig.SwingHull.Sites)
        {
            if(Rig.Surface.Vertices[I].Joint[0]!=Head)continue;
            const Point Offset=Place(I)-S.P[0];
            const float Need=RequiredDepth-(Offset|D.Floor);
            if(Need<=0.f)continue;
            // A point close to the pitch axis barely moves with lean.
            // Leave that point to the regular support pass.
            const float Gain=Offset|Rate;
            if(Gain>0.f)Lift=FMath::Max(Lift,Need*Gain/(Gain*Gain+144.f));
        }
        if(Lift>0.f)
        {
            BodyMove(Frame.Root,Quat(Y,FMath::Min(Lift,FMath::DegreesToRadians(CoilLean*W))));
            S.From(Rig,Frame);
        }
    }

    const bool Animal=Rig.IsHound() || Rig.IsCrawler();
    const bool Follow=Climb && OnEdge && EdgePose.P.Num()==S.P.Num() && Dt>.00001f;
    const Point MovingEdge=Follow && HasLip?D.Ledge-LastLip:Point::ZeroVector;

    if(Follow)
    {
        // A rapid change of airborne pose is amplified at the end of a
        // wing or tail. Bound the absolute angular swing of every support
        // frame before placing the arms. The chain lengths stay unchanged.
        const float Fast=FMath::SmoothStep(.63f,.92f,T);
        for(int J=0;J<S.P.Num();++J)
        {
            if(LandingLinks[J])continue;
            // Keep the released arm intact until its own smoothing pass.
            // Turning the shoulder here while keeping the old local elbow
            // and wrist makes a large hand roll a second time on the way up.
            if(Rig.IsHuman() && T>.375f && (Arms[0].Shoulder==J || Arms[1].Shoulder==J))continue;
            const Quat Was=EdgePose.Q[J];
            const float MaxRate=Rig.IsRay()?6.4f:Rig.IsSerpent()?8.3f:Rig.IsOctopus()?10.f:13.8f;
            const float Limit=Dt*FMath::Lerp(J==0?FMath::Min(MaxRate,6.7f):MaxRate,33.f,Fast);
            const float Arc=Was.AngularDistance(S.Q[J]);
            const Quat Want=Arc<Limit?S.Q[J]:Quat::Slerp(Was,S.Q[J],Limit/Arc);
            S.PointJoint(Rig,J,Want,Frame);
        }
        S.From(Rig,Frame);
    }
    const float Rim=(D.Ledge|Approach)-6.f;
    const auto Target=[&](int K)
    {
        const float Side=K?-1.f:1.f;
        if(Seat)return NightCabin::Grip(K,D.Wheel)/Scale;
        const Point Face=D.Approach.GetSafeNormal(1.e-5f,X);
        const Point Right=Up^Face;
        const float Lateral=NightSupport::Span(Rig);
        return D.Ledge+Right*(Side*Lateral)+Up*NightSupport::Padding(Rig);
    };
    const float Catch=Rig.IsHound()?.181f:Rig.IsCrawler()?.204f:.162f;
    const float Reach=Seat?1.f:ActionWeight(T,Catch,.357f)*(1.f-FMath::SmoothStep(.395f,.591f,T));
    // Blend across the accessible side of the corner. Directly interpolating
    // rotations takes the short route through the face as the grip releases.
    auto Corner=[&](Point Rest,Point To,float Radius)
    {
        const float Lift=FMath::SmoothStep(.0f,Catch*.83f,T);
        const float Plant=FMath::SmoothStep(Catch*.42f,Catch,T);
        const float Release=FMath::SmoothStep(.389f,.657f,T);
        Point Goal=FMath::Lerp(Rest,To,Reach);
        const float Front=(Goal|Approach)-Rim;
        const float UpTo=To.Z+7.f*(1.f-Plant);
        const float Z=FMath::Lerp(Rest.Z,UpTo,Lift);
        Goal.Z=FMath::Lerp(Z,FMath::Max(Rest.Z,D.Ledge.Z+Radius),Release);
        Radius=FMath::Lerp(Radius,To.Z-D.Ledge.Z,Plant*(1.f-Release));
        if(Goal.Z<D.Ledge.Z+Radius && Front> -Radius)
        {
            if(T<Catch && Z<D.Ledge.Z+Radius)
                Goal-=Approach*(Front+Radius)*(1.f-Plant);
            else Goal.Z=D.Ledge.Z+Radius;
        }
        return Goal;
    };
    auto StartReach=[&](int Mount,int Tip,Point Goal)
    {
        if(!Follow)return Goal;
        // A pose can change from a hooked toe to a full reach in a
        // single sample. Approach the target relative to the shoulder
        // so the vault itself cannot be counted twice.
        const float Early=1.f-FMath::SmoothStep(.118f,.216f,T);
        const float Late=FMath::SmoothStep(.405f,.654f,T);
        float Rate=Animal?870.f:Rig.IsOctopus()?1120.f:983.f;
        Rate=FMath::Lerp(1820.f,Rate,FMath::Max(Early,Late));
        const Point PreviousTip=EdgePose.P[Tip]-EdgePose.P[Mount]+S.P[Mount];
        return PreviousTip+(Goal-PreviousTip).GetClampedToMaxSize(Dt*Rate);
    };
    auto Limb=[&](int Hip,int Bend,int End,Point Goal,Point Pole,float Amount,bool Level)
    {
        if(End<1 || Bend<1 || Hip<1 || Rig.Parents[End]!=Bend || Rig.Parents[Bend]!=Hip)return;

        if(Follow)
        {
            // Keep the elbow on its previous side of the chain at full
            // extension. A straight arm has no preferred bend direction.
            const Point Was=EdgePose.P[Bend]-EdgePose.P[Hip];
            const Point Line=(Goal-S.P[Hip]).GetSafeNormal(1.e-6f,Approach);
            const Point Around=(Was-Line*(Line|Was)).GetSafeNormal(1.e-6f);
            const Point Desire=(Pole-Line*(Line|Pole)).GetSafeNormal(1.e-6f);
            if(!Around.IsNearlyZero() && !Desire.IsNearlyZero())
            {
                const float PoleTurn=FMath::Atan2((Around^Desire)|Line,Around|Desire);
                const float BendRate=Rig.IsHuman() && !Level?
                    FMath::Lerp(35.f,13.7f,FMath::SmoothStep(.138f,.243f,T)):7.7f;
                const float MaxArc=Dt*FMath::Lerp(BendRate,22.f,FMath::SmoothStep(.39f,.61f,T));
                Pole=Quat(Line,FMath::Clamp(PoleTurn,-MaxArc,MaxArc)).RotateVector(Around);
            }
        }
        const Quat WasHip=Frame.Rotations[Hip],WasBend=Frame.Rotations[Bend],WasEnd=S.Q[End];
        S.TwoBones(Rig,Hip,Bend,End,Goal,Pole,Frame);
        Frame.Rotations[Hip]=Quat::Slerp(WasHip,Frame.Rotations[Hip],Amount).GetNormalized();
        Frame.Rotations[Bend]=Quat::Slerp(WasBend,Frame.Rotations[Bend],Amount).GetNormalized();
        for(int J:{Hip,Bend,End})S.Child(Rig,J,Frame);
        if(Follow)
        {
            // The bend direction fixes the joint positions but leaves
            // the axial roll unconstrained. Transport both frames along
            // their actual tangents before blending toward the source roll.
            for(int Index=0;Index<2;++Index)
            {
                const int J=Index?Bend:Hip,Next=Index?End:Bend;
                const Point Length=Rig.Rest[Next]-Rig.Rest[J];
                const Point Was=EdgePose.Q[J].RotateVector(Length).GetSafeNormal();
                const Point AlongNew=S.Q[J].RotateVector(Length).GetSafeNormal();
                const Quat Aligned=Quat::FindBetweenNormals(Was,AlongNew)*EdgePose.Q[J];
                const float Settle=FMath::Lerp(4.f,31.f,FMath::SmoothStep(.436f,.725f,T));
                S.PointJoint(Rig,J,Quat::Slerp(Aligned,S.Q[J],1.f-FMath::Exp(-Settle*Dt)),Frame);
            }
        }
        const Quat EndRoll=Level?Quat::Slerp(WasEnd,Quat::Identity,Amount):WasEnd;
        S.PointJoint(Rig,End,EndRoll,Frame);
    };
    if(Skid && Rig.IsHound())
    {
        // Solve the contact from the loaded sternum, before extending the
        // paws. Solving against a root below the ground flips both elbows.
        float Under=MAX_flt;
        for(int I:Rig.SwingHull.Sites)
        {
            const int Bone=Rig.Surface.Vertices[I].Joint[0];
            if(Bone==0 || Bone==Chest || Bone==Waist)Under=FMath::Min(Under,Place(I)|D.Floor);
        }
        // Solve the fore and hind legs in the same frame as the sternum.
        // A front paw can be well below the rear paw in world Z.
        const Point SlopeUp=D.Floor.GetSafeNormal(1.e-6f,Up);
        const Quat GroundFrame=Quat::FindBetweenNormals(Up,SlopeUp);
        const float Upward=FMath::Max(NightSlide::MinTerrainZ,SlopeUp.Z);
        float Raise=Under<MAX_flt?(1.85f-Under)/Upward:0.f;
        Raise=FMath::Max(Raise,(.64f*Rig.Rest[0].Z-(Frame.Root|SlopeUp))/Upward);
        // On long-legged dogs the forearm can hit the ground first and
        // lever all four paws into the air. Keep each shoulder high enough
        // to let the elbow clear the floor even with the body banked.
        for(int K=0;K<2;++K)
        {
            const int Shoulder=Rig.Bone(K?"shoulderL":"shoulderR");
            if(Shoulder<=0)continue;
            const float LongLeg=FMath::SmoothStep(.365f,.535f,Rig.Rest[Shoulder].Z/H);
            const float TargetZ=Rig.Rest[Shoulder].Z*(.708f-.044f*LongLeg);
            Raise=FMath::Max(Raise,(TargetZ-(S.P[Shoulder]|SlopeUp))/Upward);
        }
        if(!D.Mallet)Raise=FMath::Max(Raise,(2.5f-PropGap(Rig,Frame,D.Gun,D.Floor))/Upward);
        BodyMove(Frame.Root+Up*FMath::Clamp(Raise,0.f,H*.45f)*W,Quat::Identity);
        S.From(Rig,Frame);
        for(int K=0;K<4;++K)
        {
            const float Side=(K&1)?-1.f:1.f;
            const bool Lead=K<2;
            const int Paw=Rig.Bone(Lead?((K&1)?"frontL":"frontR"):((K&1)?"backL":"backR"));
            if(Paw<=0)continue;
            const int End=Rig.Parents[Paw];
            if(End<=0)continue;
            const int Mid=Rig.Parents[End];
            if(Mid<=0)continue;
            const int Origin=Rig.Parents[Mid];
            if(Origin<=0)continue;
            const float L=(Rig.Rest[End]-Rig.Rest[Mid]).Size()+(Rig.Rest[Mid]-Rig.Rest[Origin]).Size();
            const float Sign=Lead?1.f:-1.f;
            const float Stride=FMath::SmoothStep(.28f,.47f,L/H);
            const Quat Wrist=GroundFrame*Lean(Y,-Sign*((Lead?48.f:52.f)+1.f*Stride));
            const Point Toe=Wrist.RotateVector(Rig.Rest[Paw]-Rig.Rest[End]);
            const float Out=FMath::Max(L*.15f,(Rig.Rest[Paw].Y-Rig.Rest[Origin].Y)*Side+L*.048f);
            const Point Probe=S.P[Origin]+GroundFrame.RotateVector(Point(Sign*L*.77f,Side*Out,0.f))+Toe;
            FNightGround::FPatch Ground;
            const float Level=D.Ground && D.Ground->Sample(Probe,Ground)?
                (Point(Probe.X,Probe.Y,Ground.Z)|SlopeUp):0.f;
            const float Drop=Level+Rig.Rest[Paw].Z-(Toe|SlopeUp)+(Lead?-.14f:.39f)-(S.P[Origin]|SlopeUp);
            const float ExtentSq=FMath::Square(L*(Lead?.79f+.012f*Stride:.86f+.021f*Stride))-Drop*Drop-Out*Out;
            const float Run=Sign*FMath::Sqrt(FMath::Max(FMath::Square(L*.195f),ExtentSq));
            const Point To=S.P[Origin]+GroundFrame.RotateVector(Point(Run,Side*Out,Drop));
            // Use swing from the bind axes. A nearly straight joint can
            // otherwise inherit a half-turn of twist from the last footfall.
            const Quat Before=Frame.Rotations[Origin],Fold=Frame.Rotations[Mid],Heel=S.Q[End],Sole=S.Q[Paw];
            S.Q[Origin]=S.Q[Mid]=GroundFrame;
            S.TwoBones(Rig,Origin,Mid,End,To,GroundFrame.RotateVector(Point(-Sign*.84f,.23f*Side,-1.f)),Frame);
            Frame.Rotations[Origin]=Quat::Slerp(Before,Frame.Rotations[Origin],W).GetNormalized();
            Frame.Rotations[Mid]=Quat::Slerp(Fold,Frame.Rotations[Mid],W).GetNormalized();
            S.Child(Rig,Origin,Frame);
            S.Child(Rig,Mid,Frame);
            S.PointJoint(Rig,End,Quat::Slerp(Heel,Wrist,W),Frame);
            S.PointJoint(Rig,Paw,Quat::Slerp(Sole,GroundFrame*Lean(Y,Lead?-1.5f:3.f),W),Frame);
        }
        S.From(Rig,Frame);
    }
    if(Skid && Rig.IsOctopus())
    {
        // Keep the equipped coils on the gun. Let the other six trail,
        // unfurl and flatten from their base to the tip in sequence.
        for(const auto& Coil:Rig.Belly.Free)
        {
            if(!Coil.Valid || LandingLinks[Coil.Bones[4]])continue;
            for(int J=0;J<9;++J)
            {
                const int Bone=Coil.Bones[J],Next=Coil.Bones[J+1];
                // Keep each link's filmed direction as its reference. Using
                // the previous link's correction again here compounds a
                // small turn through all nine links, snapping the tip.
                const Quat CapturedTurn=S.Q[Bone];
                S.Child(Rig,Bone,Frame);
                const Point Old=CapturedTurn.RotateVector(Rig.Rest[Next]-Rig.Rest[Bone]);
                const float Len=Old.Size(),F=J/9.f;
                const Point Trail=Old-X*Len*(.22f+.45f*F);
                const Point SlopeLine=Trail-D.Floor*(D.Floor|Trail);
                // Each skin has a different resting belly height. Recreate
                // the shape of its arm on the inclined floor. Let the last
                // four links keep part of their natural upward curl.
                const float Level=J<5?Rig.Rest[Next].Z:
                    FMath::Lerp(Rig.Rest[Coil.Bones[5]].Z,Rig.Rest[Next].Z,.36f);
                const float Goal=(S.P[0]|D.Floor)-Rig.Rest[0].Z+Level-FMath::SmoothStep(0.f,.4f,F);
                const float Rise=FMath::Clamp(Goal-(S.P[Bone]|D.Floor),-Len*.68f,Len*.68f);
                const float Run=FMath::Sqrt(FMath::Max(0.f,Len*Len-Rise*Rise));
                // When the tip points straight through the slope its
                // projection has no stable direction. Fade the projected
                // component near that pole and keep the captured curl.
                const float PoleFloor=FMath::Max(1.e-5f,Len*Len*.16f);
                const float ScaleForSlope=Run*FMath::InvSqrt(FMath::Max(PoleFloor,SlopeLine.SizeSquared()));
                const Point Relax=SlopeLine*ScaleForSlope+D.Floor*Rise;
                Point To=FMath::Lerp(Old,Relax,.85f);
                // Preserve a component along the filmed tangent at tight
                // bends so a nearly vertical link cannot turn inside out.
                To+=Old*FMath::Max(0.f,.19f-(To|Old)/FMath::Max(.0001f,Old.SizeSquared()));
                const Quat Swing=Quat::FindBetweenNormals(Old.GetSafeNormal(1.e-6f,X),To.GetSafeNormal(1.e-6f,X));
                S.PointJoint(Rig,Bone,Quat::Slerp(CapturedTurn,Swing*CapturedTurn,W),Frame);
            }
        }
        S.From(Rig,Frame);
    }
    if(Seat && Rig.IsHuman() && Arms[0].IsBound && Arms[1].IsBound)
    {
        // Move the driver forward along the seat runners when a child or
        // a short-armed model would otherwise miss the steering wheel.
        float Need=0,High=0;
        for(int K=0;K<2;++K)
        {
            const auto& A=Arms[K];
            const float Length=(Rig.Rest[A.Elbow]-Rig.Rest[A.Shoulder]).Size()+
                (Rig.Rest[A.Wrist]-Rig.Rest[A.Elbow]).Size()+(Rig.Rest[A.Palm]-Rig.Rest[A.Wrist]).Size();
            const Point Delta=Target(K)-S.P[A.Shoulder];
            const float V=FMath::Clamp(-Delta.Z-Length*.47f,-10.f,19.f);
            High+=V*.5f;
            Need=FMath::Max(Need,Delta.X-FMath::Sqrt(FMath::Max(0.f,FMath::Square(Length*.887f)-FMath::Square(Delta.Z+V)-FMath::Square(Delta.Y))));
        }
        if(Rig.Seat.Height>0.f)
        {
            // Steering turns the shoulders. The hips stay planted on
            // the cushion instead of following the near hand forward.
            Frame.Root.X=Rig.Seat.Forward;
            Frame.Root.Z=Rig.Seat.Height;
        }
        else Frame.Root+=Point(FMath::Min(32.f,Need),0,-High);
        S.From(Rig,Frame);
    }
    if(Seat)
    {
        Frame.Root+=Rig.Seat.Shift;
        // Drivers with short arms and a large head lift their chin
        // independently of the shoulders. A serpent bends at its chest.
        if(!Rig.IsCrawler() && Rig.Seat.Tilt!=0.f)
        {
            const int Pivot=Rig.IsSerpent()?Chest:Neck>0?Neck:Head;
            if(Pivot>0)S.PointJoint(Rig,Pivot,Lean(Y,Rig.Seat.Tilt)*S.Q[Pivot],Frame);
        }
        S.From(Rig,Frame);
        if(Rig.IsSerpent())NightSeat::Coil(Rig,D,Frame,WheelTime,S);
        // A crouched rider inherits the resting weapon pose. Aim the
        // face down the track, independent of the angle of the spine.
        // Retain the driver's own filmed glances and the bank of the car.
        if(Head>0 && (Rig.IsHuman() || Rig.IsHound()))
        {
            const Quat FollowRoad=Lean(Up,13.f*D.Wheel)*Lean(X,D.Wheel*2.1f);
            const float Pitch=Rig.IsHound()?5.f:3.f;
            const Quat Face=FollowRoad*Lean(Y,Pitch+Rig.Seat.Tilt*.49f)*Sample(Head,.19f);
            S.PointJoint(Rig,Head,Face.GetNormalized(),Frame);
            S.From(Rig,Frame);
        }
    }
    if(Climb)
    {
        // Before solving the arm contacts, move around the outside of
        // the corner. Each sample may clear the face OR the deck. A single
        // world-space box would also push away a hand already over the lip.
        const float Arc=Rig.IsHound()?FMath::SmoothStep(.020f,.263f,T):
            Rig.IsCrawler()?FMath::SmoothStep(.026f,.415f,T):FMath::SmoothStep(.102f,.515f,T);
        const float Rise=FMath::Max(.001f,Arc),Back=FMath::Max(.001f,1.f-Arc);
        Point Adjust=Point::ZeroVector;
        if(Rig.IsHuman() || Animal)
        {
            // Let short forelimbs make their catch later on the high edge.
            // A lower edge calls for a much deeper bend at the waist.
            float Low=-500.f,High=500.f;
            for(int K=0;K<2;++K)
            {
                int A=0,B=0,C=0;
                float Extra=0;
                if(Animal)
                {
                    C=NightSupport::Forepaw(Rig,K);
                    if(C<1 || (B=Rig.Parents[C])<1 || (A=Rig.Parents[B])<1)continue;
                }
                else
                {
                    const auto& Arm=Arms[K];
                    if(!Arm.IsBound)continue;
                    A=Arm.Shoulder;B=Arm.Elbow;C=Arm.Wrist;
                    Extra=(Rig.Rest[C]-Rig.Rest[Arm.Palm]).Size()*.4f;
                }
                const Point Delta=Target(K)-S.P[A];
                const float Length=(Rig.Rest[A]-Rig.Rest[B]).Size()+(Rig.Rest[B]-Rig.Rest[C]).Size()+Extra;
                const float Z=FMath::Sqrt(FMath::Max(0.f,FMath::Square(Length*.93f)-Delta.SizeSquared2D()));
                Low=FMath::Max(Low,Delta.Z-Z);
                High=FMath::Min(High,Delta.Z+Z);
            }
            Adjust.Z=FMath::Clamp(Low>0?Low:FMath::Min(High,0.f),-38.f,Animal?61.f:25.f)*Reach;
            if(Animal)Adjust.Z*=FMath::SmoothStep(.019f,.199f,T);
        }
        float Need=0.f;
        for(int I:Rig.SwingHull.Sites)
        {
            if(LandingLinks[Rig.Surface.Vertices[I].Joint[0]])continue;
            const Point A=Place(I)+Adjust;
            const float Front=(A|Approach)+1.f-Rim,Down=D.Ledge.Z+1.f-A.Z;
            if(Front>0 && Down>0)Need=FMath::Max(Need,FMath::Min(Front/Back,Down/Rise));
        }
        Adjust+=Need*(Up*Rise-Approach*Back);
        if(OnEdge)
        {
            // Carry clearance across discontinuities in the sampled hull.
            // Only ease *out* of a correction, never into a solid surface.
            // The centre of a long tail travels much farther than the capsule.
            // Release the horizontal setback in time for the final stride.
            const float Allow=Dt*(Animal?425.f:344.f);
            float SideAllowance=Rig.IsSerpent()?Allow*(1.f+.56f*FMath::SmoothStep(.4f,.76f,T)):Allow;
            float PriorProjection=(LastEdgeOffset-Adjust)|Approach;
            if(Rig.IsHuman())
            {
                // Let the crossed arm clear the ribs before rotating over
                // the hands. Wide boxing gloves need a short counterweight.
                const float Wide=FMath::SmoothStep(34.f,46.f,Rig.GripSpan);
                const float Give=FMath::Lerp(18.f,-35.f,Wide);
                const float EaseIn=FMath::SmoothStep(.068f+.007f*Wide,.172f+.018f*Wide,T);
                SideAllowance=Dt*FMath::Lerp(Give,344.f,EaseIn);
                // On the catch frame the capsule can already have moved
                // several cm. Account for that movement exactly once.
                if(Follow && !HasLip)PriorProjection=(EdgePose.P[0]-LastLip+D.Ledge-Frame.Root-Adjust)|Approach;
            }
            const float Keep=FMath::Min(0.f,PriorProjection+SideAllowance);
            Adjust+=Approach*Keep;
            Adjust.Z=FMath::Max(Adjust.Z,LastEdgeOffset.Z-Allow);
        }

        if(Follow && HasLip)
        {
            // Measure the body's travel in the lip's frame. A constant
            // per-frame cap in capsule space would still allow two moves
            // in the same direction to add up to a one-frame leap.
            const Point From=EdgePose.P[0]+MovingEdge;
            const float Cap=FMath::Lerp(Rig.IsHound()?1080.f:884.f,Rig.IsSerpent()?822.f:688.f,FMath::SmoothStep(.208f,.55f,T));
            const Point To=Frame.Root+Adjust;
            const Point StepVector=(To-From).GetClampedToMaxSize(Cap*Dt);
            Point Safe=From+StepVector-Frame.Root;
            // A slower rise requires the shoulders to wait on the near
            // side. Look for the shortest safe combination of retreat
            // and lift without ever clamping into the solid.
            float Retreat=0,Raise=0,Together=0;
            for(int I:Rig.SwingHull.Sites)
            {
                if(LandingLinks[Rig.Surface.Vertices[I].Joint[0]])continue;
                const Point A=Place(I)+Safe;
                const float Front=(A|Approach)+.98f-Rim,Down=D.Ledge.Z+.98f-A.Z;
                if(Front<=0 || Down<=0)continue;
                Retreat=FMath::Max(Retreat,Front);
                Raise=FMath::Max(Raise,Down);
                Together=FMath::Max(Together,FMath::Min(Front,Down));
            }
            if(1.414f*Together<FMath::Min(Retreat,Raise))Safe+=(Up-Approach)*Together;
            else if(Retreat<Raise)Safe-=Approach*Retreat;
            else Safe.Z+=Raise;
            Adjust=Safe;
        }
        LastEdgeOffset=Adjust;
        OnEdge=true;
        Frame.Root+=Adjust;
        S.From(Rig,Frame);
    }
    if(Rig.IsHuman())for(int K=0;K<2;++K)
    {
        const float Side=K?-1.f:1.f;
        const int Hip=Rig.Bone(K?"hipL":"hipR"),Knee=Rig.Bone(K?"kneeL":"kneeR"),Ankle=Rig.Bone(K?"ankleL":"ankleR");
        if(Hip>0 && Knee>0 && Ankle>0)
        {
            const float Length=(Rig.Rest[Knee]-Rig.Rest[Hip]).Size()+(Rig.Rest[Ankle]-Rig.Rest[Knee]).Size();
            Point Goal;
            Quat ShoeTurn=Quat::Identity;
            const bool Forward=K==1;
            Point Bend(1.f,.28f*Side,.3f);
            if(Seat)
            {
                // Heels stay on the footboard. Clear the bulkhead on long boots.
                const float Heel=FMath::Clamp(4.5f+.37f*(Length-64.f),0.f,15.f);
                Goal=Point((Forward?59.f:63.f)-Heel,Side*18.4f,52.f)/Scale;
                // Short legs cannot span the whole footwell. Keep the
                // thigh above the front seam and let the foot hang under
                // the knee instead of reaching through the cushion.
                const float Thigh=(Rig.Rest[Knee]-Rig.Rest[Hip]).Size();
                const float Shin=Length-Thigh;
                const float Short=1.f-FMath::SmoothStep(50.f,82.f,Length);
                // A high booster with the pan pushed right up to the
                // steering column needs room for dangling knees below
                // the wheel. Let the thigh slope into the footwell.
                const float Lower=FMath::SmoothStep(13.f,26.f,S.P[Hip].X)*FMath::SmoothStep(84.f,97.f,S.P[Hip].Z);
                const Point Peg=S.P[Hip]+Point(Thigh*(.96f-.24f*Lower)+Shin*.11f,
                    (.43f+.24f*Lower)*(Goal.Y-S.P[Hip].Y),-.975f*Shin-.625f*Lower*Thigh);
                Goal=FMath::Lerp(Goal,Peg,Short);
                Bend=Point(.76f,Side*.34f,1.16f);
            }
            else if(Climb)
            {
                const float Lead=ActionWeight(T,.496f,.694f);
                const float Foot=Forward?Lead:ActionWeight(T,.72f,.825f);
                Goal=S.P[Hip]+Point((-.22f+.62f*Foot)*Length,.137f*Side*Length,(-.82f+.42f*Foot)*Length);
                const float Lift=Goal.Z-D.Ledge.Z-Rig.Rest[Ankle].Z;
                const float Near=(1.f-FMath::SmoothStep(.573f,.683f,T))*(1.f-FMath::SmoothStep(2.f,23.f,Lift));
                Goal-=Approach*(Near*FMath::Max(0.f,(Goal|Approach)-Rim+31.f));
                Goal.Z=FMath::Max(Goal.Z,Rig.Rest[Ankle].Z);
                Bend=Point(.39f,Side*1.04f,.336f);
            }
            else
            {
                // Distances are measured along the snow, independent of
                // camera bearing. Keep the recorded sideways knee motion.
                const Point Recorded=Sample(Hip,.84f).RotateVector(-Up);
                const Point ReachOnFlat((Forward?.801f:-.237f)+Recorded.X*.112f,
                                        Side*(Forward?.106f:.215f)+Recorded.Y*.13f,0.f);
                Goal=S.P[Hip]+ReachOnFlat*Length;
                Goal.Z=Rig.Rest[Ankle].Z+.4f;
                if(D.Ground)
                {
                    FNightGround::FPatch Patch;
                    if(D.Ground->Sample(Goal,Patch))Goal.Z+=FMath::Clamp(Patch.Z,-27.f,30.f);
                }
                if(!Forward)Bend=Point(.72f,.71f*Side,-.32f);
                Bend+=Recorded*.175f;

                const Point N=D.Floor.GetSafeNormal(1.e-6f,Up);
                const float FollowBank=FMath::SmoothStep(.005f,.104f,1.f-N.Z);
                if(FollowBank>0.f)
                {
                    const Quat Plane=Quat::FindBetweenNormals(Up,N);
                    const Quat SoleTurn=Plane*Lean(Y,Forward?-6.f:3.f);
                    float Height=Rig.Rest[Ankle].Z+.95f;
                    for(const auto& Foot:Rig.Feet)if(Foot.Bone==Ankle)
                    {
                        float Low=MAX_flt;
                        const Point Axis=SoleTurn.UnrotateVector(N);
                        for(const Point Pad:Foot.Support)Low=FMath::Min(Low,Pad|Axis);
                        if(Low!=MAX_flt)Height=.95f-Low;
                    }
                    const float Lower=FMath::Max(.13f*Length,(S.P[Hip]|N)-Height);
                    const float Span=FMath::Sqrt(FMath::Max(.02f*Length*Length,FMath::Square(.968f*Length)-Lower*Lower));
                    const Point Track=Plane.RotateVector((ReachOnFlat*Length).GetClampedToMaxSize(Span));
                    const Point OnBank=S.P[Hip]+Track-N*Lower;
                    Goal=FMath::Lerp(Goal,OnBank,FollowBank);
                    Bend=FMath::Lerp(Bend,Plane.RotateVector(Bend),FollowBank);
                    ShoeTurn=Quat::Slerp(Quat::Identity,SoleTurn,FollowBank*W);
                }
            }
            Limb(Hip,Knee,Ankle,Goal,Bend,W,true);
            if(Skid)S.PointJoint(Rig,Ankle,ShoeTurn*S.Q[Ankle],Frame);
        }
    }
    if(Climb && Rig.IsHuman())
    {
        // The knees have their own track. Account for the inside knee of
        // the leading leg and the toe of the folded leg before loading the arms.
        S.From(Rig,Frame);
        float Need=0.f;
        const float Arc=FMath::SmoothStep(.177f,.478f,T);
        for(int I:Rig.SwingHull.Sites)
        {
            if(LandingLinks[Rig.Surface.Vertices[I].Joint[0]])continue;
            const Point A=Place(I);
            const float Front=(A|Approach)+.96f-Rim,Down=D.Ledge.Z+.96f-A.Z;
            Need=FMath::Max(Need,FMath::Min(Front/FMath::Max(.01f,1.f-Arc),Down/FMath::Max(.01f,Arc)));
        }
        const Point Guard=Need*(Up*Arc-Approach*(1.f-Arc));
        Frame.Root+=Guard;
        S.From(Rig,Frame);
    }
    // Solve the pad, glove or claw against the two faces using the actual
    // weighted vertices, including cuffs wider than the end of the arm.
    auto PadCorrection=[&](int K)
    {
        if(!Climb)return Point::ZeroVector;
        const float Arc=FMath::SmoothStep(Catch*.39f,Catch*.94f,T);
        float Need=0,Above=MAX_flt;
        S.From(Rig,Frame);
        for(int I:LandingSites[K])
        {
            const Point A=Place(I);
            const float Front=(A|Approach)-Rim+.19f,Down=D.Ledge.Z+.19f-A.Z;
            if(Front>.5f)Above=FMath::Min(Above,-Down);
            if(Front>0 && Down>0)
                Need=FMath::Max(Need,FMath::Min(Front/FMath::Max(.005f,1.f-Arc),Down/FMath::Max(.005f,Arc)));
        }
        if(Need==0 && Above>.4f && Above<16.f)
            Need=-Above*FMath::SmoothStep(Catch*.79f,Catch,T)*(1.f-FMath::SmoothStep(.331f,.407f,T));
        return (Up*Arc-Approach*(1.f-Arc))*Need;
    };
    if(Rig.IsHuman() && !Skid)for(int K=0;K<2;++K)
    {
        const float Side=K?-1.f:1.f;
        const auto& Arm=Arms[K];
        if(!Arm.IsBound || (!Seat && T>.658f))continue;
        Point Center=Target(K);
        const Point SideDir=(Up^Approach)*Side;
        const float ReturnArm=Climb?FMath::SmoothStep(.18f,.342f,T)*(1.f-FMath::SmoothStep(.5f,.648f,T)):0.f;
        const float Free=Climb?FMath::SmoothStep(.278f,.402f,T)*(1.f-FMath::SmoothStep(.485f,.65f,T)):0.f;
        if(Climb)
        {
            // Separate the crossed support hand from the weapon as the arms
            // come up. Clear the shoulder before reaching over the rim.
            const Point Loose=Corner(S.P[Arm.Palm],Center,13.f);
            const float Across=(Loose-S.P[Arm.Shoulder])|SideDir;
            const float Open=FMath::SmoothStep(0.f,.086f,T)*(1.f-FMath::SmoothStep(.086f,.186f,T));
            Center=StartReach(Arm.Shoulder,Arm.Palm,Loose+SideDir*(Open*FMath::Max(0.f,7.f-Across)));
            // Pass outside the ribs as the torso moves over the hands.
            Center+=SideDir*(9.f*Free);
        }
        // As the upper hand rides over the wheel, turn the wrist inward
        // and flare the elbow. Keep the palm on the same spot on the grip.
        const float HighGrip=Seat?FMath::SmoothStep(0.f,11.f,Center.Z-float(NightCabin::Hub.Z-NightCabin::Hip.Z+88.)):0.f;
        if(HighGrip>0.f && Rig.Seat.Tilt==0.f)Center+=Point(NightCabin::Column)*(.9f*HighGrip);
        const Point HandDir=Seat?(Rig.Seat.Tilt<0?Point(1.f,-Side*.16f,-.16f):Point(1.f,-Side*(.19f+.18f*HighGrip),-.34f-.14f*HighGrip)):FMath::Lerp(
            (S.P[Arm.Palm]-S.P[Arm.Wrist]).GetSafeNormal(1.e-6f,X),Approach-Up*(.09f+.5f*Free),Reach).GetSafeNormal(1.e-6f,X);
        const float Grip=(Rig.Rest[Arm.Palm]-Rig.Rest[Arm.Wrist]).Size();
        Point Wrist=Center-Grip*HandDir.GetSafeNormal();
        if(Seat && Rig.Seat.Reach && Arm.Clavicle>0 && Rig.Parents[Arm.Shoulder]==Arm.Clavicle)
        {
            const Point From=S.P[Arm.Clavicle];
            const Point Bar=S.P[Arm.Shoulder]-From;
            const Point To=Wrist-From;
            const float Span=Bar.Size(),Distance=To.Size();
            const float Radius=(Rig.Rest[Arm.Elbow]-Rig.Rest[Arm.Shoulder]).Size()+
                (Rig.Rest[Arm.Wrist]-Rig.Rest[Arm.Elbow]).Size();
            if(Span>1.f && Distance>1.f && Radius>1.f)
            {
                // Move the shoulder only as far as the intersection of
                // the collarbone and the slightly flexed arm will allow.
                const Point Axis=To/Distance;
                const float Cos=FMath::Clamp((Bar|Axis)/Span,-1.f,1.f);
                const float Need=(Span*Span+Distance*Distance-FMath::Square(Radius*.952f))/(2.f*Span*Distance);
                if(Need>Cos)
                {
                    const float Angle=FMath::Acos(Cos);
                    const float Bring=FMath::Max(Angle-1.10f,FMath::Acos(FMath::Max(Cos,FMath::Min(.997f,Need))));
                    const Point Bend=(Bar-Axis*(Span*Cos)).GetSafeNormal(1.e-6f,Y*Side);
                    const Point Direction=Axis*FMath::Cos(Bring)+Bend*FMath::Sin(Bring);
                    S.AimJoint(Rig,Arm.Clavicle,Arm.Shoulder,From+Direction*Span,Frame);
                    S.Child(Rig,Arm.Shoulder,Frame);
                }
            }
        }
        const float Lay=Climb?ActionWeight(T,Catch*.693f,.229f)*(1.f-FMath::SmoothStep(.408f,.613f,T)):0.f;
        if(Climb)
        {
            // Release the trigger grip and spread the fingers across the rim.
            for(int I=0;I<Arm.Digits.Num();++I)
            {
                const int Digit=Arm.Digits[I];
                if(Digit<1)continue;
                const Quat Open=Arm.ShelfFingers.IsValidIndex(I)?Arm.ShelfFingers[I]:Quat::Identity;
                Frame.Rotations[Digit]=Quat::Slerp(Frame.Rotations[Digit],Open,Lay).GetNormalized();
            }
            Frame.Rotations[Arm.Palm]=Quat::Slerp(Frame.Rotations[Arm.Palm],Quat::Identity,Lay).GetNormalized();
        }
        for(int Pass=0;Pass<4;++Pass)
        {
            const float LoadArm=Climb?FMath::SmoothStep(.094f,.19f,T)*(1.f-FMath::SmoothStep(.285f,.392f,T)):0.f;
            const Point Pole(-.63f-1.8f*ReturnArm-LoadArm,Side*(.86f+2.1f*LoadArm+.53f*HighGrip),-1.17f+.45f*ReturnArm+.85f*LoadArm+.37f*HighGrip);
            Limb(Arm.Shoulder,Arm.Elbow,Arm.Wrist,Wrist,Pole,1.f,false);
            S.AimJoint(Rig,Arm.Wrist,Arm.Palm,S.P[Arm.Wrist]+HandDir*Grip,Frame);
            if(Climb && Pass==0 && Arm.ShelfFingers.Num())
            {
                // Aiming from wrist to palm fixes two axes. Set the remaining
                // roll from the line across the knuckles, index toward thumb.
                const float Flat=FMath::SmoothStep(.035f,.188f,T)*(1.f-FMath::SmoothStep(.38f,.62f,T));
                const Point Axis=HandDir.GetSafeNormal();
                const Point Across=S.Q[Arm.Wrist].RotateVector(Arm.Knuckles);
                const Point Inward=(Axis^Up)*Side;
                const float Along=(Across|Inward)-(Across|Axis)*(Inward|Axis);
                const float Cross=(Across^Inward)|Axis;
                if(FMath::Square(Along)+FMath::Square(Cross)>1.e-8f)
                {
                    const Quat TwistHand(Axis,FMath::Atan2(Cross,Along)*Flat);
                    S.PointJoint(Rig,Arm.Wrist,TwistHand*S.Q[Arm.Wrist],Frame);
                }
            }
            S.Child(Rig,Arm.Palm,Frame);
            if(Seat || Pass==3)break;
            Point Fix=PadCorrection(K);
            if(Fix.SizeSquared()<.01f)break;
            Wrist+=Fix.GetClampedToMaxSize(15.f);
        }
    }
    if(Climb && Rig.IsHuman() && T<.66f)
    {
        // Let the forearm absorb wrist twist while the palm stays on the shelf.
        // Project both neighbouring rotations onto the forearm axis. The
        // squared quaternion agreement is a sinusoid, independent of sign.
        S.From(Rig,Frame);
        const float Set=FMath::SmoothStep(.025f,.157f,T)*(1.f-FMath::SmoothStep(.445f,.66f,T));
        const float Step=Set*(1.f-FMath::Exp(-12.f*Dt));
        for(const auto& A:Arms)
        {
            if(!A.IsBound || A.Along.IsNearlyZero())continue;
            const Quat Hand=S.Q[A.Wrist],Basis=S.Q[A.Elbow];
            const Quat Tangent=Basis*Quat(A.Along.X,A.Along.Y,A.Along.Z,0.f);
            float Along=.16f,Side=0.f;
            for(const Quat& TargetRotation:{S.Q[A.Shoulder],Hand})
            {
                const float U=Basis|TargetRotation,V=Tangent|TargetRotation;
                Along+=U*U-V*V;
                Side+=2.f*U*V;
            }
            const float RollBy=FMath::Clamp(FMath::Atan2(Side,Along),-1.04f,1.04f);
            S.PointJoint(Rig,A.Elbow,Basis*Quat(A.Along,RollBy*Step),Frame);
            S.PointJoint(Rig,A.Wrist,Hand,Frame);
            S.Child(Rig,A.Palm,Frame);
        }
    }
    // The corgi's front paws stay on the wheel. A crawly's pincers have
    // a shorter reach than humanoid forearms. The shoulders remain fixed.
    if(!Skid && Animal && (Seat || T<.658f))
    {
        for(int K=0;K<2;++K)
        {
            const int Paw=NightSupport::Forepaw(Rig,K);
            if(Paw<1)continue;
            const int Elbow=Rig.Parents[Paw];
            if(Elbow<1)continue;
            const int Shoulder=Rig.Parents[Elbow];
            if(Shoulder<1)continue;
            const int Anchor=Rig.IsHound() && Rig.Parents[Shoulder]>0?Rig.Parents[Shoulder]:Shoulder;
            Point Goal=Seat?Target(K):StartReach(Anchor,Paw,Corner(S.P[Paw],Target(K),10.f));
            const float Side=K?-1.f:1.f;
            const Point Pole=Rig.IsCrawler()?Point(-.65f,Side*1.24f,.31f):Point(-1.f,Side*.46f,-.44f);
            if(Seat && Rig.IsHound() && Anchor>0 && Anchor!=Shoulder)
            {
                // In a paw chain the carpus is an extra joint. Put it on
                // the driver's side of the rim. Project that direction
                // onto the cone reachable by the two bones above it.
                const float Upper=Point::Dist(Rig.Rest[Anchor],Rig.Rest[Shoulder]);
                const float Lower=Point::Dist(Rig.Rest[Shoulder],Rig.Rest[Elbow]);
                const float Foot=Point::Dist(Rig.Rest[Elbow],Rig.Rest[Paw]);
                const Point Finger=Goal;
                const Point Normal(NightCabin::Column);
                const NightCabin::FRim Handle(K,D.Wheel);
                const auto FootPose=Lean(Y,-12.f)*Lean(X,6.f*D.Wheel)*Sample(Paw,.15f);
                float Offset=8.5f;
                for(int Pass=0;Pass<3;++Pass)
                {
                    Goal=Finger+Offset*Normal;
                    const Point Back=S.P[Anchor]-Goal;
                    const float Length=FMath::Max(Back.Size(),.01f);
                    const Point Toward=Back/Length;
                    const Point Press=(Point(NightCabin::Column)+Y*Side*.13f).GetSafeNormal();
                    const float Radius=FMath::Max(.01f,Upper+Lower-.03f);
                    const float Projection=FMath::Clamp((Length*Length+Foot*Foot-Radius*Radius)/
                        FMath::Max(.001f,2.f*Length*Foot),-1.f,1.f);
                    Point Angle=Press;
                    if((Press|Toward)<Projection)
                    {
                        const Point Axis=(Press-Toward*(Press|Toward)).GetSafeNormal(.0001f,-X);
                        Angle=Toward*Projection+Axis*FMath::Sqrt(FMath::Max(0.f,1.f-Projection*Projection));
                    }
                    const Point Carpus=Goal+Angle*Foot;
                    // Solve from the bind roll on every pass. Carrying
                    // the weapon pose into a folded elbow can invert an
                    // almost straight forearm in the middle of a turn.
                    S.PointJoint(Rig,Anchor,Quat::Identity,Frame);
                    S.PointJoint(Rig,Shoulder,Quat::Identity,Frame);
                    S.PointJoint(Rig,Elbow,Quat::Identity,Frame);
                    Limb(Anchor,Shoulder,Elbow,Carpus,Point(-1.2f,.46f*Side,.08f),1.f,false);
                    S.AimJoint(Rig,Elbow,Paw,Goal,Frame);
                    S.Child(Rig,Paw,Frame);
                    S.PointJoint(Rig,Paw,FootPose,Frame);
                    if(Pass==2)break;
                    // Bring the soft pad to the three actual leather sections.
                    // Work on its weighted surface in the wheel plane, with
                    // a small compression allowance so a toe can curl around.
                    float Pressure=-1.e4f;
                    for(int Site:LandingSites[K])
                    {
                        const int Joint=Rig.Surface.Vertices[Site].Joint[0];
                        if(Joint!=Paw && Joint!=Elbow)continue;
                        const Point V=Place(Site);
                        const float Depth=(V-Finger)|Normal;
                        const float R2=Handle.DistanceSquared((V-Normal*Depth)*Scale);
                        if(R2<5.29f)Pressure=FMath::Max(Pressure,FMath::Sqrt(5.29f-R2)-Depth);
                    }
                    const float Next=FMath::Clamp(Offset+Pressure-2.85f,0.f,13.f);
                    if(FMath::Abs(Next-Offset)<.35f)break;
                    Offset=Next;
                }
                continue;
            }
            for(int Pass=0;Pass<4;++Pass)
            {
                if(Rig.IsHound() && Anchor!=Shoulder)
                {
                    // The fourth joint is the paw. Solve shoulder to elbow
                    // to paw with the carpus slightly flexed. Let the bend
                    // open near full extension. An unrestrained wrist can
                    // otherwise double back as the paw crosses the chest.
                    const Point Upper=Rig.Rest[Shoulder]-Rig.Rest[Anchor];
                    const Point Lower=Rig.Rest[Elbow]-Rig.Rest[Shoulder];
                    const Point Foot=Rig.Rest[Paw]-Rig.Rest[Elbow];
                    const float A=Upper.Size(),B=Lower.Size(),C=Foot.Size();
                    const Point Line=Goal-S.P[Anchor];
                    const float Dst=FMath::Max(.001f,Line.Size());
                    const Point Axis=Line.GetSafeNormal(1.e-6f,Up);
                    // Carry the elbow under the reach. An overhead paw has
                    // the opposite forward pole to a paw below the chest.
                    const Point Bend=Approach*Axis.Z-Up*(Axis|Approach)+Y*(Side*.52f);
                    Point Out=(Bend-Axis*(Bend|Axis)).GetSafeNormal(1.e-6f,Side*Y);
                    if(Follow && T>.223f)
                    {
                        const Point Was=EdgePose.P[Shoulder]-EdgePose.P[Anchor];
                        const Point Prior=Was-Axis*(Was|Axis);
                        if(Prior.Size()>.012f*A)
                        {
                            const Point UnitArm=Prior.GetSafeNormal();
                            const float Angle=FMath::Atan2((UnitArm^Out)|Axis,UnitArm|Out);
                            const float PoleArc=Dt*FMath::Lerp(30.f,22.f,FMath::SmoothStep(.392f,.628f,T));
                            Out=Quat(Axis,FMath::Clamp(Angle,-PoleArc,PoleArc)).RotateVector(UnitArm);
                        }
                    }
                    const float Arc=.86f*(1.f-FMath::SmoothStep(.69f,.99f,Dst/FMath::Max(.01f,A+B+C)));
                    const float Total=FMath::Sqrt(B*B+C*C+2.f*B*C*FMath::Cos(Arc));
                    const float Along=FMath::Clamp((Dst*Dst+A*A-Total*Total)/(2.f*Dst),-.54f*A,A);
                    const Point FirstBone=Axis*Along+Out*FMath::Sqrt(FMath::Max(0.f,A*A-Along*Along));
                    const Point Next=(Line-FirstBone).GetSafeNormal(1.e-6f,Axis);
                    const Point Lift=(Out-Next*(Out|Next)).GetSafeNormal(1.e-6f,Up);
                    const float Rise=C*FMath::Sin(Arc)/FMath::Max(.01f,Total);
                    const Point SecondBone=Next*FMath::Sqrt(FMath::Max(0.f,1.f-Rise*Rise))-Lift*Rise;
                    const Point ThirdBone=(Next*Total-SecondBone*B).GetSafeNormal(1.e-6f,Next);
                    S.PointJoint(Rig,Anchor,Quat::FindBetweenVectors(Upper,FirstBone),Frame);
                    S.PointJoint(Rig,Shoulder,Quat::FindBetweenVectors(Lower,SecondBone),Frame);
                    const Quat Knuckle=Quat::FindBetweenVectors(Foot,ThirdBone);
                    S.PointJoint(Rig,Elbow,Knuckle,Frame);
                    const float BendAngle=Knuckle.AngularDistance(Quat::Identity);
                    S.PointJoint(Rig,Paw,Quat::Slerp(Knuckle,Quat::Identity,
                        FMath::Min(1.f,1.12f/FMath::Max(.01f,BendAngle))),Frame);
                }
                else Limb(Shoulder,Elbow,Paw,Goal,Pole,1.f,Climb);
                if(Seat || Pass==3)break;
                Point Fix=PadCorrection(K);
                if(Fix.SizeSquared()<.01f)break;
                Goal+=Fix.GetClampedToMaxSize(14.f);
            }
        }
    }
    if(Rig.IsOctopus() && !Skid)for(int K=0;K<2;++K)
    {
        const auto& Coil=Arms[K];
        if(!Coil.IsBound)continue;
        // Equal-length constraints use the measured length of each segment.
        // The last two joints curve around the edge instead of ending at it.
        const auto& Link=Coil.Links;
        Point Path[10],RestPath[10];float Len[10]{};
        for(int J=0;J<10;++J)
        {
            RestPath[J]=Path[J]=S.P[Link[J]];
            if(J)Len[J]=(Path[J]-Path[J-1]).Size();
        }
        const Point StartPoint=Path[0],End=Seat?Target(K):StartReach(Link[0],Link[7],Corner(Path[7],Target(K),12.f));
        // A free coil folds to the outside of the shoulder. Starting each
        // reach on this side of the arm prevents the two mirror solutions
        // from alternating when the forearm is almost straight.
        const Point SideAxis=(K?-1.f:1.f)*(Up^Approach);
        if(Seat || Climb)
        {
            float Length=0.f;
            for(int J=1;J<=7;++J)Length+=Len[J];
            float Along=0.f;
            const Point Axis=(End-StartPoint).GetSafeNormal(1.e-6f,Approach);
            // In a vehicle the long coils bow to the outside of the
            // steering column. Starting at the weapon pose would fold the
            // slack through the hub and wrap a second joint around it.
            const Point Outside=Seat?SideAxis-X*.86f-Up*.28f:SideAxis-Approach*.39f+Up*.17f;
            const Point Bow=(Outside-Axis*(Outside|Axis)).GetSafeNormal(1.e-6f,SideAxis);
            const float Slack=FMath::Sqrt(FMath::Max(0.f,Length*Length-Point::DistSquared(End,StartPoint)));
            const float Shape=Seat?1.f:ActionWeight(T,.13f,.398f);
            if(Seat)
            {
                // A loose seven-link arm has many solutions with the same
                // grip. Start from a circular bow with measured segment
                // lengths so none of the excess reach lands in one elbow.
                const float SpanTarget=Point::Dist(StartPoint,End);
                float Low=0.f,High=5.86f;
                for(int Trial=0;Trial<12;++Trial)
                {
                    const float Span=.5f*(Low+High);
                    float XSum=0.f,YSum=0.f,Walk=0.f,Sn[8],Cs[8];
                    for(int J=1;J<=7;++J)
                    {
                        const float Theta=Span*(.5f-(Walk+.5f*Len[J])/FMath::Max(1.f,Length));
                        FMath::SinCos(&Sn[J],&Cs[J],Theta);
                        XSum+=Cs[J]*Len[J];
                        YSum+=Sn[J]*Len[J];
                        Walk+=Len[J];
                    }
                    const float Chord=FMath::Sqrt(XSum*XSum+YSum*YSum);
                    if(Chord>SpanTarget)Low=Span;
                    else High=Span;
                    if(Trial!=11)continue;
                    XSum/=FMath::Max(.001f,Chord);
                    YSum/=FMath::Max(.001f,Chord);
                    for(int J=1;J<=7;++J)
                    {
                        const Point Way=Axis*(Cs[J]*XSum+Sn[J]*YSum)+Bow*(Sn[J]*XSum-Cs[J]*YSum);
                        Path[J]=Path[J-1]+Way*Len[J];
                    }
                }
            }
            else for(int J=1;J<7;++J)
            {
                Along+=Len[J];
                const float U=Along/FMath::Max(1.f,Length);
                const Point Arc=FMath::Lerp(StartPoint,End,U)+Bow*(Slack*.447f*FMath::Sin(PI*U));
                Path[J]=FMath::Lerp(Path[J],Arc,Shape*(Seat?.956f:.88f));
                if(Follow)
                {
                    const Point Relative=EdgePose.P[Link[J]]+FMath::Lerp(StartPoint-EdgePose.P[Link[0]],MovingEdge,U);
                    Path[J]=FMath::Lerp(Relative,Path[J],1.f-FMath::Exp(-36.f*Dt));
                }
            }
        }
        // A curved chain wraps the outside of an eroded corner. At the
        // catch, leave space for the radius of the final two suckers.
        auto Project=[&](Point& P,int LinkIndex)
        {
            if(!Climb)return;
            const float R=FMath::Lerp(8.6f,4.1f,FMath::Clamp(LinkIndex*.13f,0.f,1.f));
            const float DX=(P|Approach)-Rim+R,DZ=D.Ledge.Z+R-P.Z;
            if(DX>0 && DZ>0)
            {
                if(DZ<DX && (LinkIndex>=6 || StartPoint.Z>D.Ledge.Z+R+7.f))P.Z+=DZ;
                else P-=Approach*DX;
            }
        };
        for(int J=1;J<=7;++J)Project(Path[J],J);
        for(int I=0;I<12;++I)
        {
            Path[7]=End;
            for(int J=7;J>0;--J)
            {
                Path[J-1]=Path[J]+(Path[J-1]-Path[J]).GetSafeNormal(.000001f,-X)*Len[J];
                Project(Path[J-1],J-1);
            }
            Path[0]=StartPoint;
            for(int J=1;J<=7;++J)
            {
                Path[J]=Path[J-1]+(Path[J]-Path[J-1]).GetSafeNormal(.000001f,X)*Len[J];
                if(I<11)Project(Path[J],J);
            }
        }
        if(Climb)
        {
            const Point Side=(K?1.f:-1.f)*(Up^Approach);
            const float Plant=FMath::SmoothStep(.054f,.194f,T);
            Path[8]=Path[7]+FMath::Lerp(Up,.74f*Approach+.24f*Side+.75f*Up,Plant).GetSafeNormal()*Len[8];
            Project(Path[8],8);
            Path[9]=Path[8]+FMath::Lerp(Up,Approach*.32f+.68f*Side+.78f*Up,Plant).GetSafeNormal()*Len[9];
            Project(Path[9],9);
        }
        else
        {
            Path[8]=Path[7]+Point(.88f,K?.22f:-.22f,-.42f)*Len[8];
            Path[9]=Path[8]+Point(-.34f,0,-.94f)*Len[9];
        }
        // Interpolate the endpoint in space, then find the nearest legal
        // point on the next segment's sphere. An angular fade alone sweeps
        // a long tentacle right through the middle of the wall.
        auto SafeLink=[&](Point A,Point To,int J)
        {
            const float L=Len[J],R=J==9?16.4f:J==8?10.2f:FMath::Lerp(11.f,4.87f,J/7.f);
            const Point B=A+(To-A).GetSafeNormal(1.e-6f,X)*L;
            // At the wall the curled end points forward, well past the
            // last bone. Reserve its reach separately from its thickness
            // on top of the deck.
            const float Tip=J==9?22.65f:J==8?17.5f:J==7?13.5f:J==6?10.5f:R;
            const float Front=(B|Approach)-Rim+Tip,Below=D.Ledge.Z+R-B.Z;
            if(Front<=0 || Below<=0)return B;
            const auto Plane=[&](Point Axis,float Need,Point Fallback)
            {
                const float Dst=FMath::Clamp(((B-A)|Axis)+Need,-L,L);
                const Point Tangent=(B-A)-Axis*((B-A)|Axis);
                const float Run=FMath::Sqrt(FMath::Max(0.f,L*L-Dst*Dst));
                return A+Axis*Dst+Tangent.GetSafeNormal(1.e-6f,Fallback)*Run;
            };
            const Point High=Plane(Up,Below,X),Near=Plane(-Approach,Front,Up);
            if(High.Z<D.Ledge.Z+R-.05f)return Near;
            if((Near|Approach)>Rim-Tip+.05f)return High;
            return Point::DistSquared(High,B)<Point::DistSquared(Near,B)?High:Near;
        };
        // A tightly hooked tip can catch its own palm on entry. A more
        // open tip needs no help until it actually reaches the shelf.
        const Point PalmAxis=(Rig.Rest[Link[8]]-Rig.Rest[Link[7]]).GetSafeNormal();
        const Point TipAxis=(Rig.Rest[Link[9]]-Rig.Rest[Link[8]]).GetSafeNormal();
        const float Hook=1.f-FMath::SmoothStep(0.f,.4f,PalmAxis|TipAxis);
        for(int J=0;J<9;++J)
        {
            const int Bone=Link[J];
            S.Child(Rig,Bone,Frame);
            Point To=Path[J+1];
            if(Climb)
            {
                To=FMath::Lerp(To,RestPath[J+1],FMath::SmoothStep(.437f,.719f,T));
                if(J>=7)
                {
                    // The grip is at station seven. Let the remaining tip
                    // follow the last planted link, then return to the take
                    // as it clears the ledge. Match lengths during approach
                    // to avoid oversteering when the target is far away.
                    const Point RootAt=S.P[Bone];
                    const Point Tangent=S.Q[Link[J-1]].RotateVector(Rig.Rest[Link[J+1]]-Rig.Rest[Bone]);
                    const float Lift=FMath::SmoothStep(.05f,.15f,T)*(1.f-FMath::SmoothStep(.64f,.8f,T));
                    To=FMath::Lerp(To,RootAt+Tangent,Lift*.6f);
                    if(T<.21f && Hook>0.f)
                    {
                        const float Pre=.62f*Hook*(1.f-FMath::SmoothStep(.0756f,.21f,T));
                        const Point AlongLink=(To-RootAt).GetSafeNormal(1.e-5f,X)*Tangent.Size();
                        To=RootAt+FMath::Lerp(AlongLink,Tangent,Pre);
                    }
                }
                To=SafeLink(S.P[Bone],To,J+1);
            }
            if(Climb)
            {
                // Transport the last displayed orientation onto the new
                // tangent. A folded strand has an unconstrained roll about
                // this axis. Re-aiming in parent space accumulates a half
                // turn at the end whenever the base passes the hand.
                const Point Rest=Rig.Rest[Link[J+1]]-Rig.Rest[Bone];
                const Point Goal=(To-S.P[Bone]).GetSafeNormal(1.e-6f,X);
                auto AlignSegment=[&](Quat Reference)
                {
                    const Point Prior=Reference.RotateVector(Rest).GetSafeNormal(1.e-6f,X);
                    return (Quat::FindBetweenNormals(Prior,Goal)*Reference).GetNormalized();
                };
                Quat Q=AlignSegment(S.Q[Bone]);
                if(Follow)
                {
                    const Quat PreviousTurn=AlignSegment(EdgePose.Q[Bone]);
                    const float EaseOut=FMath::SmoothStep(.54f,.78f,T);
                    const float Relax=FMath::Lerp(2.5f,32.f,EaseOut);
                    Q=Quat::Slerp(PreviousTurn,Q,1.f-FMath::Exp(-Relax*Dt)).GetNormalized();
                }
                S.PointJoint(Rig,Bone,Q,Frame);
                S.Child(Rig,Link[J+1],Frame);
            }
            else
            {
                S.AimJoint(Rig,Bone,Link[J+1],To,Frame);
                S.Child(Rig,Bone,Frame);
            }
        }
    }
    if(Climb)
    {
        if(Follow)
        {
            // The held poses release into the airborne take. Follow its
            // orientation smoothly, even on a short vault, without slowing
            // the root or changing a segment's length.
            S.From(Rig,Frame);
            const float Out=FMath::SmoothStep(.365f,.539f,T);
            const float Restored=FMath::SmoothStep(.776f,.97f,T);
            for(int J=1;J<S.P.Num();++J)
            {
                const float Arc=EdgePose.Q[J].AngularDistance(S.Q[J]);
                const float ReachPeriod=FMath::SmoothStep(.09f,.16f,T)*(1.f-Out);
                const float LogRate=Rig.IsHuman()?14.1f:Rig.IsOctopus()?12.2f:Rig.IsHound()?16.f:13.9f;
                const float Limit=Dt*FMath::Lerp(LogRate,29.f,ReachPeriod);
                const float Fraction=Arc<=Limit?1.f:FMath::Lerp(Limit/Arc,1.f,Restored);
                S.PointJoint(Rig,J,Quat::Slerp(EdgePose.Q[J],S.Q[J],Fraction),Frame);
            }
        }
        if(Rig.IsOctopus() || Rig.IsHound())ShapeCoils(Rig,D,Frame,Dt);
        if(Rig.IsHuman() && T<.63f)
        {
            // A two-bone reach fixes the elbow but can twist the sleeve
            // down to a narrow strip. Rotate around the upper arm itself,
            // restoring the elbow frame so the hand stays on the ledge.
            S.From(Rig,Frame);
            const float Set=FMath::SmoothStep(.03f,.18f,T)*(1.f-FMath::SmoothStep(.44f,.63f,T));
            for(const auto& A:Arms)
            {
                if(!A.IsBound)continue;
                const Point Upper=Rig.Rest[A.Elbow]-Rig.Rest[A.Shoulder];
                const Point Axis=Upper.GetSafeNormal();
                if(Axis.IsNearlyZero())continue;
                // Short arms are close to straight at the end of the reach.
                // Give them longer to settle before taking up more twist.
                const float Length=Upper.Size()+(Rig.Rest[A.Wrist]-Rig.Rest[A.Elbow]).Size();
                const float Room=FMath::SmoothStep(40.f,50.f,Length);
                const float ShareTwist=Set*(1.f-FMath::Exp(-(4.f+6.f*Room)*Dt));
                const Quat Below=S.Q[A.Elbow],Basis=S.Q[A.Shoulder];
                const Quat Tangent=Basis*Quat(Axis.X,Axis.Y,Axis.Z,0.f);
                float Along=.16f,Lateral=0.f;
                for(int J:{Rig.Parents[A.Shoulder],A.Elbow})
                {
                    const float Weight=J==A.Elbow?1.f:1.f+.6f*Room;
                    const float U=Basis|S.Q[J],V=Tangent|S.Q[J];
                    Along+=Weight*(U*U-V*V);
                    Lateral+=Weight*2.f*U*V;
                }
                const float RollBy=FMath::Clamp(FMath::Atan2(Lateral,Along),-1.2f,1.2f);
                S.PointJoint(Rig,A.Shoulder,Basis*Quat(Axis,RollBy*ShareTwist),Frame);
                S.PointJoint(Rig,A.Elbow,Below,Frame);
            }
        }
        // Press the actual glove, foot or sucker onto the shelf. A joint
        // offset alone does not describe a curl at the end of an arm or
        // the thickness of the two different gauntlets. Each correction
        // distributes the remaining slide and lift over the tangents of this chain.
        const float Plant=FMath::SmoothStep(Catch*.88f,Catch*1.114f,T)*(1.f-FMath::SmoothStep(.36f,.446f,T));
        // A broad cuff can require a last adjustment of the body.
        // Re-seat the pads after that move, while preserving clearance.
        for(int Round=0;Round<3;++Round)
        {
            if(Plant>0.f)for(int K=0;K<2;++K)
            {
                if(LandingSites[K].IsEmpty())continue;
                int Chain[4]={INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE};
                if(Rig.IsOctopus() && Arms[K].IsBound)
                {
                    for(int J=0;J<3;++J)Chain[J]=Arms[K].Links[J*2];
                }
                else if(Rig.IsHuman() && Arms[K].IsBound)
                {
                    Chain[0]=Arms[K].Shoulder;
                    Chain[1]=Arms[K].Elbow;
                    Chain[2]=Arms[K].Wrist;
                    Chain[3]=Arms[K].Clavicle;
                }
                else if(Animal)
                {
                    const int End=NightSupport::Forepaw(Rig,K);
                    if(End<=0)continue;
                    Chain[1]=Rig.Parents[End];
                    if(Chain[1]>0)Chain[0]=Rig.Parents[Chain[1]];
                    Chain[2]=End;
                    if(Rig.IsHound() && Chain[0]>0)Chain[3]=Rig.Parents[Chain[0]];
                }
                if(Chain[0]<=0)continue;
                // Minimise the gap to the *surface* of the grip patch, not
                // only the height of the first vertex already over the lip.
                // This matters for short forelegs and inward curling claws.
                const int Tip=NightSupport::GripBone(Rig,K);
                if(Tip<=0)continue;
                if(Pads[Tip].Hand!=K+1)continue;
                bool Touched=false;
                // A short foreleg sometimes reaches the edge only after the
                // shoulder lifts. Give those pads time to settle on both
                // passes. Stop at first contact with the target patch.
                // Avoid ending the solve on a costly last step when the
                // forearm clears the face but a fingertip loses the deck.
                const bool Held=Rig.IsHuman() && Plant>=.9f;
                Quat Best[4];
                float Penalty=MAX_flt;
                // A wide glove can start more than a forearm away from
                // its patch. Allow extra refinements for a difficult catch.
                const float Limit=Rig.IsHuman()?69.f:32.f;
                const int Budget=Rig.IsHound()?(Round?6:10):(Round?3:7)+(Held?4:0);
                const int Passes=Budget+(Held?18:0);
                for(int Iter=0;Iter<Passes;++Iter)
                {
                    S.From(Rig,Frame);
                    float Score=MAX_flt,Deep=Held?.29f:.36f,Actual=MAX_flt;
                    Point Lowest(0,0,MAX_flt);
                    int Site=INDEX_NONE,Sunken=INDEX_NONE;
                    Point Free=Point::ZeroVector;
                    Point Push=Point::ZeroVector;
                    const Point Side=Up^Approach,Anchor=Target(K);
                    for(int I:LandingSites[K])
                    {
                        const int B=Rig.Surface.Vertices[I].Joint[0];
                        const Point A=Place(I);
                        const float Front=(A|Approach)-Rim,Across=(A-Anchor)|Side;
                        // A palm that crosses the edge has several samples
                        // on top and some through the wall. Free its deepest
                        // sample first, even if another already touches.
                        const float Into=Front+.21f,Below=D.Ledge.Z+.21f-A.Z;
                        const float Depth=FMath::Min(Into,Below);
                        if(Depth>Deep)
                        {
                            Deep=Depth;
                            Sunken=I;
                            Free=Into<Below?-Approach*Into:Up*Below;
                        }
                        if(Pads[B].Hand!=K+1)continue;
                        if(Held && Front>=1.f && A.Z<Lowest.Z)Lowest=A;
                        const float Along=FMath::Clamp(Front,1.7f,21.f)-Front;
                        const float Wide=FMath::Clamp(Across,-13.f,13.f)-Across;
                        const float Gap=D.Ledge.Z+(Held?.27f:.29f)-A.Z;
                        if(Held)
                        {
                            const float CostX=FMath::Clamp(Front,.7f,22.7f)-Front;
                            const float CostY=FMath::Clamp(Across,-14.5f,14.5f)-Across;
                            Actual=FMath::Min(Actual,CostX*CostX+CostY*CostY+Gap*Gap);
                        }
                        const float Cost=Along*Along+Wide*Wide+Gap*Gap;
                        if(Cost>=Score)continue;
                        Score=Cost;
                        Site=I;
                        Push=Approach*Along+Side*Wide+Up*Gap;
                    }
                    if(Held)
                    {
                        const float Value=Actual+3.f*(Sunken>=0?Deep*Deep:0.f);
                        if(Value<Penalty)
                        {
                            Penalty=Value;
                            for(int J=0;J<4;++J)if(Chain[J]>0)Best[J]=Frame.Rotations[Chain[J]];
                        }
                        if(Iter==Passes-1 || (Iter==Budget-1 && Penalty<=.62f*.62f))break;
                    }
                    // An outstretched finger beyond the patch may touch
                    // first, preventing the heel of a large glove from
                    // settling. Fit the two surface samples together. Tilt
                    // at the wrist, then return the heel via the arm solve.
                    bool Levelled=false;
                    if(Held && Site>=0 && Lowest.Z<MAX_flt && Score>.1f && Deep<3.f)
                    {
                        const Point Heel=Place(Site);
                        const Point Axis=(Lowest-Heel)^Up;
                        const float Span=Axis.Size();
                        if(Span>4.f && Heel.Z-Lowest.Z>.24f && Heel.Z>D.Ledge.Z+.44f && Lowest.Z<D.Ledge.Z+1.35f)
                        {
                            const Quat Level(Axis/Span,FMath::Min(.132f,(Heel.Z-Lowest.Z-.14f)/Span));
                            const int Joint=Chain[2];
                            const Quat Parent=S.Q[Rig.Parents[Joint]];
                            const Point Radius=Heel-S.P[Joint];
                            Frame.Rotations[Joint]=(Parent.Inverse()*Level*Parent*Frame.Rotations[Joint]).GetNormalized();
                            Push+=1.6f*(Radius-Level.RotateVector(Radius));
                            Score=Push.SizeSquared();
                            Levelled=true;
                        }
                    }
                    if(!Levelled && Sunken>=0)
                    {
                        Site=Sunken;
                        Score=Deep*Deep;
                        Push=Free;
                    }
                    if(Site<0 || Score<.32f*.32f || Score>Limit*Limit)break;
                    // Alternate the load across fingers and wrist only
                    // until one has touched. Settle into a stable position
                    // between the two limits instead of overshooting when
                    // a fingertip moves past the front of the patch.
                    if(Sunken>=0)Touched=true;
                    else if(!Levelled && Touched && Push.Z<0.f && Rig.IsHuman())
                        Push.Z*=1.f-.74f*FMath::SmoothStep(6.f,11.f,(S.P[Tip]-Anchor)|Approach);
                    // Account for all weights at this particular point.
                    // An elbow may only drive part of a vertex at a cuff.
                    // Invert the damped 3x3 endpoint response, then spread
                    // that correction over the contributing joint frames.
                    Point Lever[4]={};
                    const auto& V=Rig.Surface.Vertices[Site];
                    Point Row[3]={X*12.f,Y*12.f,Up*12.f};
                    const float Share[4]={1.f,1.f,Levelled?0.f:.82f,.33f};
                    for(int J=0;J<4;++J)
                    {
                        const int Bone=Chain[J];
                        if(Bone<=0)continue;
                        for(int L=0;L<4 && V.Weight[L];++L)
                        {
                            const int From=V.Joint[L];
                            int A=From;
                            while(A>Bone)A=Rig.Parents[A];
                            if(A!=Bone)continue;
                            Lever[J]+=(S.P[From]-S.P[Bone]+S.Q[From].RotateVector(V.Bind-Rig.Rest[From]))*(V.Weight[L]/255.f);
                        }
                        for(int H0=0;H0<3;++H0)
                        {
                            Row[H0][H0]+=Share[J]*Lever[J].SizeSquared();
                            Row[H0]-=Lever[J]*(Share[J]*Lever[J][H0]);
                        }
                    }
                    for(Point Way:{Approach,Side})
                    {
                        const float Slack=FMath::Abs(Push|Way)<.1f?2400.f:6.f;
                        for(int J=0;J<3;++J)Row[J]+=Way*(Way[J]*Slack);
                    }
                    const Point Face=Row[1]^Row[2];
                    const Point Gradient=(Face*Push.X+(Row[2]^Row[0])*Push.Y+(Row[0]^Row[1])*Push.Z)/FMath::Max(1.f,Row[0]|Face);
                    for(int J=0;J<4;++J)
                    {
                        const int Bone=Chain[J];
                        if(Bone<=0)continue;
                        const Point RollDelta=(Lever[J]^Gradient)*Share[J];
                        const float Angle=RollDelta.Size();
                        if(Angle<.0001f)continue;
                        const float MaxTurn=(Held?.8f:1.f)*(Iter?.124f:.18f)*(Rig.IsOctopus()?.81f:J==3?.6f:1.f);
                        const Quat Parent=S.Q[Rig.Parents[Bone]];
                        const Quat Rotate=Parent.Inverse()*Quat(RollDelta/Angle,Plant*FMath::Min(Angle,MaxTurn))*Parent;
                        Frame.Rotations[Bone]=(Rotate*Frame.Rotations[Bone]).GetNormalized();
                    }
                }
                if(Penalty<MAX_flt)
                    for(int J=0;J<4;++J)if(Chain[J]>0)Frame.Rotations[Chain[J]]=Best[J];
            }
            if(Rig.IsHuman() && Follow && Plant>0.f && T<.219f)
            {
                // The best contact point can switch from heel to finger as
                // the cuff clears the riser. Bound the change in *absolute*
                // rotation, parent first. Keep the solved orientation of a
                // child even when its parent did not finish turning.
                S.From(Rig,Frame);
                const float Step=29.f*Dt;
                const float Fade=FMath::SmoothStep(.196f,.219f,T);
                for(const auto& Arm:Arms)
                {
                    if(!Arm.IsBound)continue;
                    const int Chain[4]={Arm.Clavicle,Arm.Shoulder,Arm.Elbow,Arm.Wrist};
                    for(int Bone:Chain)
                    {
                        if(Bone<=0)continue;
                        const Quat InitialQ=EdgePose.Q[Bone],Goal=S.Q[Bone];
                        const float Sweep=InitialQ.AngularDistance(Goal);
                        const float TurnFraction=Sweep<=Step?1.f:FMath::Lerp(Step/Sweep,1.f,Fade);
                        S.PointJoint(Rig,Bone,TurnFraction>=1.f?Goal:Quat::Slerp(InitialQ,Goal,TurnFraction),Frame);
                    }
                }
            }
            // Use the complete pad surface here, including the web of a
            // partly folded tentacle and the outside of a padded sleeve.
            // Find a small translation around this corner. A constraint is
            // satisfied by clearing either the riser or the top.
            S.From(Rig,Frame);
            if(Rig.IsHuman() && Round==0 && Plant>0.f)
            {
                // The heel can be planted with four fingers still a few cm
                // above it. Bring each knuckle down as far as its closest
                // moving skin sample allows. Keep a small clearance for cloth.
                for(int K=0;K<2;++K)
                {
                    const auto& HandArm=Arms[K];
                    if(!HandArm.IsBound || HandArm.ShelfFingers.IsEmpty())continue;
                    Point FlattenAxis[5];
                    float Allow[5];
                    bool Present[5]={};
                    for(int Finger=0;Finger<5;++Finger)
                    {
                        const Point Span=S.P[HandArm.Digits[3*Finger+2]]-S.P[HandArm.Digits[3*Finger]];
                        FlattenAxis[Finger]=(Up^Span).GetSafeNormal();
                        Allow[Finger]=.47f;
                    }
                    for(int I:LandingSites[K])
                    {
                        const auto& V=Rig.Surface.Vertices[I];
                        const int Finger=Pads[V.Joint[0]].Digit;
                        if(Finger<0)continue;
                        const Point A=Place(I);
                        if((A|Approach)<Rim-.3f)continue;
                        const Point Pivot=S.P[HandArm.Digits[3*Finger]];
                        const Point Lever=A-Pivot;
                        const float Gain=-((FlattenAxis[Finger]^Lever)|Up);
                        if(Gain<.38f)continue;
                        const float Gap=A.Z-D.Ledge.Z-.225f;
                        Allow[Finger]=FMath::Min(Allow[Finger],FMath::Max(0.f,Gap)/(Gain+.25f*FMath::Max(Lever.Z,0.f)));
                        Present[Finger]=true;
                    }
                    for(int Finger=0;Finger<5;++Finger)
                    {
                        if(!Present[Finger] || Allow[Finger]<.0001f || FlattenAxis[Finger].IsNearlyZero())continue;
                        const int RootDigit=HandArm.Digits[3*Finger];
                        const Quat Adjust(FlattenAxis[Finger],Allow[Finger]*Plant);
                        S.PointJoint(Rig,RootDigit,Adjust*S.Q[RootDigit],Frame);
                    }
                }
                S.From(Rig,Frame);
            }
            float Push[7]={};
            const Point Out=-Approach;
            const auto Inspect=[&](int I)
            {
                const Point A=Place(I);
                const float XIn=(A|Approach)-Rim+.18f;
                const float ZIn=D.Ledge.Z+.18f-A.Z;
                if(XIn<=0.f || ZIn<=0.f)return;
                Push[0]=FMath::Max(Push[0],XIn);
                Push[6]=FMath::Max(Push[6],ZIn);
                for(int J=1;J<6;++J)Push[J]=FMath::Max(Push[J],FMath::Min(XIn/(6-J),ZIn/J));
            };
            // The coarse tool hull can miss the edge of a pauldron or a lip.
            // Reject whole triangle batches with the projectile query's bounds.
            // The skinned point lies inside the convex hull of its influences,
            // so either plane can reject a group only if all links clear it.
            const auto& Skin=Rig.Surface;
            if(Skin.Groups.IsEmpty())
            {
                for(int I=0;I<Skin.Vertices.Num();++I)Inspect(I);
            }
            else
            {
                auto& Inspected=ClearSurfaceMask(Skin.Vertices.Num());
                for(const auto& Batch:Skin.Groups)
                {
                    bool Inside=false,Below=false;
                    for(int J=Batch.From;J<Batch.From+Batch.Links;++J)
                    {
                        const auto& B=Skin.Bounds[J];
                        const Point Center=S.P[B.Joint]+S.Q[B.Joint].RotateVector(B.Offset);
                        Inside|=(Center|Approach)+B.Radius>Rim-.18f;
                        Below|=Center.Z-B.Radius<D.Ledge.Z+.18f;
                        if(Inside && Below)break;
                    }
                    if(!Inside || !Below)continue;
                    for(int J=Batch.Start;J<Batch.Start+Batch.Count;++J)
                    {
                        const int I=int(Skin.Indices[J]);
                        if(Inspected[I])continue;
                        Inspected[I]=true;
                        Inspect(I);
                    }
                }
            }
            Point Correction=Out*Push[0];
            const Point EdgeDelta=Follow && HasLip?Frame.Root-EdgePose.P[0]-MovingEdge:Point::ZeroVector;
            auto Score=[&](Point Fix){return Fix.SizeSquared()+Plant*(Round?21.f:8.f)*Fix.Z*Fix.Z+.31f*(Fix+EdgeDelta).SizeSquared();};
            if(Push[0]>0.f)for(int J=1;J<=6;++J)
            {
                const Point Try=J==6?Up*Push[J]:(Out*float(6-J)+Up*float(J))*Push[J];
                if(Score(Try)<Score(Correction))Correction=Try;
            }
            Frame.Root+=Correction;
            LastEdgeOffset+=Correction;
            if(Plant<.9f)break;
            if(Correction.SizeSquared()>=.54f*.54f)continue;
            if(!Rig.IsHuman() || Round==2)break;
            // Fully extended arms can leave the palms above a high lip
            // when the climbing body advances faster than a short arm
            // can reach. Only lower the body if excess height was
            // measured at the actual contact patch. The next round fits
            // both arms again and rechecks all vertices for clearance.
            if(Round==0)
            {
                float Settle=0.f;
                for(int K=0;K<2;++K)
                {
                    const auto& Arm=Arms[K];
                    if(!Arm.IsBound)continue;
                    const float Distance=(S.P[Arm.Wrist]-S.P[Arm.Shoulder]).Size();
                    const float Length=(Rig.Rest[Arm.Elbow]-Rig.Rest[Arm.Shoulder]).Size()+
                        (Rig.Rest[Arm.Wrist]-Rig.Rest[Arm.Elbow]).Size();
                    if(Distance<.92f*Length)continue;
                    const Point Side=Up^Approach,Anchor=Target(K);
                    float Above=MAX_flt;
                    for(int I:LandingSites[K])
                    {
                        if(Pads[Rig.Surface.Vertices[I].Joint[0]].Hand!=K+1)continue;
                        const Point A=Place(I)+Correction;
                        const float Front=(A|Approach)-Rim;
                        if(Front<0.f || Front>23.f || FMath::Abs((A-Anchor)|Side)>15.f)continue;
                        Above=FMath::Min(Above,A.Z-D.Ledge.Z);
                    }
                    if(Above>.86f && Above<10.f)
                        Settle=FMath::Max(Settle,(Above-.86f)*FMath::SmoothStep(.92f,.99f,Distance/Length));
                }
                if(Settle>0.f)
                {
                    Settle=Plant*FMath::Min(3.8f,Settle);
                    Frame.Root.Z-=Settle;
                    LastEdgeOffset.Z-=Settle;
                    continue;
                }
            }
            // A small correction at one cuff can still lift the other
            // palm. Test the finished skin against the 23 x 30 cm patch
            // after the root shift and knuckle pass. Stop at first contact.
            bool Planted=true;
            for(int K=0;K<2 && Planted;++K)
            {
                if(LandingSites[K].IsEmpty())continue;
                const Point Side=Up^Approach,Anchor=Target(K);
                bool Found=false;
                for(int I:LandingSites[K])
                {
                    if(Pads[Rig.Surface.Vertices[I].Joint[0]].Hand!=K+1)continue;
                    const Point A=Place(I)+Correction;
                    const float Front=(A|Approach)-Rim,Across=(A-Anchor)|Side;
                    const float Ex=FMath::Clamp(Front,0.f,23.f)-Front;
                    const float Ey=FMath::Clamp(Across,-15.f,15.f)-Across;
                    const float Ez=D.Ledge.Z-A.Z;
                    if(Ex*Ex+Ey*Ey+Ez*Ez<=.86f*.86f){Found=true;break;}
                }
                Planted=Found;
            }
            if(Planted)break;
        }
        EdgePose.From(Rig,Frame);
        LastLip=D.Ledge;
        HasLip=true;
    }
    if(!Climb && Seat && Rig.IsHound())
    {
        // The rear paws carry the rider. Stay planted on the fitted seat
        // even while the filmed pelvis shifts and banks into a corner.
        S.From(Rig,Frame);
        for(int K=0;K<2;++K)
        {
            const auto& Leg=Rig.Seat.Rear[K];
            const int Paw=Leg.Foot;
            if(Paw<4)continue;
            const int Heel=Rig.Parents[Paw];
            const int Knee=Heel>0?Rig.Parents[Heel]:-1;
            const int Hip=Knee>0?Rig.Parents[Knee]:-1;
            if(Hip<1)continue;
            const Point Hock=Leg.Goal-(Rig.Rest[Paw]-Rig.Rest[Heel]);
            S.PointJoint(Rig,Hip,Quat::Identity,Frame);
            S.PointJoint(Rig,Knee,Quat::Identity,Frame);
            S.TwoBones(Rig,Hip,Knee,Heel,Hock,Point(1.f,K?-.32f:.32f,.20f),Frame);
            S.PointJoint(Rig,Heel,Quat::Identity,Frame);
            S.PointJoint(Rig,Paw,Quat::Identity,Frame);
        }
    }
    if(!Climb && Seat && D.Inboard)NightSeat::Fold(Rig,D,Frame,WheelTime,S);
    if(!Climb && Seat && (Rig.IsOctopus() || Rig.IsHound()))ShapeCoils(Rig,D,Frame,Dt);
    if(Skid && D.Ground && W<.5f)SettleKnees();
}
