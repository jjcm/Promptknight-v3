#include "NightAnimator.h"

// Preserve every station on the contact path. A rotation around a segment's
// axis leaves the centre of the next joint fixed, but changes the skin on
// both sides of this ring. Fit these remaining rotations together so an
// entire turn doesn't wind up on the few vertices nearest the last sucker.
void FNightAnimator::ShapeCoils(const FNightRig& Rig,const FNightDrive& D,FNightFrame& Frame,float Dt)
{
    const bool Animal=Rig.IsHound();
    if(CoilSeated!=D.Seated)HasCoilPose=false;
    CoilSeated=D.Seated;
    const bool Lifting=!Animal && D.Climb>=0.f && !D.Seated;
    const bool Turning=!Animal && !D.Seated && D.Skid>=0.f && !Lifting;
    // A planted sucker is constrained by the ledge. Once it has left,
    // the rest of the chain may follow that curl instead of winding up.
    const float Release=Lifting?FMath::SmoothStep(.392f,.534f,D.Climb):0.f;
    constexpr float LimitArc=1.46f,WrapRate=22.f,LiftArc=1.7f,BaseArc=1.64f;
    FRigSpace& Now=StuntSpace;
    Now.From(Rig,Frame);
    for(int K=0;K<2;++K)
    {
        int Paw[4];
        if(Animal)
        {
            Paw[3]=Rig.Bone(K?"frontL":"frontR");
            for(int J=2;J>=0;--J)Paw[J]=Paw[J+1]>0?Rig.Parents[Paw[J+1]]:INDEX_NONE;
            if(Paw[0]<1)continue;
        }
        else if(!Arms[K].IsBound)continue;
        const int* Row=Animal?Paw:Arms[K].Links;
        const int Count=Animal?3:9;
        const int Begin=Animal?0:1;
        Quat GuidePose[9],Quarter[9],Fits[9],Nearest[9];
        for(int J=0;J<Count;++J)
        {
            const int Bone=Row[J];
            GuidePose[J]=Fits[J]=Now.Q[Bone];
            const Point Along=Rig.Rest[Row[J+1]]-Rig.Rest[Bone];
            const Point Axis=Along.GetSafeNormal(1.e-6f,Point::ForwardVector);
            Quarter[J]=GuidePose[J]*Quat(Axis.X,Axis.Y,Axis.Z,0.f);
            // Start in the same turn as the previous display. The source
            // pose can flip its roll by pi as the target passes a pole.
            Nearest[J]=GuidePose[J];
            if(HasCoilPose)
            {
                const float U=CoilPose[K][J]|GuidePose[J],V=CoilPose[K][J]|Quarter[J];
                if(U*U+V*V>1.e-6f)
                    Nearest[J]=(GuidePose[J]*U+Quarter[J]*V).GetNormalized();
            }
        }
        for(int J=Begin;J<Count;++J)
        {
            const Quat Prior=J?Fits[J-1]:Now.Q[Rig.Parents[Row[J]]];
            const float U=Prior|GuidePose[J],V=Prior|Quarter[J];
            if(U*U+V*V>1.e-6f)Fits[J]=(GuidePose[J]*U+Quarter[J]*V).GetNormalized();
        }
        // With all other sections fixed, a unit quaternion on this circle
        // is B cos(t) + C sin(t). Maximise the weighted squared projections
        // using a two-by-two symmetric form. Squaring removes the sign
        // ambiguity between a rotation and its negative.
        for(int Pass=0;Pass<10;++Pass)for(int Step=Begin;Step<Count;++Step)
        {
            const int J=Pass&1?Count+Begin-1-Step:Step;
            const Quat& B=GuidePose[J];
            const Quat& C=Quarter[J];
            float Difference=0.f,Product=0.f;
            auto Prefer=[&](const Quat& Guide,float Strength)
            {
                const float U=Guide|B,V=Guide|C;
                Difference+=Strength*(U*U-V*V);
                Product+=2.f*Strength*U*V;
            };
            Prefer(J?Fits[J-1]:Now.Q[Rig.Parents[Row[J]]],Lifting && J>=6?3.f:1.f);
            if(J<Count-1)Prefer(Fits[J+1],Lifting && J>=5?3.f:1.f);
            else if(Animal)Prefer(Now.Q[Paw[3]],1.f);
            const float Anchor=Animal?.043f:J<3?.25f:J>=7 && D.Climb<0.f && !D.Seated?.108f:.061f;
            const float Memory=Lifting?.8f:1.f;
            Prefer(B,Anchor*Memory);
            if(HasCoilPose)Prefer(Nearest[J],Memory*FMath::Clamp((D.Seated?.009f:.0035f)/FMath::Max(.001f,Dt),.024f,.85f));
            float Sine,Cosine;
            FMath::SinCos(&Sine,&Cosine,.5f*FMath::Atan2(Product,Difference));
            Fits[J]=(B*Cosine+C*Sine).GetNormalized();
        }
        Quat PreviousBase=Quat::Identity;
        for(int J=0;J<Count;++J)
        {
            Quat Q=Fits[J];
            if(HasCoilPose)
            {
                const float Limit=(D.Seated?4.1f:Animal?10.f:Lifting?15.f:7.1f)*Dt;
                const float Difference=Nearest[J].AngularDistance(Q);
                if(Difference>FMath::Max(1.e-5f,Limit))
                    Q=Quat::Slerp(Nearest[J],Q,Limit/Difference).GetNormalized();
            }
            if(Turning && J>=6)
            {
                // Project the parent's rotation onto this link's allowed
                // circle. Remove only the excess twist. Rotating about the
                // tangent keeps the centre of the next joint on its mark.
                const Quat ParentQ=Now.Q[Row[J-1]];
                constexpr float MaxArc=1.68f;
                const float Cap=FMath::Cos(.5f*MaxArc);
                const float A=ParentQ|Q;
                if(FMath::Abs(A)<Cap)
                {
                    const Point Axis=(Rig.Rest[Row[J+1]]-Rig.Rest[Row[J]]).GetSafeNormal(1.e-6f,Point::ForwardVector);
                    const Quat Other=Q*Quat(Axis.X,Axis.Y,Axis.Z,0.f);
                    const float B=ParentQ|Other;
                    const float Rad=FMath::Sqrt(A*A+B*B);
                    if(Rad>1.e-4f)
                    {
                        const float Arc=FMath::Atan2(FMath::Abs(B),FMath::Abs(A));
                        const float Allowed=Rad>Cap?FMath::Acos(Cap/Rad):0.f;
                        float Sine,Cosine;
                        FMath::SinCos(&Sine,&Cosine,(Arc-Allowed)*(A*B<0.f?-1.f:1.f));
                        Q=(Q*Cosine+Other*Sine).GetNormalized();
                        if(HasCoilPose)
                        {
                            const float CapRate=18.f*Dt;
                            const float RollSweep=Nearest[J].AngularDistance(Q);
                            if(RollSweep>FMath::Max(1.e-5f,CapRate))
                                Q=Quat::Slerp(Nearest[J],Q,CapRate/RollSweep).GetNormalized();
                        }
                    }
                }
            }
            // The last two links are free before contact. Unwind them
            // in the parent's frame on approach as well as on release.
            // Otherwise a short wrist can flip through the palm when
            // the reach reverses direction in the first few frames.
            const float Entry=Lifting && J>=7?1.f-FMath::SmoothStep(.392f,.54f,D.Climb):0.f;
            const float Ease=FMath::Min(Entry+Release,1.f);
            if(Ease>0.f && J>=2)
            {
                // Limit the change in the bend relative to the parent. A
                // world-space blend can cross a half-turn when two links
                // sweep in opposite directions on the way over the lip.
                const auto Relative=[](Quat Local)
                {
                    if(Local.W<0.f)Local*=-1.f;
                    return Local.ToRotationVector();
                };
                const Quat Root=Now.Q[Row[J-1]];
                Point Goal=Relative(Root.Inverse()*Q).GetClampedToMaxSize(FMath::Lerp(LiftArc,LimitArc,Entry));
                if(HasCoilPose)
                {
                    const Point Prior=Relative(PreviousBase.Inverse()*CoilPose[K][J]);
                    Goal=Prior+(Goal-Prior).GetClampedToMaxSize(FMath::Max(1.e-5f,WrapRate*Dt));
                }
                const Quat Mellow=Root*Quat::MakeFromRotationVector(Goal);
                Q=Quat::Slerp(Q,Mellow,Ease).GetNormalized();
            }
            if(Release>0.f && J<=2)
            {
                // Vertices near the mantle follow both the body and the
                // root of an arm. As the grip releases, keep that junction
                // from twisting through the belly while the tip swings down.
                const Quat MantleFrame=Now.Q[Rig.Parents[Row[0]]];
                const float Angle=MantleFrame.AngularDistance(Q);
                if(Angle>BaseArc)
                    Q=Quat::Slerp(Q,MantleFrame,Release*(1.f-BaseArc/Angle)).GetNormalized();
            }
            if(HasCoilPose)PreviousBase=CoilPose[K][J];
            Now.PointJoint(Rig,Row[J],Q,Frame);
            CoilPose[K][J]=Q;
        }
        if(Animal)Now.PointJoint(Rig,Paw[3],Now.Q[Paw[3]],Frame);
    }
    HasCoilPose=true;
}
