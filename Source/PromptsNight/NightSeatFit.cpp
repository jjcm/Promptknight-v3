#include "NightSeatFit.h"
#include "NightAnimator.h"
#include "NightCabin.h"
#include "NightSeatPan.h"
#include "NightSupport.h"
#include "Components/SceneComponent.h"

namespace
{
    using P=FVector3f;
    using Q=FQuat4f;
    struct FChairSample
    {
        float Base=1.e5f;
        float Runner=0;
        float Advance=-1.e4f,Height=0;
        float Bearing=1.e4f,Front=1.e4f;
        float Recess=-1.e5f;
        float Rail=0;
        float Grip=0;
    };

    // Keep the moving hands out of the clearance test. The two grip
    // positions are instead constraints on how far we can shift the hips.
    FChairSample SampleDriver(const FNightRig& Rig,const TArray<uint8>& Core,float Steering,FNightAnimator& Motion)
    {
        FNightDrive D;
        D.Seated=D.Crouching=true;
        D.Wheel=Steering;
        D.Throttle=.42f;
        FNightFrame F;
        Motion.Evaluate(Rig,D,1.f/60.f,F);
        TArray<Q,TInlineAllocator<96>> Rot;
        TArray<P,TInlineAllocator<96>> Pos;
        Rot.Add(F.Rotations[0]);
        Pos.Add(F.Root+P(NightCabin::Hip)-P(0.f,0.f,88.f));
        for(int J=1;J<F.Rotations.Num();++J)
        {
            const int Parent=Rig.Parents[J];
            Rot.Add((Rot[Parent]*F.Rotations[J]).GetNormalized());
            Pos.Add(Pos[Parent]+Rot[Parent].RotateVector(Rig.Rest[J]-Rig.Rest[Parent]));
        }
        FChairSample Result;
        if(Rig.IsHuman())
        {
            Result.Advance=F.Root.X;
            Result.Height=F.Root.Z;
            // Front of the adjustable pan stops behind the knee fold.
            const int Knee=Rig.Bone("kneeL"),Hip=Rig.Bone("hipL");
            const float Thigh=Knee>0 && Hip>0?(Rig.Rest[Knee]-Rig.Rest[Hip]).Size():43.f;
            const float Front=FMath::Min(0.f,.80f*Thigh-32.f);
            Result.Runner=FMath::Clamp(F.Root.X+Front,-8.f,23.f);
        }
        if(Rig.IsHound())
        {
            // Centre the cushion under the rear feet, even on a long
            // torso whose pelvis needs extra room behind the column.
            const int Left=Rig.Bone("backL"),Right=Rig.Bone("backR");
            if(Left>0 && Right>0)Result.Runner=FMath::Clamp(.5f*(Pos[Left].X+Pos[Right].X)+7.5f,-46.f,0.f);
        }
        for(int K=0;K<2;++K)
        {
            const int Grip=NightSupport::GripBone(Rig,K);
            if(Grip>0)
            {
                const P Target=NightCabin::Grip(K,Steering)+P(NightCabin::Hip)-P(0,0,88);
                // Paw pads meet the wheel a short distance in front of
                // the toe joint. Only that much motion along the column
                // is free. Sliding along the rim is still a missed grip.
                const P Line=Pos[Grip]-Target;
                const float Pad=Rig.IsHound()?FMath::Clamp(Line|P(NightCabin::Column),0.f,13.f):0.f;
                Result.Grip=FMath::Max(Result.Grip,(Line-P(NightCabin::Column)*Pad).Size());
            }
        }
        auto Skin=[&](const auto& Site)
        {
            P At=P::ZeroVector;
            for(int K=0;K<4;++K)if(Site.Weight[K])
            {
                const int B=Site.Joint[K];
                At+=(Pos[B]+Rot[B].RotateVector(Site.Bind-Rig.Rest[B]))*(Site.Weight[K]/255.f);
            }
            return At;
        };
        const P Out(NightCabin::Column);
        const P Roof(NightCabin::Hub);
        const auto& Cloud=Rig.Surface.Vertices;
        const int Step=FMath::Max(1,Cloud.Num()/5900);
        // Use a profile for the underside of the thighs. On short legs
        // a low toe or the heel can hang beneath the cushion's front
        // edge. Pull the pan back until it ends behind that leg.
        constexpr int Bins=44;
        float Section[Bins];
        for(float& V:Section)V=1.e4f;
        for(int I=0;I<Cloud.Num();I+=Step)
        {
            const auto& Site=Cloud[I];
            const P At=Skin(Site);
            const float Across=FMath::Abs(At.Y);
            const float X=At.X-Rig.Seat.Runner;
            if(Rig.IsHuman() && Across<24.f)
            {
                const int Slice=FMath::FloorToInt(At.X-Pos[0].X+8.f);
                if(Slice>=0 && Slice<Bins)Section[Slice]=FMath::Min(Section[Slice],At.Z);
                if(Slice>=-7 && Slice<=11)
                    Result.Bearing=FMath::Min(Result.Bearing,At.Z);
            }
            if(Across<23.7f && X>=-27.f && X<11.5f)
                Result.Base=FMath::Min(Result.Base,At.Z);
            if(Across<24.f && At.Z>=72.f && At.Z<=134.f)
            {
                const float Trim=-26.2f-.232f*(At.Z-82.f);
                Result.Recess=FMath::Max(Result.Recess,Trim-X);
            }
            if(!Core[Site.Joint[0]] && !Site.Vital)continue;
            const P Delta=At-Roof;
            const float Plane=Delta|Out;
            if(At.Z<98.f || Plane>6.f || Plane<-45.f)continue;
            const float RadiusSq=Delta.SizeSquared()-Plane*Plane;
            if(RadiusSq<27.f*27.f)
                Result.Rail=FMath::Max(Result.Rail,6.f-Plane);
        }
        if(Rig.IsHuman())
        {
            for(int Bin=12;Bin<Bins;++Bin)if(Section[Bin]<Result.Bearing-1.9f)
            {
                Result.Front=Pos[0].X+Bin-8.f;
                break;
            }
        }
        return Result;
    }
}

void FNightSeatFit::Fit(FNightRig& Rig)
{
    *this={};
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCabinSurvey")) &&
       FParse::Param(FCommandLine::Get(),TEXT("NightFixedSeat")))return;
#endif
    if(Rig.Surface.Vertices.IsEmpty() || Rig.SteerTake.Frames.IsEmpty())return;
    TArray<uint8> Core;
    Core.Init(0,Rig.Rest.Num());
    for(FName Key:{FName("pelvis"),FName("waist"),FName("chest"),FName("neck"),FName("head"),FName("keel")})
    {
        const int I=Rig.Bone(Key);
        if(I>=0)Core[I]=1;
    }
    // Cover the steering arc at several moments in the driver's own
    // performance. Each candidate must keep its original reach.
    auto Sweep=[&](int Count=5)
    {
        FChairSample Result;
        for(int I=0;I<Count;++I)
        {
            FNightAnimator Motion;
            Motion.Reset(Rig);
            Motion.WheelTime=float(I)/Count;
            const float Turn=FMath::Sin(Motion.WheelTime*UE_TWO_PI*(Count>5?2.f:1.f));
            const auto S=SampleDriver(Rig,Core,Turn,Motion);
            Result.Base=FMath::Min(Result.Base,S.Base);
            Result.Recess=FMath::Max(Result.Recess,S.Recess);
            Result.Rail=FMath::Max(Result.Rail,S.Rail);
            Result.Grip=FMath::Max(Result.Grip,S.Grip);
            Result.Runner+=S.Runner/Count;
            Result.Advance=FMath::Max(Result.Advance,S.Advance);
            Result.Height+=S.Height/Count;
            Result.Bearing=FMath::Min(Result.Bearing,S.Bearing);
            Result.Front=FMath::Min(Result.Front,S.Front);
        }
        return Result;
    };
    auto Best=Sweep(Rig.IsHuman()?11:5);
    if(Rig.IsHuman())
    {
        const auto Initial=Best;
        Forward=Best.Advance;
        // A short driver's knees can reach the bottom of the wheel.
        // Let the pan sink as it moves forward on its runners.
        Height=Best.Height-(Best.Rail>1.f?0.f:5.6f*FMath::SmoothStep(11.f,27.f,Forward));
        Best=Sweep();
        if(Best.Grip>FMath::Max(2.f,Initial.Grip+.6f))
        {
            Forward=Height=0;
            Best=Initial;
        }
    }
    const float MaxReach=FMath::Max(2.f,Best.Grip+.58f);
    const bool Lift=Rig.IsCrawler() || Rig.IsHuman() || Rig.IsSerpent();
    if(Best.Rail>1.f && Lift)
    {
        Tilt=-FMath::Clamp(Best.Rail*(Rig.IsCrawler()?.44f:Rig.IsSerpent()?1.95f:1.48f),3.f,Rig.IsCrawler()?14.f:20.f);
        const auto Trial=Sweep();
        if(Trial.Grip<=MaxReach && Trial.Rail<Best.Rail)Best=Trial;
        else Tilt=0;
    }
    const float Margin=Rig.IsCrawler()?3.3f:Rig.IsHound()?4.2f:Rig.IsSerpent()?5.f:1.5f;
    const float Want=FMath::Min(Best.Rail+Margin,Rig.IsHuman()?14.f:Rig.IsCrawler()?42.f:Rig.IsSerpent()?24.f:Rig.IsHound()?46.f:26.f);
    if(Best.Rail>.2f)
    {
        for(float Gain:{1.f,.89f,.82f,.65f,.46f,.28f,.135f})
        {
            // Raise a quadruped only slightly. Following the full rake of
            // the column lifts the shoulders away from the low grip.
            Shift=Rig.IsHound()?P(-Want*Gain/.891f,0.f,2.f*Gain):P(NightCabin::Column)*(Want*Gain);
            const auto Trial=Sweep();
            if(Trial.Grip<=MaxReach){Best=Trial;break;}
            Shift=P::ZeroVector;
        }
    }
    Runner=Best.Runner;
    if(Rig.IsHuman())Runner=FMath::Max(-15.f,FMath::Min(float(Runner),Best.Front-15.f));
    Best=Sweep(11);
    if(Rig.IsHuman() && Best.Bearing<1.e4f)
    {
        const float Fit=FMath::Max(-15.f,FMath::Min(float(Runner),Best.Front-15.f));
        if(Fit<Runner-.5){Runner=Fit;Best=Sweep(11);}
    }
    if(Best.Base<1.e4f)
    {
        const float Air=Rig.IsRay() || Rig.IsHover()?17.f:Rig.IsHound()?2.f:Rig.IsHuman()?.8f:.5f;
        PadHeight=FMath::Clamp(Best.Base-82.f-Air,-25.f,32.f);
    }
    const float Behind=Best.Recess+.14f*float(PadHeight)+(Rig.IsHuman()?5.5f:3.25f);
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCabinSurvey")))
        UE_LOG(LogTemp,Display,TEXT("Driver fit %s tilt %.2f offset %.2f rail %.3f reach %.3f limit %.3f"),*Rig.Id,Tilt,Shift.Size(),Best.Rail,Best.Grip,MaxReach);
#endif
    LowBack=(!Rig.IsHuman() && !Rig.IsSerpent()) || Behind>17.f;
    Recess=LowBack?0.:FMath::Clamp(Behind,-18.f,17.f);
    if(Rig.IsHound())for(int K=0;K<2;++K)
    {
        const int Paw=Rig.Bone(K?"backL":"backR");
        if(Paw<4)continue;
        for(const auto& Foot:Rig.Feet)if(Foot.Bone==Paw && !Foot.Support.IsEmpty())
        {
            float Low=0;
            for(const P& Point:Foot.Support)Low=FMath::Min(Low,Point.Z);
            const float Side=K?-1.f:1.f;
            Rear[K].Foot=Paw;
            // Measure the fur against the stitched surface, including the
            // higher outer bolster. Let the loaded sole depress it 4 mm.
            const float Across=Side*FMath::Clamp(FMath::Abs(Rig.Rest[Paw].Y),11.f,15.f);
            double Bearing=0.;
            for(const auto& V:Rig.Surface.Vertices)if(V.Joint[0]==Paw)
            {
                const P Delta=V.Bind-Rig.Rest[Paw];
                if(Delta.Z>Low+9.f)continue;
                const double H=NightSeatPan::Top(-4.+Delta.X,Across+Delta.Y);
                if(H>0.)Bearing=FMath::Max(Bearing,40.+(H-40.)*(1.+PadHeight/42.)-Delta.Z);
            }
            if(Bearing<=0.)Bearing=82.+PadHeight-Low;
            const P Pan(Runner-4.,Across,Bearing-.4);
            Rear[K].Goal=Pan-P(NightCabin::Hip)+P(0,0,88);
        }
    }
}

void FNightSeatFit::Place(USceneComponent* Pan,USceneComponent* Back,double Stowed,bool Show) const
{
    const double Scale=1.+PadHeight/42.;
    Pan->SetRelativeTransform(FTransform(FQuat::Identity,FVector(Runner,0,40.*(1.-Scale)),FVector(1.,1.,Scale)));
    // Slide the back vertically into the floor before hiding it. Keep the
    // buckle sewn to the cushion while the backrest moves independently.
    Back->SetRelativeLocation(FVector(Runner-Recess,0.,PadHeight*.6-92.*Stowed));
    if(Pan->IsVisible()!=Show)Pan->SetVisibility(Show);
    const bool Up=Show && Stowed<1.;
    if(Back->IsVisible()!=Up)Back->SetVisibility(Up);
}
