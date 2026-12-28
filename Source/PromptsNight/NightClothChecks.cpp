#include "NightChecks.h"

#if !UE_BUILD_SHIPPING
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "NightAnimator.h"
#include "Wardrobe.h"

namespace NightCloth
{
using P=FVector3f;

// Static contact at the tie and the scalp is intentional. Intersections
// of the free lock with the rest of the moving body are not.
struct FFace
{
    int A,B,C;
    FBox3f Box{ForceInit};
    bool Crosses(P A0,P A1,TConstArrayView<P> X) const
    {
        const P D=A1-A0,L=X[B]-X[A],M=X[C]-X[A];
        const P N=D^M;
        const float Area=L|N;
        if(FMath::Abs(Area)<1.e-8f)return false;
        const P O=A0-X[A];
        const float U=(O|N)/Area;
        if(U<0.f || U>1.f)return false;
        const P K=O^L;
        const float V=(D|K)/Area;
        if(V<0.f || V+U>1.f)return false;
        const float T=(M|K)/Area;
        return T>.00001f && T<.99999f;
    }
    bool Through(const FFace& Other,TConstArrayView<P> X) const
    {
        return Crosses(X[Other.A],X[Other.B],X) || Crosses(X[Other.B],X[Other.C],X) ||
               Crosses(X[Other.C],X[Other.A],X);
    }
};

struct FSection
{
    TArray<FFace> Faces;
    FBox3f Box{ForceInit};
    int Group=0;
};

struct FScan
{
    const FNightRig& Rig;
    const FNightSurface& Surface;
    TArray<FSection> Tail,Garment;
    TArray<P> Position,Previous,Velocity;
    TArray<FTransform3f> Bone;
    TArray<int> Epoch,Points;
    int Step=0,Frames=0,Bad=0;
    int Width=0;
    explicit FScan(const FNightRig& R):Rig(R),Surface(R.Surface) {}

    bool Begin()
    {
        const int Count=Surface.Vertices.Num();
        if(!Count || Rig.Bone("braid0")<0)return false;
        TBitArray<> Lock(false,Rig.Names.Num()),Movable(false,Rig.Names.Num());
        const int Head=Rig.Bone("head");
        for(int I=0;I<Rig.Names.Num();++I)
        {
            Lock[I]=Rig.Names[I].ToString().StartsWith(TEXT("braid"));
            Movable[I]=I!=Head && !Lock[I] && Rig.Parents[I]!=Head;
        }
        TBitArray<> Free(false,Count),Hair(false,Count),Body(false,Count);
        for(int I=0;I<Count;++I)
        {
            const auto& V=Surface.Vertices[I];
            int Loose=0,Clothing=0;
            for(int K=0;K<4;++K)
            {
                if(Lock[V.Joint[K]])Loose+=V.Weight[K];
                if(Movable[V.Joint[K]])Clothing+=V.Weight[K];
            }
            Hair[I]=Loose!=0;
            Body[I]=!Hair[I] && Clothing>=128;
            if(Loose>=128){Free[I]=true;Points.Add(I);}
        }
        for(int I=0;I<Surface.Groups.Num();I++)
        {
            const auto& G=Surface.Groups[I];
            FSection Part,Strand;
            Part.Group=Strand.Group=I;
            for(int J=G.Start;J<G.Start+G.Count;J+=3)
            {
                const int A=Surface.Indices[J],B=Surface.Indices[J+1],C=Surface.Indices[J+2];
                if(Free[A] || Free[B] || Free[C])
                {
                    Strand.Faces.Add(FFace{A,B,C});
                    Width++;
                    if(Strand.Faces.Num()>=19){Tail.Add(MoveTemp(Strand));Strand=FSection();Strand.Group=I;}
                }
                else if(!Hair[A] && !Hair[B] && !Hair[C] && (Body[A] || Body[B] || Body[C]))
                    Part.Faces.Add(FFace{A,B,C});
            }
            if(Part.Faces.Num())Garment.Add(MoveTemp(Part));
            if(Strand.Faces.Num())Tail.Add(MoveTemp(Strand));
        }
        Position.SetNumUninitialized(Count);
        Previous.SetNumZeroed(Count);
        Velocity.SetNumZeroed(Count);
        Epoch.SetNumZeroed(Count);
        Bone.SetNum(Rig.Rest.Num());
        return Width>0 && Garment.Num()>0;
    }

    const P& Place(int I)
    {
        if(Epoch[I]!=Step)
        {
            const auto& V=Surface.Vertices[I];
            P Y=P::ZeroVector;
            for(int K=0;K<4;++K)if(V.Weight[K])
                Y+=Bone[V.Joint[K]].TransformPositionNoScale(V.Bind-Rig.Rest[V.Joint[K]])*float(V.Weight[K]);
            Position[I]=Y*(1.f/255.f);
            Epoch[I]=Step;
        }
        return Position[I];
    }
    void Skin(FSection& Block)
    {
        Block.Box.Init();
        for(auto& Face:Block.Faces)
        {
            Face.Box.Init();
            Face.Box+=Place(Face.A);
            Face.Box+=Place(Face.B);
            Face.Box+=Place(Face.C);
            Block.Box+=Face.Box;
        }
    }
    void Pose(const FNightFrame& Frame,const FString& Cut,int Gun,int Profile,int I,float Seconds,float Hz,FString& Rows)
    {
        ++Step;
        for(int J=0;J<Bone.Num();++J)
        {
            int Parent=Rig.Parents[J];
            const auto& Rot=Frame.Rotations[J];
            Bone[J]=(Parent<0)?FTransform3f(Rot,Frame.Root):
                FTransform3f(Bone[Parent].GetRotation()*Rot,Bone[Parent].TransformPositionNoScale(Rig.Rest[J]-Rig.Rest[Parent]));
        }
        FBox3f Fringe(ForceInit);
        for(auto& Part:Tail){Skin(Part);Fringe+=Part.Box;}
        int Pairs=0,Vertex=-1,Link=-1,GarmentVertex=-1;
        for(auto& Part:Garment)
        {
            FBox3f Limits(ForceInit);
            const auto& Group=Surface.Groups[Part.Group];
            for(int J=Group.From;J<Group.From+Group.Links;++J)
            {
                const auto& Bound=Surface.Bounds[J];
                const P Center=Bone[Bound.Joint].TransformPositionNoScale(Bound.Offset);
                Limits+=Center-P(Bound.Radius);
                Limits+=Center+P(Bound.Radius);
            }
            if(!Fringe.Intersect(Limits))continue;
            Skin(Part);
            if(!Fringe.Intersect(Part.Box))continue;
            for(const auto& Strand:Tail)if(Strand.Box.Intersect(Part.Box))
                for(const auto& A:Part.Faces)if(Strand.Box.Intersect(A.Box))
                    for(const auto& B:Strand.Faces)if(A.Box.Intersect(B.Box))
                        if(A.Through(B,Position) || B.Through(A,Position))
                        {
                            ++Pairs;
                            Vertex=B.A;
                            GarmentVertex=A.A;
                            Link=Surface.Vertices[A.A].Joint[0];
                        }
        }
        float Speed=0.f,Turn=0.f;
        const float S=Hz/60.f;
        for(int J:Points)
        {
            const P X=Place(J);
            const P V=(X-Previous[J])*S;
            if(I>0)Speed=FMath::Max(Speed,V.SizeSquared());
            if(I>1)Turn=FMath::Max(Turn,(V-Velocity[J]).SizeSquared());
            Previous[J]=X;Velocity[J]=V;
        }
        Rows.Appendf(TEXT("%s,%s,%d,%d,%.0f,%d,%.5f,%d,%d,%s,%.5f,%.5f"),
            *Rig.Id,*Cut,Gun,Profile,Hz,I,Seconds,Pairs,Vertex,Link>=0?*Rig.Names[Link].ToString():TEXT(""),
            FMath::Sqrt(Speed),FMath::Sqrt(Turn));
        if(Pairs)
        {
            const int HeadBase=Rig.Bone("head"),Chest=Rig.Bone("chest"),Tie=Rig.Bone("braid0");
            const auto& SurfacePoint=Surface.Vertices[GarmentVertex];
            const auto& TailPoint=Surface.Vertices[Vertex];
            const auto& Basis=Bone[Chest];
            auto FrameAt=[&](P X)
            {
                return Basis.GetRotation().UnrotateVector(X-Basis.GetLocation());
            };
            const P TieCenter=FrameAt(Bone[Tie].GetLocation());
            for(P X:{SurfacePoint.Bind-Rig.Rest[HeadBase],TailPoint.Bind-Rig.Rest[HeadBase],
                     FrameAt(Place(GarmentVertex))-TieCenter,FrameAt(Place(Vertex))-TieCenter})
                Rows.Appendf(TEXT(",%.3f,%.3f,%.3f"),X.X,X.Y,X.Z);
            Rows.Appendf(TEXT(",%d"),GarmentVertex);
        }
        else Rows+=TEXT(",,,,,,,,,,,,,");
        Rows+=LINE_TERMINATOR;
        Bad+=int(Pairs>0);
        ++Frames;
    }
};
}

bool NightChecks::Cloth(UWorld* World,const TArray<FString>& Keys,const FString& Report,TConstArrayView<float> Rates)
{
    if(!UWardrobe::IsKey(Report) || Keys.IsEmpty())return false;
    const auto* Options=FCommandLine::Get();
    int Gun=-1,Profile=-1;
    const int First=FParse::Param(Options,TEXT("NightStress"))?8:0;
    FParse::Value(Options,TEXT("NightGun="),Gun);
    FParse::Value(Options,TEXT("NightScenario="),Profile);
    FString Rows=TEXT("skin,cut,gun,profile,hz,frame,seconds,intersections,vertex,bone,speed,acceleration,body_x,body_y,body_z,bind_x,bind_y,bind_z,fabric_x,fabric_y,fabric_z,lock_x,lock_y,lock_z,body_vertex\n");
    bool Passed=true;
    for(const auto& Id:Keys)
    {
        auto Rig=World->GetSubsystem<UWardrobe>()->Load(Id);
        if(!Rig)return false;
        NightCloth::FScan Scan(*Rig);
        if(!Scan.Begin())return false;
        FNightFrame Frame;
        for(const auto& Item:Rig->Tracks)
        {
            const auto& Cut=Item.Value;
            const int Count=FMath::Max(2,FMath::RoundToInt(Cut.Duration*60.f));
            for(int I=0;I<=Count;++I)
            {
                const float T=float(I)/Count;
                Cut.Sample(T,Frame);
                Scan.Pose(Frame,Item.Key.ToString(),Cut.Weapon,-1,I,T*Cut.Duration,Count/Cut.Duration,Rows);
            }
        }
        if(!FParse::Param(Options,TEXT("NightOnlyLibrary")))
            for(float Hz:Rates)for(int W=0;W<5;++W)if(Gun<0 || Gun==W)
                for(int K=First;K<(First?12:8);++K)if(Profile<0 || Profile==K)
                {
                    FNightAnimator Motion;Motion.Reset(*Rig);
                    for(int I=0;I<FMath::RoundToInt(Hz*12.f);++I)
                    {
                        const float T=I/Hz;
                        Motion.Evaluate(*Rig,FNightDrive::Rehearsal(T,W,K),1.f/Hz,Frame);
                        Scan.Pose(Frame,TEXT("drive"),W,K,I,T,Hz,Rows);
                    }
                }
        UE_LOG(LogTemp,Display,TEXT("Cloth %s %d loose vertices, %d triangles, %d samples, %d crossings"),
               *Id,Scan.Points.Num(),Scan.Width,Scan.Frames,Scan.Bad);
        Passed&=Scan.Bad==0 && Scan.Frames>0;
    }
    return FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Passed;
}
#endif
