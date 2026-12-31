#include "NightView.h"
#include "Wardrobe.h"

float FNightView::Eye(const FNightRig* Rig,float Crouch)
{
    float High=133.f;
    if(Rig)
    {
        const auto& R=*Rig;
        High=R.SideMount()?FMath::Clamp(.77f*R.Dimensions.Z+R.NaturalLift(),89.f,147.f):
             R.IsCrawler()?FMath::Clamp(R.Dimensions.Z+14.f,93.f,140.f):R.IsHound()?88.f:
             R.IsOctopus()?109.f:R.IsRay()?116.f:FMath::Clamp(R.Dimensions.Z*.72f,107.f,139.f);
    }
    return FMath::Lerp(High,High*.765f,Crouch);
}

void FNightFraming::Bind(const FNightRig& Rig)
{
    using V=FVector3f;
    using Q=FQuat4f;
    float Side[Stops]={},Sin[Stops],Cos[Stops];
    const auto& Vertices=Rig.Surface.Vertices;
    for(int J=0;J<Stops;++J)
        FMath::SinCos(&Sin[J],&Cos[J],FMath::DegreesToRadians(15.f*(J-6)));
    // Pose a distributed subset rather than using the bind pose. A knight's
    // outstretched arms and a ray's wings have very different playing widths.
    const int Step=FMath::Max(1,Vertices.Num()/3800);
    TArray<V,TInlineAllocator<128>> Location;
    TArray<Q,TInlineAllocator<128>> Rotation;
    Location.SetNumUninitialized(Rig.Rest.Num());
    Rotation.SetNumUninitialized(Rig.Rest.Num());
    int Sample=0;
    for(auto Track:{"ready_pistol","carry_smg","fire_rifle","aim_rifle","aim_shotgun","aim_smg",
                    "carry_shotgun","fire_pistol","aim_sniper","walk","left","right","crouch_walk","crouch"})
    {
        auto* Clip=Rig.Find(Track);
        if(!Clip || !Clip->Frames.Num())continue;
        bool Low=FCStringAnsi::Strncmp(Track,"crouch",6)==0;
        float Height=FNightView::Eye(&Rig,Low)+11.f;
        FNightFrame Pose;
        Clip->Sample(Sample%2?.21f:.62f,Pose);
        Location[0]=Pose.Root;
        Rotation[0]=Pose.Rotations[0];
        for(int J=1;J<Rig.Rest.Num();++J)
        {
            int K=Rig.Parents[J];
            Rotation[J]=(Rotation[K]*Pose.Rotations[J]).GetNormalized();
            Location[J]=Location[K]+Rotation[K].RotateVector(Rig.Rest[J]-Rig.Rest[K]);
        }
        // Only the armed poses have a useful forearm position for a biped.
        if(Rig.IsHuman() && Clip->Weapon<0)continue;
        for(int I=Sample++%Step;I<Vertices.Num();I+=Step)
        {
            const auto& W=Vertices[I];
            V P=V::ZeroVector;
            for(int K=0;K<4;++K)if(W.Weight[K])
            {
                const int J=W.Joint[K];
                P+=(Rotation[J].RotateVector(W.Bind-Rig.Rest[J])+Location[J])*float(W.Weight[K]);
            }
            P/=255.f;
            if(P.Y<24.f)continue;
            P.Z-=Height;
            // Include the region around each sampled pitch and allow for
            // crouch, gait, upward aim and camera lift between zoom levels.
            for(int J=0;J<Stops;++J)
            {
                const float Depth=Cos[J]*P.X+Sin[J]*P.Z;
                const float Gap=FMath::Abs(Cos[J]*P.Z-Sin[J]*P.X);
                const float D=FMath::Max(0.f,Gap-(26.f+.24f*FMath::Abs(Depth)));
                Side[J]=FMath::Max(Side[J],P.Y+Depth*.0568f-1.58f*D);
            }
        }
    }
    // Bound the rate of lateral travel with pitch. Smooth both the value
    // and derivative in Reach so fine vertical aim stays continuous.
    for(int I=0;I<Stops;++I)
    {
        float Limit=0;
        for(int J=0;J<Stops;++J)
            Limit=FMath::Max(Limit,Side[J]-17.f*FMath::Abs(I-J));
        Edge[I]=FMath::Clamp(Limit,0.f,165.f);
    }
}

float FNightFraming::Reach(float Pitch) const
{
    const float U=FMath::Clamp(Pitch/15.f+6.f,0.f,11.9999f);
    const int K=int(U);
    const float T=U-K;
    const float Previous=Edge[FMath::Max(0,K-1)],Next=Edge[FMath::Min(K+2,Stops-1)];
    return FMath::CubicInterp(Edge[K],.5f*(Edge[K+1]-Previous),Edge[K+1],.5f*(Next-Edge[K]),T);
}

FNightView FNightView::Plan(const FNightRig* Rig,double Pitch,float Ads,float Crouch,bool Gliding)
{
    const double Height=Eye(Rig,Crouch);
    if(Gliding)return {Height,68.,575.,24.};
    const bool Ray=Rig && Rig->IsRay();
    const bool Octo=Rig && Rig->IsOctopus();
    const bool Pet=Rig && Rig->IsHound();
    const bool Crab=Rig && Rig->IsCrawler();
    const bool LongBody=Rig && Rig->SideMount();
    const bool Wide=Octo || Ray || Crab || LongBody;
    Pitch=FRotator::NormalizeAxis(Pitch);
    const double Up=FMath::SmoothStep(2.,37.,Pitch);
    const double Down=FMath::SmoothStep(10.,47.,-Pitch);
    const double Reach=Rig?Rig->Framing.Reach(Pitch):0.;
    const bool Biped=Rig && Rig->IsHuman();
    const double Thick=Biped?FMath::SmoothStep(49.,76.,Reach):0.;
    const double Below=FMath::SmoothStep(48.,81.,-Pitch);
    // Close the full distance along the sight axis. Keep most of the
    // hip shoulder and height so a centred target stays near the dot.
    const double Across=.25*Ads;
    const double Posture=FMath::Lerp(Pet?2.:4.,Ray?21.:Octo?13.:Pet?16.:15.+13.*Thick,Across)+Up*11.;
    // A bent wrist, the outer half of a forearm, and the raised magazine
    // of a side carrier have different sweeps as the gun pitches past us.
    const double Margin=Biped?10.+9.*Thick:Pet?19.:Ray?5.:Crab?9.:Octo?8.+8.*FMath::SmoothStep(30.,68.,Pitch):12.;
    auto Distance=[&](double Scale,double MinArm,double MinSide)
    {
        // The sight cone needs more room as the boom lengthens. Solve for
        // both a minimum angular separation and a useful on-screen size.
        const double Edge=Reach+Margin;
        constexpr double Slope=.061;
        double Offset=FMath::Max3(MinSide,Edge+MinArm*Slope,Edge/(1.-Scale*Slope));
        double Arm=FMath::Max(MinArm,Offset*Scale);
        return FVector2D(Arm,Offset);
    };
    const FVector2D Free=Distance(3.02,Wide?354.:Pet?265.:324.,Wide?115.:Pet?70.:86.+12.*Below);
    double Shoulder=Ray?124.:LongBody?FMath::Clamp(49.+.55*Rig->Dimensions.Y,92.,154.):Crab?96.:Octo?98.:Pet?55.:66.;
    Shoulder+=Pet?(Up*9.+Down*8.):Biped?Up*5.+16.*Below:Up*5.;
    const FVector2D Focus=Distance(2.27,Ray?278.:LongBody?251.:Crab?229.:Octo?241.:Pet?149.:157.,Shoulder);
    return {Height,Posture,FMath::Lerp(Free.X,Focus.X,double(Ads)),FMath::Lerp(Free.Y,Focus.Y,Across)};
}
