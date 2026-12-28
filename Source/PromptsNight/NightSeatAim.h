#pragma once

#include "NightAnimator.h"
#include "NightSupport.h"

namespace NightSeat
{
    // The neighbouring shoulder, rear rack and folded limbs occupy
    // different parts of the cabin. Use the current skinned pose, including
    // a reloading arm, to calculate the minimum lean out of that space.
    inline FVector3f Clearance(const FNightRig& Rig,const FNightDrive& D,
        TConstArrayView<FVector3f> At,TConstArrayView<FQuat4f> R)
    {
        using P=FVector3f;
        if(!D.Inboard || Rig.Surface.Vertices.IsEmpty())return P::ZeroVector;
        // A long abdomen may overhang either front seat. Keep space
        // for it on both sides, following the curved top and outer edge.
        const bool Rear=D.Bench>0;
        TArray<P,TInlineAllocator<768>> Forward;
        float Inward=0,Longitudinal=0;
        const auto& Points=Rig.Surface.Vertices;
        const int Step=FMath::Max(1,Points.Num()/1024);
        for(int Index=0;Index<Points.Num();Index+=Step)
        {
            const auto& V=Points[Index];
            P Site=P::ZeroVector;
            for(int N=0;N<4;++N)if(V.Weight[N])
            {
                const int J=V.Joint[N];
                Site+=(At[J]+R[J].RotateVector(V.Bind-Rig.Rest[J]))*(V.Weight[N]/255.f);
            }
            Inward=FMath::Max(Inward,Site.Y*D.Inboard);
            Longitudinal=FMath::Max(Longitudinal,Site.X*D.Bench);
            if(Rear && Site.X>60.f)Forward.Emplace(Site.X,Site.Y*D.Inboard,Site.Z);
        }
        float Away=FMath::Clamp(Inward-68.f,0.f,56.f);
        if(!Rear)
        {
            return P(FMath::Clamp(Longitudinal-102.f,0.f,60.f),-D.Inboard*Away,0.f);
        }
        auto Deck=[&](float Side,float Lift)
        {
            float Push=0.f;
            for(P V:Forward)
            {
                const float Y=Side-V.Y;
                // A tentacle or bent knee can run along the bottom of
                // the next seat. Allow more reach above that lower ledge.
                const float Slope=.329f+.211f*FMath::SmoothStep(110.f,131.f,V.Z+Lift);
                const float Across=FMath::Clamp((Y-18.f)*Slope,0.f,54.f);
                const float Above=FMath::Clamp((V.Z+Lift-141.f)/24.f,0.f,1.f)*
                    (18.f+FMath::Clamp((Y-44.f)*.62f,0.f,24.f));
                Push=FMath::Max(Push,V.X-63.f-Across-Above);
            }
            return Push;
        };
        const float Reach=Deck(Away,0.f);
        Away=FMath::Max(Away,FMath::Min(Reach*.52f,36.f));
        const float Up=FMath::Min(Reach*.245f,19.f);
        return P(-FMath::Min(Deck(Away,Up),75.f),-D.Inboard*Away,Up);
    }

    // The same gun pose, with its muzzle, magazine and both hands, turns as
    // a unit. Support limbs retain the orientations of the folded seat pose.
    template<class SpaceT>
    void Gunner(const FNightRig& Rig,const FNightDrive& D,const FNightFrame& Seat,int Visual,FNightFrame& Out,SpaceT& Body)
    {
        using P=FVector3f;
        using Q=FQuat4f;
        const Q Turn(P::UpVector,FMath::DegreesToRadians(D.SeatYaw));
        if(Rig.IsCrawler() && !Rig.Harness.Paired())
        {
            // A dorsal bracket has its own swivel. Keep every foot and
            // the abdomen in the fitted seat as the receiver traverses.
            // Preserve the recoil and magazine offsets around the pivot.
            const P Dorsal=Out.Rotations[0].RotateVector(P(0,0,Rig.Dorsal));
            Out.Prop=Seat.Root+Seat.Rotations[0].RotateVector(P(0,0,Rig.Dorsal))+
                Turn.RotateVector(Out.Prop-Out.Root-Dorsal);
            Out.PropRotation=(Turn*Out.PropRotation).GetNormalized();
            Out.Root=Seat.Root;
            Out.Rotations=Seat.Rotations;
            // Aiming down pitches a tall head forward off the headrest.
            // Reserve a little more room for that nod in the back row.
            if(D.Bench>0)
            {
                Out.Root.X-=5.f;
                Out.Prop.X-=5.f;
            }
            Body.From(Rig,Out);
            Out.Prop+=Rig.Harness.Extension(Rig,Body.P,Body.Q,Out,Visual,D.Gun,D.Swap>0.f?1.f:0.f);
            return;
        }
        P Perch=Seat.Root;
        Perch.Y-=D.Inboard*(Rig.IsHuman()?15.f:Rig.IsOctopus()?19.f:Rig.IsHound()?17.f:36.f);
        Perch.Z+=Rig.IsHuman()?8.f:Rig.IsOctopus()?11.f:Rig.IsHound()?15.f:26.f;
        if(Rig.IsCrawler())Perch.X*=.15f;
        if(Rig.IsHound())
        {
            // A dog's pelvis can sit well behind the centre of its seat.
            // Turning about that joint swings the muzzle into the next row.
            const P Pivot(FMath::Clamp(-Seat.Root.X*.82f,0.f,48.f),0,0);
            Perch+=Pivot-Turn.RotateVector(Pivot);
        }
        Out.Prop=Perch+Turn.RotateVector(Out.Prop-Out.Root);
        Out.PropRotation=(Turn*Out.PropRotation).GetNormalized();
        Out.Root=Perch;
        Out.Rotations[0]=(Turn*Out.Rotations[0]).GetNormalized();
        const Q Back=Out.Rotations[0].Inverse()*Seat.Rotations[0];
        auto Base=[&](int J)
        {
            while(J>0 && Rig.Parents[J]>0)J=Rig.Parents[J];
            return J;
        };
        const int HandR=Base(NightSupport::GripBone(Rig,0));
        const int HandL=Base(NightSupport::GripBone(Rig,1));
        const int HipL=Rig.Bone("hipL"),HipR=Rig.Bone("hipR");
        const int Tail=Rig.Bone("tail0");
        const int FinR=Rig.IsRay()?Rig.Bone("finR0"):INDEX_NONE;
        const int FinL=Rig.IsRay()?Rig.Bone("finL0"):INDEX_NONE;
        const int Arms=Rig.IsOctopus()?Rig.Bone("t0_0"):INDEX_NONE;
        const int First=Rig.IsCrawler()?Rig.Bone("coxa0R"):INDEX_NONE;
        TArray<uint8,TInlineAllocator<96>> Fixed;
        Fixed.SetNumZeroed(Rig.Parents.Num());
        for(int J=1;J<Rig.Parents.Num();++J)
        {
            const int Parent=Rig.Parents[J];
            if(Parent==0)
            {
                const bool Limb=First>0 && J>=First && J<First+3*Rig.Feet.Num();
                if(J==HandR || J==HandL)continue;
                const bool Wing=J==FinL || J==FinR;
                const bool Fan=Arms>0 && J>=Arms;
                if(J!=HipL && J!=HipR && !Limb && !Wing && !Fan &&
                    !(J==Tail && (Rig.IsSerpent() || Rig.IsHound() || Rig.IsRay())))continue;
                Out.Rotations[J]=(Back*Seat.Rotations[J]).GetNormalized();
                Fixed[J]=1;
            }
            else if(Parent>0 && Fixed[Parent])
            {
                Out.Rotations[J]=Seat.Rotations[J];
                Fixed[J]=1;
            }
        }
        Body.From(Rig,Out);
        const P Shift=Clearance(Rig,D,Body.P,Body.Q);
        Out.Prop+=Shift;
        Out.Root+=Shift;
    }
}
