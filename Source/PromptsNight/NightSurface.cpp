#include "NightSurface.h"

namespace
{
    using Point=FVector3f;

    FBox3f Enclose(TConstArrayView<FNightSurface::FLink> Links,TConstArrayView<FTransform3f> Bones)
    {
        FBox3f Box(ForceInit);
        for(const auto& Link:Links)
        {
            const Point C=Bones[Link.Joint].TransformPositionNoScale(Link.Offset);
            Box+=C-Point(Link.Radius);
            Box+=C+Point(Link.Radius);
        }
        return Box;
    }

    bool Through(const FBox3f& Box,Point From,Point Inverse,float End)
    {
        // Never multiply by infinity when a ray runs along a box face.
        const Point A=(Box.Min-From)*Inverse,B=(Box.Max-From)*Inverse;
        const float Start=A.ComponentMin(B).GetMax();
        const float Stop=A.ComponentMax(B).GetMin();
        return Start<=FMath::Min(Stop,End)+.002f && Stop>=0;
    }
}

void FNightSurface::Prepare(TConstArrayView<uint32> Triangles,TConstArrayView<Point> Joints,int Skull,float Height,bool Biped,bool OnlyMask,TConstArrayView<uint8> FaceJoints)
{
    Head=Skull;
    FBox3f Bind(ForceInit);
    TArray<float> Width;
    for(auto& V:Vertices)
    {
        Bind+=V.Bind;
        V.Vital=0;
        // A brow or jaw can move independently on a filmed face. Keep
        // their original share of the skull when classifying a hit.
        for(int K=0;K<4;++K)
        {
            const int J=V.Joint[K];
            if(J==Head || (FaceJoints.IsValidIndex(J) && FaceJoints[J]))V.Vital+=V.Weight[K];
        }
        const Point P=V.Bind-Joints[Head];
        if(Biped && V.Vital>=128 && P.Z>.037f*Height && P.Z<.116f*Height)
            Width.Add(FMath::Abs(P.Y));
    }
    // The skull joint also drives ornaments on top of a humanoid head.
    // Use the facial width to trim only that excess. Preserve genuinely
    // large heads and mantles at their full physical scale.
    if(Biped && Width.Num()>=16)
    {
        Width.Sort();
        const float Crown=2.34f*Width[int(.963f*(Width.Num()-1))];
        for(auto& V:Vertices)
        {
            const float Z=V.Bind.Z-Joints[Head].Z;
            if(Z>Crown || Z<-.017f*Height)V.Vital=0;
        }
    }
    if(OnlyMask)return;

    // Locality only affects query cost. The position and index streams still
    // describe all original triangles with the exact four byte weights.
    struct FFace { uint32 Key; int Offset; };
    TArray<FFace> Order;
    Order.Reserve(Triangles.Num()/3);
    const Point Scale=Point(1020.f)/Bind.GetSize().ComponentMax(Point(1));
    for(int K=0;K<Triangles.Num();K+=3)
    {
        const Point Center=(Vertices[Triangles[K]].Bind+Vertices[Triangles[K+1]].Bind+Vertices[Triangles[K+2]].Bind)/3.f;
        const Point U=(Center-Bind.Min)*Scale;
        Order.Add(FFace{FMath::MortonCode3(uint32(U.X))|(FMath::MortonCode3(uint32(U.Y))<<1)|
                        (FMath::MortonCode3(uint32(U.Z))<<2),K});
    }
    Order.Sort([](const FFace& A,const FFace& B){return A.Key==B.Key?A.Offset<B.Offset:A.Key<B.Key;});
    Indices.Reset(Triangles.Num());
    for(const auto& F:Order)Indices.Append(Triangles.GetData()+F.Offset,3);

    // Allocate camera probes by surface area. A densely tessellated
    // buckle should not outweigh the entire torso of a low-slung rig.
    CameraSites.Reset();
    if(Indices.Num())
    {
        TArray<double> Area;
        Area.Reserve(Indices.Num()/3);
        double Sum=0.;
        for(int I=0;I<Indices.Num();I+=3)
        {
            const Point A=Vertices[Indices[I]].Bind;
            const Point B=Vertices[Indices[I+1]].Bind;
            const Point C=Vertices[Indices[I+2]].Bind;
            Sum+=((B-A)^(C-A)).Size();
            Area.Add(Sum);
        }
        constexpr int Samples=144;
        int FaceIndex=0;
        for(int I=0;I<Samples;++I)
        {
            const double Slice=Sum*(I+.5)/Samples;
            while(FaceIndex+1<Area.Num() && Area[FaceIndex]<Slice)++FaceIndex;
            CameraSites.Add(Indices[3*FaceIndex+I%3]);
        }
    }
    // A bound encloses every non-zero bone contribution. Its enclosing
    // box contains their convex combination and every edge of every face.
    auto Build=[&](int Start,int Count,TArray<FLink>& Out)
    {
        TArray<FBox3f,TInlineAllocator<128>> Extents;
        Extents.Init(FBox3f(ForceInit),Joints.Num());
        for(int I=Start;I<Start+Count;++I)
        {
            const auto& V=Vertices[Indices[I]];
            for(int K=0;K<4;++K)if(V.Weight[K])Extents[V.Joint[K]]+=V.Bind;
        }
        for(int J=0;J<Extents.Num();++J)if(Extents[J].IsValid)
        {
            const FBox3f& Box=Extents[J];
            Out.Add(FLink{Box.GetCenter()-Joints[J],Box.GetExtent().Size()+.11f,J});
        }
    };
    Body.Reset();Groups.Reset();Bounds.Reset();
    Build(0,Indices.Num(),Body);
    constexpr int Batch=3*76;
    Groups.Reserve((Indices.Num()+Batch-1)/Batch);
    for(int I=0;I<Indices.Num();I+=Batch)
    {
        const int N=FMath::Min(Batch,Indices.Num()-I),First=Bounds.Num();
        Build(I,N,Bounds);
        Groups.Add(FGroup{I,N,First,Bounds.Num()-First});
    }
}

void FNightShape::Reset()
{
    Revision.Reset();
    LensVersion=BoxVersion=Version=0;
    Broad.Init();
}

void FNightShape::Update(const FNightSurface& Surface,TConstArrayView<FTransform> Pose)
{
    if(++Version==0)
    {
        Version=1;LensVersion=BoxVersion=0;
        Revision.Reset();
    }
    Exact=Pose;
    Bones.SetNumUninitialized(Pose.Num(),EAllowShrinking::No);
    for(int I=0;I<Pose.Num();++I)Bones[I]=FTransform3f(Pose[I]);
    Broad=Enclose(Surface.Body,Bones);
}

FVector FNightShape::Vertex(int Index,const FNightSurface& Surface,TConstArrayView<Point> Rest)
{
    if(Revision.Num()!=Surface.Vertices.Num())
    {
        Posed.SetNumUninitialized(Surface.Vertices.Num(),EAllowShrinking::No);
        Revision.Init(0,Posed.Num());
    }
    if(Revision[Index]==Version)return Posed[Index];
    Revision[Index]=Version;
    const auto& V=Surface.Vertices[Index];
    FVector P=FVector::ZeroVector;
    for(int K=0;K<4;K++)
    {
        if(!V.Weight[K])continue;
        const int J=V.Joint[K];
        P+=Exact[J].TransformPositionNoScale(FVector(V.Bind)-FVector(Rest[J]))*double(V.Weight[K]);
    }
    return Posed[Index]=P*(1./255.);
}

void FNightShape::Boxes(const FNightSurface& Surface)
{
    if(BoxVersion!=Version)
    {
        BoxVersion=Version;
        Limits.SetNumUninitialized(Surface.Groups.Num(),EAllowShrinking::No);
        for(int I=0;I<Limits.Num();++I)
        {
            const auto& Group=Surface.Groups[I];
            Limits[I]=Enclose(MakeArrayView(Surface.Bounds.GetData()+Group.From,Group.Links),Bones);
        }
    }
}

// Get the actual top and nearest point of the posed skin along the
// view axes. A low floating rig can bank well below its nominal eye
// point. Reuse the same deformed vertices as bullet collision. The
// cluster boxes are conservative, so skip clusters that cannot extend
// either extreme. Moving the camera along the same axes costs two dots.
bool FNightShape::BelowLens(const FNightSurface& Surface,TConstArrayView<Point> Rest,
                            FVector Start,FVector Axis,FVector Up)
{
    if(!Version || !Broad.IsValid || Surface.Groups.IsEmpty())return false;
    if(LensVersion!=Version || Axis!=LensAxis || Up!=LensUp)
    {
        Boxes(Surface);
        const FVector SizeX=Axis.GetAbs(),SizeZ=Up.GetAbs();
        LensTop=-DBL_MAX;
        LensNear=DBL_MAX;
        for(int I=0;I<Limits.Num();++I)
        {
            const FVector C(Limits[I].GetCenter()),E(Limits[I].GetExtent());
            if((C|Up)+(E|SizeZ)<LensTop && (C|Axis)-(E|SizeX)>LensNear)continue;
            const auto& Group=Surface.Groups[I];
            const int End=Group.Start+Group.Count;
            for(int K=Group.Start;K<End;++K)
            {
                const FVector P=Vertex(Surface.Indices[K],Surface,Rest);
                LensTop=FMath::Max(LensTop,P|Up);
                LensNear=FMath::Min(LensNear,P|Axis);
            }
        }
        LensVersion=Version;
        LensAxis=Axis;
        LensUp=Up;
    }
    return LensTop<=(Start|Up)-9. && LensNear>=(Start|Axis)+17.;
}

bool FNightShape::Cast(const FNightSurface& Surface,TConstArrayView<Point> Rest,
                       FVector Start,FVector Axis,FNightContact& Hit)
{
    if(!Version || !Broad.IsValid || Hit.Distance<=0)return false;
    const Point Origin(Start),D(Axis);
    auto Inv=[](float V){return FMath::Abs(V)>1.e-12f?1.f/V:(V>=0?1.e12f:-1.e12f);};
    const Point Inverse(Inv(D.X),Inv(D.Y),Inv(D.Z));
    if(!Through(Broad,Origin,Inverse,float(Hit.Distance)))return false;
    Boxes(Surface);
    // Rebase long-range shots close to the actor for sub-centimeter precision.
    const double Shift=FMath::Max(0.,((FVector(Broad.GetCenter())-Start)|Axis)-Broad.GetExtent().Size()-2.);
    // Keep the coarse boxes in centimetre-scale floats. Grazing shots can
    // cross a thin fold, so resolve the nearest triangle in double precision.
    const FVector Eye=Start+Axis*Shift;
    double Far=Hit.Distance-Shift;
    if(Far<=0)return false;
    int Index=INDEX_NONE;
    FVector Normal=FVector::ZeroVector;
    bool OnHead=false;
    for(int I=0;I<Limits.Num();++I)
    {
        if(!Through(Limits[I],Point(Eye),Inverse,float(Far)))continue;
        const auto& G=Surface.Groups[I];
        for(int K=G.Start;K<G.Start+G.Count;K+=3)
        {
            const uint32* Id=Surface.Indices.GetData()+K;
            const FVector A=Vertex(Id[0],Surface,Rest);
            const FVector U=Vertex(Id[1],Surface,Rest)-A;
            const FVector V=Vertex(Id[2],Surface,Rest)-A;
            const FVector H=Axis^V;
            const double Den=U|H;
            if(FMath::Abs(Den)<1.e-12)continue;
            const FVector Diff=Eye-A;
            const double S=(Diff|H)/Den;
            if(S<0 || S>1)continue;
            const FVector W=Diff^U;
            const double T=(W|Axis)/Den;
            if(T<0 || T+S>1)continue;
            const double Depth=(V|W)/Den;
            if(Depth<0 || Depth>Far)continue;
            Far=Depth;
            Index=K;
            Normal=U^V;
            const auto& Points=Surface.Vertices;
            OnHead=(1-S-T)*Points[Id[0]].Vital+S*Points[Id[1]].Vital+T*Points[Id[2]].Vital>127.5f;
        }
    }
    if(Index==INDEX_NONE)return false;
    Hit.Distance=Shift+Far;
    Hit.Critical=OnHead;
    Hit.Face=Index/3;
    Hit.Normal=((Normal|Axis)>0?-Normal:Normal).GetSafeNormal(1.e-12,-Axis);
    return true;
}
