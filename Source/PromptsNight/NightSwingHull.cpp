#include "NightSwingHull.h"
#include "NightMalletAim.h"
#include "Wardrobe.h"

void FNightSwingHull::Bind(const FNightRig& Rig)
{
    Gripping.Init(0,Rig.Rest.Num());
    TArray<uint8> Crown,Lower;
    Crown.Init(0,Rig.Rest.Num());
    Lower.Init(0,Rig.Rest.Num());
    const int Head=Rig.IsHuman()?Rig.Bone("head"):INDEX_NONE;
    if(Head>0)
    {
        Crown[Head]=1;
        for(int I=Head+1;I<Crown.Num();++I)
            if(Rig.Parents[I]>=0 && Crown[Rig.Parents[I]])Crown[I]=1;
    }
    HeadSites.Reset();
    for(int Side=0;Side<2;++Side)
    {
        Coil[Side].Reset();
        int Joint=INDEX_NONE;
        if(Rig.IsHuman())Joint=Rig.Bone(Side?"palmL":"palmR");
        if(Rig.IsOctopus())
        {
            const int Tentacle=Rig.Bone(FName(*FString::Printf(TEXT("t%d_7"),Rig.Arms[Side])));
            if(Tentacle>0)
            {
                Joint=Tentacle;
                int Parent=Rig.Parents[Joint];
                for(int J=0;J<7 && Parent>0;++J)
                {
                    Lower[Parent]=uint8(Side+1);
                    Parent=Rig.Parents[Parent];
                }
            }
        }
        if(Joint<1)continue;
        Gripping[Joint]=1;
        for(int I=Joint+1;I<Gripping.Num();++I)
            if(Rig.Parents[I]>=0 && Gripping[Rig.Parents[I]])Gripping[I]=1;
    }
    // Weld across texture and material seams. Retain one sample per
    // occupied cell, even for small ears, detached armour or folded fins.
    BootSites.Reset();
    TSet<FIntVector> Seen,Hairs,Shoes;
    const auto& Mesh=Rig.Surface.Vertices;
    const float Grid=1.f/3.48f;
    // Hip and ankle landmarks can be far apart even when only a small
    // strip of shin is visible. Estimate the low edge of the dressed body
    // once, excluding limbs, tails and stray vertices at a hem.
    PelvisDepth=0.f;
    const bool Standing=Rig.IsHuman() && Rig.Feet.Num()==2 && Rig.Bone("pelvis")==0;
    const int Waist=Standing?Rig.Bone("waist"):INDEX_NONE;
    const int Chest=Standing?Rig.Bone("chest"):INDEX_NONE;
    TArray<float> Underbody;
    Sites.Reset();
    for(int I=0;I<Mesh.Num();++I)
    {
        const auto& Vertex=Mesh[I];
        const int Bone=Vertex.Joint[0];
        if(Standing && Vertex.Bind.Z<Rig.Rest[0].Z &&
           FMath::Abs(Vertex.Bind.X-Rig.Rest[0].X)<.187f*Rig.Dimensions.Z &&
           FMath::Abs(Vertex.Bind.Y-Rig.Rest[0].Y)<.24f*Rig.Dimensions.Z)
        {
            int Torso=0;
            for(int J=0;J<4;++J)
            {
                const int K=Vertex.Joint[J];
                if(K==0 || K==Waist || K==Chest)Torso+=Vertex.Weight[J];
            }
            if(Torso>.55f*255.f)Underbody.Add(Vertex.Bind.Z);
        }
        if(Crown[Bone])
        {
            const auto T=Vertex.Bind*(1.f/.82f);
            bool Used=false;
            Hairs.Add(FIntVector(FMath::RoundToInt(T.X),FMath::RoundToInt(T.Y),FMath::RoundToInt(T.Z)),&Used);
            if(!Used)HeadSites.Add(I);
        }
        if(Rig.IsHuman() && Vertex.Bind.Z<=56.f)
        {
            const auto T=Vertex.Bind*(1.f/1.26f);
            bool Used=false;
            Shoes.Add(FIntVector(FMath::RoundToInt(T.X),FMath::RoundToInt(T.Y),FMath::RoundToInt(T.Z)),&Used);
            if(!Used)BootSites.Add(I);
        }
        if(Lower[Bone])Coil[Lower[Bone]-1].Add(I);
        const auto V=Vertex.Bind*Grid;
        const FIntVector Key(FMath::RoundToInt(V.X),FMath::RoundToInt(V.Y),FMath::RoundToInt(V.Z));
        bool Exists=false;
        Seen.Add(Key,&Exists);
        if(!Exists)Sites.Add(I);
    }
    if(Underbody.Num()>=64)
    {
        Underbody.Sort();
        const float Low=Underbody[Underbody.Num()/100];
        if(Low<.25f*Rig.Dimensions.Z)PelvisDepth=Rig.Rest[0].Z-Low;
    }
    // Group only after selecting the sites. Moving one sample to a
    // different group cannot change the swept occupancy intervals.
    TMap<FIntVector,TArray<int32>> Cells;
    for(int I:Sites)
    {
        const auto V=Mesh[I].Bind*(1.f/23.f);
        Cells.FindOrAdd(FIntVector(FMath::FloorToInt(V.X),FMath::FloorToInt(V.Y),FMath::FloorToInt(V.Z))).Add(I);
    }
    Blocks.Reset();
    Limits.Reset();
    Sites.Reset();
    TArray<FBox3f> Boxes;
    Boxes.Init(FBox3f(ForceInit),Rig.Rest.Num());
    for(const auto& Cell:Cells)
    {
        const int First=Limits.Num(),Start=Sites.Num();
        Sites.Append(Cell.Value);
        for(int I:Cell.Value)
        {
            const auto& V=Mesh[I];
            for(int J=0;J<4;++J)if(V.Weight[J])
                Boxes[V.Joint[J]]+=V.Bind;
        }
        for(int K=0;K<Boxes.Num();++K)if(Boxes[K].IsValid)
        {
            const FBox3f& Box=Boxes[K];
            Limits.Add({Box.GetCenter(),Box.GetExtent().Size()+.06f,K});
            Boxes[K].Init();
        }
        Blocks.Add({Start,Sites.Num(),First,Limits.Num()});
    }
}

namespace NightToolRoom
{
    // Intersect a line of candidate translations with a cylinder about Z.
    // X,Y,Z are coordinates of the vertex relative to the current centre.
    struct FDirection
    {
        float A,B,C,Inverse,Disk;
        static constexpr float Step=1.5f;
        uint64 Blocked=0;
        FDirection(FVector3f Axis):A(Axis.X),B(Axis.Y),C(Axis.Z),
            Inverse(FMath::Abs(C)<1.e-5f?0.f:1.f/C),Disk(1.f/FMath::Max(1.e-9f,A*A+B*B)){}
        FORCEINLINE void Include(const FVector3f& P,float Radius2,float Half)
        {
            const float Side=P.X*B-P.Y*A;
            const float Inside=Radius2-Side*Side*Disk;
            if(Inside<=0.f || (Disk>1.e6f && P.SizeSquared2D()>=Radius2))return;
            const float Along=(P.X*A+P.Y*B)*Disk;
            const float Span=FMath::Sqrt(Inside*Disk);
            if(Along+Span<=0.f || Along-Span>94.f)return;
            float Enter=Along-Span,Exit=Along+Span;
            if(Inverse==0.f)
            {
                if(FMath::Abs(P.Z)>Half)return;
            }
            else
            {
                const float Mid=P.Z*Inverse,Width=Half*FMath::Abs(Inverse);
                Enter=FMath::Max(Enter,Mid-Width);
                Exit=FMath::Min(Exit,Mid+Width);
                if(Enter>=Exit || Exit<=0.f || Enter>94.f)return;
            }
            const int Low=FMath::Max(0,FMath::FloorToInt(Enter/Step));
            const int High=FMath::Min(63,FMath::CeilToInt(Exit/Step));
            Blocked|=((uint64(1)<<High)-1)&(~uint64(0)<<Low);
        }
    };
}

FVector3f FNightSwingHull::Clearance(const FNightRig& Rig,TConstArrayView<FVector3f> P,TConstArrayView<FQuat4f> Q,
    const FNightFrame& Frame,float Extension,FVector3f Normal,FVector3f Last,float Dt,bool Flying,FVector3f Hint) const
{
    using namespace NightToolRoom;
    using V=FVector3f;
    using R=FQuat4f;
    struct FBone {V X,Y,Z,Offset;};
    TArray<FBone,TInlineAllocator<128>> Bones;
    const R Inv=Frame.PropRotation.Inverse();
    if(Normal.IsNearlyZero())Normal=V::ForwardVector;
    Last=V::VectorPlaneProject(Last,Normal);
    Hint=V::VectorPlaneProject(Hint,Normal);
    const auto Follow=FMath::Exp(-Dt*(Hint.IsNearlyZero()?24.f:52.f));
    // Bound the origin as well as the final step. When the cradle passes
    // from one side of a wide shell to another, stay in the same opening
    // until the tool is clear of the rim.
    // Four-foot crawlers can carry a raised pair of forelimbs in front
    // of the bell. Give the existing look-ahead more authority on a deck
    // strike, before the final gap is larger than one permitted step.
    const bool Raised=Rig.IsCrawler() && Rig.Feet.Num()==4 && Normal.Z<-.72f &&
        Hint.SizeSquared()>FMath::Square(30.f);
    const auto Origin=Last+((Hint-Last)*(1.f-Follow)).GetClampedToMaxSize((Raised?895.f:590.f)*Dt);
    const auto Pivot=Frame.Prop+Origin;
    const float Scale=Frame.PropScale;
    const float Length=(65.f+Extension)*Scale;
    const float Base=26.f*Scale;
    const float Half=.5f*(Length-9.f*Scale-Base);
    // On the deck the low edge of a mantle can lie between
    // neighbouring samples. Leave room for the broad side of
    // the rim when it passes that edge on a two-handed strike.
    const float Margin=Rig.IsOctopus() && Normal.Z<-.72f?1.94f:Raised?1.25f:Rig.IsHound()?.94f:0.f;
    const float Radius=12.9f*Scale+2.42f+Margin,Width=20.8f*Scale+2.52f+Margin;
    const float Tube=Rig.IsHuman() || Rig.IsOctopus()?3.33f*Scale+2.76f:2.9f*Scale+2.56f;
    const float Reach=68.f;
    const float Rim2=FMath::Square(Radius+Reach);
    const float Tube2=FMath::Square(Tube+Reach);
    for(int J=0;J<Q.Num();++J)
    {
        const R Turn=Inv*Q[J];
        Bones.Add({Turn.GetAxisX(),Turn.GetAxisY(),Turn.GetAxisZ(),
            Inv.RotateVector(P[J]-Pivot)-Turn.RotateVector(Rig.Rest[J])});
    }
    auto Sample=[&](int I)
    {
        const auto& Vertex=Rig.Surface.Vertices[I];
        V Pos=V::ZeroVector;
        for(int K=0;K<4;++K)if(Vertex.Weight[K])
        {
            const auto& Bone=Bones[Vertex.Joint[K]];
            Pos+=(Bone.X*Vertex.Bind.X+Bone.Y*Vertex.Bind.Y+Bone.Z*Vertex.Bind.Z+Bone.Offset)*float(Vertex.Weight[K]);
        }
        Pos*=1.f/255.f;
        return Pos;
    };

    // Usually the tool is outside the body. Reject complete patches in
    // tool space before allocating lists or expanding to the sweep range.
    // All weights are nonnegative and sum to 255. Each blended position
    // is inside the union box of the transformed influence spheres.
    auto Occupied=[&]()
    {
        for(const auto& Block:Blocks)
        {
            V Low(BIG_NUMBER),High(-BIG_NUMBER);
            for(int I=Block.First;I<Block.Stop;++I)
            {
                const auto& Bound=Limits[I];
                const auto& Bone=Bones[Bound.Joint];
                const auto& A=Bound.Center;
                const V Center=Bone.X*A.X+Bone.Y*A.Y+Bone.Z*A.Z+Bone.Offset;
                Low=Low.ComponentMin(Center-V(Bound.Radius));
                High=High.ComponentMax(Center+V(Bound.Radius));
            }
            if(Low.Z>Length+Radius || High.Z<Base-Reach)continue;
            const float X=FMath::Max3(0.f,Low.X,-High.X);
            const float Y=FMath::Max3(0.f,Low.Y,-High.Y);
            const float Z=FMath::Max3(0.f,Low.Z-Length,Length-High.Z);
            const bool BellClose=X<Width && Y*Y+Z*Z<Radius*Radius;
            const bool ShaftClose=X*X+Y*Y<Tube*Tube && High.Z>Base-2.f && Low.Z<Length-9.f*Scale+2.f;
            if(!BellClose && !ShaftClose)continue;
            for(int K=Block.Start;K<Block.End;++K)
            {
                const auto I=Sites[K];
                const V Pos=Sample(I);
                if(Pos.Z<Base-Reach || Pos.Z>Length+Radius+Reach)continue;
                if(BellClose && FMath::Abs(Pos.X)<Width &&
                   FMath::Sqrt(Pos.Y*Pos.Y+FMath::Square(Pos.Z-Length))<Radius)return true;
                if(ShaftClose && !Gripping[Rig.Surface.Vertices[I].Joint[0]] &&
                   FMath::Abs(Pos.Z-(Base+Half))-Half-2.f<0.f && Pos.Size2D()<Tube)return true;
            }
        }
        return false;
    };
#if !UE_BUILD_SHIPPING
    // The slow path checks every selected site before rejecting space.
    // Run a paired timing trace or compare the two decisions in-place,
    // including all of the look-ahead poses, in the editor.
    static const bool Unfiltered=FParse::Param(FCommandLine::Get(),TEXT("NightAllSites"));
    static const bool Audit=FParse::Param(FCommandLine::Get(),TEXT("NightCheckSites"));
#else
    constexpr bool Unfiltered=false,Audit=false;
#endif
    const bool Candidate=!Unfiltered && Occupied();
    bool BlockedNow=Candidate && !Audit;
    TArray<V,TInlineAllocator<256>> Bell,Handle;
    if(Candidate || Unfiltered || Audit)for(int I:Sites)
    {
        const auto& Vertex=Rig.Surface.Vertices[I];
        V Pos=Sample(I);
        if(Pos.Z<Base-Reach || Pos.Z>Length+Radius+Reach)continue;
        const V End(Pos.Y,Pos.Z-Length,Pos.X);
        if(FMath::Abs(End.Z)<Width+Reach && End.SizeSquared2D()<Rim2)
        {
            if(Unfiltered || Audit)
                BlockedNow|=FMath::Abs(End.Z)<Width && End.Size2D()<Radius;
            Bell.Add(End);
        }
        if(Pos.SizeSquared2D()<Tube2 && Pos.Z<Length-9.f*Scale+Reach && !Gripping[Vertex.Joint[0]])
        {
            Pos.Z-=Base+Half;
            if(Unfiltered || Audit)
                BlockedNow|=FMath::Abs(Pos.Z)-Half-2.f<0.f && Pos.Size2D()<Tube;
            Handle.Add(Pos);
        }
    }
#if !UE_BUILD_SHIPPING
    if(Audit && !Unfiltered && BlockedNow!=Candidate)
        UE_LOG(LogTemp,Fatal,TEXT("Night mallet broad phase disagrees with the unfiltered skin test."));
#endif
    // A saddle can extend past the span of a pair of arms. Keep the
    // usual travel cheap and reserve the last section for clearing a
    // broad back or tall ears through the descent.
    const bool Bracket=!Rig.IsHuman() && !Rig.IsOctopus();
    const V Across=(V::UpVector^Normal).GetSafeNormal(.001f,V::RightVector);
    const V Rise=(Normal^Across).GetSafeNormal();
    const float Reserve=Flying?1000.f:FMath::Max(0.f,Frame.Prop.Z+Length*Frame.PropRotation.GetAxisZ().Z-
        Scale*NightMalletAim::Support(Inv.RotateVector(V::UpVector))-1.f);
    float Best=BIG_NUMBER;
    V Goal=Origin;
    if(BlockedNow)
    {
        auto Choose=[&](const V& Axis)
        {
            const V Ray=Inv.RotateVector(Axis);
            FDirection Cap(V(Ray.Y,Ray.Z,Ray.X)),Bar(Ray);
            for(const auto& Site:Bell)Cap.Include(Site,Radius*Radius,FMath::Max(.1f,Width));
            for(const auto& Site:Handle)Bar.Include(Site,Tube*Tube,Half+2.f);
            const uint64 Blocked=Cap.Blocked|Bar.Blocked;
            const int Safe=FMath::CountTrailingZeros64(~Blocked);
            const float Distance=FDirection::Step*Safe;
            const V Move=Origin+Axis*Distance;
            if(Move.Z < -Reserve)return;
            const float Travel=(Move-Last).Size();
            const float Cost=Distance+.42f*Travel+.13f*Move.Size()-.055f*Move.Z+
                2.45f*FMath::Max(0.f,Travel-895.f*Dt)+
                (Bracket?3.f*FMath::Max(0.f,Move.Size()-69.f):0.f);
            if(Cost<Best)
            {
                Best=Cost;
                Goal=Move;
            }
        };
        if(Hint.SizeSquared()>.09f)Choose(Hint.GetSafeNormal());
        if(Last.SizeSquared()>.09f)Choose(Last.GetSafeNormal());
        for(int I=0;I<16;++I)
        {
            float S,C;
            FMath::SinCos(&S,&C,UE_PI*float(I)/8.f);
            Choose(Across*C+Rise*S);
        }
    }
    Goal=Goal.GetClampedToMaxSize(Bracket?104.f:73.5f);
    V Move=Last+(Goal-Last).GetClampedToMaxSize(Dt*1840.f);
    if(Move.Z < -Reserve)
    {
        const auto Up=V::VectorPlaneProject(V::UpVector,Normal);
        if(Up.Z>1.e-5f)Move+=Up*((-Reserve-Move.Z)/Up.Z);
        else Move=V::ZeroVector;
    }
    return Move;
}
