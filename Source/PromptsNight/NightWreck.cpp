#include "NightFX.h"
#include "ReefGeometry.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

using namespace Reef;

// Split a snapshot of the rendered enamel and preserve its material,
// vertex colours and wheel positions. These pieces never block a player
// and do not rely on the lifetime of the replicated car.
void UNightFX::Wreck(UProceduralMeshComponent* Shell,const TArray<TObjectPtr<UProceduralMeshComponent>>& Rims,V Motion)
{
    if(!IsValid(Shell) || !Shell->GetNumSections())return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager || V::DistSquared(PC->PlayerCameraManager->GetCameraLocation(),
        Shell->GetComponentLocation())>FMath::Square(13700.))return;
    if(Salvage.Num()>36)return;
    const auto* Source=Shell->GetProcMeshSection(0);
    if(!Source || Source->ProcIndexBuffer.Num()<3)return;
    auto* Group=GetWorld()->SpawnActor<AActor>();
    if(!Group)return;
    auto* Root=NewObject<USceneComponent>(Group,NAME_None,RF_Transient);
    Group->SetRootComponent(Root);
    Root->RegisterComponent();
    Group->SetLifeSpan(2.7f);
    const V Centre=Shell->GetComponentLocation()+V(0.,0.,79.);
    FRandomStream Dice(8163+Salvage.Num());
    auto Throw=[&](UProceduralMeshComponent& Original,FProcMeshSection& Data,bool Tire)
    {
        if(Data.ProcIndexBuffer.IsEmpty())return;
        auto* Part=Make<UProceduralMeshComponent>(Root);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        const V Pivot=Data.SectionLocalBox.GetCenter();
        const V At=Original.GetComponentTransform().TransformPosition(Pivot);
        Data.SectionLocalBox=FBox(ForceInit);
        Data.bEnableCollision=false;
        for(auto& Vertex:Data.ProcVertexBuffer)
        {
            Vertex.Position-=Pivot;
            Data.SectionLocalBox+=Vertex.Position;
        }
        Part->SetWorldLocationAndRotation(At,Original.GetComponentQuat());
        Part->SetMaterial(0,Original.GetMaterial(0));
        Part->SetProcMeshSection(0,Data);
        const V Kick=V(0.,0.,Dice.FRandRange(259.f,558.f))+(At-Centre).GetSafeNormal2D()*Dice.FRandRange(210.f,511.f);
        const V Drift=(Motion*(Tire?.52:.36)).GetClampedToMaxSize(825.);
        const V Axis=Tire?(Original.GetRightVector()+Dice.VRand()*.16).GetSafeNormal():Dice.VRand();
        Salvage.Add({Part,Drift+Kick,Axis,float(Dice.FRandRange(4.f,11.f)),Tire?34.f:17.f,Tire?2.13f:1.03f});
    };
    for(auto& Rim:Rims)
    {
        if(!IsValid(Rim) || !Rim->GetNumSections())continue;
        FProcMeshSection Wheel=*Rim->GetProcMeshSection(0);
        Throw(*Rim,Wheel,true);
    }
    // Split long triangles exactly at the sill and crossmember planes.
    // Picking the panel by centroid alone leaves spikes as broad sheets
    // of the floor and rails separate. Most triangles need no clipping.
    FProcMeshSection Panels[6];
    const auto& Points=Source->ProcVertexBuffer;
    const auto& Indices=Source->ProcIndexBuffer;
    const double Split=Source->SectionLocalBox.GetExtent().X*.36;
    TArray<int32> Table;
    Table.Init(INDEX_NONE,Points.Num()*6);
    struct FCut { FProcMeshVertex Vertex; int SourceIndex; };
    using FPolygon=TArray<FCut,TInlineAllocator<8>>;
    auto Slice=[](FPolygon& Face,int Axis,double Plane,double Side)
    {
        if(Face.IsEmpty())return;
        FPolygon Inside;
        FCut A=Face.Last();
        double Start=(A.Vertex.Position[Axis]-Plane)*Side;
        for(const auto& B:Face)
        {
            const double End=(B.Vertex.Position[Axis]-Plane)*Side;
            if(Start*End<0.)
            {
                const double T=Start/(Start-End);
                FProcMeshVertex Edge=A.Vertex;
                Edge.Position=FMath::Lerp(A.Vertex.Position,B.Vertex.Position,T);
                Edge.Normal=FMath::Lerp(A.Vertex.Normal,B.Vertex.Normal,T).GetSafeNormal();
                Edge.UV0=FMath::Lerp(A.Vertex.UV0,B.Vertex.UV0,T);
                Edge.Color=FMath::Lerp(A.Vertex.Color.ReinterpretAsLinear(),B.Vertex.Color.ReinterpretAsLinear(),float(T)).ToFColor(false);
                Inside.Add({Edge,INDEX_NONE});
            }
            if(End>=0.)Inside.Add(B);
            A=B;
            Start=End;
        }
        Face=MoveTemp(Inside);
    };
    for(int I=0;I+2<Indices.Num();I+=3)
    {
        const int A=Indices[I],B=Indices[I+1],C=Indices[I+2];
        const V Min=Points[A].Position.ComponentMin(Points[B].Position).ComponentMin(Points[C].Position);
        const V Max=Points[A].Position.ComponentMax(Points[B].Position).ComponentMax(Points[C].Position);
        auto Bay=[Split](double X){return X<-Split?0:X<Split?1:2;};
        for(int X=Bay(Min.X);X<=Bay(Max.X);++X)for(int Y=int(Min.Y>0.);Y<=int(Max.Y>0.);++Y)
        {
            const int Slot=X*2+Y;
            auto& Panel=Panels[Slot];
            auto AddVertex=[&](const FCut& Item)->int32
            {
                if(Item.SourceIndex==INDEX_NONE)
                {
                    Panel.SectionLocalBox+=Item.Vertex.Position;
                    return Panel.ProcVertexBuffer.Add(Item.Vertex);
                }
                int32& Index=Table[Slot*Points.Num()+Item.SourceIndex];
                if(Index==INDEX_NONE)
                {
                    Index=Panel.ProcVertexBuffer.Add(Item.Vertex);
                    Panel.SectionLocalBox+=Item.Vertex.Position;
                }
                return Index;
            };
            if(Bay(Min.X)==Bay(Max.X) && (Min.Y>0.)==(Max.Y>0.))
            {
                for(int Old:{A,B,C})Panel.ProcIndexBuffer.Add(AddVertex({Points[Old],Old}));
                continue;
            }
            FPolygon Face;
            for(int Old:{A,B,C})Face.Add({Points[Old],Old});
            if(X>0)Slice(Face,0,X==1?-Split:Split,1.);
            if(X<2)Slice(Face,0,X==0?-Split:Split,-1.);
            Slice(Face,1,0.,Y==1?1.:-1.);
            if(Face.Num()<3)continue;
            const int Start=AddVertex(Face[0]);
            int Last=AddVertex(Face[1]);
            for(int J=2;J<Face.Num();++J)
            {
                const int Next=AddVertex(Face[J]);
                Panel.ProcIndexBuffer.Add(Start);
                Panel.ProcIndexBuffer.Add(Last);
                Panel.ProcIndexBuffer.Add(Next);
                Last=Next;
            }
        }
    }
    for(auto& Panel:Panels)Throw(*Shell,Panel,false);
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Wreck threw %d visible pieces, %d triangles"),Salvage.Num(),Indices.Num()/3);
#endif
}

void UNightFX::Debris(float Dt)
{
    for(int K=Salvage.Num()-1;K>=0;--K)
    {
        auto& Item=Salvage[K];
        auto* Part=Item.Part.Get();
        Item.Life-=Dt;
        if(!Part || Item.Life<=0.f)
        {
            if(Part)Part->DestroyComponent();
            Salvage.RemoveAtSwap(K,1,EAllowShrinking::No);
            continue;
        }
        const double Fade=FMath::SmoothStep(0.,.43,double(Item.Life));
        V At=Part->GetComponentLocation();
        FQuat Face=Part->GetComponentQuat();
        for(float Left=FMath::Min(Dt,.18f);Left>.00001f;)
        {
            const float Step=FMath::Min(Left,.022f);
            Item.Velocity.Z-=Step*1090.;
            const V Target=At+Item.Velocity*Step;
            FHitResult Hit;
            if(GetWorld()->SweepSingleByObjectType(Hit,At,Target,FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),
                FCollisionShape::MakeSphere(FMath::Max(.5,Fade*Item.Radius))))
            {
                At=Hit.Location+Hit.Normal*(Hit.bStartPenetrating?FMath::Min(12.f,Hit.PenetrationDepth+.5f):.5f);
                const double Into=FMath::Min(0.,Item.Velocity|Hit.Normal);
                Item.Velocity=(Item.Velocity-Hit.Normal*(1.39*Into))*.84;
                Item.Spin*=.77f;
            }
            else At=Target;
            Face=(FQuat(Item.Axis,Step*Item.Spin)*Face).GetNormalized();
            Left-=Step;
        }
        Part->SetWorldTransform(FTransform(Face,At,V(Fade)));
    }
}
