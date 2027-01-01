#include "NightStructure.h"
#include "NightProfiling.h"
#include "Algo/BinarySearch.h"
#include "NightFacade.h"
#include "NightModelTrace.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "NightMode.h"
#include "NightEvents.h"
#include "NightChest.h"
#include "NightSound.h"
#include "NightSupply.h"
#include "Async/Async.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

void FNightArchitecture::Seal()
{
    // Compare latch positions once per island. Preserve authored order for
    // equal-cost approaches. Live walks still test the current rubble.
    Entrances.Reset(Rooms.Num());
    Entrances.AddDefaulted(Rooms.Num());
    for(int Room=0;Room<Rooms.Num();++Room)
    {
        const auto& Socket=Rooms[Room];
        const FVector Latch=Socket.Foot+Socket.Facing.GetAxisX()*136.;
        for(int I=0;I<Walks.Num();++I)
        {
            const auto& Walk=Walks[I];
            if(Walk.Num()>=2 && FVector::DistSquared(Walk.Last(),Latch)<FMath::Square(87.))
                Entrances[Room].Add(I);
        }
    }
#if !UE_BUILD_SHIPPING
    NightModelTrace::Save(*this);
    const bool Inspect=FParse::Param(FCommandLine::Get(),TEXT("NightGeometry"));
    double Largest=0.;
    int64 Triangles=0;
#endif
    for(int Id=0;Id<Panels.Num();++Id)
    {
        auto& P=Panels[Id];
        P.Remaining=P.Strength;
#if !UE_BUILD_SHIPPING
        if(Inspect)for(const Reef::FReefMesh* Mesh:{P.Paint.Get(),P.Cloth.Get()})
        {
            if(!Mesh)continue;
            const auto& Points=Mesh->P;
            const auto& Indices=Mesh->I;
            check(Indices.Num()%3==0);
            Triangles+=Indices.Num()/3;
            double Longest=0.;
            FVector Spot;
            for(int At=0;At<Indices.Num();At+=3)
            {
                const FVector A=Points[Indices[At]],B=Points[Indices[At+1]],C=Points[Indices[At+2]];
                check(!A.ContainsNaN() && !B.ContainsNaN() && !C.ContainsNaN());
                const double D=FMath::Max3((A-B).SizeSquared(),(B-C).SizeSquared(),(C-A).SizeSquared());
                if(D>Longest){Longest=D;Spot=A;}
            }
            Largest=FMath::Max(Largest,Longest);
            if(Longest>FMath::Square(1900.))
                UE_LOG(LogTemp,Warning,TEXT("Large panel edge %d at %s length %.1f cm"),Id,*Spot.ToString(),FMath::Sqrt(Longest));
        }
#endif
        for(int Root:P.Supports)Panels[Root].Dependents.AddUnique(Id);
    }
#if !UE_BUILD_SHIPPING
    if(Inspect)UE_LOG(LogTemp,Display,TEXT("Night geometry checked %lld triangles, max edge %.2f cm"),Triangles,FMath::Sqrt(Largest));
#endif
}

bool FNightArchitecture::Standing(int Id) const
{
    const auto& Bases=Panels[Id].Supports;
    if(Panels[Id].NeedsBoth)
        return Bases.Num()==2 && IsLive(Bases[0]) && IsLive(Bases[1]);
    return Bases.IsEmpty() || Bases.ContainsByPredicate([this](int Root){return IsLive(Root);});
}

void FNightArchitecture::Strike(int Id,int Amount,TArray<int>& Changes)
{
    Changes.Reset();
    if(!IsLive(Id) || Amount<=0)return;
    auto& P=Panels[Id];
    P.Remaining=FMath::Max(0,P.Remaining-Amount);
    Changes.Add(Id);
    if(P.Remaining)return;

    // Damage the whole support graph before the next movement query.
    // Two intact neighbours can share a lintel. Only the last one matters.
    for(int Next=0;Next<Changes.Num();++Next)
    {
        for(int Child:Panels[Changes[Next]].Dependents)
        {
            if(IsLive(Child) && !Standing(Child))
            {
                Panels[Child].Remaining=0;
                Changes.Add(Child);
            }
        }
    }
}

struct FNightFloorIndex
{
    static constexpr int Threshold=40000;
    using FCells=TMap<FIntPoint,TArray<int>>;
    FCells Sets[2];

    static FIntPoint Cell(double X,double Y)
    {
        return {FMath::FloorToInt32(X/320.),FMath::FloorToInt32(Y/320.)};
    }

    static void Build(FNightPanel& Panel,const FProcMeshSection& Part,bool Fabric)
    {
        if(Part.ProcIndexBuffer.Num()<Threshold*3)return;
        if(!Panel.FloorIndex)Panel.FloorIndex=MakeShared<FNightFloorIndex>();
        FCells& Grid=Panel.FloorIndex->Sets[Fabric];
        const auto& Points=Part.ProcVertexBuffer;
        const auto& Faces=Part.ProcIndexBuffer;
        // The heel and toe fall within 16 cm of the ball. Register the
        // expanded bounds once so a lookup never has to visit adjacent bins.
        constexpr double Pad=18.;
        int Entries=0;
        for(int J=0;J+2<Faces.Num();J+=3)
        {
            const FVector A=Points[Faces[J]].Position,B=Points[Faces[J+1]].Position,C=Points[Faces[J+2]].Position;
            const auto Lo=Cell(FMath::Min3(A.X,B.X,C.X)-Pad,FMath::Min3(A.Y,B.Y,C.Y)-Pad);
            const auto Hi=Cell(FMath::Max3(A.X,B.X,C.X)+Pad,FMath::Max3(A.Y,B.Y,C.Y)+Pad);
            // Very broad landscape ribbons are better scanned directly.
            // Keep the optional index bounded even for an unusual mesh.
            const int64 Cost=int64(Hi.X-Lo.X+1)*(Hi.Y-Lo.Y+1);
            if(Cost>4096 || Entries+Cost>Faces.Num()*3)
            {
                Grid.Empty();
                return;
            }
            Entries+=int(Cost);
            for(int X=Lo.X;X<=Hi.X;++X)for(int Y=Lo.Y;Y<=Hi.Y;++Y)
                Grid.FindOrAdd(FIntPoint(X,Y)).Add(J);
        }
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightGeometry")))
        {
            int Peak=0,Missing=0;
            for(const auto& Bin:Grid)Peak=FMath::Max(Peak,Bin.Value.Num());
            for(int J=0;J+2<Faces.Num();J+=3)
            {
                const FVector P=Points[Faces[J]].Position;
                const auto* Bin=Grid.Find(Cell(P.X+16.,P.Y-16.));
                if(!Bin || Algo::BinarySearch(*Bin,J)==INDEX_NONE)++Missing;
            }
            UE_LOG(LogTemp,Display,TEXT("Surface index %d faces, %d cells, %d peak, %d missing"),Faces.Num()/3,Grid.Num(),Peak,Missing);
            ensure(Missing==0);
        }
#endif
    }
};

FNightFaces FNightPanel::FacesAt(const FProcMeshSection& Part,FVector At,bool Fabric) const
{
    if(FloorIndex && !FloorIndex->Sets[Fabric].IsEmpty())
    {
        const auto* Bin=FloorIndex->Sets[Fabric].Find(FNightFloorIndex::Cell(At.X,At.Y));
        return Bin?FNightFaces{Bin->GetData(),Bin->Num()}:FNightFaces{};
    }
    return {nullptr,Part.ProcIndexBuffer.Num()/3};
}

// Prepare a short run of adjacent panels away from the game thread. Only
// plain geometry crosses the boundary. While one block is registering with
// the scene, later blocks can be engraving brickwork and indexing floors.
namespace NightWalls
{
    static void Convert(const Reef::FReefMesh& Mesh,FProcMeshSection& Out)
    {
        const int Count=Mesh.P.Num();
        Out.ProcVertexBuffer.SetNum(Count);
        for(int J=0;J<Count;++J)
        {
            auto& V=Out.ProcVertexBuffer[J];
            V.Position=Mesh.P[J];
            if(Mesh.N.Num()==Count)V.Normal=Mesh.N[J];
            if(Mesh.Colors.Num()==Count)V.Color=Mesh.Colors[J].ToFColor(false);
            if(Mesh.UV.Num()==Count)V.UV0=Mesh.UV[J];
            Out.SectionLocalBox+=V.Position;
        }
        Out.ProcIndexBuffer.Reserve(Mesh.I.Num());
        for(int J=0;J+2<Mesh.I.Num();J+=3)
        {
            const int A=Mesh.I[J],B=Mesh.I[J+1],C=Mesh.I[J+2];
            if(A==B || B==C || C==A)continue;
            if(!Mesh.P.IsValidIndex(A) || !Mesh.P.IsValidIndex(B) || !Mesh.P.IsValidIndex(C))continue;
            Out.ProcIndexBuffer.Add(A);
            Out.ProcIndexBuffer.Add(B);
            Out.ProcIndexBuffer.Add(C);
        }
    }

    struct FWall
    {
        int Index=INDEX_NONE;
        FNightPanel Ink;
        FProcMeshSection Stone,Fabric,Fire;

        int Take(FNightPanel& P,int Id,int& Vertices)
        {
            Index=Id;
            Ink.Type=P.Type;
            Ink.Paving=P.Paving;
            Ink.Bedrock=P.Bedrock;
            Ink.Paint=MoveTemp(P.Paint);
            Ink.Cloth=MoveTemp(P.Cloth);
            Ink.Flames=MoveTemp(P.Flames);
            int Count=0;
            for(const auto* M:{Ink.Paint.Get(),Ink.Cloth.Get(),Ink.Flames.Get()})
                if(M && !M->P.IsEmpty()){Vertices+=M->P.Num();++Count;}
            return Count;
        }

        void Prepare(bool Carved,double* Cover)
        {
            Convert(*Ink.Paint,Stone);
            if(Carved)UNightFacade::EngraveSection(Ink,Stone,Cover);
            FNightFloorIndex::Build(Ink,Stone,false);
            if(Ink.Cloth && !Ink.Cloth->P.IsEmpty())
            {
                Convert(*Ink.Cloth,Fabric);
                FNightFloorIndex::Build(Ink,Fabric,true);
            }
            if(Ink.Flames && !Ink.Flames->P.IsEmpty())Convert(*Ink.Flames,Fire);
#if !UE_BUILD_SHIPPING
            if(FParse::Param(FCommandLine::Get(),TEXT("NightProofWalls")))return;
#endif
            Ink.Paint.Reset();
            Ink.Cloth.Reset();
            Ink.Flames.Reset();
        }
    };

    struct FBlock
    {
        int End=0,Vertices=0;
        TArray<FWall> Walls;
#if !UE_BUILD_SHIPPING
        double Area[UNightFacade::Surfaces]{};
#endif
        // Keep the old batching boundaries. They also define culling,
        // the visibility mask and every panel's damage section.
        void Gather(TArray<FNightPanel>& Panels,int Start)
        {
            FVector First=FVector::ZeroVector;
            int Part=0;
            for(End=Start;End<Panels.Num();++End)
            {
                auto& P=Panels[End];
                if(!P.Paint || P.Paint->P.IsEmpty())continue;
                const FVector Origin=P.Paint->P[0];
                if(!Part)First=Origin;
                else if(Part>=24 || Vertices>43000 || FVector::DistSquared(Origin,First)>FMath::Square(3400.))break;
                Part+=Walls.AddDefaulted_GetRef().Take(P,End,Vertices);
            }
        }

        void Prepare(bool Carved)
        {
            double* Metres=nullptr;
#if !UE_BUILD_SHIPPING
            if(Carved)Metres=Area;
#endif
            for(FWall& Wall:Walls)Wall.Prepare(Carved,Metres);
        }
    };

    static int Place(UNightFacade& Surface,FProcMeshSection& Section,const TCHAR* Key)
    {
        if(Section.ProcVertexBuffer.IsEmpty())return INDEX_NONE;
        const int Slot=Surface.GetNumSections();
        // SetProcMeshSection copies its argument. Supply the bounds and
        // collision flags first, then transfer the buffers before the
        // unregistered, render-only component can create its first proxy.
        FProcMeshSection Shape;
        Shape.SectionLocalBox=Section.SectionLocalBox;
        Surface.SetProcMeshSection(Slot,Shape);
        *Surface.GetProcMeshSection(Slot)=MoveTemp(Section);
        Surface.SetMaterial(Slot,Reef::Material(Key));
        return Slot;
    }

#if !UE_BUILD_SHIPPING
    // Run the engine's original conversion and compare each face and
    // vertex attribute before allowing the candidate to enter the scene.
    static void Verify(UNightFacade* Test,const FWall& Wall,bool Carved,int& Mismatches)
    {
        auto Check=[&](const FProcMeshSection& Part,const Reef::FReefMesh* Source,bool Solid)
        {
            if(!Source || Source->P.IsEmpty()){check(Part.ProcVertexBuffer.IsEmpty());return;}
            Source->Section(Test,0,TEXT("Lacquer"));
            auto* Expected=Test->GetProcMeshSection(0);
            if(Solid && Carved)UNightFacade::EngraveSection(Wall.Ink,*Expected,nullptr);
            check(Part.ProcVertexBuffer.Num()==Expected->ProcVertexBuffer.Num());
            check(Part.ProcIndexBuffer==Expected->ProcIndexBuffer);
            check(Part.SectionLocalBox==Expected->SectionLocalBox);
            for(int I=0;I<Part.ProcVertexBuffer.Num();++I)
            {
                const auto& A=Part.ProcVertexBuffer[I];
                const auto& B=Expected->ProcVertexBuffer[I];
                if(A.Position==B.Position && A.Normal==B.Normal && A.Color==B.Color &&
                    A.UV0==B.UV0 && A.UV1==B.UV1 && A.UV2==B.UV2 && A.UV3==B.UV3 &&
                    A.Tangent.TangentX==B.Tangent.TangentX && A.Tangent.bFlipTangentY==B.Tangent.bFlipTangentY)continue;
                if(++Mismatches<=12)
                {
                    UE_LOG(LogTemp,Error,TEXT("Panel %d vertex %d differs in position %.12g, normal %.12g, colour %08x/%08x, UV %.12g/%.12g/%.12g/%.12g, tangent %.12g flip %d"),
                        Wall.Index,I,(A.Position-B.Position).Size(),(A.Normal-B.Normal).Size(),
                        A.Color.ToPackedARGB(),B.Color.ToPackedARGB(),(A.UV0-B.UV0).Size(),(A.UV1-B.UV1).Size(),
                        (A.UV2-B.UV2).Size(),(A.UV3-B.UV3).Size(),(A.Tangent.TangentX-B.Tangent.TangentX).Size(),
                        A.Tangent.bFlipTangentY!=B.Tangent.bFlipTangentY);
                }
            }
        };
        Check(Wall.Stone,Wall.Ink.Paint.Get(),true);
        Check(Wall.Fabric,Wall.Ink.Cloth.Get(),false);
        Check(Wall.Fire,Wall.Ink.Flames.Get(),false);
    }
#endif
}

// Event collisions are installed in seed order during placement. Their
// largest decorative sections can be engraved independently. The producer
// owns only vertex data. The weak actor stays with the game-thread queue.
struct FNightEventSurfaces
{
    struct FWork
    {
        TWeakObjectPtr<ANightEvent> Owner;
        TFuture<TSharedPtr<NightWalls::FWall>> Geometry;
    };
    TArray<TWeakObjectPtr<ANightEvent>> Sites;
    int32 Head=0;
    TArray<FWork> Waiting;
    ~FNightEventSurfaces()
    {
        for(auto& Job:Waiting)if(Job.Geometry.IsValid())Job.Geometry.Wait();
    }
};

void ANightState::QueueSite(ANightEvent& SiteActor)
{
    if(!EventSurfaces)EventSurfaces=MakeShared<FNightEventSurfaces>();
    EventSurfaces->Sites.Add(&SiteActor);
}

void ANightState::QueueSurface(ANightEvent& SiteActor,FNightPanel&& Panel)
{
    if(!EventSurfaces)EventSurfaces=MakeShared<FNightEventSurfaces>();
    TSharedPtr<NightWalls::FWall> Part=MakeShared<NightWalls::FWall>();
    Part->Index=SiteActor.Number;
    Part->Ink=MoveTemp(Panel);
    auto& Job=EventSurfaces->Waiting.AddDefaulted_GetRef();
    Job.Owner=&SiteActor;
    Job.Geometry=Async(EAsyncExecution::ThreadPool,[Part]()
    {
        NightWalls::Convert(*Part->Ink.Paint,Part->Stone);
        UNightFacade::EngraveSection(Part->Ink,Part->Stone,nullptr);
        return Part;
    });
}

void ANightState::MountSurface()
{
    NIGHT_TIMED_SCOPE(MountSurface);
    auto& Queue=*EventSurfaces;
    // Fit can enqueue relief geometry. No references to waiting entries
    // survive across that call. ServerWarmed waits for both queues to drain.
    if(Queue.Head<Queue.Sites.Num())
    {
        const double Deadline=FPlatformTime::Seconds()+.002;
        do
        {
            if(auto* Target=Queue.Sites[Queue.Head++].Get())Target->Fit();
        }
        while(Queue.Head<Queue.Sites.Num() && (OnIsland() || FPlatformTime::Seconds()<Deadline));
        if(Queue.Head<Queue.Sites.Num())return;
        UE_LOG(LogTemp,Display,TEXT("Night staged %d incoming sites"),Queue.Head);
        Queue.Sites.Reset();
        Queue.Head=0;
    }
    auto& Waiting=Queue.Waiting;
    if(Waiting.IsEmpty()){EventSurfaces.Reset();return;}
    auto& Next=Waiting[0];
    if(!Next.Geometry.IsReady())return;
    auto Part=Next.Geometry.Get();
    if(auto* Target=Next.Owner.Get())
    {
#if !UE_BUILD_SHIPPING
        if(FParse::Param(FCommandLine::Get(),TEXT("NightProofFormation")))
        {
            int Mismatches=0;
            NightWalls::Verify(NewObject<UNightFacade>(this),*Part,true,Mismatches);
            check(Mismatches==0);
            UE_LOG(LogTemp,Display,TEXT("Night verified event surface %d %d %d vertices"),
                   int(Target->Kind),Target->Number,Part->Stone.ProcVertexBuffer.Num());
        }
#endif
        auto* Surface=Target->NewReliefMesh();
        NightWalls::Place(*Surface,Part->Stone,TEXT("Masonry"));
        Surface->RegisterComponent();
    }
    Waiting.RemoveAt(0,1,EAllowShrinking::No);
    if(Waiting.IsEmpty())EventSurfaces.Reset();
}

struct FNightWallQueue
{
    using FBlock=NightWalls::FBlock;
    TArray<TFuture<TSharedPtr<FBlock>>> Jobs;
    int Next=0,Pending=0;
    const bool Carved=UNightFacade::Carved();
#if !UE_BUILD_SHIPPING
    double Cover[UNightFacade::Surfaces]{};
#endif
    ~FNightWallQueue()
    {
        for(auto& Job:Jobs)if(Job.IsValid())Job.Wait();
    }

    void Fill(TArray<FNightPanel>& Panels)
    {
        // Bound both the amount of CPU work and memory waiting to be
        // registered. A single large landmark is allowed to exceed it.
        while(Next<Panels.Num() && Jobs.Num()<16 && Pending<256000)
        {
            TSharedPtr<FBlock> Part=MakeShared<FBlock>();
            Part->Gather(Panels,Next);
            Pending+=Part->Vertices;
            Next=Part->End;
            Jobs.Add(Async(EAsyncExecution::ThreadPool,[Part,Relief=Carved]()
            {
                Part->Prepare(Relief);
                return Part;
            }));
        }
    }
};

bool FNightArchitecture::Dress(USceneComponent* Root,int& Start,bool Blocking)
{
    NIGHT_TIMED_SCOPE(WallBuild);
    if(!WallQueue)WallQueue=MakeShared<FNightWallQueue>();
    auto& Queue=*WallQueue;
    Queue.Fill(Panels);
    check(!Queue.Jobs.IsEmpty());
    if(!Blocking && !Queue.Jobs[0].IsReady())return false;
    auto Block=Queue.Jobs[0].Get();
    Queue.Jobs.RemoveAt(0,1,EAllowShrinking::No);
    Queue.Pending-=Block->Vertices;
    Start=Block->End;
    if(!Block->Walls.IsEmpty())
    {
        auto* Batch=NewObject<UNightFacade>(Root->GetOwner(),NAME_None,RF_Transient);
        Batch->SetupAttachment(Root);
        Batch->SetMobility(EComponentMobility::Static);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCanEverAffectNavigation(false);
#if !UE_BUILD_SHIPPING
        auto* Test=Block->Walls[0].Ink.Paint?NewObject<UNightFacade>():nullptr;
        if(Test)Test->SetCollisionEnabled(ECollisionEnabled::NoCollision);
#endif
        for(auto& Wall:Block->Walls)
        {
            NIGHT_TIMED_SCOPE(WallSections);
#if !UE_BUILD_SHIPPING
            if(Test){NightWalls::Verify(Test,Wall,Queue.Carved,WallErrors);++VerifiedPanels;}
#endif
            auto& P=Panels[Wall.Index];
            P.Model=Batch;
            P.FloorIndex=MoveTemp(Wall.Ink.FloorIndex);
            P.Section=NightWalls::Place(*Batch,Wall.Stone,Queue.Carved?TEXT("Masonry"):TEXT("Lacquer"));
            if(!FineDetail.IsEmpty())
            {
                if(auto* Cuts=FineDetail.Find(Wall.Index))
                    Batch->FineDetail.Emplace(P.Section,MoveTemp(*Cuts));
            }
            const bool Pool=P.Overlay==ENightOverlay::Basin;
            const TCHAR* Finish=Pool?TEXT("Basin"):P.Overlay==ENightOverlay::Spray?TEXT("Spray"):TEXT("Breeze");
            P.ClothSection=NightWalls::Place(*Batch,Wall.Fabric,Finish);
            // One shared material, bound before the component is registered.
            // The weather rig updates it together with the ocean.
            if(Pool)if(auto* Island=Cast<ANightIsland>(Root->GetOwner()))
            {
                auto& Basins=Island->LightRig.Basins;
                if(!Basins.IsValid())Basins=Batch->CreateDynamicMaterialInstance(P.ClothSection);
                else Batch->SetMaterial(P.ClothSection,Basins.Get());
            }
            P.FireSection=NightWalls::Place(*Batch,Wall.Fire,TEXT("Fire"));
        }
        NIGHT_TIMED_SCOPE(WallRegister);
        Batch->RegisterComponent();
    }
#if !UE_BUILD_SHIPPING
    for(int J=0;J<UNightFacade::Surfaces;++J)Queue.Cover[J]+=Block->Area[J];
    if(Start>=Panels.Num())
    {
        if(Queue.Carved)UE_LOG(LogTemp,Display,TEXT("Night masonry in square metres.%s"),*UNightFacade::Census(Queue.Cover));
        if(WallErrors)
        {
            UE_LOG(LogTemp,Error,TEXT("Wall verification failed at %d vertices"),WallErrors);
        }
        else if(VerifiedPanels)
        {
            UE_LOG(LogTemp,Display,TEXT("Verified %d panels against original conversion"),VerifiedPanels);
        }
    }
#endif
    if(Start>=Panels.Num())WallQueue.Reset();
    return true;
}

#if !UE_BUILD_SHIPPING
bool ANightIsland::CheckBody(int Index,bool Solid) const
{
    // Query the body for this precise box. A neighbour blocking at the
    // same spot cannot stand in for a lost body on the rematch.
    if(!Obstacles.IsValidIndex(Index))return false;
    if(BodyGroups.IsValidIndex(Index/GroupSize))
    {
        auto* Group=BodyGroups[Index/GroupSize].Get();
        const FBodyInstance* Instance=Group?Group->GetBodyInstance(NAME_None,false,Index%GroupSize):nullptr;
        return Instance && Instance->IsValidBodyInstance() &&
            Instance->GetCollisionEnabled(false)==(Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    }
    auto* Box=Boxes.IsValidIndex(Index)?Boxes[Index].Get():nullptr;
    if(!Box || Box->GetCollisionEnabled()!=(Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision))return false;
    return !Solid || (Box->GetBodyInstance() && Box->GetBodyInstance()->IsValidBodyInstance());
}
#endif

int ANightIsland::Breakable(const FHitResult& Hit) const
{
    const UPrimitiveComponent* Component=Hit.GetComponent();
    if(const int* Start=FirstByGroup.Find(Component))
    {
        if(Hit.Item<0 || Hit.Item>=GroupSize || !Obstacles.IsValidIndex(*Start+Hit.Item))return INDEX_NONE;
        const int Panel=Obstacles[*Start+Hit.Item].Panel;
        return Architecture.IsLive(Panel)?Panel:INDEX_NONE;
    }
    const int* Id=PanelByShape.Find(Component);
    return Id && Architecture.IsLive(*Id)?*Id:INDEX_NONE;
}

void ANightIsland::Reveal(int Id,bool Shown)
{
    if(!Shown)Douse(Id);
    auto& P=Architecture.Panels[Id];
    for(int Shape:P.Boxes)
    {
        if(Obstacles[Shape].Gone!=Shown)continue;
        Obstacles[Shape].Gone=!Shown;
        if(!Shown && GetNetMode()!=NM_Client)Breaches.Add(Shape);
        if(BodyGroups.IsValidIndex(Shape/GroupSize))
        {
            if(auto* Group=BodyGroups[Shape/GroupSize].Get())
                if(auto* Instance=Group->GetBodyInstance(NAME_None,false,Shape%GroupSize))
                    Instance->SetCollisionEnabled(Shown?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
        }
        else if(auto* Body=Boxes[Shape].Get())
            Body->SetCollisionEnabled(Shown?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    }
    if(auto* Grove=P.Group.Get())
    {
        // Keep stable instance indices across the entire match. Shrink and
        // bury a chopped trunk, then revive its exact transform on rematch.
        FTransform At;
        if(Shown)
        {
            if(Fallen.RemoveAndCopyValue(Id,At))
                Grove->UpdateInstanceTransform(P.Instance,At,false,true,true);
        }
        else if(!Fallen.Contains(Id) && Grove->GetInstanceTransform(P.Instance,At,false))
        {
            Fallen.Add(Id,At);
            At.SetScale3D(FVector(.0001));
            At.AddToTranslation(FVector(0.,0.,-100.));
            Grove->UpdateInstanceTransform(P.Instance,At,false,true,true);
        }
    }
    if(Mill && BladePanel==Id)Mill->SetVisibility(Shown);
    if(auto* Model=P.Model.Get())
    {
        auto* Facade=CastChecked<UNightFacade>(Model);
        Facade->RevealSection(P.Section,Shown);
        if(P.ClothSection!=INDEX_NONE)Facade->RevealSection(P.ClothSection,Shown);
        if(P.FireSection!=INDEX_NONE)Facade->RevealSection(P.FireSection,Shown);
    }
}

void ANightIsland::Rechart(bool Full)
{
    if(GetNetMode()!=NM_Client)
    {
        if(Full)Footpaths.Survey(Obstacles);
        else if(!Breaches.IsEmpty())Footpaths.Breach(Breaches);
    }
    Breaches.Reset();
}

// A remote driver's motor runs ahead of the server. Let just this roof
// give way on first contact, including the chase camera. No damage, wear,
// chest state or loot is predicted. Sweep again against everything else.
bool ANightIsland::PreviewBurst(const FNightPavilion& Loft,int Id,FVector Point,FVector Out)
{
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || State->HasAuthority() || State->Island!=this || !Ready() || !PreviewParts.IsEmpty() ||
       (State->Phase!=ENightPhase::Drop && State->Phase!=ENightPhase::Battle))return false;
    TArray<uint16> Parts{uint16(Id)};
    for(int Part:Loft.Members)
        if(Part!=Id && Architecture.IsLive(Part))Parts.Add(uint16(Part));
    for(int Part:Parts)Reveal(Part,false);
    Fracture(Parts,Point,Out,State->Seed,true,true);
    PreviewParts=MoveTemp(Parts);
    PreviewUntil=GetWorld()->GetTimeSeconds()+.75;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NightLateWear")))
        CheckWearAfter=GetWorld()->GetTimeSeconds()+1.25;
#endif
    return true;
}

// Only the local driver's matching launch snapshot can confirm a preview.
// A late acknowledgement can arrive after the speculative timeout. Keep
// only that roof hidden until its wear arrives or the island is restored.
void ANightIsland::ConfirmBurst(int Index)
{
    if(!Ready() || !Architecture.Pavilions.IsValidIndex(Index))return;
    const auto& Loft=Architecture.Pavilions[Index];
    if(!PreviewParts.IsEmpty() && !Loft.Members.Contains(PreviewParts[0]))return;
    if(PreviewParts.IsEmpty())
        for(int Id:Loft.Members)if(Architecture.IsLive(Id))
        {
            PreviewParts.Add(uint16(Id));
            Reveal(Id,false);
        }
    BurstConfirmed=!PreviewParts.IsEmpty();
}

void ANightIsland::EndPreview()
{
    // Only the replicated wear log changes Remaining. Put back every part
    // the server didn't break, even if another player damaged it meanwhile.
    for(int Id:PreviewParts)if(Architecture.IsLive(Id))Reveal(Id,true);
    PreviewParts.Reset();
    BurstConfirmed=false;
}

void ANightIsland::Restore()
{
    EndPreview();
    bool Opened=false;
    for(int Id:ChangedPanels)
    {
        auto& P=Architecture.Panels[Id];
        if(P.Remaining==0){Reveal(Id,true);Opened=true;}
        P.Remaining=P.Strength;
    }
    if(Opened)Rechart(true);
    ChangedPanels.Reset();
    RevisionSeen=0;
    BuiltFor.Reset();
}

bool ANightIsland::Strike(int Id,int Damage,FVector Point,FVector Normal,TConstArrayView<int> Linked)
{
    auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !State->HasAuthority() || State->Island!=this || !Ready() ||
       (State->Phase!=ENightPhase::Drop && State->Phase!=ENightPhase::Battle))return false;
    TArray<int> Changes;
    Architecture.Strike(Id,Damage,Changes);
    if(!Changes.Num())return false;
    // Remove linked timbers before resolving the cascade's collision, loot
    // and replication. Each live member enters the damage log only once.
    if(!Architecture.IsLive(Id))
    {
        TArray<int> Cascade;
        for(int Part:Linked)if(Architecture.IsLive(Part))
        {
            Architecture.Strike(Part,Architecture.Panels[Part].Remaining,Cascade);
            Changes.Append(Cascade);
        }
    }
    const uint32 Stamp=State->RoundStamp();
    for(int Changed:Changes)
    {
        const auto& P=Architecture.Panels[Changed];
        if(!State->Damage.Indices.Contains(Changed))ChangedPanels.Add(Changed);
        State->Damage.Set(Changed,P.Remaining,Stamp);
        if(!P.Remaining)Reveal(Changed,false);
    }
    // Effects can be lost. Panel health, visibility and collision always
    // come from the wear log, including on a late connection.
    TArray<uint16> SplinterIds;
    for(int Group:Changes)
    {
        SplinterIds.Add(uint16(Group));
        if(SplinterIds.Num()>=84)break;
    }
    State->Splinters(Stamp,SplinterIds,Point,Normal,!Architecture.IsLive(Id),!Linked.IsEmpty());
    for(int Changed:Changes)
        if(!Architecture.IsLive(Changed) && Orchard.Pots.Contains(Changed))Orchard.Splash(*this,Changed);
    if(!Architecture.IsLive(Id))
    {
        if(auto* Host=GetWorld()->GetAuthGameMode<ANightMode>())
        {
            // Resolve a whole cascade against the final supports. This is a
            // synchronous query with overlaps disabled. A moving lid can
            // catch another parcel at its destination, never in midair.
            for(ANightChest* Chest:Host->Chests)if(IsValid(Chest))Chest->PinLanding();
            for(ANightChest* Chest:Host->Chests)if(IsValid(Chest))Chest->Settle(*this);
            // Loose items also fall when a suspended slab disappears.
            for(ANightSupply* Supply:Host->Items)
            {
                if(!IsValid(Supply))continue;
                const FVector Location=Supply->GetActorLocation();
                bool Above=false;
                for(int Group:Changes)
                {
                    for(int Box:Architecture.Panels[Group].Boxes)
                    {
                        const auto& B=Obstacles[Box];
                        FVector D=B.Rotation.UnrotateVector(Location-B.Center).GetAbs();
                        if(D.X<B.Extent.X+16 && D.Y<B.Extent.Y+16 && D.Z<B.Extent.Z+80)Above=true;
                    }
                }
                if(!Above)continue;
                FHitResult Floor;
                // Closed chests can catch falling loot, even though their
                // lids are dynamic. Characters ignore this visibility ray.
                if(GetWorld()->LineTraceSingleByChannel(Floor,Location+FVector(0,0,5),Location-FVector(0,0,40000),
                    ECC_Visibility) && Floor.ImpactPoint.Z<Location.Z-9.)
                {
                    Supply->DropTo(Floor.ImpactPoint+FVector(0,0,3));
                }
            }
            for(ANightChest* Chest:Host->Chests)
                if(IsValid(Chest) && Chest->InFlight())Chest->BeginFall();
        }
    }
    State->ForceNetUpdate();
    return true;
}

void ANightState::Splinters_Implementation(uint32 Round,const TArray<uint16>& Groups,
    FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,bool Broken,bool Drive)
{
    if(Island && Round==RoundStamp() && Island->Ready() && GetNetMode()!=NM_DedicatedServer)
        Island->Fracture(Groups,Point,Normal,Seed,Broken,Drive);
}

void ANightIsland::Fracture(TConstArrayView<uint16> Groups,FVector Point,FVector Out,int Seed,bool Broken,bool Drive)
{
    // The multicast can reach the driver on either side of the wear log.
    if(Drive && !Groups.IsEmpty() && PreviewParts.Contains(Groups[0]))return;
    for(int I=0;I<Groups.Num();++I)
    {
        if(!Architecture.Panels.IsValidIndex(Groups[I]))continue;
        const auto& P=Architecture.Panels[Groups[I]];
        if(!P.Boxes.Num())continue;
        if(Broken && Orchard.Pots.Contains(Groups[I]))
            FNightOrchard::Shine(*GetWorld(),Obstacles[P.Boxes[0]].Center,false,true);
        if(I==0)
        {
            // One spatial cue for the whole collapse, including supported decor.
            // Use the primary material even when multiple roofs come down at once.
            if(auto* Mixer=GetWorld()->GetSubsystem<UNightSound>())
            {
                const bool Stone=P.Type==ENightPart::Masonry;
                const bool Pane=P.Type==ENightPart::Glass;
                const bool Soft=P.Type==ENightPart::Prop;
                FName Key=Broken?(Pane?"Shard":Stone?"Rubble":"Splinter"):
                    (Pane?"GlassTick":Stone?"MasonTick":Soft?"SoftTick":"WoodTick");
                if(P.Wild && P.Type==ENightPart::Timber && P.Group.IsValid())
                {
                    const UStaticMesh* Mesh=P.Group->GetStaticMesh();
                    const FString Label=Mesh?Mesh->GetName():FString();
                    if(Label.StartsWith(TEXT("SM_Canopy_6_")))Key=Broken?"FellSalt":"GlassTick";
                    else if(Label.StartsWith(TEXT("SM_Canopy_7_")))Key=Broken?"FellCap":"SoftTick";
                    else if(Label==TEXT("SM_Canopy_2_2"))Key=Broken?"FellReed":"WoodTick";
                    else if(Broken)Key="FellWood";
                }
                const float Pitch=.908f+.026f*((uint32(Seed)+Groups[0]*7u)%8);
                Mixer->At(nullptr,Key,Point,Broken?.82f:.32f,Pitch);
            }
        }
        // A frame, window and attached ornament form a single fracture.
        // Use the rotated bounds of the entire assembly for the debris.
        FNightBlock B=Obstacles[P.Boxes[0]];
        if(P.Boxes.Num()>1)
        {
            FBox Bounds(ForceInit);
            double Nearest=DBL_MAX;
            for(int Shape:P.Boxes)
            {
                const auto& Part=Obstacles[Shape];
                if(Broken)
                {
                    const FTransform Relative(B.Rotation.Inverse()*Part.Rotation,B.Rotation.UnrotateVector(Part.Center-B.Center));
                    Bounds+=FBox(-Part.Extent,Part.Extent).TransformBy(Relative);
                }
                else
                {
                    const double D=FBox(-Part.Extent,Part.Extent).ComputeSquaredDistanceToPoint(Part.Rotation.UnrotateVector(Point-Part.Center));
                    if(D<Nearest){B=Part;Nearest=D;}
                }
            }
            if(Broken)
            {
                B.Center+=B.Rotation.RotateVector(Bounds.GetCenter());
                B.Extent=Bounds.GetExtent();
            }
        }
        Rubble.Impact(Landscape,B,P.Type,Point,I?FVector::ZeroVector:Out,Seed,Broken,Drive?-Out:FVector::ZeroVector);
    }
}

void ANightIsland::ApplyEdits(const ANightState& State)
{
    if(State.HasAuthority() || !Ready())return;
    if(State.Match!=BuiltFor)
    {
        Restore();
        BuiltFor=State.Match;
    }
    if(!PreviewParts.IsEmpty() && GetWorld()->GetTimeSeconds()>=PreviewUntil &&
       (!BurstConfirmed || !PreviewParts.ContainsByPredicate([&](int Id){return Architecture.IsLive(Id);})))
        EndPreview();
#if !UE_BUILD_SHIPPING
    if(GetWorld()->GetTimeSeconds()<CheckWearAfter)return;
#endif
    if(RevisionSeen==State.Damage.Revision || BuiltFor.IsEmpty())return;
    const uint32 Round=State.RoundStamp();
    State.Damage.Since(RevisionSeen,[&](const FNightWear& Edit)
    {
        const int Id=Edit.Panel();
        if(Edit.Round!=Round || !Architecture.Panels.IsValidIndex(Id))return;
        auto& P=Architecture.Panels[Id];
        if(Edit.Health()>=P.Remaining)return;
        if(P.Remaining==P.Strength)ChangedPanels.Add(Id);
        P.Remaining=Edit.Health();
        if(!P.Remaining)Reveal(Id,false);
    });
    RevisionSeen=State.Damage.Revision;
}
