#include "Wardrobe.h"
#include "NightTransit.h"
#include "NightForge.h"
#include "NightFracture.h"
#include "NightFiligree.h"
#include "NightRules.h"
#include "Hash/Blake3.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Async/Async.h"
#include "Misc/QueuedThreadPool.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "Rendering/SkeletalMeshLODRenderData.h"

void FNightFrame::Blend(const FNightFrame& Other,float Weight)
{
    const float W=FMath::Clamp(Weight,0.f,1.f);
    if(W<=0) return;
    if(W>=1 || Rotations.Num()!=Other.Rotations.Num()) { *this=Other; return; }
    Root=FMath::Lerp(Root,Other.Root,W);
    Prop=FMath::Lerp(Prop,Other.Prop,W);
    PropRotation=FQuat4f::Slerp(PropRotation,Other.PropRotation,W);
    PropScale=FMath::Lerp(PropScale,Other.PropScale,W);
    Mechanism=FMath::Lerp(Mechanism,Other.Mechanism,W);
    Shutter=FMath::Lerp(Shutter,Other.Shutter,W);
    for(int i=0;i<Rotations.Num();++i)
        Rotations[i]=FQuat4f::Slerp(Rotations[i],Other.Rotations[i],W);
}

void FNightTrack::Sample(float Phase,FNightFrame& Out) const
{
    if(Frames.IsEmpty()) return;
    const float Cycle=Loop?Phase-FMath::FloorToFloat(Phase):FMath::Clamp(Phase,0.f,1.f);
    const float Cursor=Cycle*(Frames.Num()-(Loop?0:1));
    const int A=FMath::Clamp(FMath::FloorToInt(Cursor),0,Frames.Num()-1);
    const int B=Loop?(A+1)%Frames.Num():FMath::Min(A+1,Frames.Num()-1);
    Out=Frames[A];
    Out.Blend(Frames[B],Cursor-A);
}

// Keep the filmed joint and tool frames together. Budget time by the
// faster of the moving head and the fastest rotating link. Anchor each
// half independently so the damage frame and the seam never drift.
void FNightSwing::FTake::Pace()
{
    auto Tip=[](const FNightFrame& Key)
    {
        return Key.Prop+Key.PropRotation.GetAxisZ()*(65.f*Key.PropScale);
    };
    constexpr int Hit=26;
    check(Frames.Num()==61);
    for(int Start:{0,Hit})
    {
        const int End=Start==0?Hit:60;
        float Total=0.f;
        for(int I=Start+1;I<=End;++I)
        {
            const FNightFrame& A=Frames[I-1];
            const FNightFrame& B=Frames[I];
            float Turn=A.PropRotation.AngularDistance(B.PropRotation);
            for(int K=0;K<A.Rotations.Num();++K)
                Turn=FMath::Max(Turn,A.Rotations[K].AngularDistance(B.Rotations[K]));
            const float Move=(Tip(A)-Tip(B)).Size();
            Total+=FMath::Max3(.79f,Turn/FMath::DegreesToRadians(13.f),Move/18.f);
            Beat[I]=Total;
        }
        for(int I=Start+1;I<End;++I)
            Beat[I]=Start+(End-Start)*(Beat[I]/Total);
        Beat[End]=End;
    }
}

void FNightSwing::FTake::Sample(float Phase,FNightFrame& Out) const
{
    if(Beat[60]>0.f)
    {
        const float At=FMath::Clamp(Phase,0.f,1.f)*60.f;
        int Low=0,High=60;
        while(High-Low>1)
        {
            const int Mid=(Low+High)/2;
            if(At<Beat[Mid])High=Mid;
            else Low=Mid;
        }
        Phase=(Low+(At-Beat[Low])/(Beat[High]-Beat[Low]))/60.f;
    }
    FNightTrack::Sample(Phase,Out);
}

FVector3f FNightEyes::Read(float Seconds) const
{
    if(!Track.Num() || !FMath::IsFinite(Seconds))return FVector3f::ZeroVector;
    const double Frame=FMath::Fmod(60.*FMath::Max(double(Seconds),0.),double(Track.Num()));
    const int A=FMath::Clamp(FMath::FloorToInt(Frame),0,Track.Num()-1);
    return FMath::Lerp(Track[A],Track[(A+1)%Track.Num()],float(Frame-A));
}

namespace ReefFiles
{
struct FReader
{
    const TArray<uint8>& Bytes;
    int32 Pos=0;
    bool Good=true;
    explicit FReader(const TArray<uint8>& B):Bytes(B){}
    int32 Left() const { return Bytes.Num()-Pos; }
    const uint8* Take(int32 Count)
    {
        if(!Good || Count<0 || Count>Left()) { Good=false;return nullptr; }
        Pos+=Count;
        return Bytes.GetData()+Pos-Count;
    }
    template<typename T> T Read()
    {
        T Value{};
        if(const uint8* Data=Take(sizeof(T))) FMemory::Memcpy(&Value,Data,sizeof(T));
        return Value;
    }
    int32 Int(){return Read<int32>();}
    float Real(float Limit=10000)
    {
        const float V=Read<float>();
        if(!FMath::IsFinite(V)||FMath::Abs(V)>Limit) Good=false;
        return V;
    }
    FVector3f Point()
    {
        const float X=Real(),Y=Real(),Z=Real();
        return FVector3f(X,Y,Z);
    }
    FQuat4f Quat()
    {
        const float X=Read<int16>()/32767.f,Y=Read<int16>()/32767.f,Z=Read<int16>()/32767.f,W=Read<int16>()/32767.f;
        FQuat4f Q(X,Y,Z,W);
        if(!FMath::IsNearlyEqual(Q.SizeSquared(),1.f,.003f)) Good=false;
        Q.Normalize(); return Q;
    }
    FString String()
    {
        int N=Int();
        if(N<=0 || N>256) {Good=false; return FString();}
        if(const uint8* Data=Take(N))
        {
            FUTF8ToTCHAR Convert(reinterpret_cast<const ANSICHAR*>(Data),N);
            return FString(Convert.Length(),Convert.Get());
        }
        return FString();
    }
    TConstArrayView<uint8> Image()
    {
        int N=Int();
        if(N<32 || N>24*1024*1024) {Good=false; return {};}
        if(const uint8* Ptr=Take(N)) return MakeArrayView(Ptr,N);
        return {};
    }
};

struct FVertex
{
    FVector3f Position,Normal;
    float Tangent[4];
    FVector2f UV;
    uint8 Joints[4],Weights[4];
};
static_assert(sizeof(FVertex)==56);

IImageWrapperModule& Images()
{
    // The first call is on the game thread, before any background work.
    static IImageWrapperModule& Codec=FModuleManager::LoadModuleChecked<IImageWrapperModule>("ImageWrapper");
    return Codec;
}
// Leave room for the wider glove to pass the ribs during a pull. In a
// neutral T pose the total width mostly measures the outstretched arms.
// Sample wrists and trunk once, before sharing the rig with any actors.
static float GripHalfWidth(const FNightRig& Rig)
{
    if(!Rig.IsHuman())return 0.f;
    const int Shoulder[2]={Rig.Bone("shoulderL"),Rig.Bone("shoulderR")};
    const int Wrist[2]={Rig.Bone("wristL"),Rig.Bone("wristR")};
    const int Palm[2]={Rig.Bone("palmL"),Rig.Bone("palmR")};
    const int Hip=Rig.Bone("pelvis"),Chest=Rig.Bone("chest"),Belt=Rig.Bone("waist");
    const int Left=Rig.Bone("clavicleL"),Right=Rig.Bone("clavicleR");
    FVector3f Axis[2];
    for(int K=0;K<2;++K)
    {
        if(Shoulder[K]<=0 || Wrist[K]<=0 || Palm[K]<=0)return 0.f;
        Axis[K]=(Rig.Rest[Palm[K]]-Rig.Rest[Wrist[K]]).GetSafeNormal();
    }
    TArray<float> Glove[2],Trunk;
    for(const auto& V:Rig.Surface.Vertices)
    {
        int Slot=0;
        for(int I=1;I<4;++I)if(V.Weight[I]>V.Weight[Slot])Slot=I;
        const int J=V.Joint[Slot];
        if(J==Chest || J==Belt || J==Hip || J==Left || J==Right)
            Trunk.Add(FMath::Abs(V.Bind.Y));
        else for(int K=0;K<2;++K)if(J==Wrist[K] || J==Palm[K])
        {
            const FVector3f P=V.Bind-Rig.Rest[Palm[K]];
            Glove[K].Add((P-Axis[K]*(P|Axis[K])).Size());
        }
    }
    // Keep a stray cuff, loose strap or isolated underweighted vertex
    // from setting the width for both hands.
    auto Extent=[](TArray<float>& Values)
    {
        if(Values.IsEmpty())return 0.f;
        Values.Sort();
        return Values[FMath::FloorToInt(.97f*(Values.Num()-1))];
    };
    const float ShoulderSpan=.5f*FMath::Abs(Rig.Rest[Shoulder[0]].Y-Rig.Rest[Shoulder[1]].Y);
    const float Width=.7f*Extent(Trunk)+.45f*ShoulderSpan;
    return Width+1.08f*FMath::Max(Extent(Glove[0]),Extent(Glove[1]));
}


struct FBody
{
    TArray<FVertex> Vertices;
    FNightFractureLayout Fracture;
#if !UE_BUILD_SHIPPING
    TArray<uint32> BeforeCut;
    bool CheckCut(const FSkeletalMeshLODRenderData& Lod) const;
#endif
    TArray<uint8> FaceJoints;
    TArray<uint32> Indices;
    TArray<uint8> Bytes;
    TConstArrayView<uint8> Paint,Channels;
    TSharedPtr<FNightRig> Rig=MakeShared<FNightRig>();

    bool ReadTravel(FReader& In)
    {
        const auto* Magic=In.Take(4);
        if(!Magic || FMemory::Memcmp(Magic,"MOV1",4))return false;
        const int32 Bones=In.Int(),Samples=In.Int();
        if(!In.Good || Bones<1 || Bones>Rig->Names.Num() || Samples!=61 ||
           In.Left()<3*Samples*(6+8*Bones))return false;
        TArray<int> Map;
        for(int K=0;K<Bones;++K)
        {
            const FString Name=In.String();
            if(!In.Good || !UWardrobe::IsKey(Name.ToLower()))return false;
            const int J=Rig->Bone(FName(*Name,FNAME_Find));
            if(J<0 || Map.Contains(J))return false;
            Map.Add(J);
        }
        if(Map[0]!=0)return false;
        for(auto* Track:{&Rig->SkidTake,&Rig->ClimbTake,&Rig->SteerTake})
        {
            if(!Track->Frames.IsEmpty())return false;
            Track->Duration=Track==&Rig->SkidTake?.84f:Track==&Rig->ClimbTake?.67f:3.87f;
            Track->Frames.SetNum(Samples);
            for(auto& Pose:Track->Frames)
            {
                for(int I=0;I<3;++I)Pose.Root[I]=In.Read<int16>()/32767.f;
                if(Pose.Root.Size()>.501f)return false;
                Pose.Rotations.Init(FQuat4f::Identity,Rig->Names.Num());
                for(int J:Map)
                {
                    FQuat4f Q=In.Quat();
                    if(!In.Good || Q.W<.77f)return false;
                    Pose.Rotations[J]=Q;
                }
            }
        }
        return In.Good;
    }

    bool ReadSwing(FReader& In)
    {
        const auto* Tag=In.Take(4);
        if(!Tag || FMemory::Memcmp(Tag,"MAL",3) || (Tag[3]!='1' && Tag[3]!='2'))return false;
        const bool HasTransfer=Tag[3]=='2';
        const int Joints=In.Int(),Passes=In.Int(),Samples=In.Int();
        const float Scale=In.Real(2.75f);
        if(!In.Good || Scale<.28f || Joints<1 || Joints>Rig->Names.Num() ||
           Passes<1 || Passes>2 || Samples!=61)return false;
        auto Joint=[&]() -> int
        {
            const FString Name=In.String();
            if(!In.Good || !UWardrobe::IsKey(Name.ToLower()))return INDEX_NONE;
            const FName Key(*Name,FNAME_Find);
            return Key.IsNone()?INDEX_NONE:Rig->Bone(Key);
        };
        FNightSwing Clip;
        Clip.Anchor=Joint();
        if(Clip.Anchor<0)return false;
        TSet<int> Unique;
        for(int I=0;I<Joints;++I)
        {
            const int Bone=Joint();
            const float Carry=In.Real(1.f),Drive=In.Real(1.f);
            if(!In.Good || Bone<0 || Unique.Contains(Bone) || Carry<0.f || Drive<Carry)return false;
            Unique.Add(Bone);
            Clip.Mask.Add({Bone,Carry,Drive});
        }
        if(In.Left()<Passes*Samples*((HasTransfer?32:20)+8*Joints))return false;
        for(int I=0;I<Passes;++I)
        {
            auto& Arc=Clip.Takes.AddDefaulted_GetRef();
            Arc.Duration=FNightSwing::Seconds;
            Arc.Frames.Reserve(Samples);
            for(int K=0;K<Samples;++K)
            {
                auto& Frame=Arc.Frames.AddDefaulted_GetRef();
                if(HasTransfer)
                {
                    Frame.Root=In.Point();
                    if(Frame.Root.GetAbsMax()>25.f || Frame.Root.Z>1.f ||
                        (K>0 && (Frame.Root-Arc.Frames[K-1].Root).SizeSquared()>49.f))return false;
                    if((K==0 || K==Samples-1) && !Frame.Root.IsNearlyZero(.01f))return false;
                }
                Frame.Prop=In.Point();
                Frame.PropRotation=In.Quat();
                Frame.PropScale=Scale;
                Frame.Rotations.Reserve(Joints);
                for(int J=0;J<Joints;++J)Frame.Rotations.Add(In.Quat());
                if(!In.Good || Frame.Prop.GetAbsMax()>450)return false;
            }
            if(Rig->IsHuman())Arc.Pace();
            const auto& First=Arc.Frames[0];
            const auto& Last=Arc.Frames.Last();
            if(!First.Prop.Equals(Last.Prop,.015f) ||
               First.PropRotation.AngularDistance(Last.PropRotation)>.007f)return false;
            for(int J=0;J<Joints;++J)
                if(First.Rotations[J].AngularDistance(Last.Rotations[J])>.007f)return false;
        }
        Rig->Swing=MoveTemp(Clip);
        return true;
    }

    bool ReadMechanism(FReader& In)
    {
        In.Take(4);
        const int32 Count=In.Int();
        if(!In.Good || Count<1 || Count>10)return false;
        TSet<FName> Done;
        for(int I=0;I<Count;++I)
        {
            const FString Label=In.String();
            const int32 Samples=In.Int();
            if(!In.Good || !UWardrobe::IsKey(Label))return false;
            if(!(Label==TEXT("reload") || Label.StartsWith(TEXT("reload_")) || Label.StartsWith(TEXT("fire_"))))return false;
            const FName Key(*Label,FNAME_Find);
            auto* Clip=Rig->Tracks.Find(Key);
            if(!Clip || Clip->Weapon<0 || Clip->Loop || Done.Contains(Key) ||
               Samples!=Clip->Frames.Num() || In.Left()<Samples*4)return false;
            Done.Add(Key);
            for(auto& Frame:Clip->Frames)
            {
                Frame.Mechanism.X=In.Read<uint16>()/65535.f;
                Frame.Mechanism.Y=In.Read<uint16>()/65535.f;
            }
            if(!Clip->Frames[0].Mechanism.IsZero() || !Clip->Frames.Last().Mechanism.IsZero())return false;
        }
        return In.Good;
    }
    bool ReadEyes(FReader& In)
    {
        // The optional fixed-size socket block cannot supply materials or
        // indices. The geometry is kept close to the actual head on this rig.
        using S=FNightSocket;
        const uint8* Magic=In.Take(4);
        const bool Edits=Magic && !FMemory::Memcmp(Magic,"EYE2",4);
        if(!Magic || (!Edits && FMemory::Memcmp(Magic,"EYE1",4)))return false;
        auto Color=[&]()
        {
            const uint8 R=In.Read<uint8>(),G=In.Read<uint8>(),B=In.Read<uint8>();
            return FLinearColor::FromSRGBColor(FColor(R,G,B));
        };
        auto Eyes=MakeShared<FNightEyes>();
        Eyes->Head=Rig->Bone("head");
        Eyes->Iris=Color();
        Eyes->Sclera=Color();
        const float Radius=In.Real(.65f),Pupil=In.Real(.96f);
        Eyes->Pattern=FLinearColor(Radius,Pupil,0,1);
        const int Samples=In.Int();
        if(!In.Good || Radius<.16f || Pupil<.16f || Samples<0 || Samples>2400 ||
           In.Left()<2*(16+S::Columns*(14+14*S::Rows))+Samples*6 || Rig->Face.IsEmpty())return false;
        FBox3f Limits(ForceInit);
        for(const auto& F:Rig->Face)Limits+=F;
        Limits=Limits.ExpandBy(6.f);
        constexpr int Cells=S::Columns*S::Rows;
        for(S& Socket:Eyes->Socket)
        {
            Socket.Width=In.Real(49.f);
            Socket.Forward=In.Point();
            if(!In.Good || Socket.Width<.8f || !FMath::IsNearlyEqual(Socket.Forward.SizeSquared(),1.f,.005f))return false;
            Socket.Edges.SetNum(S::Columns);
            for(auto& Edge:Socket.Edges)
            {
                Edge.Top=In.Real(1.6f);
                Edge.Bottom=In.Real(1.6f);
                if(!In.Good || Edge.Top>Edge.Bottom)return false;
            }
            for(auto& Edge:Socket.Edges)
            {
                Edge.Upper=Color();
                Edge.Lower=Color();
            }
            Socket.Surface.SetNumUninitialized(Cells);
            for(FVector3f& Point:Socket.Surface)
            {
                Point=In.Point();
                if(!In.Good || !Limits.IsInsideOrOn(Point))return false;
            }
            Socket.Bones.Append(In.Take(Cells),Cells);
            Socket.Weight.Append(In.Take(Cells),Cells);
            for(int I=0;I<Cells;++I)
            {
                if(!Rig->Rest.IsValidIndex(Socket.Bones[I]))return false;
                if(Socket.Weight[I]>0)Eyes->Flexible=true;
                if(I>0 && (Socket.Surface[I]-Socket.Surface[0]).Size()>Socket.Width*2.18f)return false;
            }
        }
        Eyes->Track.Reserve(Samples);
        for(int I=0;I<Samples;++I)
        {
            const float Closed=In.Read<int16>()/32767.f,U=In.Read<int16>()/32767.f,V=In.Read<int16>()/32767.f;
            if(Closed<0 || FMath::Abs(U)>.191f || FMath::Abs(V)>.191f)return false;
            Eyes->Track.Emplace(Closed,U,V);
        }
        if(Edits)
        {
            const int32 Count=In.Int();
            if(!In.Good || Count<1 || Count>Rig->Tracks.Num())return false;
            TSet<FName> Bound;
            for(int J=0;J<Count;++J)
            {
                const FString Name=In.String();
                const int32 Frames=In.Int();
                if(!In.Good || !UWardrobe::IsKey(Name))return false;
                const FName Key(*Name,FNAME_Find);
                auto* Clip=Rig->Tracks.Find(Key);
                if(!Clip || Bound.Contains(Key) || Clip->Frames.Num()!=Frames || In.Left()<2*Frames)return false;
                Bound.Add(Key);
                for(auto& Pose:Clip->Frames)
                {
                    const float Closure=In.Read<uint16>()/65535.f;
                    Pose.Shutter=FVector2f(Closure,1.f);
                }
            }
        }
        if(In.Left()!=0)return false;
        Rig->Eyes=MoveTemp(Eyes);
        return In.Good;
    }

    bool Parse(const TArray<uint8>& Compressed, const FString& Id, bool Fitting=false)
    {
        if(Compressed.Num()<16 || Compressed.Num()>40*1024*1024)return false;
        const bool EightSlots=FMemory::Memcmp(Compressed.GetData(),Fitting?"PNF2":"PNS6",4)==0;
        const bool TenSlots=FMemory::Memcmp(Compressed.GetData(),Fitting?"PNF3":"PNS7",4)==0;
        const bool Walker=EightSlots || TenSlots;
        // The number of stance pairs serialized per clip is fixed by
        // the file version. Never read old files at the runtime capacity.
        const int32 Slots=TenSlots?10:EightSlots?8:4;
        const bool Contacts=Walker || FMemory::Memcmp(Compressed.GetData(),Fitting?"PNF1":"PNS5",4)==0;
        if(!Contacts && (Fitting || FMemory::Memcmp(Compressed.GetData(),"PNS4",4)))return false;
        int32 Len=0;
        FMemory::Memcpy(&Len,Compressed.GetData()+4,4);
        if(Len<64 || Len>80*1024*1024)return false;
        Bytes.SetNumUninitialized(Len);
        if(!FCompression::UncompressMemory(NAME_Zlib,Bytes.GetData(),Len,Compressed.GetData()+8,Compressed.Num()-8))return false;
        FReader In(Bytes);
        Rig->Id=In.String();
        Rig->Title=In.String();
        Rig->Kind=In.String();
        Rig->Source=In.String();
        Rig->Dimensions=In.Point();
        int32 Count=In.Int();
        if(!In.Good || Count<2 || Count>128 || Rig->Id!=Id || !UWardrobe::IsKey(Id) ||
           Rig->Dimensions.GetMin()<=0 || Rig->Dimensions.GetMax()>650 ||
           Walker!=Rig->IsCrawler() ||
           !(Rig->IsHuman()||Rig->IsHound()||Rig->IsRay()||Rig->IsOctopus()||Rig->IsCrawler()||Rig->SideMount())) return false;
        for(int i=0;i<Count;++i)
        {
            FString Key=In.String();
            int ParentIndex=In.Int();
            if(!In.Good || !UWardrobe::IsKey(Key.ToLower()) || (i==0 ? ParentIndex!=-1 : ParentIndex<0||ParentIndex>=i))return false;
            FName Name(*Key);
            if(Name.IsNone() || Rig->Names.Contains(Name))return false;
            Rig->Names.Add(Name);
            Rig->Parents.Add(ParentIndex);
            Rig->Rest.Add(In.Point());
        }
        const int Head=Rig->Bone("head");
        if(Head==INDEX_NONE || Rig->Bone("pelvis")!=0)return false;
        FaceJoints.SetNumZeroed(Count);
        FaceJoints[Head]=1;
        for(const char* Name:{"mandible","brow0","brow1","upperLip","tongue","cheekR","cheekL"})
        {
            const int Joint=Rig->Bone(Name);
            if(Joint>0 && Rig->Parents[Joint]==Head)FaceJoints[Joint]=1;
        }
        // The expression pass can append head children after the fixed
        // body layout. Exclude only that exact suffix from limb arithmetic.
        // Weights, poses and the vertex stream still address every joint.
        int BodyCount=Count;
        while(BodyCount>Head+1 && FaceJoints[BodyCount-1])--BodyCount;
        if((EightSlots && BodyCount!=22 && BodyCount!=28 && BodyCount!=34) ||
           (TenSlots && BodyCount!=34 && BodyCount!=40) ||
           (Rig->IsHover() && BodyCount!=14) || (Rig->IsSerpent() && BodyCount!=20))return false;
        if(Rig->IsSerpent() && (Rig->Bone("neck")<=0 || Rig->Bone("tail12")<=0))return false;
        if(Rig->IsHover() && (Rig->Bone("finL2")<=0 || Rig->Bone("finR2")<=0 || (!Rig->IsRigid() && Rig->Bone("keel")<=0)))return false;
        const int V=In.Int();
        const int I=In.Int();
        if(!In.Good || V<3 || V>260000 || I<3 || I%3 || I>900000)return false;
        const uint8* VB=In.Take(sizeof(FVertex)*V);
        const uint8* IB=In.Take(sizeof(uint32)*I);
        if(!In.Good)return false;
        Vertices.SetNumUninitialized(V);
        Indices.SetNumUninitialized(I);
        FMemory::Memcpy(Vertices.GetData(),VB,V*sizeof(FVertex));
        FMemory::Memcpy(Indices.GetData(),IB,I*sizeof(uint32));
        for(uint32 Index:Indices)if(Index>=uint32(V))return false;
        for(const FVertex& Vertex:Vertices)
        {
            if(Vertex.Position.ContainsNaN() || Vertex.Normal.ContainsNaN() || Vertex.UV.ContainsNaN() ||
               Vertex.Position.GetAbsMax()>850 || Vertex.Normal.GetAbsMax()>1.5f) return false;
            int Total=0;
            for(int i=0;i<4;++i)
            {
                if(Vertex.Joints[i]>=Count || !FMath::IsFinite(Vertex.Tangent[i]) || FMath::Abs(Vertex.Tangent[i])>1.5f)return false;
                Total+=Vertex.Weights[i];
            }
            if(Total!=255)return false;
        }
        const float Step=FMath::Max(1.8f,Rig->Dimensions.Z*.014f);
        TSet<FIntVector> Cells;
        for(const FVertex& Vertex:Vertices)
        {
            int FacialWeight=0;
            for(int J=0;J<4;++J)if(FaceJoints[Vertex.Joints[J]])FacialWeight+=Vertex.Weights[J];
            if(!FaceJoints[Vertex.Joints[0]] || FacialWeight<112)continue;
            const FVector3f P=Vertex.Position-Rig->Rest[Head];
            if(P.X<-.112f*Rig->Dimensions.Z && !Rig->IsHound() && !Walker)continue;
            const FIntVector Cell(FMath::RoundToInt(P.X/Step),FMath::RoundToInt(P.Y/Step),FMath::RoundToInt(P.Z/Step));
            if(Cells.Contains(Cell))continue;
            Rig->Face.Add(P);
            Cells.Add(Cell);
            if(Cells.Num()>=2200)break;
        }
        Paint=In.Image();
        Channels=In.Image();
        if(Fitting)return In.Good && In.Left()==0;
        if(Contacts)
        {
            if(Walker)
            {
                Rig->Dorsal=In.Real(Rig->Dimensions.Z);
                if(Rig->Dorsal<0 || Rig->Bone("chest")<1 || Rig->Bone("abdomen")<1)return false;
            }
            for(int& Arm:Rig->Arms)
            {
                Arm=In.Int();
                if(Arm<0 || Arm>15)return false;
            }
            const int32 Soles=In.Int();
            // A crab and a spider can share a bone count, as can a mantis
            // and a beetle. Only walking legs get soles. A raised pair must
            // occupy the final two chains in exactly the order below.
            const bool Claws=Walker && Rig->Bone("clawR")>=0;
            if(Walker && Claws!=(Rig->Bone("clawL")>=0))return false;
            if(EightSlots && BodyCount==34 && !Claws)return false;
            if(TenSlots && Claws!=(BodyCount==40))return false;
            if(Claws)
            {
                static const FName Tips[6]={"clawBaseR","clawElbowR","clawR","clawBaseL","clawElbowL","clawL"};
                for(int Tip=0;Tip<6;Tip++)
                {
                    const int Link=BodyCount-6+Tip;
                    if(Rig->Names[Link]!=Tips[Tip] || Rig->Parents[Link]!=(Tip%3?Link-1:0))return false;
                }
            }
            const int SupportCount=Walker?((BodyCount-4)/3-(Claws?2:0)):Rig->IsHuman()?2:Rig->IsHound()?4:0;
            if(!In.Good || Soles!=SupportCount || Soles>Slots)return false;
            for(int J=0;J<Soles;++J)
            {
                auto& Sole=Rig->Feet.AddDefaulted_GetRef();
                Sole.Bone=In.Int();
                const int32 Points=In.Int();
                if(!In.Good || Sole.Bone<3 || Sole.Bone>=BodyCount || Points<1 || Points>256)return false;
                if(Walker)
                {
                    const int Leg=4+3*J;
                    const FString Suffix=FString::FromInt(J/2)+(J%2?TEXT("L"):TEXT("R"));
                    if(Sole.Bone!=Leg+2 || Rig->Parents[Leg]!=0 || Rig->Parents[Leg+1]!=Leg ||
                       Rig->Parents[Leg+2]!=Leg+1 || Rig->Names[Leg+2]!=FName(*(TEXT("pad")+Suffix)))return false;
                }
                for(int K=0;K<Points;++K)
                {
                    FVector3f Point=In.Point();
                    if(Point.GetAbsMax()>240)return false;
                    Sole.Support.Add(Point);
                }
            }
        }
        const int TrackCount=In.Int();
        if(!In.Good || TrackCount<1 || TrackCount>180)return false;
        int FramesLeft=25000;
        for(int k=0;k<TrackCount;++k)
        {
            FString Name=In.String();
            const int Frames=In.Int();
            if(!In.Good || !UWardrobe::IsKey(Name) || Frames<1 || Frames>1200 || Frames>FramesLeft)return false;
            FramesLeft-=Frames;
            const FName Key(*Name);
            if(Key.IsNone() || Rig->Tracks.Contains(Key))return false;
            FNightTrack& Track=Rig->Tracks.Add(Key);
            Track.Duration=In.Real(60);
            Track.Stride=In.Real(1600);
            Track.Weapon=In.Int();
            Track.Loop=In.Int()!=0;
            if(Contacts)
                for(int J=0;J<Slots;++J)
                {
                    Track.MidStance[J]=In.Real(1.f);
                    Track.Duty[J]=In.Real(1.f);
                    if(Track.MidStance[J]<0 || Track.Duty[J]<0)return false;
                    if(EightSlots && Rig->Feet.Num()==4 && J>=4 &&
                       (Track.MidStance[J]!=0.f || Track.Duty[J]!=0.f))return false;
                }
            if(!In.Good || Track.Duration<.015f || Track.Stride<0 || Track.Weapon<-1 || Track.Weapon>=5)return false;
            Track.Frames.Reserve(Frames);
            for(int i=0;i<Frames;++i)
            {
                FNightFrame& F=Track.Frames.AddDefaulted_GetRef();
                F.Root=In.Point();
                F.Rotations.Reserve(Count);
                for(int j=0;j<Count;++j) F.Rotations.Add(In.Quat());
                F.Prop=In.Point();
                F.PropRotation=In.Quat();
                F.PropScale=In.Real(4);
                if(!In.Good || F.PropScale<.02f || F.Root.GetAbsMax()>550 || F.Prop.GetAbsMax()>550)return false;
            }
        }
        if(Contacts && In.Good && In.Left()>=4 && !FMemory::Memcmp(In.Bytes.GetData()+In.Pos,"MAL",3))
            if(!ReadSwing(In))return false;
        if(Contacts && In.Good && In.Left()>=4 && !FMemory::Memcmp(In.Bytes.GetData()+In.Pos,"ACT1",4))
            if(!ReadMechanism(In))return false;
        if(Contacts && In.Good && In.Left()>=4 && !FMemory::Memcmp(In.Bytes.GetData()+In.Pos,"JAW1",4))
        {
            if(!Walker || Rig->Bone("clawR")!=BodyCount-4 ||
               Rig->Feet.Num()!=(BodyCount-10)/3 || In.Left()<36)return false;
            In.Take(4);
            const float H=Rig->Dimensions.Z;
            for(int K=0;K<2;++K)
            {
                auto& Jaw=Rig->Harness.Jaw[K];
                Jaw.Bone=BodyCount-4+3*K;
                Jaw.Offset=In.Point();
                Jaw.Radius=In.Real(.077f*H);
                if(!In.Good || Jaw.Offset.Size()>.42f*H || Jaw.Radius<.015f*H ||
                   (Rig->Rest[Jaw.Bone].Y+Jaw.Offset.Y)*(K?-1.f:1.f)<.084f*H)return false;
            }
        }
        if(Contacts && In.Good && In.Left()>=4 && !FMemory::Memcmp(In.Bytes.GetData()+In.Pos,"MOV1",4))
            if(!ReadTravel(In))return false;
        if(Contacts && In.Good && In.Left() && !ReadEyes(In))
        {
            UE_LOG(LogTemp,Warning,TEXT("Rejected facial performance on %s (%d bytes left)"),*Id,In.Left());
            return false;
        }
        return In.Good && !In.Left() && Rig->Find("idle")!=nullptr;
    }

    struct FTexture
    {
        TUniquePtr<FTexturePlatformData> Pixels;
        int Width=0;

        static TSharedPtr<IImageWrapper> Read(TConstArrayView<uint8> Payload)
        {
            if(Payload.Num()<32)return {};
            auto& Codec=Images();
            EImageFormat Kind=Codec.DetectImageFormat(Payload.GetData(),Payload.Num());
            if(Kind!=EImageFormat::JPEG && Kind!=EImageFormat::PNG)return {};
            auto File=Codec.CreateImageWrapper(Kind);
            if(!File || !File->SetCompressed(Payload.GetData(),Payload.Num()))return {};
            const auto W=File->GetWidth();
            if(W<128 || W>4096 || W!=File->GetHeight() || !FMath::IsPowerOfTwo(int(W)) || File->GetBitDepth()!=8)return {};
            return File;
        }
        bool Decode(TConstArrayView<uint8> Payload,bool SRGB)
        {
            // Validate dimensions before allocating a surface. Each worker
            // owns its decoder, decoded pixels and entire mip chain.
            auto File=Read(Payload);
            if(!File)return false;
            FImage Image;
            if(!Images().DecompressImage(Payload.GetData(),Payload.Num(),Image) || Image.SizeX!=File->GetWidth() ||
               Image.SizeY!=File->GetHeight() || Image.NumSlices!=1)return false;
            Image.ChangeFormat(ERawImageFormat::BGRA8,Image.GammaSpace);
            Width=Image.SizeX;
            if(Image.RawData.Num()!=Width*Width*4)return false;
            Pixels=MakeUnique<FTexturePlatformData>();
            Pixels->SizeX=Width;
            Pixels->SizeY=Width;
            Pixels->SetNumSlices(1);
            Pixels->PixelFormat=PF_B8G8R8A8;
            auto Store=[this](const uint8* Source,int W)
            {
                FTexture2DMipMap* Mip=new FTexture2DMipMap(W,W,1);
                Pixels->Mips.Add(Mip);
                Mip->BulkData.Lock(LOCK_READ_WRITE);
                FMemory::Memcpy(Mip->BulkData.Realloc(W*W*4),Source,W*W*4);
                Mip->BulkData.Unlock();
            };
            uint8* Src=Image.RawData.GetData();
            Store(Src,Width);
            // Average in linear light, so fine highlights and seams retain
            // the same energy when an opponent retreats across the bay.
            struct FTransfer
            {
                uint16 Linear[256];
                uint8 Encoded[16385];
                FTransfer()
                {
                    for(int C=0;C<256;++C)
                    {
                        const float V=C/255.f;
                        Linear[C]=FMath::RoundToInt((V<=.04045f?V/12.92f:FMath::Pow((V+.055f)/1.055f,2.4f))*16384.f);
                    }
                    for(int C=0;C<=16384;++C)
                    {
                        const float V=C/16384.f;
                        Encoded[C]=FMath::Clamp(FMath::RoundToInt((V<=.0031308f?12.92f*V:1.055f*FMath::Pow(V,1.f/2.4f)-.055f)*255.f),0,255);
                    }
                }
            };
            static const FTransfer Light;
            for(int W=Width/2;W>=1;W/=2)
            {
                // In-place rows never overwrite a later source pixel.
                for(int Y=0;Y<W;++Y)
                    for(int X=0;X<W;++X)
                    {
                        const uint8* A=Src+(2*Y*W+X)*8;
                        const uint8* B=A+8*W;
                        uint8* D=Src+(Y*W+X)*4;
                        for(int C=0;C<4;++C)
                        {
                            if(SRGB && C!=3)
                            {
                                const auto& L=Light.Linear;
                                D[C]=Light.Encoded[(L[A[C]]+L[A[C+4]]+L[B[C]]+L[B[C+4]]+2)>>2];
                            }
                            else D[C]=uint8((int(A[C])+A[C+4]+B[C]+B[C+4]+2)>>2);
                        }
                    }
                Store(Src,W);
            }
            return true;
        }

        UTexture2D* Upload(bool SRGB)
        {
            if(!Pixels || Pixels->Mips.IsEmpty())return nullptr;
            // Install the completed chain in one handoff. CreateTransient
            // with initial data immediately uploads the first level.
            auto* Texture=NewObject<UTexture2D>(GetTransientPackage(),NAME_None,RF_Transient);
            Texture->SetPlatformData(Pixels.Release());
            Texture->bNotOfflineProcessed=true;
            Texture->SRGB=SRGB;
            Texture->NeverStream=true;
            Texture->Filter=TF_Default;
            Texture->AddressX=TA_Clamp;
            Texture->AddressY=TA_Clamp;
            Texture->UpdateResource();
            return Texture;
        }
    };
    FTexture Diffuse,Properties;
    void BindSurface(bool OnlyMask=false)
    {
        auto& Surface=Rig->Surface;
        Surface.Vertices.Reserve(Vertices.Num());
        for(const auto& Source:Vertices)
        {
            auto& V=Surface.Vertices.AddDefaulted_GetRef();
            V.Bind=Source.Position;
            FMemory::Memcpy(V.Joint,Source.Joints,4);
            FMemory::Memcpy(V.Weight,Source.Weights,4);
        }
        Surface.Prepare(Indices,Rig->Rest,Rig->Bone("head"),Rig->Dimensions.Z,
                        Rig->IsHuman(),OnlyMask,FaceJoints);
        if(!OnlyMask)Rig->GripSpan=GripHalfWidth(*Rig);
    }
    bool Prepare(const FString& Id,bool Render,const FString& Package=FString());
    TUniquePtr<FSkeletalMeshLODRenderData> Buffers;
    void StageBuffers();
    USkeletalMesh* Build();
};
}

#if !UE_BUILD_SHIPPING
// Inspect the final render buffers, including any duplicated vertices and
// 16/32-bit index conversion. Only requested for the wardrobe verification.
bool ReefFiles::FBody::CheckCut(const FSkeletalMeshLODRenderData& Lod) const
{
    const int Count=Rig->PlateAnchors.Num();
    const int N=Fracture.Slots.Num();
    const auto& Attributes=Lod.StaticVertexBuffers.StaticMeshVertexBuffer;
    const auto& Positions=Lod.StaticVertexBuffers.PositionVertexBuffer;
    TArray<uint32> Rendered;
    Lod.MultiSizeIndexContainer.GetIndexBuffer(Rendered);
    if(!Count || !N || Rendered!=Indices || Rendered.Num()!=BeforeCut.Num() ||
        Positions.GetNumVertices()!=uint32(N) || Attributes.GetNumVertices()!=uint32(N))return false;
    TArray<int> Visits;
    Visits.Init(0,Vertices.Num());
    TBitArray<> Anchored(false,Count);
    int Used=0;
    for(int I=0;I<N;++I)
    {
        const auto& Slot=Fracture.Slots[I];
        const int Source=Slot.Source;
        const int Id=int(Slot.Plate);
        if(!Vertices.IsValidIndex(Source) || !Rig->PlateAnchors.IsValidIndex(Id))return false;
        if(!Visits[Source]++)++Used;
        Anchored[Id]=bool(Anchored[Id]) || Rig->PlateAnchors[Id]==Slot.Source;
        const auto& V=Vertices[Source];
        const auto& Surface=Rig->Surface.Vertices[Source];
        const auto Fields=Attributes.GetVertexUV(I,1);
        if(Positions.VertexPosition(I)!=Surface.Bind || Attributes.GetVertexUV(I,0)!=V.UV ||
           Fields.X!=Surface.Vital/255.f || Fields.Y!=Slot.Plate)return false;
        for(int J=0;J<4;++J)
        {
            if(Lod.SkinWeightVertexBuffer.GetBoneIndex(I,J)!=Surface.Joint[J] ||
               Lod.SkinWeightVertexBuffer.GetBoneWeight(I,J)!=uint16(Surface.Weight[J])*257)return false;
        }
    }
    if(Anchored.Contains(false))return false;
    for(const auto& Slot:Fracture.Slots)
        if(FMath::Frac(Slot.Plate)!=(Visits[Slot.Source]>1?.75f:.25f))return false;
    for(int I=0;I<Rendered.Num();++I)
    {
        const auto& Slot=Fracture.Slots[Rendered[I]];
        if(Slot.Source!=BeforeCut[I] || int(Slot.Plate)!=int(Fracture.Slots[Rendered[I-I%3]].Plate))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Night cut verified %s, %d triangles, %d plates, %d source, %d render"),
        *Rig->Id,Rendered.Num()/3,Count,Used,N);
    return true;
}
#endif

// The LOD has no UObject, scene or RHI resources until Build attaches
// it to a mesh. A discarded reader owns its unregistered buffers outright.
void ReefFiles::FBody::StageBuffers()
{
    check(!Buffers);
    Buffers=MakeUnique<FSkeletalMeshLODRenderData>(false);
    auto* Lod=Buffers.Get();
    const bool Cut=!Fracture.Slots.IsEmpty();
    const int N=Cut?Fracture.Slots.Num():Vertices.Num();
    auto& Section=Lod->RenderSections.AddDefaulted_GetRef();
    Section.NumVertices=N;
    Section.NumTriangles=Indices.Num()/3;
    Section.bCastShadow=true;
    Section.bVisibleInRayTracing=false;
    Section.bUnifiedBoneMap=true;
    Section.DuplicatedVerticesBuffer.Init(N,TMap<int32,TArray<int32>>());
    for(int32 i=0;i<Rig->Names.Num();++i)
    {
        Section.BoneMap.Add(i);
        Lod->RequiredBones.Add(i);
        Lod->ActiveBoneIndices.Add(i);
    }
    auto& Position=Lod->StaticVertexBuffers.PositionVertexBuffer;
    auto& Attrib=Lod->StaticVertexBuffers.StaticMeshVertexBuffer;
    Position.Init(N);
    Attrib.SetUseFullPrecisionUVs(true);
    Attrib.Init(N,2);
    TArray<FSkinWeightInfo> Weights;
    Weights.SetNumZeroed(N);
    for(int32 i=0;i<N;++i)
    {
        const int Source=Cut?int(Fracture.Slots[i].Source):i;
        const auto& V=Vertices[Source];
        const FVector3f Tangent(V.Tangent[0],V.Tangent[1],V.Tangent[2]);
        const FVector3f Bitangent=(V.Normal^Tangent)*V.Tangent[3];
        Position.VertexPosition(i)=V.Position;
        Attrib.SetVertexTangents(i,Tangent,Bitangent,V.Normal);
        Attrib.SetVertexUV(i,0,V.UV);
        Attrib.SetVertexUV(i,1,FVector2f(Rig->Surface.Vertices[Source].Vital/255.f,Cut?Fracture.Slots[i].Plate:0.f));
        for(int j=0;j<4;++j)
        {
            Weights[i].InfluenceBones[j]=V.Joints[j];
            Weights[i].InfluenceWeights[j]=uint16(V.Weights[j])*257;
        }
    }
    Lod->SkinWeightVertexBuffer.SetNeedsCPUAccess(true);
    Lod->SkinWeightVertexBuffer.SetMaxBoneInfluences(4);
    Lod->SkinWeightVertexBuffer.SetUse16BitBoneIndex(false);
    Lod->SkinWeightVertexBuffer.SetUse16BitBoneWeight(false);
    Lod->SkinWeightVertexBuffer=Weights;
    Lod->MultiSizeIndexContainer.RebuildIndexBuffer(N<=65535?2:4,Indices);
}

USkeletalMesh* ReefFiles::FBody::Build()
{
    check(IsInGameThread());
    UMaterialInterface* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Cast.M_Cast"));
    if(!Base)return nullptr;
    const double Started=FPlatformTime::Seconds();
    UTexture2D* Albedo=Diffuse.Upload(true);
    UTexture2D* Detail=Properties.Upload(false);
    if(!Albedo||!Detail)return nullptr;
    const double TexturesReady=FPlatformTime::Seconds();
    USkeletalMesh* Mesh=NewObject<USkeletalMesh>(GetTransientPackage(),NAME_None,RF_Transient);
    USkeleton* Skeleton=NewObject<USkeleton>(Mesh,NAME_None,RF_Transient);
    auto* Look=UMaterialInstanceDynamic::Create(Base,Mesh);
    Look->SetTextureParameterValue("Paint",Albedo);
    Look->SetTextureParameterValue("Surface",Detail);
    Mesh->SetSkeleton(Skeleton);
    Mesh->NeverStream=true;
    Mesh->SetHasVertexColors(false);
    FSkeletalMaterial& Slot=Mesh->GetMaterials().AddDefaulted_GetRef();
    Slot.MaterialInterface=Look;
    Slot.MaterialSlotName="Body";
    Slot.UVChannelData.bInitialized=true;
    Slot.UVChannelData.LocalUVDensities[0]=64;
    {
        FReferenceSkeletonModifier Edit(Mesh->GetRefSkeleton(),Skeleton);
        for(int32 i=0;i<Rig->Parents.Num();++i)
        {
            const int P=Rig->Parents[i];
            const FVector3f Offset=P<0?Rig->Rest[i]:Rig->Rest[i]-Rig->Rest[P];
            FMeshBoneInfo Info(Rig->Names[i],Rig->Names[i].ToString(),P);
            Edit.Add(Info,FTransform(FVector(Offset)));
        }
    }
    Skeleton->MergeAllBonesToBoneTree(Mesh);
    Mesh->CalculateInvRefMatrices();
    Mesh->SetImportedBounds(FBoxSphereBounds(FBox(FVector(-180,-205,-68),FVector(188,205,275))));
    const double SkeletonReady=FPlatformTime::Seconds();
    Mesh->AllocateResourceForRendering();
    auto* Render=Mesh->GetResourceForRendering();
    Render->NumInlinedLODs=1;
    Render->NumNonOptionalLODs=1;
    Render->CurrentFirstLODIdx=0;
    Render->PendingFirstLODIdx=0;
    Render->bSupportRayTracing=false;
    // A live fitting or an unprimed skin may have no staged copy.
    if(!Buffers)StageBuffers();
    auto* Lod=Buffers.Release();
    Lod->AddRef();
    Render->LODRenderData.Add(Lod);
    FSkeletalMeshLODInfo& LodInfo=Mesh->AddLODInfo();
    LodInfo.ScreenSize=1.f;
    LodInfo.LODHysteresis=.02f;
#if !UE_BUILD_SHIPPING
    if(!BeforeCut.IsEmpty() && !CheckCut(*Lod))
    {
        UE_LOG(LogTemp,Error,TEXT("Night cut mismatch in %s"),*Rig->Id);
        return nullptr;
    }
#endif
    Render->InitUnifiedBoneMapFromLODs();
    const double BuffersReady=FPlatformTime::Seconds();
    Mesh->InitResources();
    Rig->Skin=Mesh;
    UE_LOG(LogTemp,Display,TEXT("Night upload %s textures %.2f ms skeleton %.2f ms buffers %.2f ms init %.2f ms"),
        *Rig->Id,1000*(TexturesReady-Started),1000*(SkeletonReady-TexturesReady),
        1000*(BuffersReady-SkeletonReady),1000*(FPlatformTime::Seconds()-BuffersReady));
    return Mesh;
}

const TArray<FNightSample>& UWardrobe::Samples()
{
    // Additional original prompts which shipped with this build. Only
    // files baked into the game can grant a trial through this catalog.
    static const TArray<FNightSample> List=[]()
    {
        TArray<FNightSample> Out;
        TArray<FString> Lines;
        FString Root=FPaths::ProjectContentDir()/TEXT("Wardrobe");
        FFileHelper::LoadFileToStringArray(Lines,*(Root/TEXT("Samples.pnt")));
        for(auto& Line:Lines)
        {
            TArray<FString> Fields;
            Line.ParseIntoArray(Fields,TEXT("\t"),false);
            if(Fields.Num()!=4 || !IsKey(Fields[0]) || !Fields[0].StartsWith(TEXT("guest_")))continue;
            if(!IFileManager::Get().FileExists(*(Root/(Fields[0]+TEXT(".pns")))))continue;
            if(Out.ContainsByPredicate([&](const FNightSample& E){return E.Id==Fields[0];}))continue;
            Out.Add({Fields[0],Fields[1].Left(24),Fields[2].Left(27),Fields[3].Left(240)});
        }
        return Out;
    }();
    return List;
}

const TArray<FString>& UWardrobe::Starters()
{
    static const TArray<FString> List=[]()
    {
        TArray<FString> Out={TEXT("sol"),TEXT("sumi"),TEXT("dash"),TEXT("kiko"),TEXT("kite")};
        for(auto& Entry:Samples())Out.Add(Entry.Id);
        return Out;
    }();
    return List;
}

const TArray<FString>& UWardrobe::HouseSkins()
{
    static const TArray<FString> List=[]()
    {
        TArray<FString> Out=Starters();
        // Alternate meshes are available for a side-by-side lab review.
        // Their presence never selects a service or adds a trial to the game.
        for(const FString& Base:Starters())
            if(!Base.StartsWith(TEXT("guest_")))Out.Add(Base+TEXT("_meshy"));
        return Out;
    }();
    return List;
}

bool UWardrobe::HasPair(const FString& Id)
{
    return IsHouse(Id) && !Id.StartsWith(TEXT("guest_"));
}

bool UWardrobe::IsHouse(const FString& Id)
{
    return HouseSkins().Contains(Id);
}

bool UWardrobe::IsKey(const FString& Id)
{
    if(Id.IsEmpty() || Id.Len()>56)return false;
    for(TCHAR C:Id)
        if(!((C>='a'&&C<='z')||(C>='0'&&C<='9')||C=='_'))return false;
    return true;
}

FString UWardrobe::CustomRoot()
{
#if !UE_BUILD_SHIPPING
    FString Sandbox;
    if(FParse::Value(FCommandLine::Get(),TEXT("NightCache="),Sandbox) && IsKey(Sandbox))
        return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("QA"),Sandbox,TEXT("Skins"));
#endif
    return FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Skins"));
}

FString UWardrobe::PathFor(const FString& Id)
{
    if(!IsKey(Id))return FString();
    const FString Directory=IsHouse(Id)?FPaths::Combine(FPaths::ProjectContentDir(),TEXT("Wardrobe")):CustomRoot();
    return FPaths::Combine(Directory,Id+TEXT(".pns"));
}

bool UWardrobe::CheckPackage(const FString& Id, const TArray<uint8>& Data)
{
    ReefFiles::FBody Body;
    return Body.Parse(Data,Id) && ReefFiles::FBody::FTexture::Read(Body.Paint) && ReefFiles::FBody::FTexture::Read(Body.Channels);
}

FRotator UWardrobe::CellRotation(int Family,int Model,double Lift)
{
    static constexpr double Tilt[]={-5.,-10.,-7.5,13.,-4.};
    const double Turn=FMath::SmoothStep(.24,.88,Lift);
    const double Lean=Tilt[Family]*Turn*(Model==1?1.18:.93);
    return FRotator(Lean,Turn*(Family==NightRules::Shotgun?-8.:3.),0);
}

// Immutable part geometry is shared between worlds and the background
// skin loader. No objects or materials are created on the loader thread.
static void ReadParts(TArray<FPropGeometry>& Arsenal,int Model)
{
    TArray<uint8> Raw;
    static constexpr const TCHAR* Names[]={TEXT("Wardrobe/Arsenal.pnw"),TEXT("Wardrobe/ArsenalB.pnw"),TEXT("Wardrobe/ArsenalC.pnw")};
    static_assert(UE_ARRAY_COUNT(Names)==NightRules::Variants);
    if(!FFileHelper::LoadFileToArray(Raw,*(FPaths::ProjectContentDir()/Names[Model])))return;
    ReefFiles::FReader In(Raw);
    if(In.Left()<4)return;
    const uint8* Header=In.Take(4);
    const bool Moving=!FMemory::Memcmp(Header,"PNW3",4);
    if(!Moving && FMemory::Memcmp(Header,"PNW2",4))return;
    TArray<FPropGeometry> Props;
    for(int k=0;k<(Moving?21:6);++k)
    {
        auto& Prop=Props.AddDefaulted_GetRef();
        int N=In.Int(),I=In.Int();
        if(N<3||N>100000||I%3||I<3||I>300000)return;
        Prop.Muzzle=FVector(In.Point());
        for(int j=0;j<N;++j)
        {
            const FVector P(In.Point());
            Prop.Positions.Add(P);
            Prop.Plane.Add(FVector2D(P.X,P.Y));
            Prop.Height.Add(FVector2D(P.Z,0.));
            Prop.Normals.Add(FVector(In.Point()));
            FVector3f RGB=In.Point();
            const float Rough=In.Real(),Metal=In.Real(),Lux=In.Real();
            FLinearColor Color=FLinearColor::FromSRGBColor(FColor(uint8(RGB.X),uint8(RGB.Y),uint8(RGB.Z)));
            Color.A=Lux*.25f;
            Prop.Colors.Add(Color);
            Prop.Surface.Add(FVector2D(Rough,Metal));
        }
        for(int j=0;j<I;++j)
        {
            int Index=In.Int();
            if(Index<0 || Index>=N)return;
            Prop.Triangles.Add(Index);
        }
        int32 Count=In.Int();
        if(Count<4 || Count>N)return;
        for(int32 Pt=0;Pt<Count;++Pt)Prop.Hull.Add(In.Point());
    }
    if(In.Good && In.Left()==0)Arsenal=MoveTemp(Props);
}

namespace ReefFiles
{
    static FCriticalSection PartsGuard;
    static TArray<FPropGeometry> Parts[NightRules::Variants];
    static TConstArrayView<FPropGeometry> ReadArsenal(int Model=0)
    {
        FScopeLock Lock(&PartsGuard);
        Model=FMath::Clamp(Model,0,NightRules::Variants-1);
        if(Parts[Model].IsEmpty())ReadParts(Parts[Model],Model);
        return Parts[Model];
    }
}

bool ReefFiles::FBody::Prepare(const FString& Id,bool Render,const FString& Package)
{
    TArray<uint8> Data;
    auto& Body=*this;
    const bool Import=!Package.IsEmpty();
    const FString Destination=UWardrobe::PathFor(Id);
    if(!FFileHelper::LoadFileToArray(Data,Import?*Package:*Destination) || !Parse(Data,Id))return false;
    // Existing signed releases keep their original compressed bytes and
    // damage profiles. New user-made packages carry MAL2 inside the skin.
    if(Rig->Swing.Takes.IsEmpty())
    {
        TArray<uint8> Motion;
        const FString Supplement=FPaths::ProjectContentDir()/TEXT("Wardrobe/Swing")/(Id+TEXT(".pnm"));
        if(IFileManager::Get().FileExists(*Supplement))
        {
            if(!FFileHelper::LoadFileToArray(Motion,*Supplement))return false;
            FReader In(Motion);
            if(!ReadSwing(In) || In.Left()!=0)
            {
                UE_LOG(LogTemp,Warning,TEXT("Rejected hammer motion on %s"),*Id);
                return false;
            }
        }
    }
    // Old releases filmed the hammer before the fitted hands were assembled.
    // Their corrections are bound to the exact original package, including the
    // weights. A new player skin carries the finished take in its own bundle.
    if(!Import && Rig->IsHuman() && UWardrobe::IsHouse(Id))
    {
        FString Path=FPaths::ProjectContentDir()/TEXT("Wardrobe/Hands")/(Id+TEXT(".pnh"));
#if !UE_BUILD_SHIPPING
        FString Study;
        if(FParse::Value(FCommandLine::Get(),TEXT("NightCache="),Study) && UWardrobe::IsKey(Study))
        {
            const FString Trial=FPaths::ProjectSavedDir()/TEXT("QA")/Study/TEXT("Hands")/(Id+TEXT(".pnh"));
            if(IFileManager::Get().FileExists(*Trial))Path=Trial;
        }
#endif
        if(IFileManager::Get().FileExists(*Path))
        {
            TArray<uint8> Motion;
            if(!FFileHelper::LoadFileToArray(Motion,*Path) || Motion.Num()<36 ||
                FMemory::Memcmp(Motion.GetData(),"GRP1",4))return false;
            const auto Stamp=FBlake3::HashBuffer(Data.GetData(),Data.Num());
            if(!FMemory::Memcmp(Motion.GetData()+4,Stamp.GetBytes(),32))
            {
                FReader In(Motion);
                In.Take(36);
                if(!ReadSwing(In) || In.Left()!=0)return false;
                UE_LOG(LogTemp,Verbose,TEXT("Seated both hammer grips on %s"),*Id);
            }
        }
    }
    // Older cast samples predate locomotion capture. Bind each supplement
    // to its own skin bytes. User imports carry MOV1 inside the skin.
    if(!Import && Rig->SkidTake.Frames.IsEmpty() && UWardrobe::IsHouse(Id))
    {
        const FString Path=FPaths::ProjectContentDir()/TEXT("Wardrobe/Travel")/(Id+TEXT(".pnv"));
        if(IFileManager::Get().FileExists(*Path))
        {
            TArray<uint8> Motion;
            if(!FFileHelper::LoadFileToArray(Motion,*Path) || Motion.Num()<36 || Motion.Num()>1<<20 ||
               FMemory::Memcmp(Motion.GetData(),"DRV1",4))return false;
            const auto Stamp=FBlake3::HashBuffer(Data.GetData(),Data.Num());
            if(!FMemory::Memcmp(Motion.GetData()+4,Stamp.GetBytes(),32))
            {
                FReader In(Motion);
                In.Take(36);
                if(!ReadTravel(In) || In.Left()!=0)return false;
            }
        }
    }
    if(Import && (Rig->Tracks.Num()<51 || (!Render && (!FTexture::Read(Paint) || !FTexture::Read(Channels)))))return false;
    {
        const bool Known=FNightBalance::Precomputed(Id,Data,Body.Rig->Balance);
        Body.BindSurface();
        Body.Rig->Belly.Bind(*Body.Rig);
        Body.Rig->SwingHull.Bind(*Body.Rig);
        Body.Rig->Riser.Bind(*Body.Rig);
        Body.Rig->WingRest.Bind(*Body.Rig);
        const auto Arsenal=ReadArsenal();
        // The baked pose is shared by all three models. Give the side
        // mount room for the widest moving magazine before a skin spawns.
        TConstArrayView<FPropGeometry> Alternates[NightRules::Variants];
        if(Render || Body.Rig->IsHound())
            for(int Model=1;Model<NightRules::Variants;++Model)Alternates[Model]=ReadArsenal(Model);
        if(Arsenal.Num()>=6)
        {
            auto& Harness=Body.Rig->Harness;
            Harness.Bind(*Body.Rig);
            Body.Rig->Stock.Bind(*Body.Rig);
            for(int K=0;K<5;++K)
            {
                Body.Rig->Equipment[K]=Arsenal[K].Hull;
                if(Harness.Base<0)continue;
                auto& Points=Harness.Carrier[K];
                Points=Arsenal[K].Hull;
                // The case and slide extremes share the same local frame.
                if(Arsenal.Num()>=21)
                {
                    for(int Index:{11+K,16+K})
                    {
                        const auto& Part=Arsenal[Index];
                        for(auto V:Part.Hull)Points.Add(V+FVector3f(Part.Muzzle));
                    }
                }
                if(Body.Rig->IsHound() && Arsenal.Num()>=21)
                {
                    for(int Model=1;Model<NightRules::Variants;++Model)
                    {
                        const auto& Kit=Alternates[Model];
                        if(!Kit.IsValidIndex(11+K))continue;
                        const auto& Part=Kit[11+K];
                        // The narrow straight magazines fit the existing support
                        // points. Keep wide, round magazines on their own rail.
                        if(!Part.Hull.ContainsByPredicate([](FVector3f V){return FMath::Abs(V.Y)>4.f;}))continue;
                        auto& Drum=Harness.Drums[K].AddDefaulted_GetRef();
                        Drum.Model=Model;
                        Drum.Hull=Part.Hull;
                        Drum.Rail=FVector3f(Arsenal[11+K].Muzzle);
                    }
                }
            }
            if(Body.Rig->IsRay())Harness.FitTracks(*Body.Rig);
        }
        Body.Rig->Framing.Bind(*Body.Rig);
        Body.Rig->Victory.Bind(*Body.Rig);
        Body.Rig->Seat.Fit(*Body.Rig);
        if(!Known)Body.Rig->Balance=FNightBalance::Measure(*Body.Rig);
        const auto& B=Body.Rig->Balance;
#if !UE_BUILD_SHIPPING
        if(!Rig->SkidTake.Frames.IsEmpty())
            UE_LOG(LogTemp,Display,TEXT("Night travel restored %s %d %d %d"),*Id,
                Rig->SkidTake.Frames.Num(),Rig->ClimbTake.Frames.Num(),Rig->SteerTake.Frames.Num());
#endif
        UE_LOG(LogTemp,Display,TEXT("Shot profile %s body %.2f critical %.2f cm2. x%.4f x%.4f"),
            *Id,B.BodyArea,B.HeadArea,B.Body,B.Critical);
    }
    if(Render && (!Diffuse.Decode(Paint,true) || !Properties.Decode(Channels,false)))return false;
#if !UE_BUILD_SHIPPING
    if(Render && FParse::Param(FCommandLine::Get(),TEXT("NightAuditFracture")))BeforeCut=Indices;
#endif
    if(Render)
    {
        Fracture.Cut(*Rig,Indices);
#if !UE_BUILD_SHIPPING
        if(!FParse::Param(FCommandLine::Get(),TEXT("NightSerialBuffers")))
#endif
        {
            StageBuffers();
#if !UE_BUILD_SHIPPING
            if(BeforeCut.IsEmpty())
#endif
            {
                Vertices.Empty();
                Indices.Empty();
                Fracture.Slots.Empty();
            }
        }
    }
    if(Import)
    {
        auto& Files=IFileManager::Get();
        const auto Temporary=Destination+TEXT(".incoming");
        if(!Files.MakeDirectory(*FPaths::GetPath(Destination),true) ||
           !FFileHelper::SaveArrayToFile(Data,*Temporary) || !Files.Move(*Destination,*Temporary,true,true))
        {
            Files.Delete(*Temporary);
            return false;
        }
    }
    Bytes.Empty();
    Paint={};
    Channels={};
    return true;
}

struct FNightPreparation
{
    using FTask=TFuture<TSharedPtr<ReefFiles::FBody>>;
    // A skin decode can occupy a worker for hundreds of milliseconds.
    // Keep both CPU readers off the queue used by scene updates and
    // physics. A small machine only needs one reader. The resources
    // themselves still enter the game one per frame on the main thread.
    TUniquePtr<FQueuedThreadPool> Readers;
    FNightPreparation()
    {
        if(!FPlatformProcess::SupportsMultithreading())return;
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightSharedReaders")))return;
#endif
        const int Count=FPlatformMisc::NumberOfCores()>=6?2:1;
        Readers.Reset(FQueuedThreadPool::Allocate());
        if(Readers && !Readers->Create(Count,2*1024*1024,TPri_BelowNormal,TEXT("NightReader")))
            Readers.Reset();
    }
    template<class FRead> FTask Read(FRead&& Work)
    {
        if(Readers)return AsyncPool(*Readers,Forward<FRead>(Work));
        return Async(EAsyncExecution::ThreadPool,Forward<FRead>(Work));
    }
    TMap<FString,FTask> Tasks;
    TSet<FString> Failed;
};

void UWardrobe::RefreshCustom(const FString& Id)
{
    if(IsHouse(Id) || !IsKey(Id))return;
    if(Pending)
    {
        Pending->Failed.Remove(Id);
        Pending->Tasks.Remove(Id);
    }
    Rigs.Remove(Id);
    Skins.Remove(Id);
}

bool UWardrobe::Rejected(const FString& Id) const
{
    return Pending && Pending->Failed.Contains(Id);
}

// A Sabin delivery may finish in the middle of a firefight. Run the reader,
// area sampling, surface checks and image mip generation on a worker. Match
// enrollment has no access to the skin until the entire file is committed.
TSharedPtr<FNightRig> UWardrobe::Receive(const FString& Id,const FString& Package,bool& Waiting)
{
    Waiting=false;
    if(!IsKey(Id) || IsHouse(Id) || Package.IsEmpty())return {};
    if(auto* Item=Rigs.Find(Id))return *Item;
    if(!Pending)Pending=MakeShared<FNightPreparation>();
    if(Rejected(Id))return {};
    auto& Tasks=Pending->Tasks;
    if(auto* Task=Tasks.Find(Id))
    {
        if(Task->IsReady())return Load(Id);
    }
    else
    {
        const auto Size=IFileManager::Get().FileSize(*Package);
        if(Size<=0 || Size>44*1024*1024)return {};
        ReefFiles::Images();
        const bool Render=FApp::CanEverRender();
        Tasks.Add(Id,Pending->Read([Id,Render,Package]()
        {
            auto Item=MakeShared<ReefFiles::FBody>();
            const bool Valid=Item->Prepare(Id,Render,Package);
            return Valid?TSharedPtr<ReefFiles::FBody>(Item):TSharedPtr<ReefFiles::FBody>();
        }));
    }
    Waiting=true;
    return {};
}

int UWardrobe::Prime(const TArray<FString>& Ids)
{
    // Only plain data crosses this boundary. UObject allocation and the
    // render-resource handoff run on the game thread, one skin per tick.
    if(!Pending)Pending=MakeShared<FNightPreparation>();
    auto& Tasks=Pending->Tasks;
    FString Ready;
    for(const auto& Pair:Tasks)if(Pair.Value.IsReady()){Ready=Pair.Key;break;}
    if(!Ready.IsEmpty() && !Load(Ready))Pending->Failed.Add(Ready);
    const bool Render=FApp::CanEverRender();
    if(Render)ReefFiles::Images();
    int Count=0;
    for(const FString& Id:Ids)
    {
        if(Rigs.Contains(Id)){++Count;continue;}
        if(Tasks.Num()>=2 || Tasks.Contains(Id) || Pending->Failed.Contains(Id) || !IsKey(Id))continue;
        if(!IsHouse(Id) && !IFileManager::Get().FileExists(*PathFor(Id)))continue;
        Tasks.Add(Id,Pending->Read([Id,Render]()
        {
            TSharedPtr<ReefFiles::FBody> Item=MakeShared<ReefFiles::FBody>();
            if(!Item->Prepare(Id,Render))Item.Reset();
            return Item;
        }));
    }
    return Count;
}

TSharedPtr<FNightRig> UWardrobe::Load(const FString& Id)
{
    if(auto* Item=Rigs.Find(Id))
    {
        if(Arsenal.IsEmpty())LoadArsenal();
        return *Item;
    }
    if(!IsKey(Id))return {};
    const double Begin=FPlatformTime::Seconds();
    TSharedPtr<ReefFiles::FBody> Instance;
    const bool Staged=Pending && Pending->Tasks.Contains(Id);
    if(Staged)
    {
        Instance=Pending->Tasks.FindChecked(Id).Get();
        Pending->Tasks.Remove(Id);
    }
    else
    {
        Instance=MakeShared<ReefFiles::FBody>();
        if(!Instance->Prepare(Id,FApp::CanEverRender()))Instance.Reset();
    }
    if(!Instance)
    {
        UE_LOG(LogTemp,Warning,TEXT("Wardrobe rejected %s"),*Id);
        return {};
    }
    auto& Body=*Instance;
    if(FApp::CanEverRender())
    {
        USkeletalMesh* Skin=Body.Build();
        if(!Skin)return {};
        Skins.Add(Id,Skin);
    }
    // Joining players can inspect a moving skin in the Motion Lab locally.
    // Match hits are still resolved exclusively by the authority.
    LoadArsenal();
    Rigs.Add(Id,Body.Rig);
    if(Staged)UE_LOG(LogTemp,Display,TEXT("Night prepared skin %s in %.2f ms on game thread"),*Id,1000*(FPlatformTime::Seconds()-Begin));
    UE_LOG(LogTemp,Display,TEXT("Dressed %s with %d bones, %d tracks in %.1f ms"),*Id,Body.Rig->Names.Num(),Body.Rig->Tracks.Num(),1000*(FPlatformTime::Seconds()-Begin));
    return Body.Rig;
}

void UWardrobe::LoadArsenal()
{
    if(Arsenal.Num()>=6)return;
    if(Coats.IsEmpty() && FApp::CanEverRender() && GetWorld()->GetNetMode()!=NM_DedicatedServer)
    {
        // Start preparing shader resources in the locker. The first change of
        // equipment and the first region overlay should be immediate.
        for(const TCHAR* Path:{TEXT("/Game/Reef/M_Enamel.M_Enamel"),TEXT("/Game/Reef/M_Exchange.M_Exchange"),
                              TEXT("/Game/Reef/M_Zones.M_Zones"),TEXT("/Game/Reef/M_Ward.M_Ward"),
                              TEXT("/Game/Reef/M_Fracture.M_Fracture")})
            if(auto* Style=LoadObject<UMaterialInterface>(nullptr,Path))Coats.Add(Style);
        // Immutable, shared between held props, articulated moving parts
        // and loot. No character can recolour another's copy of a gun.
        auto* Common=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Enamel.M_Enamel"));
        auto* Style=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Regalia.M_Regalia"));
        Finishes.Add(Common);
        for(int I=1;I<=NightRules::MaxTier && Style;++I)
        {
            auto* Coat=UMaterialInstanceDynamic::Create(Style,this);
            Coat->SetScalarParameterValue(TEXT("Rank"),I);
            Finishes.Add(Coat);
        }
    }
    Arsenal=ReefFiles::ReadArsenal();
}
UMaterialInterface* UWardrobe::FinishFor(int Tier)
{
    return Finishes.IsValidIndex(Tier)?Finishes[Tier].Get():(Finishes.IsEmpty()?nullptr:Finishes[0].Get());
}
void UWardrobe::DressProp(UProceduralMeshComponent* Component,int Index,int Tier,int Model)
{
    LoadArsenal();
    if(!Arsenal.IsValidIndex(Index))return;
    const auto Shapes=Model>0?ReefFiles::ReadArsenal(Model):Arsenal;
    const FPropGeometry& G=Shapes.IsValidIndex(Index)?Shapes[Index]:Arsenal[Index];
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetGenerateOverlapEvents(false);
    Component->CreateMeshSection_LinearColor(0,G.Positions,G.Triangles,G.Normals,G.Surface,G.Plane,G.Height,{},G.Colors,{},false,false);
    Component->SetMaterial(0,FinishFor(Tier));
    NightFiligree::Fit(*Component,Index,Tier,Muzzle(Index>=6?(Index-6)%5:Index));
}
FVector UWardrobe::Muzzle(int Index) const
{
    return Arsenal.IsValidIndex(Index)?Arsenal[Index].Muzzle:FVector(35,0,9);
}

void UWardrobe::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    auto* Transit=UNightTransit::For(GetWorld());
    if(!Transit || Transit->Skins.IsEmpty())return;
    Skins=MoveTemp(Transit->Skins);
    Rigs=MoveTemp(Transit->Rigs);
    UE_LOG(LogTemp,Display,TEXT("Night travel reused %d built-in skins"),Skins.Num());
}

void UWardrobe::Deinitialize()
{
    if(Ensemble)FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);
    Ensemble.Reset();
    if(Pending)for(auto& Task:Pending->Tasks)Task.Value.Wait();
    Pending.Reset();
    if(auto* Transit=UNightTransit::For(GetWorld()))
    {
        Transit->Rigs.Reset();
        Transit->Skins.Reset();
        // New packs may arrive at any time under an existing player key.
        // Keep only the fixed starter roster shipped with this build.
        for(const FString& Key:Starters())
        {
            auto* Skin=Skins.Find(Key);
            auto* Rig=Rigs.Find(Key);
            if(!Skin || !IsValid(Skin->Get()) || !Rig || !*Rig || (*Rig)->Skin.Get()!=Skin->Get())continue;
            Transit->Skins.Add(Key,*Skin);
            Transit->Rigs.Add(Key,*Rig);
        }
    }
    Skins.Reset();
    Rigs.Reset();
    Arsenal=TConstArrayView<FPropGeometry>();
    Coats.Reset();
    Finishes.Reset();
    Super::Deinitialize();
}

void UNightForge::LoadFitting()
{
    AttemptedStamp=SampleStamp;
    if(SampleId.Len()!=33 || !SampleId.StartsWith(TEXT("p")) || !UWardrobe::IsKey(SampleId))return;
    ReefFiles::Images();
    TWeakObjectPtr<UNightForge> Owner(this);
    auto File=SampleFile,Ticket=SampleStamp,Id=SampleId;
    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask,[File,Ticket,Id,Owner]()
    {
        const int64 Size=IFileManager::Get().FileSize(*File);
        FString Version;
        TArray<uint8> Data;
        TSharedPtr<ReefFiles::FBody> Body=MakeShared<ReefFiles::FBody>();
        const bool Ok=Size>=64 && Size<=36*1024*1024 &&
            FFileHelper::LoadFileToArray(Data,*File) &&
            FFileHelper::LoadFileToString(Version,*FPaths::ChangeExtension(File,TEXT("version"))) && Version==Ticket &&
            Body->Parse(Data,Id,true) && Body->Diffuse.Decode(Body->Paint,true) && Body->Properties.Decode(Body->Channels,false);
        if(!Ok)return;
        FBox Bounds(ForceInit);
        Body->BindSurface(true);
        for(const auto& V:Body->Vertices)Bounds+=FVector(V.Position);
        AsyncTask(ENamedThreads::GameThread,[Ticket,Id,Owner,Body,Bounds]()
        {
            UNightForge* J=Owner.Get();
            if(!J || !J->Busy() || Ticket!=J->SampleStamp || Id!=J->SampleId)return;
            // Never attach a preview to a world cache or a player's inventory.
            auto* Mesh=Body->Build();
            if(!Mesh)return;
            J->Envelope=Bounds;
            J->SampleMesh=Mesh;
            J->SampleRig=Body->Rig;
            J->ResetView();
            UE_LOG(LogTemp,Display,TEXT("Night 3D fitting %s with %d bones"),*Id,Body->Rig->Names.Num());
        });
    });
}
