#include "NightHarness.h"
#include "Wardrobe.h"

namespace NightRack
{
    using P=FVector3f;
    using Q=FQuat4f;
    int Region(FName Name,bool Snake)
    {
        FString S=Name.ToString();
        if(Name=="head" || S.StartsWith(TEXT("ear")))return 1;
        if(S.StartsWith(TEXT("tail")))return 2;
        if(S.StartsWith(TEXT("fin")))return S.StartsWith(TEXT("finR"))?4:3;
        if(Snake && (Name=="pelvis" || Name=="rise0" || Name=="chest"))return 5;
        return 0;
    }
    P Skin(const FNightRig& Rig,TConstArrayView<P> Position,TConstArrayView<Q> Rotation,int Index)
    {
        const auto& V=Rig.Surface.Vertices[Index];
        P X=P::ZeroVector;
        for(int I=0;I!=4;++I)if(V.Weight[I])
        {
            const int J=V.Joint[I];
            X+=(Position[J]+Rotation[J].RotateVector(V.Bind-Rig.Rest[J]))*(float(V.Weight[I])/255.f);
        }
        return X;
    }
    float LowerBound(TConstArrayView<P> Points,P Axis)
    {
        float Lowest=BIG_NUMBER;
        for(const auto& V:Points)Lowest=FMath::Min(Lowest,V|Axis);
        return Lowest;
    }
}

void FNightHarness::Bind(const FNightRig& Rig)
{
    using namespace NightRack;
    if(!Rig.IsCrawler() && !Rig.IsRay() && !Rig.IsHound() && !Rig.SideMount())return;
    Base=Rig.IsSerpent()?Rig.Bone("neck"):Rig.IsHound()?Rig.Bone("chest"):0;
    if(Base<0)return;
    Gripper.Fit(Rig);
    if(Rig.IsRay())FitPins(Rig);
    else if(!Paired())FitSeat(Rig);
    const bool Side=Rig.IsHound() || Rig.SideMount();
    const P Across=Side?P::UpVector:P::RightVector;
    const P Forward=Paired()?P::UpVector:P::ForwardVector;
    const P Outward=Paired()?P::ForwardVector:Side?P::RightVector:Rig.IsRay()?-P::UpVector:P::UpVector;
    Planes.Add(Outward);
    auto Ring=[&](float Radius,int N)
    {
        for(int K=0;K<N;++K)
        {
            const float A=2.f*PI*K/N;
            Planes.Add(Outward+Radius*(FMath::Cos(A)*Forward+FMath::Sin(A)*Across));
        }
    };
    Ring(.34f,8);
    Ring(.801f,12);
    Ring(1.62f,12);
    Ring(3.6f,8);
    TArray<P> Directions=Planes;
    for(const auto& V:Planes)Directions.Add(-V);
    Directions.Append({P(1,0,0),P(-1,0,0),P(0,1,0),P(0,-1,0),P(0,0,1),P(0,0,-1)});
    const int N=Directions.Num();
    TArray<float> Maximum;
    Maximum.Init(-BIG_NUMBER,N*Rig.Names.Num());
    TArray<int> Support;
    Support.Init(-1,Maximum.Num());
    const auto& SkinPoints=Rig.Surface.Vertices;
    for(int K=0;K<SkinPoints.Num();++K)
    {
        const auto& V=SkinPoints[K];
        const int First=V.Joint[0]*N;
        for(int D=0;D<N;++D)
        {
            const float Height=V.Bind|Directions[D];
            if(Height>Maximum[First+D])
            {
                Maximum[First+D]=Height;
                Support[First+D]=K;
            }
        }
    }
    for(int J=0;J<Rig.Names.Num();++J)
    {
        auto& Indices=Parts[Region(Rig.Names[J],Rig.IsSerpent())];
        for(int D=0;D<N;++D)
        {
            const int Index=Support[J*N+D];
            if(Index>=0)Indices.AddUnique(Index);
        }
    }
}

FVector3f FNightHarness::Extension(const FNightRig& Rig,TConstArrayView<FVector3f> Positions,
    TConstArrayView<FQuat4f> Rotations,const FNightFrame& Frame,int Gun,int Alternate,float Lerp) const
{
    using namespace NightRack;
    if(Base<0 || Gun<0 || Gun>=5 || Carrier[Gun].IsEmpty())return P::ZeroVector;
    const Q Orient=Rotations[Base];
    const Q Relative=Frame.PropRotation.Inverse()*Orient;
    const bool Other=Lerp>.001f && Alternate>=0 && Alternate<5 && Alternate!=Gun;
    // Test the rotating magazine in its own coordinates. Use its current
    // angle and rail position so a fully extended reload need not push
    // every walking or aiming pose away from the body.
    struct FMovingPart
    {
        const FDrum* Part;
        Q Spin;
        P Shift;
    };
    TArray<FMovingPart,TInlineAllocator<4>> Moving;
    auto Prepare=[&](int Family,float Travel)
    {
        for(const FDrum& Part:Drums[Family])
        {
            const Q Spin(UWardrobe::CellRotation(Family,Part.Model,Travel).Quaternion());
            Moving.Add(FMovingPart{&Part,Spin,Part.Rail*Travel});
        }
    };
    Prepare(Gun,Frame.Mechanism.X);
    const int Active=Moving.Num();
    if(Other)Prepare(Alternate,0.f);
    auto Support=[&](int Family,const P& U,int First,int Last)
    {
        float Low=LowerBound(Carrier[Family],U);
        for(int J=First;J<Last;++J)
        {
            const auto& M=Moving[J];
            Low=FMath::Min(Low,(M.Shift|U)+LowerBound(M.Part->Hull,M.Spin.UnrotateVector(U)));
        }
        return Low;
    };
    // Dot(plane, outward) is one for each sample, so all values can
    // be compared directly in centimetres of bracket extension.
    float Distance=0.f;
    float Boundary[41];
    int Cached=0;
    TArray<P,TInlineAllocator<512>> Body;
    for(const auto& Piece:Parts)
    {
        if(Piece.IsEmpty())continue;
        Body.Reset(Piece.Num());
        for(auto K:Piece)Body.Add(Orient.UnrotateVector(Skin(Rig,Positions,Rotations,K)-Frame.Prop));
        float Need=BIG_NUMBER;
        for(int D=0;D<Planes.Num();++D)
        {
            const P Axis=Planes[D];
            if(D>=Cached)
            {
                const P U=Relative.RotateVector(Axis);
                float Low=Support(Gun,U,0,Active);
                if(Other)Low=FMath::Lerp(Low,FMath::Min(Low,Support(Alternate,U,Active,Moving.Num())),Lerp);
                Boundary[D]=1.71f*Axis.Size()-Frame.PropScale*Low;
                ++Cached;
            }
            float Edge=-BIG_NUMBER;
            for(const auto& V:Body)Edge=FMath::Max(Edge,V|Axis);
            Need=FMath::Min(Need,Edge+Boundary[D]);
            if(Need<=Distance)break;
        }
        Distance=FMath::Max(Distance,Need);
    }
    return Orient.RotateVector(Planes[0])*FMath::Min(76.f,Distance);
}

float FNightHarness::Foresee(const FNightRig& Rig,const FNightTrack& Track) const
{
    using namespace NightRack;
    if(Base<0)return 0.f;
    // Sample the complete clip once when it is selected. The camera must
    // allow for a victory leap without panning up and down on each bounce.
    TArray<P,TInlineAllocator<64>> Joints;
    TArray<Q,TInlineAllocator<64>> Rotations;
    Joints.SetNumUninitialized(Rig.Rest.Num());
    Rotations.SetNumUninitialized(Rig.Rest.Num());
    float Top=0;
    for(const auto& F:Track.Frames)
    {
        Joints[0]=F.Root;
        Rotations[0]=F.Rotations[0];
        for(int I=1;I<Joints.Num();++I)
        {
            const int Parent=Rig.Parents[I];
            Joints[I]=Joints[Parent]+Rotations[Parent].RotateVector(Rig.Rest[I]-Rig.Rest[Parent]);
            Rotations[I]=(Rotations[Parent]*F.Rotations[I]).GetNormalized();
        }
        for(const auto& Piece:Parts)
            for(int Index:Piece)Top=FMath::Max(Top,Skin(Rig,Joints,Rotations,Index).Z);
        if(Track.Weapon>=0 && Track.Weapon<5)
        {
            const P Axis=F.PropRotation.UnrotateVector(-P::UpVector);
            Top=FMath::Max(Top,F.Prop.Z-F.PropScale*LowerBound(Carrier[Track.Weapon],Axis));
        }
    }
    return Top;
}

FVector3f FNightHarness::Balance(const FNightRig& Rig,TConstArrayView<FVector3f> At,TConstArrayView<FQuat4f> Rotation,
    const FNightFrame& F,int Gun,int Other,float Lerp) const
{
    using namespace NightRack;
    // Let the swivels take small side loads. On a hard bank carry the
    // weapon back under the two feet so the links cannot cross the sight.
    const P A=F.PropRotation.UnrotateVector(Skin(Rig,At,Rotation,Pin[0])-F.Prop);
    const P B=F.PropRotation.UnrotateVector(Skin(Rig,At,Rotation,Pin[1])-F.Prop);
    auto Roof=[](int K){return K==4?32.1f:K?25.16f:18.1f;};
    float Clearance=Roof(Gun);
    if(Other>=0 && Other<5)Clearance=FMath::Lerp(Clearance,FMath::Max(Clearance,Roof(Other)),Lerp);
    const float S=F.PropScale;
    const float Y=(A.Y+B.Y)*.5f;
    const float Travel=FMath::Max(0.f,FMath::Abs(Y)-2.2f*S);
    const float Across=Travel*Travel/(Travel+1.64f*S);
    const float Rise=FMath::Max(0.f,Clearance*S-FMath::Min(A.Z,B.Z));
    return F.PropRotation.RotateVector(P(0,FMath::Sign(Y)*Across,-Rise*Rise/(Rise+.74f*S)));
}

void FNightHarness::FitTracks(FNightRig& Rig) const
{
    using namespace NightRack;
    if(Pin[0]<0 || Pin[1]<0)return;
    // Imported performances can predate the two-sided mount. Apply the
    // same contact limits to a paused frame as to in-game movement.
    TArray<P,TInlineAllocator<64>> At;
    TArray<Q,TInlineAllocator<64>> R;
    At.SetNumUninitialized(Rig.Rest.Num());
    R.SetNumUninitialized(Rig.Rest.Num());
    for(auto& Take:Rig.Tracks)
    {
        int Gun=Take.Value.Weapon;
        if(Gun<0 || Gun>=5)continue;
        float Lift=0;
        for(auto& F:Take.Value.Frames)
        {
            At[0]=F.Root;
            R[0]=F.Rotations[0];
            for(int J=1;J<R.Num();++J)
            {
                const int K=Rig.Parents[J];
                At[J]=At[K]+R[K].RotateVector(Rig.Rest[J]-Rig.Rest[K]);
                R[J]=(R[K]*F.Rotations[J]).GetNormalized();
            }
            const auto Travel=Balance(Rig,At,R,F,Gun,-1,0.f);
            F.Prop+=Travel;
            if(!Travel.IsNearlyZero(.035f))
                F.Prop+=Extension(Rig,At,R,F,Gun,-1,0.f);
            const P Up=F.PropRotation.UnrotateVector(P::UpVector);
            Lift=FMath::Max(Lift,3.4f-F.Prop.Z-F.PropScale*LowerBound(Carrier[Gun],Up));
        }
        if(Lift>0)for(auto& F:Take.Value.Frames){F.Root.Z+=Lift;F.Prop.Z+=Lift;}
    }
}
