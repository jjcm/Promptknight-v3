#include "NightFracture.h"
#include "NightBurst.h"
#include "Performer.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    struct FJoin
    {
        int Cell,Next;
    };

    // Seed a small jittered lattice in the character's bind pose.
    // The lattice is temporary. Only a pivot and a phase go to the GPU.
    struct FCells
    {
        TArray<FVector3f> Pivots;
        FVector3f Base;
        float Scale;
        int Row,Plane;
        explicit FCells(const FBox3f& Box,uint32 Salt)
        {
            const FVector3f Size=Box.GetSize();
            const float Width=FMath::Max(8.25f,Size.GetMax()*.078f);
            Scale=1.f/Width;
            Base=Box.Min-FVector3f(Width*.52f);
            Row=FMath::CeilToInt(Size.X*Scale)+3;
            Plane=Row*(FMath::CeilToInt(Size.Y*Scale)+3);
            const int Count=FMath::CeilToInt(Size.Z*Scale)+3;
            FRandomStream Stream(Salt);
            Pivots.Reserve(Count*Plane);
            auto Jitter=[&](){return Stream.FRandRange(-.34f,.34f);};
            for(int Z=0;Z<Count;++Z)
                for(int Y=0;Y<Plane/Row;++Y)
                    for(int X=0;X<Row;++X)
                    {
                        const float DX=Jitter(),DY=Jitter(),DZ=Jitter();
                        const FVector3f P=Base+FVector3f(X+DX,Y+DY,Z+DZ)*Width;
                        Pivots.Add(P);
                    }
        }
        int Nearest(const FVector3f& At) const
        {
            const FVector3f Local=(At-Base)*Scale;
            int Index=int(Local.X)+Row*int(Local.Y)+Plane*int(Local.Z);
            int Best=Index;
            float Score=MAX_flt;
            for(int K=0;K<8;++K)
            {
                const int I=Index+(K&1)+(K&2?Row:0)+(K&4?Plane:0);
                const FVector3f D=At-Pivots[I];
                const float R=D.SizeSquared();
                if(R<Score){Best=I;Score=R;}
            }
            return Best;
        }
    };

    FLinearColor Pack(const FVector& V){return FLinearColor(V.X,V.Y,V.Z,1.f);}
    void AlignPose(UMaterialInstanceDynamic& Look,const FTransform& Basis,FVector Core,FVector Strike)
    {
        Look.SetVectorParameterValue(TEXT("Centre"),Pack(Core));
        Look.SetVectorParameterValue(TEXT("Strike"),Pack(Strike-Core));
        Look.SetVectorParameterValue(TEXT("Forward"),Pack(Basis.GetScaledAxis(EAxis::X)));
        Look.SetVectorParameterValue(TEXT("Right"),Pack(Basis.GetScaledAxis(EAxis::Y)));
        Look.SetVectorParameterValue(TEXT("Up"),Pack(Basis.GetScaledAxis(EAxis::Z)));
    }
}

void FNightBurst::Prime(UPerformer& Body)
{
    if(Primed || !Body.Skin || !Body.Rig || !Body.Rig->Skin.IsValid() || !Body.GetWorld()->IsGameWorld())return;
    // On Metal, requesting these shader pipelines alone may leave the first
    // actual draw on the fallback material. Warm both variants on a subpixel
    // copy inside the first model, with neither collision nor shadows.
    Primed=true;
    for(const TCHAR* Name:{TEXT("/Game/Reef/M_Fracture.M_Fracture"),TEXT("/Game/Reef/M_Zones.M_Zones")})
    {
        auto* Material=LoadObject<UMaterialInterface>(nullptr,Name);
        if(!Material)continue;
        auto* Preview=NewObject<UPoseableMeshComponent>(Body.GetOwner(),NAME_None,RF_Transient);
        Preview->SetupAttachment(&Body);
        Preview->SetRelativeLocation(FVector(0,0,Body.Rig->Dimensions.Z*.5));
        Preview->SetRelativeScale3D(FVector(.0005));
        Preview->SetBoundsScale(2500.f);
        Preview->SetCanEverAffectNavigation(false);
        Preview->SetGenerateOverlapEvents(false);
        Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Preview->SetCastShadow(false);
        Preview->SetReceivesDecals(false);
        Preview->SetSkinnedAssetAndUpdate(Body.Rig->Skin.Get());
        Preview->SetMaterial(0,Material);
        Preview->RegisterComponent();
        FTimerHandle Cleanup;
        Body.GetWorld()->GetTimerManager().SetTimer(Cleanup,FTimerDelegate::CreateWeakLambda(Preview,
            [Preview](){Preview->DestroyComponent();}),1.15f,false);
    }
}

void FNightFractureLayout::Cut(FNightRig& Rig,TArray<uint32>& Indices)
{
    // Run once per renderable rig, normally on the asset worker. Original
    // collision, hit areas, skin bytes and binding vertices stay untouched.
    const auto& V=Rig.Surface.Vertices;
    if(V.IsEmpty() || Indices.IsEmpty())return;
    FBox3f Box(ForceInit);
    for(const auto& P:V)Box+=P.Bind;
    FCells Cells(Box,GetTypeHash(Rig.Id));
    TArray<int> Heads,Ids;
    Heads.Init(INDEX_NONE,V.Num());
    Ids.Init(INDEX_NONE,Cells.Pivots.Num());
    TArray<float> Distance;
    TArray<FJoin> Links;
    Slots.Reserve(V.Num()+V.Num()/4);
    Links.Reserve(Slots.Max());
    Rig.PlateAnchors.Reset();
    for(int I=0;I<Indices.Num();I+=3)
    {
        uint32* Tri=Indices.GetData()+I;
        const int P=Cells.Nearest((V[Tri[0]].Bind+V[Tri[1]].Bind+V[Tri[2]].Bind)/3.f);
        int& Id=Ids[P];
        if(Id==INDEX_NONE)
        {
            Id=Rig.PlateAnchors.Add(Tri[0]);
            Distance.Add(MAX_flt);
        }
        for(int J=0;J<3;++J)
        {
            const uint32 Source=Tri[J];
            const float D=(V[Source].Bind-Cells.Pivots[P]).SizeSquared();
            if(D<Distance[Id]){Distance[Id]=D;Rig.PlateAnchors[Id]=Source;}
            int K=Heads[Source];
            while(K!=INDEX_NONE && Links[K].Cell!=Id)K=Links[K].Next;
            if(K==INDEX_NONE)
            {
                K=Links.Add({Id,Heads[Source]});
                Heads[Source]=K;
                Slots.Add({Source,float(Id)+.25f});
            }
            Tri[J]=K;
        }
    }
    // Integer portion identifies the plate, fractional portion encodes its
    // boundary. UV1.x remains available for the Motion Lab's hit zones.
    for(auto& Slot:Slots)
        if(Links[Heads[Slot.Source]].Next!=INDEX_NONE)Slot.Plate+=.5f;
}

UMaterialInstanceDynamic* FNightBurst::Freeze(UPerformer& Body,UPoseableMeshComponent* Figure,
                                               FVector Core,FVector Carry,FVector Strike)
{
    const auto& Rig=*Body.Rig;
    const auto& SkinMesh=Rig.Surface;
    auto* Skin=Rig.Skin.Get();
    if(!Body.Skin || !Skin || Rig.PlateAnchors.IsEmpty())return nullptr;
    UMaterialInterface* Original=Skin->GetMaterials().IsEmpty()?nullptr:Skin->GetMaterials()[0].MaterialInterface.Get();
    UTexture* Paint=nullptr;
    if(!Original || !Original->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Paint")),Paint) || !Paint)return nullptr;
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Fracture.M_Fracture"));
    if(!Material)return nullptr;
    const double Started=FPlatformTime::Seconds();
    // One sample per rigid plate instead of rebuilding the whole posed mesh.
    // Using the final contact and the nearest skinned vertex for each pivot
    // lets a bent knee or curled tentacle break from where it actually was.
    const FTransform& Basis=Body.GetComponentTransform();
    const FVector Local=Basis.InverseTransformPosition(Core);
    const FVector3f Contact(Strike-Core);
    constexpr int Width=64;
    const int Count=Rig.PlateAnchors.Num();
    const int Height=FMath::DivideAndRoundUp(Count,Width);
    auto* Map=UTexture2D::CreateTransient(Width,Height,PF_A32B32G32R32F);
    if(!Map)return nullptr;
    Map->Filter=TF_Nearest;
    Map->SRGB=false;
    Map->NeverStream=true;
    Map->AddressX=Map->AddressY=TA_Clamp;
    FRandomStream Noise(GetTypeHash(Rig.Id)+Count);
    float SpanSq=1.f;
    auto& Storage=Map->GetPlatformData()->Mips[0].BulkData;
    auto* Data=static_cast<FVector4f*>(Storage.Lock(LOCK_READ_WRITE));
    for(int I=0;I<Count;++I)
    {
        const FVector3f At(Body.SurfacePose.Vertex(Rig.PlateAnchors[I],SkinMesh,Rig.Rest)-Local);
        Data[I]=FVector4f(At,Noise.FRandRange(.001f,.999f));
        SpanSq=FMath::Max(SpanSq,(FVector3f(Basis.TransformVector(FVector(At)))-Contact).SizeSquared());
    }
    for(int I=Count;I<Height*Width;++I)Data[I]=Data[Count-1];
    Storage.Unlock();
    Map->UpdateResource();
    const double Posed=FPlatformTime::Seconds();
    Figure->SetWorldTransform(Body.Skin->GetComponentTransform());
    Figure->SetCanEverAffectNavigation(false);
    Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Figure->SetGenerateOverlapEvents(false);
    Figure->SetCastShadow(false);
    Figure->SetReceivesDecals(false);
    Figure->SetBoundsScale(2.f);
    Figure->SetSkinnedAssetAndUpdate(Skin);
    auto* Look=UMaterialInstanceDynamic::Create(Material,Figure);
    Look->SetTextureParameterValue(TEXT("Paint"),Paint);
    Look->SetTextureParameterValue(TEXT("Pivots"),Map);
    AlignPose(*Look,Basis,Core,Strike);
    Look->SetVectorParameterValue(TEXT("Carry"),Pack(Carry));
    Look->SetScalarParameterValue(TEXT("InverseSpan"),FMath::InvSqrt(SpanSq));
    Look->SetScalarParameterValue(TEXT("Rows"),Height);
    Look->SetScalarParameterValue(TEXT("Age"),0.f);
    Look->SetScalarParameterValue(TEXT("PreviousAge"),0.f);
    Figure->SetMaterial(0,Look);
    if(!Figure->IsRegistered())Figure->RegisterComponent();
    Figure->BoneSpaceTransforms=Body.Skin->BoneSpaceTransforms;
    Figure->RefreshBoneTransforms();
    Figure->SetComponentTickEnabled(false);
    UE_LOG(LogTemp,Display,TEXT("Night fracture %s, %d triangles, %d plates, %.2f ms pose %.2f ms submit"),
        *Rig.Id,SkinMesh.Indices.Num()/3,Count,(Posed-Started)*1000.,(FPlatformTime::Seconds()-Posed)*1000.);
    return Look;
}

bool FNightBurst::Fracture(UPerformer& Body,FVector Core,FVector Carry,FVector Strike)
{
    if(Figures.Num()>=8)return false;
    auto* Scene=Body.GetWorld()->SpawnActor<AActor>();
    if(!Scene)return false;
    auto* Figure=NewObject<UPoseableMeshComponent>(Scene,NAME_None,RF_Transient);
    Scene->SetRootComponent(Figure);
    auto* Look=Freeze(Body,Figure,Core,Carry,Strike);
    if(!Look){Scene->Destroy();return false;}
    Scene->SetLifeSpan(1.8f);
    Figures.Add({Scene,Look,0.f});
    return true;
}

bool FNightBurst::Rehearse(UPerformer& Body,UPoseableMeshComponent* Figure,float Age)
{
    // Reuse the same skinned buffers and material when paused, orbiting,
    // stepping backwards, or playing another loop on the same stand.
    if(!Body.PrepareSurface() || !Body.Skin)return false;
    const auto& Basis=Body.GetComponentTransform();
    const FVector Core=Body.CenterMass();
    const FVector Strike=Core+Basis.TransformVector(FVector(20.,-4.,13.));
    UMaterialInstanceDynamic* Look=nullptr;
    if(Figure->GetSkinnedAsset()==Body.Rig->Skin.Get())
    {
        Look=Cast<UMaterialInstanceDynamic>(Figure->GetMaterial(0));
        if(Look)
        {
            Figure->SetWorldTransform(Body.Skin->GetComponentTransform());
            AlignPose(*Look,Basis,Core,Strike);
        }
    }
    if(!Look)Look=Freeze(Body,Figure,Core,FVector::ZeroVector,Strike);
    if(!Look)return false;
    const float Last=Look->K2_GetScalarParameterValue(TEXT("Age"));
    Look->SetScalarParameterValue(TEXT("PreviousAge"),FMath::Abs(Age-Last)<.092f?Last:Age);
    Look->SetScalarParameterValue(TEXT("Age"),Age);
    return true;
}

void FNightBurst::Evolve(float Dt,bool Clear)
{
    for(int I=Figures.Num()-1;I>=0;--I)
    {
        auto& Figure=Figures[I];
        AActor* Scene=Figure.Actor.Get();
        auto* Look=Figure.Coating.Get();
        if(Clear || !Scene || !Look || Figure.Age>=.88f)
        {
            if(Scene && !Scene->GetWorld()->bIsTearingDown)Scene->Destroy();
            Figures.RemoveAtSwap(I,1,EAllowShrinking::No);
            continue;
        }
        Look->SetScalarParameterValue(TEXT("PreviousAge"),Look->K2_GetScalarParameterValue(TEXT("Age")));
        Look->SetScalarParameterValue(TEXT("Age"),Figure.Age);
        // A slow frame as loot appears can skip straight from the intact pose to
        // dust. Preserve the first visible scatter, then continue at real speed.
        const float Step=Figure.Age<.15f?FMath::Min(Dt,.083f):Dt;
        Figure.Age+=Dt>=.90f?Dt:Figure.Age<.26f?FMath::Min(Step,.34f-Figure.Age):Step;
    }
}
