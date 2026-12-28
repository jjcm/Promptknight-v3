#pragma once
#include "NightAnimator.h"
#include "NightGround.h"

// A rider on the left folds the right fin / right legs and vice versa.
// Apply after wheel IK. Leave the gripping pair and the outer silhouette
// alone. The cabin rotates on its springs so all targets are in rig space.
namespace NightSeat
{
    template<class SpaceT>
    void Fold(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Frame,float Phase,SpaceT& S)
    {
        using V=FVector3f;
        using Q=FQuat4f;
        if(!Rig.IsRay() && !Rig.IsOctopus() && !Rig.IsCrawler())return;
        S.From(Rig,Frame);
        const float Side=float(D.Inboard);
        const V X=V::ForwardVector,Y=V::RightVector*Side,Z=V::UpVector;
        const float Clock=Phase*UE_TWO_PI;
        if(Rig.IsRay())
        {
            // Raise the inside fin in a smooth arc around the long axis.
            // Keep the sampled backsweep, roll and ripple along its edge.
            const int First=Rig.Bone(Side>0?"finR0":"finL0");
            if(First>0)
            {
                float Along=0,LastAngle=0;
                for(int I=First;I<First+8 && Rig.Parents.IsValidIndex(I);++I)
                {
                    if(I>First && Rig.Parents[I]!=I-1)break;
                    if(I<First+7 && Rig.Parents.IsValidIndex(I+1) && Rig.Parents[I+1]==I)
                    {
                        const V Link=S.Q[I].RotateVector(Rig.Rest[I+1]-Rig.Rest[I]);
                        const float Width=FMath::Sqrt(Link.Y*Link.Y+Link.Z*Link.Z);
                        const float A=FMath::Atan2(Link.Z,Link.Y*Side);
                        const float Rise=FMath::SmoothStep(0.f,61.f,Along+Width*.5f);
                        const float E=.493f+1.274f*Rise+.16f*A+.031f*FMath::Sin(Clock-Along*.033f);
                        LastAngle=(E-A)*Side;
                        Along+=Width;
                    }
                    S.PointJoint(Rig,I,Q(X,LastAngle)*S.Q[I],Frame);
                }
            }
            // Keep the tip of the tail on this side of the rear grab bar.
            const int Tail=Rig.Bone("tail0");
            if(Tail>0)
            {
                float Along=0;
                for(int I=Tail;I<Tail+8 && Rig.Parents.IsValidIndex(I);++I)
                {
                    if(I>Tail && Rig.Parents[I]!=I-1)break;
                    const float T=FMath::SmoothStep(24.f,88.f,Along);
                    const float Lift=T*(1.32f+.09f*FMath::Sin(Clock-2.f*T));
                    S.PointJoint(Rig,I,Q(V::RightVector,Lift)*S.Q[I],Frame);
                    if(Rig.Rest.IsValidIndex(I+1))Along+=(Rig.Rest[I+1]-Rig.Rest[I]).Size();
                }
            }
        }
        if(Rig.IsOctopus())
        {
            // Tip a long, rear-heavy mantle slightly forward at the waist.
            // Only descendants of the waist move. Both palms stay fixed.
            const int Waist=Rig.Bone("waist"),Head=Rig.Bone("head");
            if(Waist>0 && Head>Waist && Rig.Parents[Head]==Waist)
            {
                const float Lean=FMath::SmoothStep(24.f,40.f,Rig.Rest[0].X-Rig.Rest[Head].X)*.238f;
                S.PointJoint(Rig,Waist,Q(V::RightVector,Lean)*S.Q[Waist],Frame);
                S.Child(Rig,Head,Frame);
            }
            // Free arms can drape over the outside rail. Shape the inner
            // three like a fan of bent elbows, with the tips rolled back
            // toward the suckers. Transport twist along the filmed strand
            // so curled tips can't flip as they cross a vertical tangent.
            for(const auto& Arm:Rig.Belly.Free)
            {
                if(!Arm.Valid)continue;
                const V Spread=Rig.Rest[Arm.Bones[0]]-Rig.Rest[0];
                if((Spread|Y)<=0)continue;
                const bool Front=Spread.X>0,Back=Spread.X<-FMath::Abs(Spread.Y);
                Q Travel=Q::Identity;
                float Distance=0;
                for(int J=0;J<9;++J)
                {
                    const int I=Arm.Bones[J],Next=Arm.Bones[J+1];
                    const V Raw=S.Q[I].RotateVector(Rig.Rest[Next]-Rig.Rest[I]);
                    const float L=Raw.Size();
                    const float U=Distance+.5f*L;
                    const float Ripple=FMath::Sin(Clock+Spread.X*.17f-U*.045f);
                    V Goal;
                    if(Front)
                    {
                        const float Arc=FMath::SmoothStep(6.f,58.f,U);
                        const float Tip=FMath::SmoothStep(75.f,142.f,U);
                        const float Angle=-.35f+Arc*1.95f+Tip*3.87f;
                        Goal=Y*(1.f-Arc-.05f)+Arc*(X*FMath::Cos(Angle)+Z*FMath::Sin(Angle));
                    }
                    else if(Back)
                    {
                        const float A=.16f+4.9f*FMath::SmoothStep(46.f,151.f,U);
                        Goal=-X*FMath::Cos(A)-Z*FMath::Sin(A)+Y*.12f;
                    }
                    else
                    {
                        const float Arc=FMath::SmoothStep(8.f,63.f,U);
                        const float A=.57f+4.7f*FMath::SmoothStep(61.f,150.f,U);
                        Goal=Y*(.905f-1.032f*Arc)-Arc*(X*FMath::Cos(A)+Z*FMath::Sin(A));
                    }
                    Goal+=Y*(.033f*Ripple)+Z*(.065f*Ripple)+.091f*Raw.GetSafeNormal();
                    Travel=(Q::FindBetweenNormals(Travel.RotateVector(Raw.GetSafeNormal(1.e-6f,X)),Goal.GetSafeNormal(1.e-6f,X))*Travel).GetNormalized();
                    S.PointJoint(Rig,I,Travel*S.Q[I],Frame);
                    Distance+=L;
                }
                const int End=Arm.Bones[9];
                S.PointJoint(Rig,End,Travel*S.Q[End],Frame);
            }
        }
        if(Rig.IsCrawler())
        {
            // Stow each of the inboard walking pairs against the shell.
            // The foremost pair still steers or grips the passenger rail.
            // A crab's separate claw chains follow the walking legs and
            // have the same number of joints. Stop at the last foot so
            // the fold can never undo either grip on the bar or wheel.
            const int End=FMath::Min(Rig.Rest.Num(),4+3*Rig.Feet.Num());
            for(int I=Rig.Bone(Side>0?"coxa1R":"coxa1L");I>0 && I+2<End;I+=6)
            {
                if(Rig.Parents[I]!=0 || Rig.Parents[I+1]!=I || Rig.Parents[I+2]!=I+1)break;
                const V Base=S.P[I];
                const V A=S.P[I+1]-Base,B=S.P[I+2]-S.P[I+1];
                const float Out=FMath::Clamp((54.f-(Base|Y))/FMath::Max(A.Size(),.01f),.12f,.90f);
                const float Along=FMath::Clamp((Base.X+40.f)*.014f,-.56f,.56f);
                const V Rest=(Y*Out+(Z+X*Along).GetSafeNormal()*FMath::Sqrt(1.f-Out*Out)+.095f*A.GetSafeNormal()).GetSafeNormal();
                const V Foot=(-Z*.95f+X*(.31f+Along*.17f)+.11f*B.GetSafeNormal()).GetSafeNormal();
                const Q Raise=Q::FindBetweenNormals(A.GetSafeNormal(),Rest);
                const Q Tuck=Q::FindBetweenNormals(B.GetSafeNormal(),Foot);
                S.PointJoint(Rig,I,Raise*S.Q[I],Frame);
                S.PointJoint(Rig,I+1,Tuck*S.Q[I+1],Frame);
                S.PointJoint(Rig,I+2,Tuck*S.Q[I+2],Frame);
            }
        }
        S.From(Rig,Frame);
    }
}
