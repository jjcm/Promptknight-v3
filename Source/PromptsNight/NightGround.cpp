#include "NightGround.h"
#include "NightSlide.h"
#include "NightTile.h"
#include "Engine/World.h"
#include "Wardrobe.h"

bool FNightGround::Trace(FVector P,float Above,float Below,FPatch& Out) const
{
    // Restrict queries to the actual island. Pawns, supplies and effects
    // cannot become a new step under the boot or a six-legged chassis.
    FHitResult Hit;
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NightFooting),false);
    if(!World->LineTraceSingleByObjectType(Hit,P+FVector(0,0,Above),P-FVector(0,0,Below),Static,Query))return false;
    const float MinUp=SlidingOnGround && Cast<UNightTile>(Hit.GetComponent())?NightSlide::MinTerrainZ:.688f;
    if(Hit.ImpactNormal.Z<MinUp || Hit.bStartPenetrating)return false;
    Out.Up=FVector3f(Turn.UnrotateVector(Hit.ImpactNormal)).GetSafeNormal();
    Out.Z=float(Hit.ImpactPoint.Z-Center.Z);
    return Out.Up.Z>=(SlidingOnGround?NightSlide::MinTerrainZ:.67f);
}

bool FNightGround::Place(const UWorld* Scene,FVector Origin,FQuat Facing,bool Sliding)
{
    SlidingOnGround=Sliding;
    World=Scene;
    Center=Origin;
    Turn=Facing;
    FPatch Patch;
    if(!World || !Trace(Origin,19.f,51.f,Patch))return false;
    Up=Patch.Up;
    // On the sharpest slopes the rounded capsule sits 43 cm above the
    // surface at its centre. Ordinary foot plants retain the step limit.
    Lift=FMath::Clamp(Patch.Z,Sliding && Up.Z<.688f?-47.f:-23.f,11.f);
    Center.Z+=Lift;
    return true;
}

bool FNightGround::Sample(FVector3f Ankle,FPatch& Contact) const
{
    const float Step=-(Ankle.X*Up.X+Ankle.Y*Up.Y)/Up.Z;
    if(Platform){Contact={Up,Step};return true;}
    FVector Probe=Center+Turn.RotateVector(FVector(Ankle.X,Ankle.Y,Step));
    if(!Trace(Probe,37.f,42.f,Contact))return false;
    // Discard an unsupported drop or a wall ledge beyond leg travel.
    return FMath::Abs(Contact.Z-Step)<31.f;
}

FVector3f FNightGround::Stance(float HalfLength,float HalfWidth) const
{
    // Estimate the plane over a broad footprint. A single center normal
    // rotates distant feet up or down whenever the capsule crosses an edge.
    FVector3f Normal=Up;
    for(int Axis=0;Axis<2;++Axis)
    {
        const float R=FMath::Clamp(Axis?HalfWidth:HalfLength,17.f,84.f);
        const FVector3f AxisArm=Axis?FVector3f(0,R,0):FVector3f(R,0,0);
        FPatch A,B;
        if(Sample(AxisArm,A) && Sample(-AxisArm,B))
            Normal[Axis]=(B.Z-A.Z)*Up.Z/(2.f*R);
    }
    return Normal.GetSafeNormal(1.e-5f,Up);
}

void FNightBelly::Bind(const FNightRig& Rig)
{
    if(!Rig.IsOctopus() && !Rig.IsSerpent())return;
    using Point=FVector3f;
    // Compare two-link sections so a knuckle can rest on a higher step.
    // On a serpent use a separate support region for each tail segment.
    TArray<int> Groups;
    Groups.Init(0,Rig.Rest.Num());
    if(Rig.IsOctopus())
    {
        for(int I=0;I<8;++I)for(int J=0;J<10;++J)
        {
            const int K=Rig.Bone(FName(*FString::Printf(TEXT("t%d_%d"),I,J)));
            if(K>=0)Groups[K]=1+5*I+J/2;
            FStrand& Arm=Free[I];
            if(!J)Arm.Valid=I!=Rig.Arms[0] && I!=Rig.Arms[1];
            Arm.Valid&=K>0 && (!J || Rig.Parents[K]==Arm.Bones[J-1]);
            Arm.Bones[J]=K;
        }
    }
    else
    {
        for(int J=0;J<13;++J)
        {
            const int K=Rig.Bone(FName(*FString::Printf(TEXT("tail%d"),J)));
            if(K>=0)Groups[K]=J+1;
        }
    }
    TArray<Point> Directions;
    Directions.Add(Point::UpVector);
    for(float Radius:{.33f,.88f,2.4f})
        for(int I=0;I<10;++I)
        {
            const float Az=2.f*PI*I/10.f+Radius*.37f;
            Directions.Add(Point(FMath::Cos(Az)*Radius,FMath::Sin(Az)*Radius,1.f));
        }
    struct FCandidate { int Vertex=-1; float Dot=BIG_NUMBER; };
    TArray<FCandidate> Ranking;
    const int Count=Directions.Num();
    Ranking.SetNum(Count*Rig.Rest.Num());
    for(int I=0;I<Rig.Surface.Vertices.Num();++I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        int Main=0;
        for(int J=1;J<4;++J)if(V.Weight[J]>V.Weight[Main])Main=J;
        FCandidate* Row=Ranking.GetData()+Count*V.Joint[Main];
        for(int K=0;K<Count;++K)
        {
            const float Value=V.Bind|Directions[K];
            if(Value<Row[K].Dot)Row[K]={I,Value};
        }
    }
    Probes.Reset();
    TBitArray<> Marked(false,Rig.Surface.Vertices.Num());
    for(int K=0;K<Ranking.Num();++K)
    {
        const int I=Ranking[K].Vertex;
        if(I<0 || Marked[I])continue;
        Marked[I]=true;
        Probes.Add({I,Groups[K/Count]});
    }
    for(auto& Row:Wrap)Row.Reset();
    if(!Rig.IsOctopus())return;
    // The arms turn their suction cups upwards around the handle. Sample
    // both hemispheres of these links, including the original upper skin.
    TArray<int> Stations;
    Stations.Init(-1,Rig.Rest.Num());
    for(int K=0;K<2;++K)for(int J=0;J<10;++J)
    {
        const int Index=Free[Rig.Arms[K]].Bones[J];
        if(Index>0)Stations[Index]=10*K+J;
    }
    // Some of the web belongs to the mantle and one or both arms.
    // Keep the two sets of probes independent. The base of the body can
    // bear weight, while the set used for grip clearance must include
    // the folded web even if the pelvis has the largest single weight.
    Brace.Reset();
    for(auto& Row:Rims)Row.Reset();
    auto Influence=[&](const FNightSurface::FPoint& V)
    {
        int Best=-1,Weight=0;
        for(int I=0;I<4;++I)
        {
            const int Index=Stations[V.Joint[I]];
            if(Index>=0 && V.Weight[I]>Weight){Best=Index;Weight=V.Weight[I];}
        }
        return Best;
    };
    for(const auto& Probe:Probes)
    {
        const int Index=Influence(Rig.Surface.Vertices[Probe.Vertex]);
        if(Index<0)Brace.Add(Probe);
        else if(Index%10<=7)Rims[Index/10].Add({Probe.Vertex,Index%10});
    }
    // Groups of similar weights fold together but can rotate relative
    // to one another. Keep the rim of each group, including a contact
    // on the rigid underside that a web masks in the bind pose.
    constexpr int Bands=6;
    TArray<FCandidate> SortedRims;
    // The nearly flat, rigid underside competes with the soft web.
    // Sample its shallow inclines separately so a partially weighted
    // fold can't hide the true lowest contact while the body rocks.
    constexpr int FixedGroups=4;
    TArray<Point> Under=Directions;
    for(float Radius:{.074f,.182f})for(int J=0;J<12;++J)
    {
        const float Angle=2.f*UE_PI*J/12.f;
        Under.Add(Point(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),1.f));
    }
    const int EdgeCount=Under.Num();
    SortedRims.SetNum(EdgeCount*(FixedGroups+Bands*20));
    for(int I=0;I<Rig.Surface.Vertices.Num();++I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        const int Index=Influence(V);
        if(Index>=0 && Index%10>7)continue;
        int Main=0,Weight=0;
        for(int J=0;J<4;++J)
        {
            if(V.Weight[J]>V.Weight[Main])Main=J;
            if(Index>=0 && Stations[V.Joint[J]]==Index)Weight+=V.Weight[J];
        }
        if(Index<0 && Groups[V.Joint[Main]]!=0)continue;
        const int Group=Index<0?(V.Weight[Main]==255?0:1+(V.Weight[Main]*3)/255):FixedGroups+Bands*Index+(Weight*Bands)/256;
        auto* Row=SortedRims.GetData()+Group*EdgeCount;
        for(int J=0;J<EdgeCount;++J)
        {
            const float Dot=V.Bind|Under[J];
            if(Dot<Row[J].Dot)Row[J]={I,Dot};
        }
    }
    for(int J=0;J<SortedRims.Num();++J)
    {
        const int I=SortedRims[J].Vertex;
        if(I<0 || Marked[I])continue;
        Marked[I]=true;
        if(J<FixedGroups*EdgeCount)Brace.Add({I,0});
        else
        {
            const int Index=(J/EdgeCount-FixedGroups)/Bands;
            Rims[Index/10].Add({I,Index%10});
        }
    }
    Directions.Reset();
    for(int A=-1;A<=1;++A)for(int B=-1;B<=1;++B)for(int C=-1;C<=1;++C)
        if(A || B || C)Directions.Add(Point(A,B,C));
    const int Axes=Directions.Num();
    Ranking.Reset();
    Ranking.SetNum(Axes*20);
    for(int I=0;I<Rig.Surface.Vertices.Num();++I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        int Main=0;
        for(int J=1;J<4;++J)if(V.Weight[J]>V.Weight[Main])Main=J;
        const int Index=Stations[V.Joint[Main]];
        if(Index<0)continue;
        FCandidate* Row=Ranking.GetData()+Axes*Index;
        for(int K=0;K<Axes;++K)
        {
            const float Value=V.Bind|Directions[K];
            if(Value<Row[K].Dot)Row[K]={I,Value};
        }
    }
    Marked.Init(false,Rig.Surface.Vertices.Num());
    for(int K=0;K<Ranking.Num();++K)
    {
        const int I=Ranking[K].Vertex;
        if(I<0 || Marked[I])continue;
        Marked[I]=true;
        const int Station=K/Axes;
        Wrap[Station/10].Add({I,Station%10});
    }
    // The upper surface of the web is concave in the bind pose.
    // A vertex well inside its convex hull can lead the whole arm
    // after the cup rolls. Sample narrower sections under the stock.
    constexpr int Sections=4, Radials=10, Before=5;
    Ranking.Reset();
    Ranking.SetNum(Sections*Radials*Before);
    for(int I=0;I<Rig.Surface.Vertices.Num();++I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        int Main=0;
        for(int J=1;J<4;++J)if(V.Weight[J]>V.Weight[Main])Main=J;
        const int Index=Stations[V.Joint[Main]];
        if(Index<0 || Index>=Before)continue;
        const auto& Chain=Free[Rig.Arms[0]];
        const Point A=Rig.Rest[Chain.Bones[Index]];
        const Point B=Rig.Rest[Chain.Bones[Index+1]];
        const Point Axis=(B-A).GetSafeNormal();
        const Point U=(Axis^Point::UpVector).GetSafeNormal(1.e-5f,Point::RightVector);
        const Point W=Axis^U;
        const float Alpha=((V.Bind-A)|Axis)/FMath::Max(1.f,(B-A).Size());
        const int Section=FMath::Clamp(FMath::FloorToInt(Sections*(Alpha+.25f)/1.5f),0,Sections-1);
        FCandidate* Row=Ranking.GetData()+Radials*(Index*Sections+Section);
        for(int K=0;K<Radials;++K)
        {
            const float Angle=2.f*PI*K/Radials;
            const float Value=(V.Bind-A)|(FMath::Cos(Angle)*U+FMath::Sin(Angle)*W);
            if(Value<Row[K].Dot)Row[K]={I,Value};
        }
    }
    for(int K=0;K<Ranking.Num();++K)
    {
        const int I=Ranking[K].Vertex;
        if(I<0 || Marked[I])continue;
        Marked[I]=true;
        Wrap[0].Add({I,K/(Radials*Sections)});
    }
    Mantle.Reset();
    Sight.Reset();
    const int Waist=Rig.Bone("waist"),Pelvis=Rig.Bone("pelvis");
    for(int I=0;I<12;++I)
    {
        const float Yaw=FMath::Lerp(-.56f,1.51f,I/11.f);
        for(float Z:{-.71f,-.36f,0.f,.29f,.72f})
            Sight.Add(Point(FMath::Cos(Yaw),FMath::Sin(Yaw),Z).GetSafeNormal());
    }
    Ranking.Reset();
    Ranking.SetNum(3*Sight.Num());
    for(int V=0;V<Rig.Surface.Vertices.Num();++V)
    {
        const auto& Vertex=Rig.Surface.Vertices[V];
        if(Vertex.Bind.X<-.13f*Rig.Dimensions.Z)continue;
        // Vertices in a broad web can sit closer to the weapon than the
        // belly itself. Their strongest weight can be a mobile arm.
        int Web=0;
        for(int I=0;I<4;++I)
            if(Vertex.Joint[I]==Waist || Vertex.Joint[I]==Pelvis)Web+=Vertex.Weight[I];
        if(Web<12)continue;
        const int J=Vertex.Joint[0];
        auto* Record=Ranking.GetData()+(J==Waist?1:J==Pelvis?0:2)*Sight.Num();
        for(int I=0;I<Sight.Num();++I)
        {
            const float Height=-(Vertex.Bind|Sight[I]);
            if(Height<Record[I].Dot)Record[I]={V,Height};
        }
    }
    for(auto V:Ranking)if(V.Vertex>=0)Mantle.AddUnique(V.Vertex);
}

FVector3f FNightBelly::Extend(const FNightRig& Rig,TConstArrayView<FVector3f> P,
    TConstArrayView<FQuat4f> R,const FNightFrame& Out,int Gun,int Next,float Swap) const
{
    // The head and web are separate convex regions. An optic can clear
    // the face while the butt of a long stock still enters the belly.
    // Solve along a fixed sight diagonal so the hands never snap sideways
    // when the active separating plane changes during a reload.
    using Point=FVector3f;
    if(Mantle.IsEmpty() || Rig.Equipment[Gun].IsEmpty())return Point::ZeroVector;
    TArray<Point,TInlineAllocator<180>> Sites;
    for(int Index:Mantle)
    {
        const auto& V=Rig.Surface.Vertices[Index];
        Point At(0);
        for(int I=0;I<4;++I)if(V.Weight[I])
        {
            const int J=V.Joint[I];
            At+=float(V.Weight[I])*(P[J]+R[J].RotateVector(V.Bind-Rig.Rest[J]));
        }
        Sites.Add(At/255.f-Out.Prop);
    }
    const Point Axis=Point(.84f,.54f,1.03f).GetSafeNormal();
    float Distance=26.f;
    for(const Point& Normal:Sight)
    {
        const Point Local=Out.PropRotation.UnrotateVector(Normal);
        auto Edge=[&](int K)
        {
            float Low=BIG_NUMBER;
            for(const Point& V:Rig.Equipment[K])Low=FMath::Min(Low,V|Local);
            return Low;
        };
        float Hull=Edge(Gun);
        if(Swap>0.f && Next>=0 && Next!=Gun)
            Hull=FMath::Lerp(Hull,FMath::Min(Hull,Edge(Next)),Swap);
        float High=-BIG_NUMBER;
        for(const Point& V:Sites)High=FMath::Max(High,V|Normal);
        const float Push=High+3.24f-Hull*Out.PropScale;
        if(Push<=0.f)return Point::ZeroVector;
        Distance=FMath::Min(Distance,Push/FMath::Max(.19f,Axis|Normal));
    }
    return Axis*Distance;
}

float FNightBelly::Height(const FNightRig& Rig,const FNightGround& Ground,
    TConstArrayView<FVector3f> Joints,TConstArrayView<FQuat4f> Rotations,FVector3f Up,FSupport* Contacts,bool OmitGrip) const
{
    using Point=FVector3f;
    struct FSite
    {
        Point Pos=Point::ZeroVector;
        float Level=BIG_NUMBER;
    };
    struct FHeel { FSite Main; FSite Rim[4]; };
    FHeel Low[Zones];
    float Any=BIG_NUMBER;
    for(const auto& Test:OmitGrip?Brace:Probes)
    {
        const auto& V=Rig.Surface.Vertices[Test.Vertex];
        Point Pos=Point::ZeroVector;
        for(int I=0;I<4;++I)if(V.Weight[I])
        {
            const int J=V.Joint[I];
            Pos+=(Joints[J]+Rotations[J].RotateVector(V.Bind-Rig.Rest[J]))*float(V.Weight[I]);
        }
        Pos*=1.f/255.f;
        const float Height=Up|Pos;
        FHeel& Part=Low[Test.Zone];
        if(Height<Part.Main.Level)Part.Main={Pos,Height};
        for(int K=0;K<4;++K)
        {
            auto& Rim=Part.Rim[K];
            const float Turn=Height+Pos[K&1]*(K<2?.59f:-.59f);
            if(Turn<Rim.Level)Rim={Pos,Turn};
        }
        Any=FMath::Min(Height,Any);
    }
    float Remaining=BIG_NUMBER;
    for(int K=0;K<Zones;++K)
    {
        const auto& Site=Low[K].Main;
        if(Site.Level>Any+14.f || Site.Level>27.f)continue;
        FNightGround::FPatch Patch;
        auto Include=[&](Point Pos)
        {
            const float Gap=Pos.Z-Patch.Z;
            Remaining=FMath::Min(Remaining,Gap);
            if(Contacts && K>0)
            {
                auto& Best=Contacts[(K-1)/5];
                if(Gap<Best.Gap)Best={Pos,Patch.Up,Gap};
            }
        };
        const bool Hit=Ground.Sample(Site.Pos,Patch);
        if(Hit)Include(Site.Pos);
        // Probe around the local contact on rough ground. A pivot can be
        // over the edge while the underside still bears weight behind it.
        const float Level=Hit?Patch.Z-Site.Pos.Z+Site.Level/Up.Z:BIG_NUMBER;
        if(Site.Level>Any+8.f && Hit && FMath::Abs(Level)<3.f)continue;
        const bool Edge=!Hit || FMath::Abs(Level)>6.5f;
        if(Site.Level>Any+3.f && Hit && (Patch.Up|Up)>.9997f && FMath::Abs(Level)<.21f)continue;
        for(const auto& Rim:Low[K].Rim)
        {
            if((Rim.Pos-Site.Pos).SizeSquared()<4.f || (Rim.Pos|Up)>Any+11.f)continue;
            if(Ground.Sample(Rim.Pos,Patch))Include(Rim.Pos);
        }
        // A terrace can run through the middle of a contact. Sample a
        // small rounded footprint there, including the uphill side.
        if(Edge || Site.Level<Any+1.5f)
        {
            for(int J=0;J<8;++J)
            {
                constexpr float A=.70710678f;
                constexpr float X[]={1,A,0,-A,-1,-A,0,A};
                constexpr float Y[]={0,A,1,A,0,-A,-1,-A};
                const float R=Edge?6.25f:3.45f;
                Point Pos=Site.Pos+Point(X[J],Y[J],0)*R;
                if(!Ground.Sample(Pos,Patch))continue;
                const float Bend=R*R/27.f;
                Pos.Z=Site.Pos.Z-(((Pos-Site.Pos)|Up)/Up.Z)+Bend;
                Include(Pos);
            }
        }
    }
    return Remaining;
}
