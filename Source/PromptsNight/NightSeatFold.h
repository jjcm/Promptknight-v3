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
            // When separate claws hold the wheel, the first walking leg
            // must fold too. Other crawlers steer with their first feet.
            const int Claw=Rig.Bone(Side>0?"clawR":"clawL");
            const int Tip=Claw>0?Claw:Rig.Bone(Side>0?"pad0R":"pad0L");
            const int Bend=Tip>0?Rig.Parents[Tip]:-1;
            const int BaseJoint=Bend>0?Rig.Parents[Bend]:-1;
            if(BaseJoint>0)
            {
                // Rotate both links about the line between the shoulder
                // and the grip. Tuck a claw above the bar or a walking
                // foot underneath, keeping the next pair clear,
                // without moving the pincer or changing the contact angle.
                const V Axis=(S.P[Tip]-S.P[BaseJoint]).GetSafeNormal();
                const V Center=S.P[BaseJoint]+Axis*((S.P[Bend]-S.P[BaseJoint])|Axis);
                const V Offset=S.P[Bend]-Center;
                const V Across=Y-Axis*(Y|Axis);
                const float Span=Across.Size()*Offset.Size();
                const float Edge=(Center|Y)+Span;
                const float Upper=V::Dist(Rig.Rest[Bend],Rig.Rest[BaseJoint]);
                const float Limit=Claw>0?FMath::Lerp(56.f,63.f,FMath::SmoothStep(40.f,67.f,Upper)):64.f;
                if(Edge>Limit-.5f && Span>1.f && !Axis.IsNearlyZero())
                {
                    const V Shelf=Across.GetSafeNormal();
                    const V Guide=(Axis^Shelf)*(Claw>0?Side:-Side);
                    const float Cos=FMath::Clamp((Limit-(Center|Y))/Span,-.96f,.975f);
                    const V Toward=Shelf*Cos+Guide*FMath::Sqrt(1.f-Cos*Cos);
                    const V Before=Offset.GetSafeNormal();
                    const float Turn=FMath::Atan2((Before^Toward)|Axis,Before|Toward);
                    const Q Tuck(Axis,Turn*FMath::SmoothStep(Limit-.5f,Limit+3.5f,Edge));
                    const Q Hold=S.Q[Tip];
                    S.PointJoint(Rig,BaseJoint,Tuck*S.Q[BaseJoint],Frame);
                    S.PointJoint(Rig,Bend,Tuck*S.Q[Bend],Frame);
                    S.PointJoint(Rig,Tip,Hold,Frame);
                }
            }
            const int End=FMath::Min(Rig.Rest.Num(),4+3*Rig.Feet.Num());
            const int First=Claw>0?Rig.Bone(Side>0?"coxa0R":"coxa0L"):Rig.Bone(Side>0?"coxa1R":"coxa1L");
            for(int I=First;I>0 && I+2<End;I+=6)
            {
                if(Rig.Parents[I]!=0 || Rig.Parents[I+1]!=I || Rig.Parents[I+2]!=I+1)break;
                const V Base=S.P[I];
                const V A=S.P[I+1]-Base,B=S.P[I+2]-S.P[I+1];
                const bool Lead=Claw>0 && I==First;
                const float Along=FMath::Clamp((Base.X+40.f)*.014f,-.56f,.56f);
                // On a short shell the first two roots can be almost
                // coincident. Send the leading shin forward into open
                // space. On a long abdomen it can rest beside the body.
                const float Room=Lead && I+6<End?FMath::SmoothStep(6.f,24.f,FMath::Abs(Base.X-S.P[I+6].X)):1.f;
                const float Width=Lead?FMath::Lerp(52.f,56.f,Room):54.f;
                const float Out=FMath::Clamp((Width-(Base|Y))/FMath::Max(A.Size(),.01f),.12f,.90f);
                const float Reserve=Claw<1 && I==First && BaseJoint>0?
                    FMath::SmoothStep(42.f,55.f,(Rig.Rest[Bend]-Rig.Rest[BaseJoint]).Size()):0.f;
                const V Guide=Lead?FMath::Lerp(X+Z*.21f,Z+X*.17f,Room):Z+X*(Along-.33f*Reserve);
                const float Step=Lead?FMath::Lerp(.83f,.22f,Room):.31f+Along*.17f-.30f*Reserve;
                const V Rest=(Y*Out+Guide.GetSafeNormal()*FMath::Sqrt(1.f-Out*Out)+(Lead?.06f:.095f)*A.GetSafeNormal()).GetSafeNormal();
                const V Foot=(-Z*.95f+X*Step+(Lead?.065f:.11f)*B.GetSafeNormal()).GetSafeNormal();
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
