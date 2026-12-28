#include "NightStructure.h"
#include "Algo/BinarySearch.h"
#include "NightFacade.h"
#include "NightModelTrace.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "NightMode.h"
#include "NightChest.h"
#include "NightSound.h"
#include "NightSupply.h"
#include "Async/ParallelFor.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/InstancedStaticMeshComponent.h"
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

    static void Build(FNightPanel& Panel,UProceduralMeshComponent& Surface,bool Fabric)
    {
        const int Section=Fabric?Panel.ClothSection:Panel.Section;
        const auto* Part=Section>=0?Surface.GetProcMeshSection(Section):nullptr;
        if(!Part || Part->ProcIndexBuffer.Num()<Threshold*3)return;
        if(!Panel.FloorIndex)Panel.FloorIndex=MakeShared<FNightFloorIndex>();
        FCells& Grid=Panel.FloorIndex->Sets[Fabric];
        const auto& Points=Part->ProcVertexBuffer;
        const auto& Faces=Part->ProcIndexBuffer;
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

void FNightArchitecture::Dress(USceneComponent* Root,int& Start)
{
    // Each panel keeps its own section. The proxy joins adjacent visible
    // ranges on the GPU and takes a single visibility mask on a break.
    // All of a building shares one material, so relief costs no extra draw.
    const bool Carved=UNightFacade::Carved();
#if !UE_BUILD_SHIPPING
    const bool Opening=Start==0;
#endif
    TArray<FNightPanel*,TInlineAllocator<32>> Dressed;
    UNightFacade* Batch=nullptr;
    FVector First=FVector::ZeroVector;
    int Part=0;
    int Points=0;
    for(;Start<Panels.Num();++Start)
    {
        auto& P=Panels[Start];
        if(!P.Paint || P.Paint->P.IsEmpty())continue;
        FVector Origin=P.Paint->P[0];
        if(!Batch)
        {
            First=Origin;
            Batch=NewObject<UNightFacade>(Root->GetOwner(),NAME_None,RF_Transient);
            Batch->SetupAttachment(Root);
            Batch->SetMobility(EComponentMobility::Static);
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetGenerateOverlapEvents(false);
            Batch->SetCanEverAffectNavigation(false);
        }
        else if(Part>=24 || Points>43000 || FVector::DistSquared(Origin,First)>FMath::Square(3400.))break;
        P.Section=Part++;
        P.Model=Batch;
        Points+=P.Paint->P.Num();
        P.Paint->Section(Batch,P.Section,Carved?TEXT("Masonry"):TEXT("Lacquer"));
        if(P.Cloth && P.Cloth->P.Num())
        {
            P.ClothSection=Part++;
            Points+=P.Cloth->P.Num();
            P.Cloth->Section(Batch,P.ClothSection,TEXT("Breeze"));
        }
        Dressed.Add(&P);
    }
    // Square metres by surface, a row for each panel. Only development builds keep count.
    constexpr int Skins=UNightFacade::Surfaces;
    TArray<double> Areas;
#if !UE_BUILD_SHIPPING
    if(Carved)Areas.SetNumZeroed(Dressed.Num()*Skins);
#endif
    // The sections exist now and nothing has been drawn yet. Every panel is engraved
    // from its own source mesh, in double precision, before that is let go.
    ParallelFor(Dressed.Num(),[&](int J)
    {
        auto& Panel=*Dressed[J];
        if(Carved)Batch->Engrave(Panel,Areas.IsEmpty()?nullptr:&Areas[J*Skins]);
        FNightFloorIndex::Build(Panel,*Batch,false);
        if(Panel.ClothSection>=0)FNightFloorIndex::Build(Panel,*Batch,true);
    });
    for(FNightPanel* Panel:Dressed)
    {
        Panel->Paint.Reset();
        Panel->Cloth.Reset();
    }
    if(Batch)Batch->RegisterComponent();
#if !UE_BUILD_SHIPPING
    static double Cover[Skins];
    if(Opening)FMemory::Memzero(Cover);
    for(int J=0;J<Areas.Num();++J)Cover[J%Skins]+=Areas[J];
    if(Carved && Start>=Panels.Num())
        UE_LOG(LogTemp,Display,TEXT("Night masonry in square metres.%s"),*UNightFacade::Census(Cover));
#endif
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

void ANightIsland::Restore()
{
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

bool ANightIsland::Strike(int Id,int Damage,FVector Point,FVector Normal)
{
    auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !State->HasAuthority() || State->Island!=this || !Ready() ||
       (State->Phase!=ENightPhase::Drop && State->Phase!=ENightPhase::Battle))return false;
    TArray<int> Changes;
    Architecture.Strike(Id,Damage,Changes);
    if(!Changes.Num())return false;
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
    State->Splinters(Stamp,SplinterIds,Point,Normal,!Architecture.IsLive(Id));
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
    FVector_NetQuantize Point,FVector_NetQuantizeNormal Normal,bool Broken)
{
    if(Island && Round==RoundStamp() && Island->Ready() && GetNetMode()!=NM_DedicatedServer)
        Island->Fracture(Groups,Point,Normal,Seed,Broken);
}

void ANightIsland::Fracture(TConstArrayView<uint16> Groups,FVector Point,FVector Out,int Seed,bool Broken)
{
    for(int I=0;I<Groups.Num();++I)
    {
        if(!Architecture.Panels.IsValidIndex(Groups[I]))continue;
        const auto& P=Architecture.Panels[Groups[I]];
        if(!P.Boxes.Num())continue;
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
        Rubble.Impact(Landscape,B,P.Type,Point,I?FVector::ZeroVector:Out,Seed,Broken);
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
