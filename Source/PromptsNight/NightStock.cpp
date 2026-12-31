#include "NightStock.h"
#include "Wardrobe.h"
#include <algorithm>

namespace
{
void MeasureChest(const FNightRig& Rig,int Chest,TArray<FVector4f>& Planes)
{
    const int Shoulder=Rig.Bone("shoulderL"),Elbow=Rig.Bone("elbowL");
    const int Neck=Rig.Bone("neck"),Waist=Rig.Bone("waist"),Hips=Rig.Bone("pelvis");
    if(Shoulder<0 || Elbow<0 || Neck<0 || Hips<0)return;
    const float Cell=FMath::Max(.30f,(Rig.Rest[Elbow]-Rig.Rest[Shoulder]).Size()*.025f);
    // The arms in the reference pose must never become part of the volume
    // they are trying to clear. Sample each patch once even at a UV seam.
    TSet<FIntVector> Occupied;
    TArray<FVector3f> Shell;
    for(const auto& V:Rig.Surface.Vertices)
    {
        if(V.Bind.Z<Rig.Rest[Hips].Z-3.f || V.Bind.Z>Rig.Rest[Neck].Z+1.f)continue;
        int Body=0;
        for(int K=0;K<4;++K)
        {
            const int J=V.Joint[K];
            if(J==Chest || J==Neck || J==Waist || J==Hips)Body+=V.Weight[K];
        }
        if(Body<207)continue;
        const FVector3f Local=V.Bind-Rig.Rest[Chest];
        const FVector3f P=Local/Cell;
        bool Present=false;
        Occupied.Add(FIntVector(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y),FMath::RoundToInt(P.Z)),&Present);
        if(!Present)Shell.Add(Local);
    }
    if(Shell.Num()<100)return;
    // Limit the influence of tassels, buckles and loose triangles. Select
    // the outer percentile once at bind time, never on the animation tick.
    TArray<float> D;
    D.SetNumUninitialized(Shell.Num());
    const int Rank=Shell.Num()-FMath::Max(3,Shell.Num()/250);
    auto Add=[&](FVector3f Normal)
    {
        Normal.Normalize();
        for(int I=0;I<D.Num();++I)D[I]=Normal|Shell[I];
        std::nth_element(D.GetData(),D.GetData()+Rank,D.GetData()+D.Num());
        Planes.Emplace(Normal.X,Normal.Y,Normal.Z,D[Rank]);
    };
    Add(FVector3f::ForwardVector);
    for(float Rise:{0.f,.64f,-.64f,1.65f,-1.65f})
    {
        const bool Cap=FMath::Abs(Rise)>1.f;
        for(int A=Cap?-75:-108;A<=(Cap?15:36);A+=Cap?45:24)
        {
            const float Angle=FMath::DegreesToRadians(float(A));
            Add(FVector3f(FMath::Cos(Angle),FMath::Sin(Angle),Rise));
        }
    }
    Add(FVector3f::UpVector);
    Add(-FVector3f::UpVector);
}
}

float FNightStock::SleeveGap(FVector3f Elbow,FVector3f Wrist) const
{
    // The fixed wrist is a grip constraint. Sample only the free part of
    // the forearm. A front or side plane can separate the whole segment.
    float Gaps[]={-BIG_NUMBER,-BIG_NUMBER,-BIG_NUMBER,-BIG_NUMBER,-BIG_NUMBER};
    for(const auto& Plane:ChestPlanes)
    {
        const FVector3f N(Plane.X,Plane.Y,Plane.Z);
        const float A=(Elbow|N)-Plane.W;
        const float Step=((Wrist-Elbow)|N)*.2f;
        if(A>8.f && A+4.f*Step>8.f)return 8.f;
        for(int I=0;I<5;++I)Gaps[I]=FMath::Max(Gaps[I],A+I*Step);
    }
    float Near=Gaps[0];
    for(int I=1;I<5;++I)Near=FMath::Min(Near,Gaps[I]);
    return Near;
}

void FNightStock::Bind(const FNightRig& Rig)
{
    ChestPlanes.Reset();
    if(!Rig.IsHuman())return;
    const int32 Torso=Rig.Bone("chest");
    Forearm=Rig.Bone("elbowR");
    if(Torso<0 || Forearm<0 || Rig.Rest.IsEmpty())return;
    MeasureChest(Rig,Torso,ChestPlanes);
    TArray<int32> Mask={Torso,Rig.Bone("neck"),Rig.Bone("waist"),Rig.Bone("pelvis"),
                         Rig.Bone("shoulderR"),Rig.Bone("clavicleR"),Rig.Bone("clavicleL"),Forearm};
    for(int I=0;I<2;++I)
    {
        Sleeve[I]=Rig.Sleeve(0,I,Forearm);
        if(Sleeve[I]>=0)Mask.Add(Sleeve[I]);
    }
    auto& Samples=Rig.Surface.Vertices;
    TMap<FIntVector,int32> Hull,Hip,Pads;
    const int32 Collar=Rig.Bone("clavicleR"),Upper=Rig.Bone("shoulderR");
    const int32 R=Rig.Bone("hipR"),L=Rig.Bone("hipL");
    const int32 LeftArm=Rig.Bone("shoulderL");
    const bool Small=LeftArm>=0 && Upper>=0 && (Rig.Rest[Upper]-Rig.Rest[LeftArm]).Size()<24.f;
    const int32 ToeR=Rig.Bone("toeR"),ToeL=Rig.Bone("toeL");
    const int32 FootR=Rig.Bone("ankleR"),FootL=Rig.Bone("ankleL");
    const int32 RightKnee=Rig.Bone("kneeR"),LeftKnee=Rig.Bone("kneeL");
    float H=Rig.Dimensions.Z;
    const float Step=FMath::Min(1.489f,FMath::Max(.98f,H*.0086f));
    for(int32 I=0;I<Samples.Num();++I)
    {
        const auto& V=Samples[I];
        const FVector3f X=V.Bind;
        const int J=V.Joint[0];
        if(J==R || J==L || J==RightKnee || J==LeftKnee || (Small && (J==FootR || J==FootL || J==ToeR || J==ToeL)))
        {
            if(!Small && (X.X<Rig.Rest[0].X-H*.045f || X.Z<Rig.Rest[0].Z-H*.316f))continue;
            const float Grid=1.28f*Step;
            const FIntVector Cell(FMath::RoundToInt(X.X/Grid),FMath::RoundToInt(X.Y/Grid),FMath::RoundToInt(X.Z/Grid));
            if(auto* Id=Hip.Find(Cell))
            {
                if(X.X>Samples[*Id].Bind.X)*Id=I;
            }
            else Hip.Add(Cell,I);
            continue;
        }
        if(!Mask.Contains(J))continue;
        if(J==Collar || J==Upper || IsForearm(J))
        {
            const float Fine=.279f*Step;
            const FIntVector T(FMath::RoundToInt(X.X/Fine),FMath::RoundToInt(X.Y/Fine),FMath::RoundToInt(X.Z/Fine));
            auto& Site=Pads.FindOrAdd(T,I);
            if(X.X>Samples[Site].Bind.X)Site=I;
        }
        if(!IsForearm(V.Joint[0]) && (X.X<Rig.Rest[Torso].X-.083f*H ||
            X.Z<Rig.Rest[0].Z-.066f*H || X.Y<-.13f*H))continue;
        const FIntVector Cell(FMath::RoundToInt(X.X/Step),FMath::RoundToInt(X.Y/Step),FMath::RoundToInt(X.Z/Step));
        if(auto* Id=Hull.Find(Cell))
        {
            if(X.X>Samples[*Id].Bind.X)*Id=I;
        }
        else Hull.Add(Cell,I);
    }
    Hip.GenerateValueArray(Legs);
    Legs.Sort();
    for(int32 Id:Legs)for(int K=0;K<4;++K)
        if(Samples[Id].Weight[K])Lower.AddUnique(Samples[Id].Joint[K]);
    Hull.GenerateValueArray(Sites);
    Sites.Sort();
    Pads.GenerateValueArray(Arm);
    Arm.Sort();
    for(int32 Id:Arm)for(int K=0;K<4;++K)
        if(Samples[Id].Weight[K])Joints.AddUnique(Samples[Id].Joint[K]);
    for(int32 Id:Sites)for(int K=0;K<4;++K)
        if(Samples[Id].Weight[K])Joints.AddUnique(Samples[Id].Joint[K]);
}

float FNightStock::Advance(const FNightRig& Rig,TConstArrayView<FVector3f> P,
    TConstArrayView<FQuat4f> Q,const FNightFrame& Pose,int32 Gun,bool ForearmOnly,FVector3f Feed) const
{
    if(Sites.IsEmpty() || Gun<0 || Gun>4 || Pose.PropScale<.1f)return 0.f;
    struct FBasis { FVector3f O,X,Y,Z; };
    FBasis Local[256];
    const float S=Pose.PropScale;
    const auto Inv=Pose.PropRotation.Inverse();
    for(int32 Id:Joints)
    {
        FBasis& A=Local[Id];
        const auto R=Inv*Q[Id];
        const auto Offset=P[Id]-Pose.Prop-Q[Id].RotateVector(Rig.Rest[Id]);
        A={Inv.RotateVector(Offset)/S,R.GetAxisX()/S,R.GetAxisY()/S,R.GetAxisZ()/S};
    }
    const FVector3f Direction=Inv.RotateVector(Feed);
    const int32 Chest=Gun?INDEX_NONE:Rig.Bone("chest"),Waist=Gun?INDEX_NONE:Rig.Bone("waist");
    constexpr float Back[5]={0,17,28,30,32};
    float Amount=0;
    for(int32 Id:Sites)
    {
        const auto& V=Rig.Surface.Vertices[Id];
        const bool NearArm=IsForearm(V.Joint[0]);
        if(ForearmOnly!=NearArm)continue;
        if(!Gun && V.Joint[0]!=Chest && V.Joint[0]!=Waist)continue;
        FVector3f W=FVector3f::ZeroVector;
        const auto B=V.Bind;
        for(int K=0;K<4;++K)if(V.Weight[K])
        {
            const auto& A=Local[V.Joint[K]];
            W+=(A.O+A.X*B.X+A.Y*B.Y+A.Z*B.Z)*float(V.Weight[K]);
        }
        W*=1.f/255.f;
        if(!Gun)
        {
            // A pistol turns across the chest during a reload. Project
            // the deformed front plate into the grip's frame. Feed both
            // wrists away from the ribs, even when the barrel is vertical.
            if(W.SizeSquared()>FMath::Square(47.f))continue;
            auto Clearance=[&](FVector3f Center,float R)
            {
                const FVector3f Delta=W-Center;
                const float Forward=Delta|Direction;
                const float Across2=FMath::Max(0.f,Delta.SizeSquared()-Forward*Forward);
                const float Lift=R+Forward-.57f*Across2/R;
                Amount=FMath::Max(Amount,Lift);
            };
            const float Cell=Pose.Mechanism.X;
            const float Slide=Pose.Mechanism.Y;
            Clearance(FVector3f(-1.4f,0,-3.9f),4.95f);
            Clearance(FVector3f(-2.6f-.72f*Cell,0,-9.5f-2.93f*Cell),4.77f);
            Clearance(FVector3f(-.1f,0,2.1f),4.89f);
            Clearance(FVector3f(-2.12f-3.2f*Slide,0,8.55f),5.96f);
            Clearance(FVector3f(4.f,0,9.17f),5.92f);
            Clearance(FVector3f(10.5f,0,9.17f),5.85f);
            Clearance(FVector3f(17.6f,0,8.86f),5.32f);
            continue;
        }
        if(ForearmOnly)
        {
            // Signed clearances to the rear pad, comb and receiver.
            const float X=W.X+Back[Gun],Y=FMath::Abs(W.Y);
            const float RearGap=FMath::Max3(FMath::Abs(X-1.7f-.093f*(W.Z-5.2f))-3.62f,
                        FMath::Abs(W.Z-5.2f)-7.31f,Y-3.97f);
            const float Comb=FMath::Max3(FMath::Abs(X-8.2f)-9.2f,FMath::Abs(W.Z-8.69f)-4.11f,Y-3.63f);
            const float Rail=FMath::Max3(FMath::Abs(W.X+1.2f)-9.3f,FMath::Abs(W.Z-9.f)-6.86f,Y-4.1f);
            Amount=FMath::Max(Amount,.17f-FMath::Min3(RearGap,Comb,Rail));
            continue;
        }
        const float Rear=W.X+Back[Gun]+2.27f-.08f*(W.Z-5.2f);
        if(Rear<Amount)continue;
        const float Side=FMath::Max(0.f,FMath::Abs(W.Y)-4.12f);
        const float Height=FMath::Max(0.f,FMath::Abs(W.Z-5.57f)-7.94f);
        // Continuous falloff at both long edges of the rubber pad.
        float Depth=Rear-3.15f*FMath::Sqrt(Side*Side+Height*Height);
        Amount=FMath::Max(Amount,Depth);
    }
    return Amount*S;
}

float FNightStock::Raise(const FNightRig& Rig,TConstArrayView<FVector3f> P,
    TConstArrayView<FQuat4f> Q,const FNightFrame& Pose,int32 Gun) const
{
    if(Legs.IsEmpty() || Gun<0 || Gun>4 || Pose.PropScale<.1f)return 0.f;
    const float Down=-Pose.PropRotation.GetForwardVector().Z;
    // When a short torso sits on a large boot the magazine can touch
    // the thigh even in level carry. Use the full lift before the long
    // stock rotates into the lap.
    const float Mini=1.f-FMath::SmoothStep(.501f,.664f,Pose.PropScale);
    const float Enter=.183f-.362f*Mini;
    if(Down<Enter)return 0.f;
    struct FBasis { FVector3f O,X,Y,Z; };
    FBasis Local[256];
    const float S=Pose.PropScale;
    const auto Inv=Pose.PropRotation.Inverse();
    for(int32 Id:Lower)
    {
        const auto R=Inv*Q[Id];
        const auto Offset=P[Id]-Pose.Prop-Q[Id].RotateVector(Rig.Rest[Id]);
        Local[Id]={Inv.RotateVector(Offset)/S,R.GetAxisX()/S,R.GetAxisY()/S,R.GetAxisZ()/S};
    }
    // Lower support planes of the grip, magazine, secondary grip
    // and handguard. Round their sides to avoid a discontinuity as
    // a knee crosses the edge of the projecting magazine.
    float Amount=0.f;
    for(int32 Id:Legs)
    {
        const auto& V=Rig.Surface.Vertices[Id];
        FVector3f W=FVector3f::ZeroVector;
        const auto B=V.Bind;
        for(int K=0;K<4;++K)if(V.Weight[K])
        {
            const auto& A=Local[V.Joint[K]];
            W+=(A.O+A.X*B.X+A.Y*B.Y+A.Z*B.Z)*float(V.Weight[K]);
        }
        W*=1.f/255.f;
        if(W.Z<Amount-17.f || W.X<-15.f-20.f*Mini || W.X>52.f+30.f*Mini || FMath::Abs(W.Y)>20.f)continue;
        auto Pad=[&](float A,float End,float Half,float Base)
        {
            if(W.Z-Base+.92f<Amount)return;
            const float Run=FMath::Max3(0.f,A-W.X,W.X-End);
            const float Side=FMath::Max(0.f,FMath::Abs(W.Y)-Half);
            Amount=FMath::Max(Amount,W.Z-Base+.92f-1.42f*FMath::Sqrt(Side*Side+Run*Run));
        };
        const float Cell=Pose.Mechanism.X;
        Pad(-5.98f,2.34f,3.05f,-11.09f-(Gun==0?2.96f*Cell:0.f));
        if(Gun>0)
        {
            if(Gun!=3)Pad(7.f,16.56f,2.85f,-10.42f-Cell*5.36f);
            if(Gun==1)Pad(15.f,21.4f,2.72f,-3.47f);
            Pad(5.5f,42.f,4.32f,Gun==3?-.53f:1.85f);
            if(Mini>.001f)
            {
                constexpr float Back[]={0,17,28,30,32};
                Pad(-5.98f-Mini*(Back[Gun]-2.7f),-3.2f,3.96f,-1.7f);
            }
        }
    }
    return FMath::Min(14.f,Amount*S*1.36f)*FMath::SmoothStep(Enter,.46f-.379f*Mini,Down);
}

namespace
{
    // Frontier of the three rear components from arsenal.py. Rounded
    // edges get a little extra room for the fitted and padded costumes.
    float Penetration(FVector3f X)
    {
        const float Y=FMath::Abs(X.Y);
        const float D=X.Z-5.2f;
        const float First=FMath::Min3(3.695f-Y,7.05f-FMath::Abs(.9968f*D+.0799f*(X.X+.58f)),
            1.175f-FMath::Abs(.9968f*(X.X+.58f)-.0799f*D));
        const float Other=FMath::Min3(3.55f-Y,6.4f-FMath::Abs(.9888f*(D-.3f)+.1494f*(X.X-2.2f)),
            3.06f-FMath::Abs(.9888f*(X.X-2.2f)-.1494f*(D-.3f)));
        const float Comb=FMath::Min3(3.45f-Y,2.75f-FMath::Abs(X.Z-8.95f),6.675f-FMath::Abs(X.X-6.f));
        return FMath::Max3(First,Other,Comb);
    }
    float Square4(FVector4f V)
    {
        return V.X*V.X+V.Y*V.Y+V.Z*V.Z+V.W*V.W;
    }
    FVector4f Cap4(FVector4f V,float Limit)
    {
        const float D=Square4(V);
        return D<=Limit*Limit?V:V*(Limit*FMath::InvSqrt(D));
    }
}

FVector4f FNightStock::Relief(const FNightRig& Rig,TConstArrayView<FVector3f> P,
    TConstArrayView<FQuat4f> Q,const FNightFrame& Pose,int32 Gun,FVector4f Last,float Step,
    TFunctionRef<void(FVector4f)> Place,float Projection) const
{
    using Vec=FVector3f;
    const FVector4f Zero(0,0,0,0);
    if(Arm.IsEmpty() || Gun<0 || Gun>4 || Pose.PropScale<.215f)return Zero;
    if(!Gun)
    {
        const FVector4f Recovery=Last-Cap4(Last,Step);
        Place(Recovery);
        return Recovery;
    }
    const float S=Pose.PropScale;
    constexpr float Back[5]={0,17,28,30,32};
    const auto Inv=Pose.PropRotation.Inverse();
    struct FFrame { Vec T,X,Y,Z; };
    FFrame Bones[256];
    auto Refresh=[&]()
    {
        for(int Id:Joints)
        {
            auto& A=Bones[Id];
            const auto R=Inv*Q[Id];
            A={Inv.RotateVector(P[Id]-Q[Id].RotateVector(Rig.Rest[Id])-Pose.Prop)/S+
               Vec(Back[Gun],0,0),R.GetAxisX()/S,R.GetAxisY()/S,R.GetAxisZ()/S};
        }
    };
    auto Sample=[&](int Id)
    {
        const auto& V=Rig.Surface.Vertices[Id];
        const auto B=V.Bind;
        Vec Site=Vec::ZeroVector;
        for(int K=0;K<4;++K)if(V.Weight[K])
        {
            const auto& A=Bones[V.Joint[K]];
            Site+=(A.T+A.X*B.X+A.Y*B.Y+A.Z*B.Z)*float(V.Weight[K]);
        }
        return Site*(1.f/255.f);
    };
    // Work only near the pad. Keep nearby clear points in the active
    // set so a successful collar swing cannot put the cuff into the pad.
    TArray<int,TInlineAllocator<256>> Use;
    Refresh();
    float Initial=0;
    const float Compact=1.f-FMath::SmoothStep(.73f,.88f,S);
    const float Margin=.641f+.353f*Compact+.075f*(1.f-FMath::SmoothStep(.501f,.656f,S));
    const float Band=3.75f/S;
    for(int Id:Arm)
    {
        const auto X=Sample(Id);
        if(X.X< -2.46f-Band || X.X>12.8f+Band || FMath::Abs(X.Y)>3.72f+Band ||
           FMath::Abs(X.Z-5.39f)>7.61f+Band)continue;
        const float Depth=Penetration(X)*S+Margin;
        if(Depth< -3.62f)continue;
        Use.Add(Id);
        Initial=FMath::Max(Initial,Depth);
    }
    if(Initial<.001f && Square4(Last)<1.e-8f)return Zero;
    // Reserve extra collar travel on a short reach when the stock
    // actually pressures the chest. Otherwise avoid fighting the cuff
    // during an overhead swing by leaving its natural roll in the solve.
    const float LimitArm=.323f+.185f*(1.f-FMath::SmoothStep(.501f,.656f,S))+(.087f+.128f*FMath::SmoothStep(2.3f,8.25f,Projection))*Compact;
    auto Clamp=[&](FVector4f Offset)
    {
        FVector4f Request=Cap4(Offset,LimitArm);
        return Last+Cap4(Request-Last,Step);
    };
    FVector4f Best=Clamp(Zero);
    auto Energy=[&](FVector4f Offset)
    {
        Place(Offset);
        Refresh();
        float Worst=0.f,Total=0.f;
        for(int Id:Use)
        {
            const float Depth=FMath::Max(0.f,Penetration(Sample(Id))*S+Margin);
            Worst=FMath::Max(Worst,Depth);
            Total+=Depth*Depth;
        }
        return FMath::Sqrt(.83f*Worst*Worst+.030f*Total+
            .41f*Square4(Offset)+.24f*Square4(Offset-Last));
    };
    float Score=Energy(Best);
    auto Try=[&](FVector4f V)
    {
        V=Clamp(V);
        const float Cost=Energy(V);
        if(Cost<Score){Best=V;Score=Cost;}
    };
    // The derivative of elbow bend grows steep near full extension.
    // Measure it on the actual solve, including clavicle and sleeve roll.
    if(Initial>.001f && Square4(Last)>1.e-7f)Try(Last*.968f);
    for(int Pass=0;Pass<3 && Score>.053f && !Use.IsEmpty();++Pass)
    {
        const float H=Pass==0?.029f:Pass==1?.015f:.007f;
        const FVector4f Probe=Best;
        const float At=Score;
        FVector4f G=Zero;
        for(int K=0;K<4;++K)
        {
            auto Shift=Zero;
            Shift[K]=H;
            const float A=Energy(Probe+Shift);
            const float B=Energy(Probe-Shift);
            G[K]=(A-B)*(.5f/H);
            if(FMath::Min(A,B)<Score)Try(A<B?Probe+Shift:Probe-Shift);
        }
        const auto Move=G*(At*1.33f/(Square4(G)+.31f));
        Try(Probe-Move);
        if(Score>.82f*At)Try(Probe-Move*.46f);
    }
    // When two opposite faces of the pad touch the jacket at once,
    // the gradient of the deepest point can reverse within a fraction
    // of a degree. Test shallow diagonal arcs on that rare ridge.
    if(Score>.496f && !Use.IsEmpty())
    {
        for(float Limit:{.143f,.063f,.026f})
        {
            const FVector4f Probe=Best;
            const float D=FMath::Min(Limit,Step);
            for(int Index=0;Index<16;++Index)
            {
                const FVector4f Turn(Index&1?D:-D,Index&2?D:-D,Index&4?D:-D,Index&8?D:-D);
                Try(Probe+Turn*.5f);
            }
            if(Score<.351f)break;
        }
    }
    Place(Best);
    return Best;
}
