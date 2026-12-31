#include "NightChecks.h"
#include "NightHouseRoute.h"
#include "Wardrobe.h"
#if !UE_BUILD_SHIPPING
#include "NightAtlas.h"
#include "NightSkyDrive.h"
#include "NightCartography.h"
#include "NightScarps.h"
#include "NightTile.h"
#include "NightChest.h"
#include "NightFighter.h"
#include "NightIsland.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightSupply.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/FileHelper.h"
#include "Materials/MaterialInstanceDynamic.h"

// Bring down every upper floor on the production map and put it back, twice.
// Each raised room is stocked and looted, then loses its supports one at a time
// to real hammer blows. All that lies between the rounds is the reset players
// get, so anything it leaves behind will spoil the second.
namespace NightChecks::Demolition
{
using V=FVector;
constexpr int Blow=90;       // one hammer contact, as in the loft test
constexpr double Storey=64.; // anything less is settling, and earns no coverage

// A support, with the nearest wall that does not lean on it.
struct FProp
{
    int Id,Beside;
    double Gap;
};
struct FLoft
{
    int Room=INDEX_NONE,Site=0,Loot=0;
    V Stand=V::ZeroVector;
    TArray<FProp> Props;
    TArray<V> Spill;
};
struct FTally
{
    V Spot=V::ZeroVector;
    int Rooms=0,Blows=0,Walls=0,Cases=0,Pickups=0;
};
struct FScar
{
    int Panel;
    FHitResult Hit;
};

struct FTrial
{
    UWorld& World;
    ANightMode& Mode;
    ANightState& State;
    ANightIsland& Land;
    const FNightArchitecture& A;
    TFunctionRef<void(ANightFighter&)> Swing;
    const FCollisionObjectQueryParams Fixed;
    FCollisionQueryParams Query;
    ANightFighter* Fighter=nullptr;
    TArray<FLoft> Lofts;
    TMap<int,FTally> Kinds;
    TArray<int> HP;               // what every panel ought to have left
    TArray<int> Story[2];         // panels in the order they went
    TArray<V> Rest[2];            // where each case and pickup came to lie
    TArray<FScar> Scars;          // hits taken on supports before they broke
    TArray<FVector2D> Posts,Ways; // supports on the bots' chart, and the way around them
    FString CSV=TEXT("type,id,kind,edition,x,y,z,localX,localY,localZ,panel,info\n");
    int Round=0,Errors=0,Remote=0;

    FTrial(UWorld& InWorld,ANightMode& InMode,ANightState& InState,ANightIsland& InLand,TFunctionRef<void(ANightFighter&)> InSwing)
        :World(InWorld),Mode(InMode),State(InState),Land(InLand),A(InLand.Architecture),Swing(InSwing),Fixed(ECC_WorldStatic){}

    static int Lot(V Point)
    {
        const auto& Sites=NightReach::Lots();
        int Best=0;
        for(int I=1;I<Sites.Num();++I)
            if(V::DistSquaredXY(Point,Sites[I].Origin)<V::DistSquaredXY(Point,Sites[Best].Origin))Best=I;
        return Best;
    }
    void Note(const TCHAR* Type,int Index,V Point,int Panel,int Info=0,bool Failed=true)
    {
        const auto& Owner=NightReach::Lots()[Lot(Point)];
        const V P=FQuat(V::UpVector,Owner.Yaw).UnrotateVector(Point-Owner.Origin);
        const FString Line=FString::Printf(TEXT("%s,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d"),Type,Index,
            Owner.Kind,Owner.Edition,Point.X,Point.Y,Point.Z,P.X,P.Y,P.Z,Panel,Info);
        CSV+=Line+LINE_TERMINATOR;
        if(Failed && ++Errors<=10)UE_LOG(LogTemp,Display,TEXT("Demolition issue %s"),*Line);
    }
    V Where(int Id) const
    {
        const auto& Boxes=A.Panels[Id].Boxes;
        return Boxes.IsEmpty()?V::ZeroVector:Land.Obstacles[Boxes[0]].Center;
    }

    // Half the height of a box, however it is turned.
    static double Rise(const FNightBlock& B){return B.Rotation.UnrotateVector(V::UpVector).GetAbs()|B.Extent;}
    static V Onto(const FNightBlock& B,V P)
    {
        return B.Center+B.Rotation.RotateVector(B.Rotation.UnrotateVector(P-B.Center).BoundToBox(-B.Extent,B.Extent));
    }
    // Step back and forth between two boxes until neither can come any closer.
    static double Apart(const FNightBlock& One,const FNightBlock& Two)
    {
        V P=One.Center,Q=Onto(Two,P);
        for(int K=0;K<12;++K){P=Onto(One,Q);Q=Onto(Two,P);}
        return V::Distance(P,Q);
    }
    bool Leans(int Id,int Root,int Depth=8) const
    {
        if(Depth>0)for(int Next:A.Panels[Id].Supports)if(Next==Root || Leans(Next,Root,Depth-1))return true;
        return false;
    }
    FProp Beside(int Id) const
    {
        FProp Prop{Id,INDEX_NONE,120.};
        for(int Shape:A.Panels[Id].Boxes)
        {
            const auto& B=Land.Obstacles[Shape];
            for(const auto& Other:Land.Obstacles)
            {
                if(Other.Panel==Id || !A.Panels.IsValidIndex(Other.Panel) ||
                   V::DistSquared(B.Center,Other.Center)>FMath::Square(B.Extent.Size()+Other.Extent.Size()+Prop.Gap))continue;
                // Waist high and wider than a post, so the wall below a window counts.
                const auto& P=A.Panels[Other.Panel];
                if(P.Type>ENightPart::Glass || P.Wild || P.Paving || Rise(Other)<45. ||
                   FMath::Max(Other.Extent.X,Other.Extent.Y)<20. || Leans(Other.Panel,Id))continue;
                const double D=Apart(B,Other);
                if(D<Prop.Gap){Prop.Beside=Other.Panel;Prop.Gap=D;}
            }
        }
        return Prop;
    }

    // Read the targets from the map, so that a building can change its panels,
    // floors or rooms without a visit to this file.
    void Plan()
    {
        for(int I=0;I<A.Rooms.Num();++I)
        {
            const auto& Room=A.Rooms[I];
            if(Room.Floor==INDEX_NONE)continue;
            auto& Loft=Lofts.AddDefaulted_GetRef();
            Loft.Room=I;
            Loft.Site=Lot(Room.Foot);
            const V Front=Room.Foot+Room.Facing.GetAxisX()*136.;
            double Best=DBL_MAX;
            for(const auto& Walk:A.Walks)
            {
                if(Walk.IsEmpty())continue;
                const double D=V::DistSquared(Front,Walk.Last());
                if(D<Best){Best=D;Loft.Stand=Walk.Last();}
            }
            for(int Id:A.Panels[Room.Floor].Supports)Loft.Props.Add(Beside(Id));
            // A slab bedded on the land has nothing to knock away but itself.
            if(Loft.Props.IsEmpty())Loft.Props.Add(Beside(Room.Floor));
            Loft.Props.StableSort([](const FProp& L,const FProp& R){return L.Gap<R.Gap;});
            for(const FProp& Prop:Loft.Props)
            {
                Posts.Add(FVector2D(Where(Prop.Id)));
                Ways.Add(Land.Footpaths.Destination(Posts.Last()));
            }
            auto& Tally=Kinds.FindOrAdd(NightReach::Lots()[Loft.Site].Kind);
            if(!Tally.Rooms++)Tally.Spot=Room.Foot;
        }
        Kinds.KeySort(TLess<int>());
        // Work down through each building. From the bottom, the first floor to go
        // would take the rooms above it before their turn.
        Lofts.StableSort([this](const FLoft& L,const FLoft& R)
        {
            return L.Site==R.Site?A.Rooms[L.Room].Foot.Z>A.Rooms[R.Room].Foot.Z:L.Site<R.Site;
        });
    }

    // The rule of the kit, worked out again from the supports alone. A part stands
    // while any one of them does, and a cord needs both of its ends.
    void Cascade()
    {
        for(bool Again=true;Again;)
        {
            Again=false;
            for(int Id=0;Id<HP.Num();++Id)
            {
                const auto& P=A.Panels[Id];
                if(!HP[Id] || P.Supports.IsEmpty())continue;
                int Held=0;
                for(int Root:P.Supports)Held+=HP[Root]>0;
                if(P.NeedsBoth?Held==2:Held>0)continue;
                HP[Id]=0;
                Again=true;
            }
        }
    }
    // Nothing on the island may lose health that the blows do not account for.
    bool Audit()
    {
        bool Agreed=true;
        for(int Id=0;Id<HP.Num();++Id)
        {
            const int Real=A.Panels[Id].Remaining;
            if(Real==HP[Id])continue;
            Note(TEXT("health"),HP[Id],Where(Id),Id,Real);
            HP[Id]=Real;
            Agreed=false;
        }
        return Agreed;
    }

    // Ask the physics scene itself, with a line through the middle of the box from
    // face to face. Flags and health could agree on a wall that stops nobody.
    bool Blocks(int Shape,FHitResult* Found=nullptr) const
    {
        const auto& B=Land.Obstacles[Shape];
        const int Thin=B.Extent.X<=B.Extent.Y?(B.Extent.X<=B.Extent.Z?0:2):(B.Extent.Y<=B.Extent.Z?1:2);
        V Reach=V::ZeroVector;
        Reach[Thin]=B.Extent[Thin]+2.;
        Reach=B.Rotation.RotateVector(Reach);
        TArray<FHitResult> Hits;
        World.LineTraceMultiByObjectType(Hits,B.Center+Reach,B.Center-Reach,Fixed);
        for(const FHitResult& Hit:Hits)
        {
            V Middle=V::ZeroVector,Half=V::ZeroVector;
            if(const auto* Group=Cast<UInstancedStaticMeshComponent>(Hit.GetComponent()))
            {
                FTransform At;
                if(!Group->GetInstanceTransform(Hit.Item,At,true))continue;
                Middle=At.GetLocation();
                Half=At.GetScale3D()*50.;
            }
            else if(const auto* Single=Cast<UBoxComponent>(Hit.GetComponent()))
            {
                Middle=Single->GetComponentLocation();
                Half=Single->GetScaledBoxExtent();
            }
            if(!Middle.Equals(B.Center,.05) || !Half.Equals(B.Extent,.05))continue;
            if(Found)*Found=Hit;
            return true;
        }
        return false;
    }
    // Its flags, its bodies and its picture must agree on whether a panel is there.
    void Bodies(int Id,bool Live)
    {
        const auto& P=A.Panels[Id];
        for(int Shape:P.Boxes)
        {
            const auto& B=Land.Obstacles[Shape];
            if(B.Gone!=Live && Blocks(Shape)==Live)continue;
            Note(Live?TEXT("missing"):TEXT("ghost"),Id,B.Center,Id,Shape);
            return;
        }
        // Banners and lanterns are drawn apart from the panel that carries them.
        const auto* Model=P.Model.Get();
        if(Model && (Model->IsMeshSectionVisible(P.Section)!=Live ||
           (P.ClothSection!=INDEX_NONE && Model->IsMeshSectionVisible(P.ClothSection)!=Live)))
            Note(TEXT("picture"),Id,Where(Id),Id,P.Section);
    }
    bool Lies(const AActor& Thing,double Slack) const
    {
        FHitResult Hit;
        const V Base=Thing.GetActorLocation();
        const V Top=Base+V(0,0,5),Bottom=Base-V(0,0,Slack);
        if(Thing.IsA<ANightSupply>() && World.LineTraceSingleByChannel(Hit,Top,Bottom,ECC_Visibility))
        {
            // A supply may sit on a lid. Verify that this particular
            // chest has solid ground as well. Reject any other actor.
            if(auto* Catcher=Cast<ANightChest>(Hit.GetActor()))
                return Hit.ImpactNormal.Z>.8 && Lies(*Catcher,7.);
        }
        return World.LineTraceSingleByObjectType(Hit,Top,Bottom,Fixed);
    }

    // Find where a player could stand to reach this part. It takes a floor, room
    // for the capsule, and the hammer's own reticle on the right panel.
    bool Approach(int Id)
    {
        const FCollisionShape Capsule=FCollisionShape::MakeCapsule(38,88);
        for(int Shape:A.Panels[Id].Boxes)
        {
            const auto& B=Land.Obstacles[Shape];
            const V Inset=(B.Extent-V(6.)).ComponentMax(B.Extent*.5);
            const double Low=B.Center.Z-Rise(B);
            for(double Gap:{80.,130.})
            for(double Level:{Low+150.,B.Center.Z,Low-10.})
            for(double Along:{0.,.55,-.55,.9,-.9})
            for(int Side=0;Side<4;++Side)
            {
                const double Out=Side&1?-1.:1.;
                V Spot=Side<2?V(Along*B.Extent.X,Out*(B.Extent.Y+Gap),0):V(Out*(B.Extent.X+Gap),Along*B.Extent.Y,0);
                Spot=B.Center+B.Rotation.RotateVector(Spot);
                Spot.Z=Level;
                FHitResult Floor;
                if(!World.LineTraceSingleByObjectType(Floor,Spot,Spot-V(0,0,420),Fixed) ||
                   Floor.bStartPenetrating || Floor.ImpactNormal.Z<.75)continue;
                const V Stand=Floor.ImpactPoint+V(0,0,94);
                if(World.OverlapBlockingTestByChannel(Stand,FQuat::Identity,ECC_Pawn,Capsule,Query))continue;
                Fighter->SetActorLocation(Stand,false,nullptr,ETeleportType::TeleportPhysics);
                const V Eye=Fighter->AimOrigin();
                const V Mark=B.Center+B.Rotation.RotateVector(B.Rotation.UnrotateVector(Eye-B.Center).BoundToBox(-Inset,Inset));
                Fighter->BotLook=(Mark-Eye).Rotation();
                if(Fighter->ToolTarget()==Id)return true;
            }
        }
        return false;
    }
    // Swing until it goes. Out of reach, the server takes the same blows directly
    // and the report says so.
    void Break(int Id,FTally& Tally)
    {
        const V Spot=Where(Id);
        const TArray<int> Was=HP;
        FHitResult Hit;
        Bodies(Id,true);
        if(!A.Panels[Id].Boxes.IsEmpty() && Blocks(A.Panels[Id].Boxes[0],&Hit))Scars.Add({Id,Hit});
        const bool Reached=Approach(Id);
        if(!Reached)
        {
            ++Remote;
            Note(TEXT("remote"),Id,Spot,Id,HP[Id],false);
        }
        auto Take=[&](int Amount,bool ByHand)
        {
            HP[Id]=FMath::Max(0,HP[Id]-Amount);
            if(!HP[Id])Cascade();
            if(ByHand)Swing(*Fighter);
            else Land.Strike(Id,Amount,Spot,V::UpVector);
            for(const auto& Box:Mode.Chests)
                if(IsValid(Box) && !Box->CheckDescent())Note(TEXT("descent"),Id,Box->GetActorLocation(),Box->Footing);
            for(const auto& Parcel:Mode.Items)
                if(IsValid(Parcel) && !Parcel->CheckDescent())Note(TEXT("parcel"),Id,Parcel->GetActorLocation(),-1);
            return Audit();
        };
        bool Agreed=true;
        while(Agreed && HP[Id]>0)
        {
            Agreed=Take(Blow,Reached);
            if(Reached)++Tally.Blows;
        }
        // A stray blow has been reported by now. Finish the job regardless.
        if(HP[Id]>0)Take(HP[Id],false);
        for(int Other=0;Other<HP.Num();++Other)
        {
            if(!Was[Other] || HP[Other])continue;
            Story[Round].Add(Other);
            Bodies(Other,false);
        }
        if(Land.Breakable(Hit)!=INDEX_NONE)Note(TEXT("queued"),Id,Spot,Id,Land.Breakable(Hit));
    }

    // Fill every room, as the walking test does, and empty the raised ones. The
    // second round also proves that each socket got its floor and its space back.
    bool Stock()
    {
        if(!Mode.Chests.IsEmpty() || !Mode.Items.IsEmpty() || !Mode.Fighters.IsEmpty())
        {
            UE_LOG(LogTemp,Error,TEXT("Demolition needs an empty test room before stocking"));
            return false;
        }
        State.Phase=ENightPhase::Battle;
        State.Match=FString::Printf(TEXT("Demolition-%d"),Round+1);
        Land.Update(State,1.f/60.f);
        Note(TEXT("round"),Round+1,V::ZeroVector,-1,Lofts.Num(),false);
        HP.Reset();
        for(const auto& P:A.Panels)HP.Add(P.Strength);
        Audit();
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for(int I=0;I<A.Rooms.Num();++I)
        {
            const auto& Room=A.Rooms[I];
            FHitResult Hit;
            if(!World.LineTraceSingleByObjectType(Hit,Room.Foot+V(0,0,15),Room.Foot-V(0,0,32),Fixed) || Land.Breakable(Hit)!=Room.Floor)
                Note(TEXT("floor"),I,Room.Foot,Room.Floor,Land.Breakable(Hit));
            if(World.OverlapBlockingTestByChannel(Room.Foot+V(0,0,44),Room.Facing,ECC_Pawn,FCollisionShape::MakeBox(V(44,52,39))))
                Note(TEXT("case"),I,Room.Foot,Room.Floor);
            auto* Chest=World.SpawnActor<ANightChest>(Room.Foot+V(0,0,1),Room.Facing.Rotator(),Spawn);
            if(!Chest)return false;
            Chest->Socket=I;
            Chest->Footing=Room.Floor;
            Mode.Chests.Add(Chest);
        }
        Fighter=World.SpawnActor<ANightFighter>(V(0,0,20000),FRotator::ZeroRotator,Spawn);
        if(!Fighter)return false;
        Mode.Fighters.Add(Fighter);
        Fighter->Enter(TEXT("tester"),TEXT("Builder"),TEXT("sol"),false,112);
        Fighter->EquipRangePistol();
        Fighter->Gliding=false;
        Fighter->Bot=true;
        Fighter->GetCharacterMovement()->StopMovementImmediately();
        Query=FCollisionQueryParams(SCENE_QUERY_STAT(Demolition),false,Fighter);
        for(FLoft& Loft:Lofts)
        {
            auto* Chest=Mode.Chests[Loft.Room].Get();
            Fighter->SetActorLocation(Loft.Stand+V(0,0,94),false,nullptr,ETeleportType::TeleportPhysics);
            Loft.Loot=Mode.Items.Num();
            Loft.Spill.Reset();
            const bool First=Chest->Open(Fighter),Second=Chest->Open(Fighter);
            for(int J=Loft.Loot;J<Mode.Items.Num();++J)Loft.Spill.Add(Mode.Items[J]->GetActorLocation());
            if(!First || Second || Loft.Spill.Num()!=2)
                Note(TEXT("latch"),Loft.Room,Loft.Stand,A.Rooms[Loft.Room].Floor,Loft.Spill.Num());
        }
        return true;
    }

    void Collapse(const FLoft& Loft)
    {
        const auto& Room=A.Rooms[Loft.Room];
        const ANightChest& Chest=*Mode.Chests[Loft.Room];
        const V Perch=Room.Foot+V(0,0,1);
        FTally& Tally=Kinds[NightReach::Lots()[Loft.Site].Kind];
        for(const FProp& Prop:Loft.Props)
        {
            // Either may have gone already, with a room that shared it.
            if(!HP[Room.Floor] || !HP[Prop.Id])continue;
            Break(Prop.Id,Tally);
            if(Prop.Beside!=INDEX_NONE && HP[Prop.Beside]>0)
            {
                Bodies(Prop.Beside,true);
                ++Tally.Walls;
            }
            // One support is enough. The slab and its case wait for the last.
            if(!HP[Room.Floor])continue;
            Bodies(Room.Floor,true);
            if(Chest.Footing!=Room.Floor || !Chest.GetActorLocation().Equals(Perch,.5))
                Note(TEXT("early"),Loft.Room,Chest.GetActorLocation(),Room.Floor,Prop.Id);
        }
        // It must come down onto something that is really there. How far depends on
        // the building, so the distance is on record and only a storey counts.
        const V Now=Chest.GetActorLocation();
        const double Drop=Perch.Z-Now.Z;
        const bool Fell=!HP[Room.Floor] && Drop>0. && Lies(Chest,7.) && (Chest.Footing==INDEX_NONE || A.IsLive(Chest.Footing));
        Note(Fell?TEXT("fell"):TEXT("collapse"),Loft.Room,Now,Room.Floor,int(Drop),!Fell);
        if(Fell && Drop>=Storey)++Tally.Cases;
        // Production leaves a pickup alone if the next surface is within 9 cm.
        for(int J=0;J<Loft.Spill.Num();++J)
        {
            const ANightSupply& Item=*Mode.Items[Loft.Loot+J];
            const double Fall=Loft.Spill[J].Z-Item.GetActorLocation().Z;
            if(!Lies(Item,9.5))Note(TEXT("float"),Loft.Room,Item.GetActorLocation(),Room.Floor,int(Fall));
            else if(Fall>=Storey)++Tally.Pickups;
        }
    }

    // With all the lofts down, look over the whole island once.
    void Sweep()
    {
        // Leave some of what still stands hurt. A reset has to heal that as well.
        for(int Id=0;Id<HP.Num();Id+=41)
        {
            if(HP[Id]<=27)continue;
            HP[Id]-=27;
            Land.Strike(Id,27,Where(Id),V::UpVector);
        }
        Audit();
        // A late player rebuilds the damage from this log and nothing else.
        int Worn=0;
        for(int Id=0;Id<HP.Num();++Id)
        {
            if(HP[Id]==A.Panels[Id].Strength)continue;
            ++Worn;
            const int* Row=State.Damage.Indices.Find(Id);
            const FNightWear* Edit=Row && State.Damage.Items.IsValidIndex(*Row)?&State.Damage.Items[*Row]:nullptr;
            if(!Edit || Edit->Panel()!=Id || Edit->Health()!=HP[Id] || Edit->Round!=State.RoundStamp())
                Note(TEXT("wear"),HP[Id],Where(Id),Id,Edit?Edit->Health():-1);
        }
        if(Worn!=State.Damage.Items.Num())Note(TEXT("edits"),Worn,V::ZeroVector,-1,State.Damage.Items.Num());
        // The next frame lets the bots through.
        Land.Update(State,1.f/60.f);
        int Opened=0;
        for(int I=0;I<Posts.Num();++I)if(!Land.Footpaths.Destination(Posts[I]).Equals(Ways[I],1.))++Opened;
        if(!Opened)Note(TEXT("closed"),Round+1,V::ZeroVector,-1,Posts.Num());
        for(int I=0;I<Mode.Chests.Num();++I)
        {
            const ANightChest& Chest=*Mode.Chests[I];
            const auto& Room=A.Rooms[I];
            const V Now=Chest.GetActorLocation();
            Rest[Round].Add(Now);
            if(Room.Floor==INDEX_NONE && !Now.Equals(Room.Foot+V(0,0,1),.5))Note(TEXT("moved"),I,Now,-1);
            if(!Lies(Chest,7.) || (Chest.Footing!=INDEX_NONE && !A.IsLive(Chest.Footing)))Note(TEXT("hanging"),I,Now,Chest.Footing);
            for(int J=0;J<I;++J)
            {
                const V Gap=Now-Mode.Chests[J]->GetActorLocation();
                if(Gap.Size2D()<86. && FMath::Abs(Gap.Z)<38.)Note(TEXT("stacked"),I,Now,Chest.Footing,J);
            }
        }
        for(int I=0;I<Mode.Items.Num();++I)
        {
            const V Now=Mode.Items[I]->GetActorLocation();
            Rest[Round].Add(Now);
            if(!Lies(*Mode.Items[I],9.5))Note(TEXT("litter"),I,Now,-1);
        }
    }

    // The very call that ends a match. Nothing from this round may outlive it.
    void Reset()
    {
        Fighter=nullptr;
        Mode.ClearIsland();
        int Stale=Mode.Chests.Num()+Mode.Items.Num()+Mode.Fighters.Num()+State.Damage.Items.Num()+State.Damage.Indices.Num();
        for(TActorIterator<ANightChest> It(&World);It;++It)++Stale;
        for(TActorIterator<ANightSupply> It(&World);It;++It)++Stale;
        for(TActorIterator<ANightFighter> It(&World);It;++It)++Stale;
        if(Stale)Note(TEXT("leftover"),Round+1,V::ZeroVector,-1,Stale);
        for(int Id=0;Id<HP.Num();++Id)HP[Id]=A.Panels[Id].Strength;
        Audit();
        for(int Id:Story[Round])Bodies(Id,true);
        for(const auto& B:Land.Obstacles)if(B.Gone)Note(TEXT("gone"),Round+1,B.Center,B.Panel);
        // A hit that was in flight still means the same panel in a rematch.
        for(const FScar& Scar:Scars)
            if(Land.Breakable(Scar.Hit)!=Scar.Panel)Note(TEXT("queued"),Scar.Panel,Scar.Hit.ImpactPoint,Scar.Panel,Land.Breakable(Scar.Hit));
        Scars.Reset();
        for(int I=0;I<Posts.Num();++I)
            if(!Land.Footpaths.Destination(Posts[I]).Equals(Ways[I],.01))Note(TEXT("chart"),I,V(Posts[I],0.),-1);
    }

    bool Play(int Index)
    {
        Round=Index;
        if(!Stock())return false;
        for(const FLoft& Loft:Lofts)Collapse(Loft);
        Sweep();
        Reset();
        return true;
    }
    // Two rounds on a clean island are the same round. Every kind of building must
    // also have been struck by hand, beside a wall that held, and have dropped both
    // a case and a pickup by a storey.
    void Judge()
    {
        int First=0;
        while(Story[0].IsValidIndex(First) && Story[1].IsValidIndex(First) && Story[0][First]==Story[1][First])++First;
        if(First<FMath::Max(Story[0].Num(),Story[1].Num()))
        {
            const int Id=Story[Story[0].IsValidIndex(First)?0:1][First];
            Note(TEXT("repeat"),First,Where(Id),Id,Story[1].Num()-Story[0].Num());
        }
        if(Rest[0].Num()!=Rest[1].Num())Note(TEXT("count"),Rest[0].Num(),V::ZeroVector,-1,Rest[1].Num());
        for(int I=0;I<FMath::Min(Rest[0].Num(),Rest[1].Num());++I)
            if(!Rest[0][I].Equals(Rest[1][I],.1))Note(TEXT("drift"),I,Rest[1][I],-1,int(V::Distance(Rest[0][I],Rest[1][I])));
        for(const auto& Pair:Kinds)
        {
            const FTally& T=Pair.Value;
            UE_LOG(LogTemp,Display,TEXT("Demolition kind %d. %d raised rooms. Over both rounds %d blows, %d neighbours held, %d cases and %d pickups fell."),
                Pair.Key,T.Rooms,T.Blows,T.Walls,T.Cases,T.Pickups);
            if(!T.Blows || !T.Walls || !T.Cases || !T.Pickups)Note(TEXT("coverage"),Pair.Key,T.Spot,-1,T.Blows);
        }
    }
};

static bool Run(UWorld& World,ANightMode& Mode,ANightState& State,ANightIsland& Land,TFunctionRef<void(ANightFighter&)> Swing)
{
    const double Began=FPlatformTime::Seconds();
    FTrial Trial(World,Mode,State,Land,Swing);
    Trial.Plan();
    bool Played=!Trial.Lofts.IsEmpty();
    for(int Round=0;Played && Round<2;++Round)Played=Trial.Play(Round);
    if(Played)Trial.Judge();
    const bool Wrote=FFileHelper::SaveStringToFile(Trial.CSV,*(FPaths::ProjectSavedDir()/TEXT("Demolition.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Demolition tests. %d raised rooms in %d kinds of building. %d and %d panels down in two rounds, %d supports out of reach. %d issues in %.0f ms."),
        Trial.Lofts.Num(),Trial.Kinds.Num(),Trial.Story[0].Num(),Trial.Story[1].Num(),Trial.Remote,Trial.Errors,1000.*(FPlatformTime::Seconds()-Began));
    return Played && Wrote && !Trial.Errors;
}

// Shoot the primary furnishings, then their neighbours. Keep every
// preceding room in the test so stale collision also fails the check.
static bool Rooms(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    struct FFixture { V Foot; int Owner,Ceiling; bool Low; };
    TArray<FFixture> Pieces;
    TSet<int> Owners;
    auto HitPart=[&](V From,V To)
    {
        FHitResult Hit;
        return World.LineTraceSingleByChannel(Hit,Hotel.TransformPosition(From),Hotel.TransformPosition(To),ECC_Visibility)?
            Land.Breakable(Hit):INDEX_NONE;
    };
    auto Probe=[&](V Foot,bool Low=false){return HitPart(Foot+V(0,0,Low?192.:322.),Foot+V(0,0,7.));};
    auto Overhead=[&](V Foot){return HitPart(Foot+V(0,0,194.),Foot+V(0,0,341.));};
    const auto Shape=FCollisionShape::MakeCapsule(40.,88.);
    TMap<int,V> Caps;
    int Lanes=0,Pianos=0;
    for(int Level=0;Level<11;++Level)for(int Side:{-1,1})for(int I=0;I<(Level<8?3:2);++I)
    {
        const double X=(I-(Level<8?1.:.5))*860.,Mirror=(I&1)?1.:-1.;
        auto Local=[&](double U,double Y,double Z=0.){return V(X+U*Mirror,Y*Side,Z+380.*Level);};
        int OtherHalf=INDEX_NONE;
        for(double U:{-215.,215.})
        {
            const V Anchor=Local(U,897.,360.);
            const int SlabId=HitPart(Anchor-V(0,0,12.),Anchor+V(0,0,10.));
            if(!A.IsLive(SlabId))return false;
            const auto& Panel=A.Panels[SlabId];
            if(Panel.Type!=ENightPart::Floor && Panel.Type!=ENightPart::Roof)return false;
            if(OtherHalf!=INDEX_NONE && (OtherHalf!=SlabId)!=(Level==7))return false;
            OtherHalf=SlabId;
            Caps.Add(SlabId,Anchor);
            if(auto* Surface=Panel.Model.Get())
            {
                const auto* Face=Surface->GetProcMeshSection(Panel.Section);
                if(!Face || !Surface->IsMeshSectionVisible(Panel.Section))return false;
                // Find the actual trim on this half of this panel. The
                // structural deck has no vertices below its lower face.
                int Detail=0;
                for(const auto& Vertex:Face->ProcVertexBuffer)
                {
                    const V Here=Hotel.InverseTransformPosition(Surface->GetComponentTransform().TransformPosition(Vertex.Position));
                    const V Delta=Here-Anchor;
                    if(Delta.Z<-2. && Delta.Z>-26. && FMath::Abs(Delta.X)<215. && FMath::Abs(Delta.Y)<260.)++Detail;
                }
                if(Detail<16)
                {
                    UE_LOG(LogTemp,Error,TEXT("Missing ceiling at %s. Slab %d had %d trim vertices"),*Anchor.ToString(),SlabId,Detail);
                    return false;
                }
            }
            else if(FApp::CanEverRender())return false;
        }
        for(double U:{-90.,90.})
        {
            FHitResult Hit;
            if(World.SweepSingleByChannel(Hit,Hotel.TransformPosition(Local(U,392.,95.)),
                Hotel.TransformPosition(Local(U,1103.,95.)),FQuat::Identity,ECC_Pawn,Shape))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire aisle blocked at %s"),*Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString());
                return false;
            }
            ++Lanes;
        }
        bool Valid=true;
        auto Add=[&](double U,double Y,bool Low=false)
        {
            const V P=Local(U,Y);
            const int Id=Probe(P,Low);
            if(!A.IsLive(Id) || A.Panels[Id].Type!=ENightPart::Prop || Owners.Contains(Id))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire fixture at %s returned %d"),*P.ToString(),Id);
                Valid=false;
            }
            Owners.Add(Id);
            Pieces.Add({P,Id,INDEX_NONE,Low});
            return Id;
        };
        auto Hang=[&](double U,double Y)
        {
            const V P=Local(U,Y);
            const int Id=Overhead(P),Root=HitPart(P+V(0,0,345.),P+V(0,0,371.));
            if(!A.IsLive(Id) || !A.IsLive(Root) || A.Panels[Id].Type!=ENightPart::Prop ||
               Owners.Contains(Id) || !A.Panels[Id].Supports.Contains(Root) ||
               (A.Panels[Root].Type!=ENightPart::Floor && A.Panels[Root].Type!=ENightPart::Roof))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire overhead at %s returned %d, ceiling %d"),*P.ToString(),Id,Root);
                Valid=false;
            }
            Pieces.Add({P,Id,Root,false});
            Owners.Add(Id);
        };
        const int Layout=(Level*5+I*2+(Side>0?1:0))%8;
        if(Layout==6 || (Level%3==1 && Layout!=3 && Layout!=4))Add(305.,406.);
        switch(Layout)
        {
            case 0:Add(277.,978.);Add(-277.,1140.);Add(-277.,640.);break;
            case 1:Add(277.,920.);Add(-305.,800.);break;
            case 2:Add(277.,700.);Add(-238.,690.);Add(-277.,1090.);Add(319.,1065.);break;
            case 3:
                Add(-270.,800.);Add(316.,805.);
                Hang(-259.,1000.);Hang(277.,850.);
                break;
            case 4:
                Add(-373.,800.);Add(-288.,650.);Add(-288.,950.);Add(321.,1080.,true);
                Hang(277.,1100.);
                break;
            case 5:
            {
                const int Keys=Add(275.,891.);
                Add(-274.,1094.);
                Add(-281.,646.);
                // Across the open side, a low shot passes under the lid.
                // The same shot ten centimetres higher strikes the lid.
                if(HitPart(Local(178.,942.,151.),Local(264.,942.,151.))!=INDEX_NONE ||
                   HitPart(Local(178.,942.,161.),Local(264.,942.,161.))!=Keys ||
                   Probe(Local(275.,794.))!=Keys)return false;
                ++Pianos;
                break;
            }
            case 6:Add(277.,1055.);Add(355.,628.);Add(-383.,830.);Add(-258.,780.);Hang(-256.,972.);break;
            case 7:Add(277.,1000.);Add(314.,793.);Add(-278.,607.);Add(-277.,1100.);break;
        }
        if(!Valid)return false;
    }
    auto Check=[&](int Through)
    {
        for(int I=0;I<Pieces.Num();++I)
        {
            const auto& Item=Pieces[I];
            const int Hit=Item.Ceiling==INDEX_NONE?Probe(Item.Foot,Item.Low):Overhead(Item.Foot);
            if(A.IsLive(Item.Owner)!=(I>Through) || Hit!=(I>Through?Item.Owner:INDEX_NONE))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire fixture %d after %d at %s"),I,Through,*Item.Foot.ToString());
                return false;
            }
        }
        return true;
    };
    for(int I=0;I<Pieces.Num();++I)
    {
        const auto& Item=Pieces[I];
        if(!Land.Strike(Item.Owner,A.Panels[Item.Owner].Strength,Hotel.TransformPosition(Item.Foot+V(0,0,37.)),V::UpVector) ||
           !Check(I))return false;
    }
    State.Damage.Clear();
    Land.Restore();
    if(!Check(-1) || !Pianos || Lanes!=120)return false;
    TSet<int> Ceilings;
    int Fittings=0;
    for(const auto& Item:Pieces)if(Item.Ceiling!=INDEX_NONE)
    {
        ++Fittings;
        if(Ceilings.Contains(Item.Ceiling))continue;
        const int Root=Item.Ceiling;
        Ceilings.Add(Root);
        if(!Land.Strike(Root,A.Panels[Root].Strength,Hotel.TransformPosition(Item.Foot+V(0,0,360.)),V::UpVector))return false;
        // Includes the shorter caps where the top of the tower steps in.
        for(const auto& Other:Pieces)if(Other.Ceiling==Root &&
            (A.IsLive(Other.Owner) || Overhead(Other.Foot)!=INDEX_NONE))return false;
        State.Damage.Clear();
        Land.Restore();
        if(!Check(-1))return false;
    }
    if(Caps.Num()!=62)return false;
    for(const auto& Entry:Caps)
    {
        const int Id=Entry.Key;
        const auto& Panel=A.Panels[Id];
        auto Visible=[&](bool Expected)
        {
            if(auto* Model=Panel.Model.Get())return Model->IsMeshSectionVisible(Panel.Section)==Expected;
            return !FApp::CanEverRender();
        };
        if(!Land.Strike(Id,Panel.Strength,Hotel.TransformPosition(Entry.Value),V::UpVector) ||
           A.IsLive(Id) || !Visible(false))return false;
        State.Damage.Clear();
        Land.Restore();
        if(!A.IsLive(Id) || !Visible(true))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire ceiling. 120 halves and %d supports restored"),Caps.Num());
    UE_LOG(LogTemp,Display,TEXT("Sunspire overhead. %d fixtures on %d ceiling panels broke and reset"),Fittings,Ceilings.Num());
    UE_LOG(LogTemp,Display,TEXT("Sunspire furniture. %d aisles, %d raised piano lids and %d independent props restored"),Lanes,Pianos,Pieces.Num());
    return true;
}

static bool PoolVisible(const ANightIsland& Land,int Basin,bool Live)
{
    if(!Land.Architecture.Panels.IsValidIndex(Basin))return false;
    const auto& Piece=Land.Architecture.Panels[Basin];
    if(Piece.Overlay!=ENightOverlay::Basin)return false;
    const auto* Model=Piece.Model.Get();
    if(!Model)return !FApp::CanEverRender();
    const int Id=Piece.ClothSection;
    return Id!=INDEX_NONE && Land.LightRig.Basins.IsValid() &&
           Model->GetMaterial(Id)==Land.LightRig.Basins.Get() &&
           Model->IsMeshSectionVisible(Id)==Live && Model->IsMeshSectionVisible(Piece.Section)==Live;
}

static bool JetVisible(const ANightIsland& Land,int Id,bool Live)
{
    if(!Land.Architecture.Panels.IsValidIndex(Id))return false;
    const auto& Piece=Land.Architecture.Panels[Id];
    if(Piece.Overlay!=ENightOverlay::Spray)return false;
    const auto* Model=Piece.Model.Get();
    if(!Model)return !FApp::CanEverRender();
    const int Slot=Piece.ClothSection;
    return Slot!=INDEX_NONE && Model->GetMaterial(Slot) &&
           Model->GetMaterial(Slot)==Reef::Material(TEXT("Spray")) &&
           Model->IsMeshSectionVisible(Slot)==Live && Model->IsMeshSectionVisible(Piece.Section)==Live;
}

static bool Herons(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    for(int Side:{-1,1})
    {
        auto At=[&](double X,double Y,double H)
        {
            return Hotel.TransformPosition(V(1990.*Side+X,-1090.+Y,H));
        };
        auto Shot=[&](double X,double H)
        {
            FHitResult Hit;
            return World.LineTraceSingleByChannel(Hit,At(X,400.,H),At(X,-95.,H),ECC_Visibility)?
                Land.Breakable(Hit):INDEX_NONE;
        };
        const int Left=Shot(-222.,143.),Right=Shot(222.,143.),Bowl=Shot(0.,42.);
        if(Left==Right || !JetVisible(Land,Left,true) || !JetVisible(Land,Right,true) ||
           !PoolVisible(Land,Bowl,true))return false;

        auto Verify=[&](int Cut)
        {
            const bool Pool=Cut!=Bowl;
            if(!PoolVisible(Land,Bowl,Pool) || A.IsLive(Bowl)!=Pool ||
                Shot(0.,42.)!=(Pool?Bowl:INDEX_NONE) || Shot(0.,150.)!=INDEX_NONE)return false;
            for(int D:{-1,1})
            {
                const int Id=D<0?Left:Right;
                const bool Live=Pool && Id!=Cut;
                const int Target=Live?Id:INDEX_NONE;
                if(!JetVisible(Land,Id,Live) || A.IsLive(Id)!=Live || Shot(D*222.,143.)!=Target ||
                   Shot(D*174.,209.)!=Target || Shot(D*222.,77.)!=Target || Shot(D*222.,109.)!=INDEX_NONE)
                    return false;
            }
            return true;
        };
        FHitResult Hit;
        if(!Verify(INDEX_NONE) || World.SweepSingleByChannel(Hit,At(-538.,210.,97.),At(538.,210.,97.),
            FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(40.,88.)))return false;
        for(int Cut:{Left,Right,Bowl})
        {
            if(!Land.Strike(Cut,A.Panels[Cut].Strength,At(0.,0.,109.),V::UpVector) || !Verify(Cut))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire lobby pool %d failed after cutting %d"),Side,Cut);
                return false;
            }
            State.Damage.Clear();
            Land.Restore();
            if(!Verify(INDEX_NONE))return false;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire herons. Four independent jets, two pools and six restores passed"));
    return true;
}

static bool Sunset(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& Parts=Land.Architecture;
    const auto Player=FCollisionShape::MakeCapsule(40.,88.);
    auto Point=[&](V P){return Hotel.TransformPosition(P+V(0,0,4180.));};
    auto Probe=[&](V P,double A=390.,double B=2.)
    {
        FHitResult Hit;
        return World.LineTraceSingleByChannel(Hit,Point(P+V(0,0,A)),Point(P+V(0,0,B)),ECC_Visibility)?
            Land.Breakable(Hit):INDEX_NONE;
    };
    auto Lane=[&](V A,V B)
    {
        FHitResult Hit;
        if(!World.SweepSingleByChannel(Hit,Point(A),Point(B),FQuat::Identity,ECC_Pawn,Player))return true;
        UE_LOG(LogTemp,Error,TEXT("Sunset aisle hit panel %d at %s"),Land.Breakable(Hit),
               *Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString());
        return false;
    };
    for(double Y:{540.,950.,1170.})if(!Lane(V(-320.,Y,94.),V(320.,Y,94.)))return false;
    TArray<V> Places{V(20.,854.,0.),V(55.,1045.,0.)};
    for(double D:{-1.,1.})
    {
        if(!Lane(V(320.*D,540.,94.),V(320.*D,1170.,94.)))return false;
        Places.Add(V(D*410.,950.,0.));
        Places.Add(V(D*55.,742.,0.));
        Places.Add(V(D*166.,742.,0.));
    }
    TArray<int> Ids;
    auto Whole=[&]()
    {
        for(int I=0;I<Ids.Num();++I)
            if(!Parts.IsLive(Ids[I]) || Probe(Places[I])!=Ids[I])return false;
        return true;
    };
    for(V Spot:Places)
    {
        const int Id=Probe(Spot);
        if(!Parts.IsLive(Id) || Ids.Contains(Id))
        {
            UE_LOG(LogTemp,Error,TEXT("Sunset overlapping prop at %s, panel %d"),*Spot.ToString(),Id);
            return false;
        }
        Ids.Add(Id);
    }
    auto Break=[&](int Id,V Spot)
    {
        return Parts.IsLive(Id) && Land.Strike(Id,Parts.Panels[Id].Strength,Point(Spot),V::UpVector) && !Parts.IsLive(Id);
    };
    for(int I=0;I<Ids.Num();++I)
    {
        if(!Break(Ids[I],Places[I]) || Probe(Places[I])!=INDEX_NONE)return false;
        for(int J=0;J<Ids.Num();++J)if(I!=J && Probe(Places[J])!=Ids[J])return false;
        State.Damage.Clear();
        Land.Restore();
        if(!Whole())return false;
    }
    for(int Start:{2,5})
    {
        const V Foot=Places[Start];
        for(int K=0;K<12;++K)
        {
            const double A=(K+.5)*UE_DOUBLE_PI/6.;
            const V P=Foot+V(cos(A),sin(A),0.)*122.;
            FHitResult Hit;
            // Probe the cloth from above and underneath. The capsule
            // contact occurs a little uphill of the vertical ray.
            if(Probe(P,379.,206.)!=Ids[Start] || Probe(P,206.,379.)!=Ids[Start] ||
               !World.SweepSingleByChannel(Hit,Point(P+V(0,0,505.)),Point(P+V(0,0,201.)),
                                          FQuat::Identity,ECC_Pawn,Player) ||
               Land.Breakable(Hit)!=Ids[Start] || Hit.ImpactNormal.Z<.78 ||
               FMath::Abs(Hotel.InverseTransformPosition(Hit.ImpactPoint).Z-4487.)>14.)
            {
                UE_LOG(LogTemp,Error,TEXT("Sunset canopy %d sector %d failed a landing at %s"),
                       Start,K,*Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString());
                return false;
            }
        }
        const V Spot(Foot.X,520.,0.);
        const int Slab=Probe(Spot,30.,-30.);
        if(!Parts.IsLive(Slab) || Parts.Panels[Slab].Type!=ENightPart::Roof || !Break(Slab,Spot))return false;
        for(int I=0;I<Ids.Num();++I)
        {
            const bool Lost=I>=Start && I<Start+3;
            if(Parts.IsLive(Ids[I])==Lost || Probe(Places[I])!=(Lost?INDEX_NONE:Ids[I]))return false;
        }
        State.Damage.Clear();
        Land.Restore();
        if(!Whole())return false;
    }
    TSet<int> Seats;
    for(double Side:{-1.,1.})for(double D:{-1.,1.})
    {
        auto At=[&](double X,double Y){return V(D*X,Side*Y,0.);};
        const V Seat=At(622.,805.),Head=At(622.,994.),Other=At(-622.,805.),Root=At(622.,530.);
        const int Pad=Probe(Seat),Far=Probe(Other),Support=Probe(Root,30.,-30.);
        if(!Parts.IsLive(Pad) || !Parts.IsLive(Far) || Seats.Contains(Pad) || Pad==Far ||
           !Parts.IsLive(Support) || Parts.Panels[Support].Type!=ENightPart::Roof ||
           !Lane(At(744.,520.)+V(0,0,94.),At(744.,1170.)+V(0,0,94.)))return false;
        auto Upright=[&]()
        {
            return Probe(Seat,78.,6.)==Pad && Probe(Seat,186.,76.)==INDEX_NONE &&
                   Probe(Head,186.,77.)==Pad && Probe(Other)==Far;
        };
        if(!Upright())return false;
        Seats.Add(Pad);
        for(int Id:{Pad,Support})
        {
            if(!Break(Id,Id==Pad?Head:Root) || Parts.IsLive(Pad) || Probe(Seat)!=INDEX_NONE ||
               Probe(Head)!=INDEX_NONE || Probe(Other)!=Far || Parts.IsLive(Support)!=(Id!=Support))return false;
            State.Damage.Clear();
            Land.Restore();
            if(!Upright())return false;
        }
    }
    // The basin bridges both roof halves. The west and east loungers
    // belong to their own slabs. Destruction must follow those lines.
    {
        const V Rim(0,-835.,0.),Waterline(0.,-972.,0.),Tip(525.,-804.,0.),West(-622.,-805.,0.),East(622.,-805.,0.);
        const int Pad=Probe(Tip),Basin=Probe(Rim),SeatL=Probe(West),SeatR=Probe(East);
        const int HalfL=Probe(V(-333.,-609.,0.),30.,-30.),HalfR=Probe(V(333.,-609.,0.),30.,-30.);
        const V Handle(320.,-982.,0.),Gap(320.,-960.,0.),Tread(280.,-960.,0.),Towel(-400.,-1020.,0.);
        auto Intact=[&](bool Live){return PoolVisible(Land,Basin,Live);};
        auto Pristine=[&]()
        {
            return Intact(true) && Probe(Handle,139.,102.)==Basin && Probe(Tread,73.,58.)==Basin &&
                   Probe(Gap,139.,50.)==INDEX_NONE && Probe(Towel,45.,13.)==Pad &&
                   Probe(Tip)==Pad && Probe(Rim)==Basin && Probe(Waterline)==Basin &&
                   Probe(West)==SeatL && Probe(East)==SeatR && Probe(Tip,64.,13.)==INDEX_NONE;
        };
        TSet<int> PoolPieces;
        for(int Id:{Pad,Basin,SeatL,SeatR,HalfL,HalfR})
        {
            if(!Parts.IsLive(Id) || PoolPieces.Contains(Id))return false;
            PoolPieces.Add(Id);
        }
        if(!Pristine() || !Lane(V(-399.,-623.,95.),V(399.,-623.,95.)) ||
           !Lane(V(-215.,-960.,128.),V(207.,-960.,128.)))
        {
            UE_LOG(LogTemp,Error,TEXT("Pool %d, deck %d, ladder %d, gap %d, water %d, towel %d, material %d"),Basin,Pad,
                   Probe(Handle,139.,102.),Probe(Gap,139.,50.),Probe(Waterline),Probe(Towel,45.,13.),Intact(true));
            return false;
        }
        if(!Break(Basin,Rim) || Probe(Waterline)!=Pad || Probe(Tip)!=Pad || Probe(Rim)!=Pad ||
           Probe(Handle,139.,102.)!=INDEX_NONE || Probe(Towel)!=Pad || !Intact(false))return false;
        State.Damage.Clear();
        Land.Restore();
        if(!Pristine() || !Break(Pad,Tip) || Probe(Rim)!=INDEX_NONE ||
           Probe(Waterline)!=INDEX_NONE || !Intact(false) || Probe(West)!=SeatL || Probe(East)!=SeatR)return false;
        State.Damage.Clear();
        Land.Restore();
        if(!Pristine())return false;
        for(int Start:{HalfL,HalfR})
        {
            const bool First=Start==HalfL;
            if(!Break(Start,First?West:East) || Probe(Tip)!=Pad || Probe(Rim)!=Basin ||
               Probe(Waterline)!=Basin || Probe(First?West:East)!=INDEX_NONE ||
               Probe(First?East:West)!=(First?SeatR:SeatL))return false;
            if(!Break(First?HalfR:HalfL,First?East:West) || Probe(Tip)!=INDEX_NONE ||
               Probe(Rim)!=INDEX_NONE || Probe(Waterline)!=INDEX_NONE || Probe(West)!=INDEX_NONE ||
               Probe(East)!=INDEX_NONE || Parts.IsLive(Basin) || Parts.IsLive(Pad) || !Intact(false))return false;
            State.Damage.Clear();
            Land.Restore();
            if(!Pristine())return false;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire pool. Ladder, towels, pool lane, deck, water and both roof halves restored"));
    UE_LOG(LogTemp,Display,TEXT("Sunspire seats. 4 roof aisles and 8 recliner and support cases passed"));
    UE_LOG(LogTemp,Display,TEXT("Sunspire sunset. 5 aisles, 24 fabric landings and 10 break and restore cases passed"));
    return true;
}

// Shots from the stairwell and the street must hit the same blade. It
// is attached to piers on three storeys. Removing the upper attachments
// mustn't drop it until the last mounting on its own side is destroyed.
// Approach all four dials from the roof, then fire through the thin
// courses between the large blocks. An artist's brass collar can hide
// a gap wide enough for a bullet even when the player can't fit.
static bool ClockTower(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    auto Roof=[&](V P){return Hotel.TransformPosition(P+V(0,0,4180.));};
    auto Trace=[&](V Start,V End)
    {
        FHitResult Hit;
        return World.LineTraceSingleByChannel(Hit,Roof(Start),Roof(End),ECC_Visibility)?Land.Breakable(Hit):INDEX_NONE;
    };
    const int Tower=Trace(V(480,0,430),V(0,0,430));
    auto Slab=[&](int S){return Trace(V(610*S,185,48),V(610*S,185,-35));};
    const int Deck=Slab(1);
    if(!A.IsLive(Deck) || !A.IsLive(Tower) || A.Panels[Tower].Supports.Num()!=1 ||
       A.Panels[Tower].Supports[0]!=Deck)return false;
    // The tiled ring is split through the middle of the two wings.
    // Check the vertices in the draw sections and independently remove
    // each slab. A co-owned decoration must not fill the opening.
    TMap<int,V> Floor;
    Floor.Add(Deck,V(610.,185.,0.));
    for(int X:{-1,1})for(int Y:{-1,1})
    {
        const V P(182.*X,503.*Y,0.);
        const int Id=Trace(P+V(0,0,35),P-V(0,0,16));
        if(!A.IsLive(Id) || Floor.Contains(Id) || A.Panels[Id].Type!=ENightPart::Roof)return false;
        Floor.Add(Id,P);
    }
    int Measured=0;
    for(const auto& Entry:Floor)
    {
        const auto& SlabPart=A.Panels[Entry.Key];
        auto* Model=SlabPart.Model.Get();
        if(!Model)
        {
            if(FApp::CanEverRender())return false;
            continue;
        }
        const auto* Section=Model->GetProcMeshSection(SlabPart.Section);
        if(!Section || !Model->IsMeshSectionVisible(SlabPart.Section))return false;
        int Detail=0;
        for(const auto& Vertex:Section->ProcVertexBuffer)
        {
            const V P=Hotel.InverseTransformPosition(Model->GetComponentTransform().TransformPosition(Vertex.Position))-V(0,0,4180.);
            if(P.Z<.2 || P.Z>1.65 || P.SizeSquared2D()>590.*590. || P.SizeSquared2D()<526.*526.)continue;
            if(Entry.Key==Deck?FMath::Abs(P.Y)>300.05:
                 (P.Y*FMath::Sign(Entry.Value.Y)<299.95 || P.X*FMath::Sign(Entry.Value.X)<-.05))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire meridian crosses slab %d at %s"),Entry.Key,*P.ToString());
                return false;
            }
            ++Detail;
        }
        if(Detail<240)return false;
        Measured+=Detail;
    }
    for(const auto& Entry:Floor)if(Entry.Key!=Deck)
    {
        if(!Land.Strike(Entry.Key,A.Panels[Entry.Key].Strength,Roof(Entry.Value),V::UpVector))return false;
        for(const auto& Pair:Floor)
        {
            const V P=Pair.Value;
            const bool Live=Pair.Key!=Entry.Key;
            if(A.IsLive(Pair.Key)!=Live || Trace(P+V(0,0,35),P-V(0,0,16))!=(Live?Pair.Key:INDEX_NONE))return false;
        }
        if(!A.IsLive(Tower))return false;
        State.Damage.Clear();
        Land.Restore();
        if(!A.IsLive(Entry.Key))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire meridian. Five slabs, four independent cuts and %d ring vertices checked"),Measured);
    auto Check=[&](bool ClockLive,bool DeckLive)
    {
        if(A.IsLive(Tower)!=ClockLive || A.IsLive(Deck)!=DeckLive)return false;
        for(int S:{-1,1})if(Slab(S)!=(DeckLive?Deck:INDEX_NONE))return false;
        const int Expected=ClockLive?Tower:INDEX_NONE;
        int Gaps=0,Count=0;
        for(const V& N:{V::ForwardVector,V::BackwardVector,V::LeftVector,V::RightVector})
            for(double Z:{26.,62.,98.,127.,180.,300.,430.,565.,660.,690.,715.,750.,782.,820.})
            {
                const V P=V(0,0,Z)+(N^V::UpVector)*78.;
                const int Id=Trace(P+N*485.,P);
                ++Count;
                if(Id!=Expected)
                {
                    ++Gaps;
                    if(Gaps<=6)UE_LOG(LogTemp,Error,TEXT("Sunspire clock hit %d instead of %d, face %.0f %.0f at %.0f cm"),
                        Id,Expected,N.X,N.Y,Z);
                }
            }
        // A glider can land on the steel centre above the tower. The
        // armillary is open between its ribs, including at sun height.
        for(const V& N:{V::ForwardVector,V::BackwardVector,V::LeftVector,V::RightVector})
            for(double Z:{884.,946.,1000.,1210.,1340.,1650.})
            {
                const V P(0.,0.,Z);
                const V Lane=(N^V::UpVector)*74.;
                Count+=2;
                if(Trace(P+N*220.,P)!=Expected)++Gaps;
                if(Trace(P+Lane+N*220.,P+Lane-N*220.)!=INDEX_NONE)++Gaps;
            }
        if(Gaps)UE_LOG(LogTemp,Error,TEXT("Sunspire clock has %d of %d mismatched probes"),Gaps,Count);
        return !Gaps;
    };
    if(!Check(true,true))return false;
    for(int Id:{Tower,Deck})
    {
        const V P=Id==Tower?V(230.,0.,430.):V(610.,185.,0.);
        const int Health=A.Panels[Id].Strength;
        if(!Land.Strike(Id,Health,Roof(P),V::UpVector) || !Check(false,Id==Tower))return false;
        State.Damage.Clear();
        Land.Restore();
        if(!Check(true,true))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire clock. Four dials, 104 probes, clock and deck damage and restore passed"));
    return true;
}

static bool HotelBlades(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    auto Cast=[&](V Local,V End)
    {
        FHitResult Hit;
        return World.LineTraceSingleByChannel(Hit,Hotel.TransformPosition(Local),
            Hotel.TransformPosition(End),ECC_Visibility)?Land.Breakable(Hit):INDEX_NONE;
    };
    auto Sign=[&](int S){return Cast(V(2670*S,0,1730),V(2552*S,0,1730));};
    auto Back=[&](int S,int Level)
    {
        const double Z=Level*380.+409.;
        return Cast(V(2500*S,S*92.,Z),V(2605*S,S*92.,Z));
    };
    for(int S:{-1,1})
    {
        const int Blade=Sign(S),Far=Sign(-S);
        const int Wall=Cast(V(2500*S,0,1730),V(2545*S,0,1730));
        if(!A.IsLive(Blade) || !A.IsLive(Far) || Blade==Far || A.Panels[Blade].Supports.Num()!=3 ||
           !A.IsLive(Wall) || Blade==Wall)return false;
        // Front-to-back rays stop just shy of the landing. A round fired
        // past a broken edge must not be caught by a hidden piece of trim.
        auto Faces=[&](int Side,int Wanted)
        {
            auto Probe=[&](double Y,double Z,bool Metal)
            {
                const int Found=Cast(V(2670.*Side,Y,Z),V(2550.*Side,Y,Z));
                const int Target=Metal?Wanted:INDEX_NONE;
                if(Found==Target)return true;
                UE_LOG(LogTemp,Error,TEXT("Sunspire blade %d at %.1f %.1f expected %d got %d"),Side,Y,Z,Target,Found);
                return false;
            };
            for(int Row=0;Row<5;++Row)
            {
                const double Z=3024.-Row*512.;
                if(!Probe(0,Z,true))return false;
                for(double D:{-1.,1.})
                    if(!Probe(D*134.,Z-180.,true) || !Probe(D*251.,Z+172.,true) ||
                       !Probe(D*279.,Z,false))return false;
            }
            // Sweep the narrowing foot, stepped cornice and half sun,
            // including empty space just outside their silhouettes.
            for(double D:{-1.,1.})
                if(!Probe(D*151.,3410.,true) || !Probe(D*285.,3460.,false) ||
                   !Probe(D*245.,591.,false) || !Probe(D*158.,650.,true) ||
                   !Probe(D*238.,650.,false) || !Probe(D*225.,690.,true) ||
                   !Probe(D*219.,3402.,true) || !Probe(D*222.,3590.,false) ||
                   !Probe(D*131.,3700.,true) || !Probe(D*201.,3700.,false) ||
                   !Probe(D*131.,3774.,false))return false;
            return Probe(0,3552.,true) && Probe(0,526.,false) && Probe(0,570.,true) &&
                   Probe(0,3774.,true) && Probe(0,3850.,false);
        };
        auto InPlace=[&](bool Present)
        {
            const int Expected=Present?Blade:INDEX_NONE;
            if(!Faces(S,Expected) || !Faces(-S,Far))return false;
            if(A.IsLive(Blade)!=Present || Sign(S)!=Expected || Sign(-S)!=Far)
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire front %d, expected %d and %d, found %d and %d"),
                    S,Expected,Far,Sign(S),Sign(-S));
                return false;
            }
            for(int Level=1;Level<=8;++Level)
                if(Back(S,Level)!=Expected || Back(-S,Level)!=Far)
                {
                    UE_LOG(LogTemp,Error,TEXT("Sunspire print %d side %d, expected %d and %d, found %d and %d"),
                        Level,S,Expected,Far,Back(S,Level),Back(-S,Level));
                    return false;
                }
            return true;
        };
        auto Break=[&](int Id,V Spot)
        {
            return A.IsLive(Id) && Land.Strike(Id,A.Panels[Id].Strength,Hotel.TransformPosition(Spot),V::UpVector);
        };
        // Through the missing sign, the next shot hits the landing rail.
        if(!InPlace(true) || !Break(Blade,V(S*2600,0,1730)) || !InPlace(false) ||
           Cast(V(2670*S,0,1730),V(2520*S,0,1730))!=Wall)return false;
        State.Damage.Clear();
        Land.Restore();
        if(!InPlace(true))return false;
        for(int Level:{8,5,2})
        {
            const double Z=Level*380.+224.;
            const int Id=Cast(V(2470*S,169,Z),V(2545*S,169,Z));
            if(!A.Panels[Blade].Supports.Contains(Id) || !Break(Id,V(S*2524.,169,Z)) ||
               !InPlace(Level!=2))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire marquee on side %d failed when pier %d broke"),S,Level);
                return false;
            }
        }
        State.Damage.Clear();
        Land.Restore();
        if(!InPlace(true))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire signs. Ten letter bays, both perimeters, 16 gallery backs and six pier cuts passed"));
    return true;
}

// Test both climb directions and the side rails at each half-storey.
// The stairs and landing support one another in order. The outer wall
// and floor plates are on a separate chain up the tower.
static bool StairWells(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    const auto Body=FCollisionShape::MakeCapsule(40.,88.);
    TSet<int> Parts;
    int Sweeps=0;
    for(int S:{-1,1})
    for(int Level=10;Level>=0;--Level)
    {
        auto Point=[&](V Local)
        {
            Local.X*=S;
            Local.Z+=Level*380.;
            return Hotel.TransformPosition(Local);
        };
        auto Trace=[&](V From,V To)
        {
            FHitResult Hit;
            return World.LineTraceSingleByChannel(Hit,Point(From),Point(To),ECC_Visibility)?
                Land.Breakable(Hit):INDEX_NONE;
        };
        auto Walk=[&](V From,V To)
        {
            FHitResult Hit;
            ++Sweeps;
            if(!World.SweepSingleByChannel(Hit,Point(From),Point(To),FQuat::Identity,ECC_Pawn,Body))return true;
            UE_LOG(LogTemp,Error,TEXT("Sunspire stair lane blocked at %s by %d"),
                *Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString(),Land.Breakable(Hit));
            return false;
        };
        for(double Offset:{-76.,0.,76.})
        {
            // The waist of the return and the two outside edges are all
            // playable, including a wide turn around the end newels.
            if(!Walk(V(1710,-185.+Offset,97),V(2190,-185.+Offset,287)) ||
               !Walk(V(2190,185.+Offset,287),V(1710,185.+Offset,477)) ||
               !Walk(V(2355.+Offset,-261.,284),V(2355.+Offset,261.,284)))return false;
        }
        auto Casting=[&](int Target)
        {
            switch(Target)
            {
            case 0:return Trace(V(1950,-185,170),V(1950,-185,50));
            case 1:return Trace(V(2360,23,240),V(2360,23,140));
            case 2:return Trace(V(1950,185,355),V(1950,185,240));
            default:return Trace(V(2440,169,235),V(2546,169,235));
            }
        };
        int Id[4];
        for(int K=0;K<4;++K)
        {
            Id[K]=Casting(K);
            const ENightPart Kind=K==3?ENightPart::Masonry:(K==1?ENightPart::Floor:ENightPart::Stair);
            if(!A.IsLive(Id[K]) || Parts.Contains(Id[K]) || A.Panels[Id[K]].Type!=Kind)return false;
            Parts.Add(Id[K]);
        }
        auto Intact=[&](int Cut)
        {
            auto Expected=[&](int I)
            {
                // A hit low on the flight also takes down the return.
                const bool Present=I==3?Cut!=3:(Cut==3 || I<Cut);
                return Present?Id[I]:INDEX_NONE;
            };
            for(int K=0;K<4;++K)
                if(A.IsLive(Id[K])!=(Expected(K)==Id[K]) || Casting(K)!=Expected(K))return false;
            for(int E:{-1,1})
            {
                for(int Leg:{0,2})
                {
                    const double Y=Leg?185.:-185.,H=Leg?285.:95.;
                    if(Trace(V(1950,Y,H+40.),V(1950,Y+E*164.,H+40.))!=Expected(Leg) ||
                       Trace(V(1950,Y,H+136.),V(1950,Y+E*164.,H+136.))!=INDEX_NONE)return false;
                }
            }
            return true;
        };
        if(!Intact(4))return false;
        for(int Cut:{2,1,0,3})
        {
            const int Target=Id[Cut];
            if(!Land.Strike(Target,A.Panels[Target].Strength,Point(V(2360,0,190)),V::UpVector) ||
               !Intact(Cut))
            {
                UE_LOG(LogTemp,Error,TEXT("Sunspire stair cut %d at floor %d, side %d failed"),Cut,Level+1,S);
                return false;
            }
            State.Damage.Clear();
            Land.Restore();
            if(!Intact(4))return false;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire stairs. %d lanes, %d flights, turns and signed walls broken and restored"),
        Sweeps,Parts.Num());
    return Sweeps==198 && Parts.Num()==88;
}

static bool Reception(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    for(double Sign:{-1.,1.})
    {
        auto P=[&](V Point)
        {
            Point.X*=Sign;
            return Hotel.TransformPosition(Point);
        };
        auto Trace=[&](V From,V To)
        {
            FHitResult Hit;
            return World.LineTraceSingleByChannel(Hit,P(From),P(To),ECC_Visibility)?Land.Breakable(Hit):INDEX_NONE;
        };
        auto Cross=[&](V From,V To)
        {
            FHitResult Hit;
            if(!World.SweepSingleByChannel(Hit,P(From),P(To),FQuat::Identity,
                ECC_Pawn,FCollisionShape::MakeCapsule(40,88)))return true;
            UE_LOG(LogTemp,Error,TEXT("Sunspire portico blocked at %s by %d"),
                *Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString(),Land.Breakable(Hit));
            return false;
        };
        for(double E:{-1.,1.})
        {
            if(!Cross(V(2950,780.+E*76.,94),V(1430,780.+E*76.,94)) ||
               !Cross(V(1510.+E*68.,780,94),V(1510.+E*68.,220,94)))return false;
        }
        const V Ends[]={V(1510,1065,0),V(1510,1249,0),V(1844,970,0),V(1746,466,0),V(1826,1167,0),
            V(1832,511,0),V(1885,1079,0),V(2260,510,0),V(2260,1050,0),
            V(1357,1159,0),V(1905,465,0),V(1937,1166,0),V(2523,468,0),V(2530,1099,0)};
        auto Above=[&](V Base){return Trace(Base+V(0,0,340.),Base+V(0,0,5.));};
        auto Sight=[&](double H){return Trace(V(1510,925,H),V(1510,1257,H));};
        TArray<int> Pieces;
        const int Floor=Trace(V(1510,900,50),V(1510,900,-8));
        if(!A.IsLive(Floor) || A.Panels[Floor].Type!=ENightPart::Floor)return false;
        for(V Spot:Ends)
        {
            const int Id=Above(Spot);
            if(!A.IsLive(Id) || Pieces.Contains(Id) || !A.Panels[Id].Supports.Contains(Floor))return false;
            Pieces.Add(Id);
        }
        const int Desk=Pieces[0],Back=Pieces[1];
        if(Sight(90.)!=Desk || Sight(155.)!=Back || Sight(245.)!=Back ||
           !Cross(V(1430,1155,94),V(1734,1155,94)) || !Cross(V(1734,1155,94),V(1734,790,94)))
            return false;
        // Shoot through the fascia and into the portal from the road.
        // Taking the canopy down first must leave the arch standing.
        auto High=[&](){return Trace(V(2810,780,287),V(1910,780,287));};
        const int Arch=Above(V(1960,555,0)),Can=Above(V(2310,780,0));
        if(!A.IsLive(Arch) || !A.IsLive(Can) || !A.Panels[Arch].Supports.Contains(Floor) ||
           !A.Panels[Can].Supports.Contains(Arch) || High()!=Can ||
           Trace(V(1850,780,280),V(2100,780,280))!=Arch ||
           Trace(V(2810,780,250),V(1910,780,250))!=INDEX_NONE)return false;
        for(int Target:{Desk,Back,Pieces[2],Pieces[4],Can,Arch,Floor})
        {
            if(!Land.Strike(Target,A.Panels[Target].Strength,P(V(1510,1065,85)),V::UpVector))return false;
            for(int I=0;I<Pieces.Num();++I)
            {
                const bool Live=Target!=Floor && Target!=Pieces[I];
                if(A.IsLive(Pieces[I])!=Live || Above(Ends[I])!=(Live?Pieces[I]:INDEX_NONE))return false;
            }
            const bool ArchUp=Target!=Arch && Target!=Floor;
            const bool CanUp=ArchUp && Target!=Can;
            if(A.IsLive(Arch)!=ArchUp || A.IsLive(Can)!=CanUp ||
               High()!=(CanUp?Can:ArchUp?Arch:INDEX_NONE) ||
               Above(V(2310,780,0))!=(CanUp?Can:INDEX_NONE))return false;
            if(Target==Desk && (Sight(90.)!=Back || !Cross(V(1500,840,94),V(1500,1155,94))))return false;
            if(Target==Back && (Sight(155.)!=INDEX_NONE || Sight(90.)!=Desk))return false;
            State.Damage.Clear();
            Land.Restore();
            if(!A.IsLive(Floor) || High()!=Can || Sight(90.)!=Desk || Sight(155.)!=Back)return false;
            for(int I=0;I<Pieces.Num();++I)if(Above(Ends[I])!=Pieces[I])return false;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire reception. 28 separate props, 12 clear lanes and 14 break and restore cases passed"));
    return true;
}

static bool Courts(UWorld& World,ANightIsland& Land,ANightState& State,const FTransform& Hotel)
{
    const auto& A=Land.Architecture;
    auto P=[&](V Local){return Hotel.TransformPosition(Local);};
    auto Ray=[&](V At)
    {
        FHitResult Hit;
        return World.LineTraceSingleByChannel(Hit,P(At+V(0,0,423.)),P(At+V(0,0,12.)),ECC_Visibility)?
            Land.Breakable(Hit):INDEX_NONE;
    };
    const auto Shape=FCollisionShape::MakeCapsule(40.,88.);
    auto Walk=[&](V From,V To)
    {
        FHitResult Hit;
        if(!World.SweepSingleByChannel(Hit,P(From),P(To),FQuat::Identity,ECC_Pawn,Shape))return true;
        UE_LOG(LogTemp,Error,TEXT("Sunspire garden blocked at %s, panel %d"),
            *Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString(),Land.Breakable(Hit));
        return false;
    };
    // The promenade beneath each set of balconies, each side of the pool,
    // and two crossings in the narrow gaps between the board's ranks.
    for(double D:{-1.,1.})
    {
        if(!Walk(V(-2780.,D*1520.,105.),V(2780.,D*1520.,105.)) ||
           !Walk(V(D*2780.,-1520.,105.),V(D*2780.,1520.,105.)) ||
           !Walk(V(D*524.,1560.,102.),V(D*524.,3200.,102.)) ||
           !Walk(V(D*540.,-1560.,102.),V(D*540.,-3312.,102.)))return false;
    }
    auto LandAt=[&](V At,int Panel,double Z)
    {
        FHitResult Hit;
        if(World.SweepSingleByChannel(Hit,P(At+V(0,0,508.)),P(At+V(0,0,48.)),
            FQuat::Identity,ECC_Pawn,Shape) && Land.Breakable(Hit)==Panel &&
            Hit.ImpactNormal.Z>.85 && FMath::Abs(Hotel.InverseTransformPosition(Hit.ImpactPoint).Z-Z)<2.)return true;
        UE_LOG(LogTemp,Error,TEXT("Sunspire garden landing %s, expected panel %d top %.1f, got panel %d at %s"),
            *At.ToString(),Panel,Z,Land.Breakable(Hit),*Hotel.InverseTransformPosition(Hit.ImpactPoint).ToString());
        return false;
    };
    // Test a landing on the beams separately from running underneath.
    // The slatted bench is freestanding and should survive a lost post.
    for(double S:{-1.,1.})
    {
        const V Rest(S*1510.,-S*2420.,0);
        const V Seat=Rest+V(S*107.,0,0);
        auto Sit=[&]()
        {
            FHitResult Hit;
            return World.LineTraceSingleByChannel(Hit,P(Seat+V(0.,0.,166.)),P(Seat+V(0,0,8.)),ECC_Visibility)?
                Land.Breakable(Hit):INDEX_NONE;
        };
        const int Gate=Ray(Rest),Bench=Sit();
        if(!A.IsLive(Gate) || !A.IsLive(Bench) || Bench==Gate || !LandAt(Rest,Gate,303.) ||
           !Walk(Rest+V(0,-352.,100.),Rest+V(0,352.,100.)))return false;
        const V Post=P(Rest+V(176.*S,268.,165.));
        if(!Land.Strike(Gate,A.Panels[Gate].Strength,Post,V::UpVector) || Ray(Rest)!=INDEX_NONE ||
            Ray(Seat)!=Bench || Sit()!=Bench)return false;
        if(!Land.Strike(Bench,A.Panels[Bench].Strength,P(Seat+V(0,0,48.)),V::UpVector) || Sit()!=INDEX_NONE)return false;
        State.Damage.Clear();
        Land.Restore();
        if(Ray(Rest)!=Gate || Sit()!=Bench)return false;
    }
    const V Awning(1507.,2437.,0),Clock(-1580.,-2420.,0);
    const int Cloth=Ray(Awning),Dial=Ray(Clock);
    if(!A.IsLive(Cloth) || !A.IsLive(Dial) || !LandAt(Awning,Cloth,338.) || !LandAt(Clock,Dial,238.))return false;
    for(double D:{-1.,1.})
        if(!Walk(V(1320.*D,1870.*D,100.),V(1320.*D,2890.*D,100.)))return false;
    if(!Land.Strike(Cloth,A.Panels[Cloth].Strength,P(Awning+V(0,0,173)),V::UpVector))return false;
    const int Cart=Ray(Awning);
    if(!A.IsLive(Cart) || Cart==Cloth || !LandAt(Awning,Cart,126.))return false;
    State.Damage.Clear();
    Land.Restore();
    if(Ray(Awning)!=Cloth || !Land.Strike(Cart,A.Panels[Cart].Strength,P(Awning+V(0,0,94)),V::UpVector) ||
       A.IsLive(Cloth) || Ray(Awning)!=INDEX_NONE || Ray(Clock)!=Dial)return false;
    State.Damage.Clear();
    Land.Restore();
    if(Ray(Awning)!=Cloth || !A.IsLive(Cart))return false;
    TMap<int,V> Men;
    for(int J=0;J<8;++J)
        for(int I=0;I<8;++I)
        {
            const V Spot(-630.+180.*I,-1850.-180.*J,0);
            const int Id=Ray(Spot);
            if(!A.IsLive(Id))continue;
            if(Men.Contains(Id) || A.Panels[Id].Type!=ENightPart::Prop)return false;
            Men.Add(Id,Spot);
        }
    if(Men.Num()!=21)return false;
    for(const auto& Man:Men)
    {
        const int Id=Man.Key;
        if(!Land.Strike(Id,A.Panels[Id].Strength,P(Man.Value+V(0,0,23)),V::UpVector))return false;
        for(const auto& Other:Men)
            if(Ray(Other.Value)!=(Other.Key==Id?INDEX_NONE:Other.Key))return false;
        State.Damage.Clear();
        Land.Restore();
        if(Ray(Man.Value)!=Id)return false;
    }
    for(V At:{V(450,-1850,0),V(630,-3110,0)})
        if(!LandAt(At,Ray(At),221.))return false;

    const V Spots[]={V(376,2440,0),V(0,2535,0),V(-34,2440,0)};
    const int Groups[]={Ray(Spots[0]),Ray(Spots[1]),Ray(Spots[2])};
    if(!LandAt(Spots[0],Groups[0],69.) || !LandAt(Spots[1],Groups[1],191.5))return false;
    for(int K=2;K>=0;--K)
    {
        const int Id=Groups[K];
        if(!A.IsLive(Id) || !Land.Strike(Id,A.Panels[Id].Strength,P(Spots[K]+V(0,0,66)),V::UpVector))return false;
        if(!PoolVisible(Land,Groups[0],K!=0) || !JetVisible(Land,Groups[1],K>1) || !JetVisible(Land,Groups[2],false))return false;
        for(int I=0;I<3;++I)
        {
            // When the fish or tier falls, a shot continues into the next
            // surviving course. Removing the basin exposes bare ground.
            const int Want=K==0?INDEX_NONE:Groups[FMath::Min(I,K-1)];
            if(Ray(Spots[I])!=Want || A.IsLive(Groups[I])!=(I<K))return false;
        }
        State.Damage.Clear();
        Land.Restore();
        if(!PoolVisible(Land,Groups[0],true) || !JetVisible(Land,Groups[1],true) || !JetVisible(Land,Groups[2],true))return false;
        for(int I=0;I<3;++I)if(Ray(Spots[I])!=Groups[I])return false;
    }
    UE_LOG(LogTemp,Display,TEXT("Sunspire gardens. Twelve crossings, nine landings, cart and two arbours, 21 pieces and three fountain supports passed"));
    return true;
}
}

bool NightChecks::Construction(UWorld* World)
{
    using V=FVector;
    auto* Mode=World->GetAuthGameMode<ANightMode>();
    auto* State=World->GetGameState<ANightState>();
    if(!Mode || !State)return false;
    State->Phase=ENightPhase::Battle;
    State->Match=TEXT("Carpentry");
    State->Seed=4259;
    auto* Land=State->Prepare();
    if(!Land || !Land->Ready())return false;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightSheets")))
        Ink::Cartography::Engrave(Ink::Cartography::FScenery(*Land));
    auto& A=Land->Architecture;
    const int N=A.Rooms.Num();
    const bool Reference=FParse::Param(FCommandLine::Get(),TEXT("NightLoft"));
    if(!N || !A.Panels.Num())return false;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightRockChecks")))return NightCheckScarps();
    if(!Reference && FParse::Param(FCommandLine::Get(),TEXT("NightCopperRoofs")))
    {
        // Real visibility traces through the folds, plus upright fighter
        // sweeps from the side and from a drop. Use the independent panel
        // landmarks in the art rather than asking the collider for its shape.
        const auto Pawn=FCollisionShape::MakeCapsule(38.f,88.f);
        int Samples=0,Faults=0;
        TSet<int> Roofs;
        for(const auto& Site:NightReach::Lots())if(Site.Kind==43)
        {
            const FQuat Q(V::UpVector,Site.Yaw);
            auto Check=[&](V C,bool Clock,bool Turret=false)
            {
                const V Hub=Site.Origin+Q.RotateVector(C);
                const V Ring=Turret?V(41,0,1082):Clock?V(102,0,1612):V(94,0,1150);
                const auto Part=Turret?ENightPart::Masonry:ENightPart::Roof;
                const int Strength=Turret?260:165;
                int Roof=INDEX_NONE;
                auto Probe=[&](bool Removed,bool Restoring)
                {
                    for(int I=0;I<32;++I)
                    {
                        const double Az=I*UE_DOUBLE_PI/16.;
                        const V D=Q.RotateVector(V(cos(Az),sin(Az),0));
                        const double Expected=Turret?Ring.X:Ring.X/cos(FMath::Min(I%4,4-(I%4))*UE_DOUBLE_PI/16.);
                        const V Point=Hub+D*Expected+V(0,0,Ring.Z);
                        FHitResult Sight,Side,Drop;
                        const auto Up=V::UpVector;
                        const bool Found=World->LineTraceSingleByChannel(Sight,Point+D*30.,Point-D*38.,ECC_Visibility);
                        const bool Wall=World->SweepSingleByChannel(Side,Point+D*154.,Point,FQuat::Identity,ECC_Pawn,Pawn);
                        const bool Top=World->SweepSingleByChannel(Drop,Point+Up*430.,Point+Up*46.,FQuat::Identity,ECC_Pawn,Pawn);
                        const int Id=Found?Land->Breakable(Sight):INDEX_NONE;
                        if(Roof==INDEX_NONE && !Removed && !Restoring && A.IsLive(Id))Roof=Id;
                        const double Gap=Found?D|(Sight.ImpactPoint-Point):-1000.;
                        const bool Good=Removed?(!Found && !Wall && !Top):
                            (Found && Wall && Top && A.IsLive(Roof) && Id==Roof &&
                            Land->Breakable(Side)==Roof && Land->Breakable(Drop)==Roof &&
                            A.Panels[Roof].Type==Part && A.Panels[Roof].Strength==Strength &&
                            Gap>=-2. && Gap<=18. && !Side.bStartPenetrating && !Drop.bStartPenetrating);
                        if(!Good && ++Faults<9)
                            UE_LOG(LogTemp,Warning,TEXT("Coppergate roof %d side %d removed %d trace %d side %d top %d offset %.1f"),
                                Roof,I,int(Removed),Id,Wall?Land->Breakable(Side):-1,Top?Land->Breakable(Drop):-1,Gap);
                        ++Samples;
                    }
                };
                Probe(false,false);
                if(!A.IsLive(Roof)){++Faults;return;}
                Roofs.Add(Roof);
                if(!Land->Strike(Roof,Strength-1,Hub+Ring,V::UpVector) || A.Panels[Roof].Remaining!=1)++Faults;
                Probe(false,false);
                if(!Land->Strike(Roof,1,Hub+Ring,V::UpVector) || A.IsLive(Roof))++Faults;
                Probe(true,false);
                State->Damage.Clear();
                Land->Restore();
                Probe(false,true);
            };
            Check(V(1560,-405,0),false);
            Check(V(1560,405,0),false);
            Check(V(-1545,1660,0),true);
            Check(V(1692,1892,0),false,true);
            Check(V(-1592,-1892,-360),false,true);
        }
        UE_LOG(LogTemp,Display,TEXT("Coppergate tested %d roofs, %d sweeps and traces, %d errors"),Roofs.Num(),Samples*3,Faults);
        return !Faults && Roofs.Num()==5;
    }

    if(FParse::Param(FCommandLine::Get(),TEXT("NightRehearse")))return FNightHouseRoute::Rehearse(*Land)==0;
    auto Demolish=[&]()
    {
        if(Reference)
        {
            UE_LOG(LogTemp,Error,TEXT("Demolition runs on the production map. Leave out -NightLoft."));
            return false;
        }
        // The fighter's action clock is only open to this function. Carry one
        // swing through to its contact frame, as the loft test below does.
        return Demolition::Run(*World,*Mode,*State,*Land,[](ANightFighter& Crew)
        {
            Crew.NextShot=0;
            Crew.SelectTool(true);
            Crew.Swing();
            Crew.SwingAt-=FNightSwing::Seconds*FNightSwing::Impact+.01f;
            Crew.ImpactTool();
            Crew.SwingAt=-20.f;
        });
    };
    if(FParse::Param(FCommandLine::Get(),TEXT("NightDemolish")))return Demolish();

    int Errors=0,Reached=0,Steps=0,Upper=0,Changes=0;
    FString CSV=TEXT("type,id,kind,edition,x,y,z,localX,localY,localZ,panel,info\n");
    auto Note=[&](const TCHAR* Type,int Index,V Point,int Panel,int Info=0,bool Failed=true)
    {
        double Best=DBL_MAX;
        const NightReach::FSite* Owner=nullptr;
        for(const auto& Site:NightReach::Lots())
        {
            const double D=V::DistSquaredXY(Point,Site.Origin);
            if(D<Best){Owner=&Site;Best=D;}
        }
        const V P=FQuat(V::UpVector,Owner->Yaw).UnrotateVector(Point-Owner->Origin);
        const FString Line=FString::Printf(TEXT("%s,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d"),Type,Index,
            Owner->Kind,Owner->Edition,Point.X,Point.Y,Point.Z,P.X,P.Y,P.Z,Panel,Info);
        CSV+=Line+LINE_TERMINATOR;
        if(Failed && ++Errors<=10)UE_LOG(LogTemp,Display,TEXT("Building issue %s"),*Line);
    };
    if(!Reference && FParse::Param(FCommandLine::Get(),TEXT("NightEdges")))
    {
        // A player's foot on the last strip of a roof should still meet
        // real collision. Alternate petals are removed in one pass so the
        // test also catches a neighbour lending its collider across a gap.
        int Eaves=0,Jetty=0,Shots=0;
        struct FProbe {V Base,Offset;int Panel;bool Down;};
        TArray<FProbe> Probes;
        TSet<int> Remove;
        auto Ray=[&](V Base,V Offset,double& Z)->int
        {
            ++Shots;
            FHitResult Hit;
            if(!World->LineTraceSingleByObjectType(Hit,Base+Offset+V(0,0,Offset.Z),Base+Offset-V(0,0,Offset.Z),
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(CheckBrim),false)))return INDEX_NONE;
            Z=Hit.ImpactPoint.Z-Base.Z;
            return Land->Breakable(Hit);
        };
        for(const auto& Site:NightReach::Lots())
        {
            const FQuat Q(V::UpVector,Site.Yaw);
            if(Site.Kind==7)
            {
                constexpr double Arc=UE_DOUBLE_PI/4.;
                for(int K=0;K<8;++K)
                {
                    int Petal=INDEX_NONE;
                    for(double S:{-1.,1.})
                    {
                        const double Alpha=K*Arc+S*(.5*Arc-.032);
                        const V Offset=Q.RotateVector(V(764.*cos(Alpha),764.*sin(Alpha),K==0?350.:230.));
                        double Z=0;
                        const int Id=Ray(Site.Origin,Offset,Z);
                        if(!A.IsLive(Id) || A.Panels[Id].Type!=ENightPart::Roof ||
                           Z<(K==0?540.:263.) || Z>(K==0?644.:431.) || (S>0 && Petal!=Id))
                            Note(TEXT("petal"),K,Site.Origin+Offset,Id,FMath::RoundToInt(Z));
                        Petal=Id;
                        Probes.Add({Site.Origin,Offset,Id,K%2==0});
                        ++Eaves;
                    }
                    if(K%2==0 && Petal!=INDEX_NONE)Remove.Add(Petal);
                }
            }
            if(Site.Kind==2)
            {
                FRandomStream Dice(int32(uint32(Site.Edition)*2654435761u^0x51ed27u));
                const double Side=Dice.FRand()<.5f?-1.:1.;
                Dice.RandHelper(4);Dice.RandHelper(3);Dice.RandHelper(4);Dice.FRand();
                if(Dice.FRand()>=.6f)continue;
                int Deck=INDEX_NONE;
                for(double X:{0.,-46.,46.})
                {
                    const V Offset=Q.RotateVector(V(-250.+X,Side*(X!=0.?648.:572.),60.));
                    double Z=0;
                    const int Id=Ray(Site.Origin,Offset,Z);
                    if(!A.IsLive(Id) || A.Panels[Id].Type!=ENightPart::Prop ||
                       FMath::Abs(Z-(X!=0.?52.:13.))>1. || (X!=0. && Id!=Deck))
                        Note(TEXT("jetty"),Jetty,Site.Origin+Offset,Id,FMath::RoundToInt(Z));
                    Deck=Id;
                    Probes.Add({Site.Origin,Offset,Id,true});
                }
                if(Deck!=INDEX_NONE)Remove.Add(Deck);
                ++Jetty;
            }
        }
        for(int Id:Remove)
            if(!Land->Strike(Id,A.Panels[Id].Strength,Land->Obstacles[A.Panels[Id].Boxes[0]].Center,V::UpVector))++Errors;
        for(const auto& Probe:Probes)
        {
            double Z=0;
            const int Id=Ray(Probe.Base,Probe.Offset,Z);
            if(Probe.Down?(Id==Probe.Panel || (Z>248. && Probe.Offset.Z>100.) || (Z>11. && Probe.Offset.Z<100.)):(Id!=Probe.Panel))
                Note(TEXT("opening"),Probe.Panel,Probe.Base+Probe.Offset,Id,FMath::RoundToInt(Z));
        }
        State->Damage.Clear();
        Land->Restore();
        for(const auto& Probe:Probes)
        {
            double Z=0;
            const int Id=Ray(Probe.Base,Probe.Offset,Z);
            if(Id!=Probe.Panel)Note(TEXT("restore"),Probe.Panel,Probe.Base+Probe.Offset,Id);
        }
        if(!Jetty || !Eaves)++Errors;
        UE_LOG(LogTemp,Display,TEXT("Night edges. %d roof corners, %d piers, %d strikes, %d probes, %d issues"),Eaves,Jetty,Remove.Num(),Shots,Errors);
    }
    // Validate the physics mesh against the playable surface on both
    // sides of every streaming boundary, not just underneath buildings.
    int GroundSamples=0;
    TArray<UNightTile*> Tiles;
    Land->GetComponents(Tiles);
    if(Tiles.Num()!=64)Note(TEXT("tile count"),Tiles.Num(),V::ZeroVector,-1);
    for(int Tile=0;Tile<Tiles.Num();++Tile)
    {
        auto* T=Tiles[Tile];
        const auto* Mesh=T->GetProcMeshSection(0);
        if(!Mesh || Mesh->ProcVertexBuffer.Num()<4){Note(TEXT("missing tile"),Tile,V::ZeroVector,-1);continue;}
        const V Lo=Mesh->ProcVertexBuffer[0].Position;
        const V Hi=Mesh->ProcVertexBuffer.Last().Position;
        for(double U:{.00031,.173,.2931,.568,.863,.9997})
            for(double W:{.00026,.2681,.495,.706,.872,.9994})
            {
                V P=Lo+(Hi-Lo)*V(U,W,0.);
                P.Z=Land->Height(P.X,P.Y);
                FHitResult Hit;
                if(!T->LineTraceComponent(Hit,P+V(0,0,100),P-V(0,0,100),FCollisionQueryParams::DefaultQueryParam)
                    || FMath::Abs(Hit.ImpactPoint.Z-P.Z)>.22)
                    Note(TEXT("terrain"),Tile,P,-1,int(Hit.ImpactPoint.Z));
                ++GroundSamples;
            }
    }
    UE_LOG(LogTemp,Display,TEXT("Terrain collision. %d tiles, %d samples, %d errors."),Tiles.Num(),GroundSamples,Errors);
    if(N>A.Walks.Num())Note(TEXT("walk count"),N,V::ZeroVector,-1,A.Walks.Num());
    if(A.Panels.Num()>=65535)Note(TEXT("panel count"),N,V::ZeroVector,-1,A.Panels.Num());
    // Prove all supports resolve to land. Multiple supports are OR at
    // runtime, but even a spare cyclic path would leave floating debris.
    TArray<int> Need,Queue;
    for(int Id=0;Id<A.Panels.Num();++Id)
    {
        const auto& P=A.Panels[Id];
        if(P.Supports.IsEmpty())Queue.Add(Id);
        Need.Add(P.Supports.Num());
        if(P.Strength<=0 || P.Strength>=65535 || (P.Boxes.IsEmpty() && !P.Paving && !(P.NeedsBoth && P.Supports.Num()==2)))
            Note(TEXT("no body"),Id,P.Paint && P.Paint->P.Num()?V(P.Paint->P[0]):V::ZeroVector,Id,P.Strength);
        for(int Shape:P.Boxes)
        {
            if(!Land->Obstacles.IsValidIndex(Shape) || Land->Obstacles[Shape].Panel!=Id)
                Note(TEXT("wrong body"),Id,V::ZeroVector,Id,Shape);
        }
    }
    for(int I=0;I<Queue.Num();++I)
        for(int Above:A.Panels[Queue[I]].Dependents)if(!(--Need[Above]))Queue.Add(Above);
    if(Queue.Num()!=A.Panels.Num())
        for(int I=0;I<Need.Num();++I)if(Need[I]>0)Note(TEXT("cycle"),I,V::ZeroVector,I);

    TArray<int> Frequency;
    Frequency.Init(0,N);
    for(int J=0;J<128;++J)
    {
        auto Layout=ANightChest::Choose(A.Rooms,17399+J);
        TSet<int> Set(Layout);
        if(Layout!=ANightChest::Choose(A.Rooms,17399+J) || Set.Num()!=Layout.Num() || Set.Num()<1 || (N>1 && Set.Num()>=N))
            Note(TEXT("shuffle"),J,V::ZeroVector,-1);
        for(int K:Layout)++Frequency[K];
    }

    if(!Reference)
    {
        // A chest on a balcony or an open platform cannot count as a
        // guest room. Probe both partitions, the two door jambs, the
        // ceiling, the outside wall and usable door clearance. The full
        // walk below must reach every room from both ends of the hotel.
        const auto* Hotel=NightReach::Lots().FindByPredicate([](const auto& Lot){return Lot.Kind==68;});
        if(!Hotel)return false;
        const FQuat Heading(V::UpVector,Hotel->Yaw);
        const V Ground=Hotel->Origin+V(0,0,9);
        int Suites=0,Terraces=0,Doors=0,Failures=0;
        TSet<int> Floors;
        TSet<int> Facade,Landings;
        struct FBay
        {
            int Floor,Window,Landing;
            V Centre;
        };
        TArray<FBay> Bays;
        for(int Level=0;Level<11;++Level)
        for(int Side:{-1,1})
        for(int I=0;I<(Level<8?3:2);++I)
        {
            const double X=(I-(Level<8?1.:.5))*860.,Z=380.*Level;
            auto At=[&](double DX,double Y,double H){return Ground+Heading.RotateVector(V(X+DX,Side*Y,Z+H));};
            const auto* Room=A.Rooms.FindByPredicate([&](const auto& R){return R.Foot.Equals(At(0,1020,0),.75);});
            const bool Balcony=Level%2==1;
            bool Good=Room && A.IsLive(Room->Floor);
            auto Find=[&](V From,V To)
            {
                FHitResult Hit;
                return World->LineTraceSingleByChannel(Hit,From,To,ECC_Visibility)?Land->Breakable(Hit):INDEX_NONE;
            };
            for(int Sign:{-1,1})
            {
                Good&=A.IsLive(Find(At(Sign*396,523,176),At(Sign*450,523,176)));
                Good&=A.IsLive(Find(At(Sign*166,240,171),At(Sign*166,365,171)));
            }
            Good&=A.IsLive(Find(At(0,678,328),At(0,678,386)));
            const int Window=Find(At(238,1220,127),At(238,1300,127));
            Good&=A.IsLive(Window);
            if(A.IsLive(Window))Facade.Add(Window);
            const auto Body=FCollisionShape::MakeCapsule(40,88);
            auto Clear=[&](double Start,double End)
            {
                return !World->SweepTestByChannel(At(0,Start,94),At(0,End,94),FQuat::Identity,ECC_Pawn,Body);
            };
            Good&=Clear(195,425);
            int Landing=INDEX_NONE;
            if(Balcony)
            {
                Landing=Find(At(0,1390,40),At(0,1390,-32));
                Good&=Clear(1130,1390) && A.IsLive(Landing) && Landing!=Window &&
                    Find(At(0,1461,54),At(0,1550,54))==Landing;
                // Cross the full lane, land against either side and fire
                // from the opening. A protruding solid here would block the
                // lane, even with an unobstructed centre doorway.
                const double Margin=Level<8?265.:235.;
                Good&=!World->SweepTestByChannel(At(-Margin,1382.,94.),At(Margin,1382.,94.),
                    FQuat::Identity,ECC_Pawn,Body);
                for(double DX:{-Margin,-114.,0.,114.,Margin})
                {
                    Good&=Find(At(DX,1382.,285.),At(DX,1382.,-16.))==Landing;
                    Good&=Find(At(DX,1382.,76.),At(DX,1575.,76.))==Landing;
                    Good&=Find(At(DX,1382.,138.),At(DX,1575.,138.))==INDEX_NONE;
                    if(FMath::Abs(DX)<150.)
                        Good&=Find(At(DX,1144.,135.),At(DX,1575.,135.))==INDEX_NONE;
                }
                Landings.Add(Landing);
                ++Terraces;
            }
            else Good&=A.IsLive(Find(At(0,1210,50),At(0,1290,50)));
            int Paths=0;
            if(Room)
            {
                Floors.Add(Room->Floor);
                Bays.Add({Room->Floor,Window,Landing,V(X,Side*1270.,Z)});
                for(const auto& Path:A.Walks)
                    if(Path.Num()>1 && Path.Last().Equals(At(0,884,0),.75))
                    {
                        const V Start=Heading.UnrotateVector(Path[0]-Ground);
                        const V First=Path[0];
                        if(FMath::Abs(Start.X)>3320 && FMath::Abs(First.Z-ANightIsland::Height(First.X,First.Y))<1. &&
                            FVector2D::DistSquared(Land->Footpaths.Destination(FVector2D(First)),FVector2D(First))<FMath::Square(65.))
                            Paths|=Start.X>0?1:2;
                    }
            }
            Good&=Paths==3;
            if(!Good && ++Failures<=5)
                UE_LOG(LogTemp,Display,TEXT("Sunspire issue level %d side %d bay %d paths %d"),Level,Side,I,Paths);
            if(Paths==3)Doors+=2;
            ++Suites;
        }
        UE_LOG(LogTemp,Display,TEXT("Sunspire %d suites, %d floors, %d exterior panels, %d balconies, %d paths, %d issues"),
            Suites,Floors.Num(),Facade.Num(),Terraces,Doors,Failures);
        if(Failures || Suites!=60 || Floors.Num()!=60 || Facade.Num()!=60 || Terraces!=28 ||
            Landings.Num()!=Terraces || Doors!=120)return false;

        // Break through windows, remove the balcony decks, then cut
        // their floors. Use the authority's real damage log and probe
        // the collision left after each edit, including the reset.
        if(FParse::Param(FCommandLine::Get(),TEXT("NightSunspire")))
        {
            int Checks=0;
            auto Inspect=[&](int Pass,int Thru)
            {
                for(int I=0;I<Bays.Num();++I)
                {
                    const FBay& B=Bays[I];
                    const bool Whole=I>Thru;
                    const bool Front=Whole || Pass==1;
                    const bool Balcony=Whole || Pass==0;
                    const double S=FMath::Sign(B.Centre.Y);
                    auto Cast=[&](V From,V To)->int
                    {
                        FHitResult H;
                        if(!World->LineTraceSingleByChannel(H,Ground+Heading.RotateVector(B.Centre+From),
                                                              Ground+Heading.RotateVector(B.Centre+To),ECC_Visibility))return INDEX_NONE;
                        return Land->Breakable(H);
                    };
                    // Empty window piers and missing slabs must actually
                    // be traversable, not merely lose their damage IDs.
                    const int Pier=Cast(V(238.,-S*50.,127.),V(238.,S*36.,127.));
                    const int Expected=Front?B.Window:INDEX_NONE;
                    bool Good=A.IsLive(B.Window)==Front && Pier==Expected &&
                        A.IsLive(B.Floor)==(Whole || Pass!=2);
                    if(B.Landing!=INDEX_NONE)
                    {
                        Good&=A.IsLive(B.Landing)==Balcony &&
                            // Just inside the doorway the room owns the floor.
                            // Outside, only the balcony should catch your feet.
                            Cast(V(0.,4.*S,16.),V(0.,4.*S,-16.))==((Whole || Pass!=2)?B.Floor:INDEX_NONE) &&
                            Cast(V(0.,34.*S,16.),V(0.,34.*S,-16.))==(Balcony?B.Landing:INDEX_NONE) &&
                            Cast(V(0.,120.*S,42.),V(0.,120.*S,-30.))==(Balcony?B.Landing:INDEX_NONE) &&
                            Cast(V(0.,191.*S,54.),V(0.,280.*S,54.))==(Balcony?B.Landing:INDEX_NONE);
                        for(int E:{-1,1})
                        {
                            // A broken side must lose its low
                            // cover. The sight line above is always open.
                            Good&=Cast(V(E*192.,110.*S,50.),V(E*358.,110.*S,50.))==(Balcony?B.Landing:INDEX_NONE);
                            Good&=Cast(V(E*192.,110.*S,136.),V(E*358.,110.*S,136.))==INDEX_NONE;
                        }
                    }
                    ++Checks;
                    if(!Good && ++Failures<=5)
                        UE_LOG(LogTemp,Display,TEXT("Sunspire break check pass %d after %d, bay %d, pier %d expected %d, floor %d balcony %d"),
                            Pass,Thru,I,Pier,Expected,int(A.IsLive(B.Floor)),int(A.IsLive(B.Landing)));
                }
            };
            for(int Pass=0;Pass<3;++Pass)
            {
                for(int I=0;I<Bays.Num();++I)
                {
                    const auto& B=Bays[I];
                    const int Panel=Pass==0?B.Window:Pass==1?B.Landing:B.Floor;
                    if(Panel==INDEX_NONE)continue;
                    const V At=Ground+Heading.RotateVector(B.Centre);
                    if(!A.IsLive(Panel) || !Land->Strike(Panel,A.Panels[Panel].Strength-1,At,V::UpVector) ||
                       A.Panels[Panel].Remaining!=1)return false;
                    Inspect(Pass,I-1);
                    if(!Land->Strike(Panel,1,At,V::UpVector))return false;
                    Inspect(Pass,I);
                }
                State->Damage.Clear();
                Land->Restore();
                Inspect(Pass,-1);
            }
            // Land on each cabana and shoot its corner support. Test the
            // canopy lip, stepped centre, running lane and base separately.
            TSet<int> Shades;
            for(int S:{-1,1})for(int D:{-1,1})for(int Level:{3,6})
            {
                const double Z=Level*380.,Open=Level==3?2130.:1710.,End=Level==3?2690.:2130.;
                auto Place=[&](double U,double W,double H)
                {
                    return Ground+Heading.RotateVector(V(S*U,D*W,Z+H));
                };
                auto PanelAt=[&](double U,double W,double Hi,double Lo,double Top)->int
                {
                    FHitResult Hit;
                    if(!World->LineTraceSingleByChannel(Hit,Place(U,W,Hi),Place(U,W,Lo),ECC_Visibility))return INDEX_NONE;
                    return FMath::Abs(Hit.ImpactPoint.Z-Ground.Z-Z-Top)<1.?Land->Breakable(Hit):INDEX_NONE;
                };
                const int Floor=PanelAt(Open+210.,554.,72.,-15.,0.);
                const int Roof=PanelAt(Open+210.,970.,350.,204.,296.);
                auto Clear=[&](double U,double W,double Hi,double Lo)
                {
                    return !World->LineTraceTestByChannel(Place(U,W,Hi),Place(U,W,Lo),ECC_Visibility);
                };
                auto Corner=[&]()->int
                {
                    FHitResult Hit;
                    if(!World->LineTraceSingleByChannel(Hit,Place(Open+95.,680.,125.),
                         Place(Open+95.,783.,125.),ECC_Visibility))return INDEX_NONE;
                    return Land->Breakable(Hit);
                };
                auto Whole=[&]()
                {
                    return PanelAt(Open+70.,970.,350.,204.,268.)==Roof &&
                        PanelAt(Open+210.,970.,350.,204.,296.)==Roof &&
                        Corner()==Roof &&
                        PanelAt(Open+210.,554.,72.,-15.,0.)==Floor;
                };
                FHitResult Lane;
                const bool Blocked=World->SweepSingleByChannel(Lane,Place(1360.,554.,96.),Place(End-152.,554.,96.),
                    FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(40.,88.));
                if(!A.IsLive(Floor) || !A.IsLive(Roof) || A.Panels[Floor].Type!=ENightPart::Floor ||
                   A.Panels[Roof].Type!=ENightPart::Masonry || !Whole() || Blocked)
                {
                    const V Spot=Heading.Inverse().RotateVector(Lane.ImpactPoint-Ground);
                    UE_LOG(LogTemp,Display,TEXT("Sunspire terrace issue level %d corner %d %d, slab %d shade %d lip %d post %d lane %d at %s"),Level,S,D,
                        Floor,Roof,PanelAt(Open+70.,970.,350.,204.,268.),Corner(),Blocked?Land->Breakable(Lane):INDEX_NONE,*Spot.ToString());
                    return false;
                }
                Shades.Add(Roof);
                for(int Target:{Roof,Floor})
                {
                    if(!Land->Strike(Target,A.Panels[Target].Strength,Place(Open+95.,740.,Target==Roof?125.:0.),V::UpVector) ||
                        A.IsLive(Roof) || A.IsLive(Floor)!=(Target!=Floor) || !Clear(Open+70.,970.,350.,204.) ||
                        !Clear(Open+210.,970.,350.,204.) || Corner()!=INDEX_NONE)return false;
                    State->Damage.Clear();
                    Land->Restore();
                    if(!Whole())return false;
                }
            }
            if(Shades.Num()!=8)return false;
            UE_LOG(LogTemp,Display,TEXT("Sunspire terraces. Eight running lanes, landings and 16 support and reset cases passed"));
            if(!Demolition::Rooms(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::Reception(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::Herons(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::ClockTower(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::HotelBlades(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::StairWells(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::Sunset(*World,*Land,*State,FTransform(Heading,Ground)))return false;
            if(!Demolition::Courts(*World,*Land,*State,FTransform(Heading,Hotel->Origin)))return false;
            // Both entrance aprons have real collision. A single lamp
            // breaks independently. Cutting its pavement also removes
            // the things anchored to the slab, including the taxi roof.
            for(int Side:{-1,1})
            {
                auto Place=[&](double X,double Y,double Z)
                {
                    return Ground+Heading.RotateVector(V(Side*X,Y,Z));
                };
                auto Above=[&](double X,double Y,double Start,double End)
                {
                    FHitResult Hit;
                    return World->LineTraceSingleByChannel(Hit,Place(X,Y,Start),Place(X,Y,End),
                        ECC_Visibility)?Land->Breakable(Hit):INDEX_NONE;
                };
                const int Slab=Above(3010,780,86,-5);
                const auto Body=FCollisionShape::MakeCapsule(40,88);
                if(!A.IsLive(Slab) || A.Panels[Slab].Type!=ENightPart::Floor ||
                    World->SweepTestByChannel(Place(3510,780,94),Place(2300,780,94),FQuat::Identity,ECC_Pawn,Body))
                    return false;
                TSet<int> Lamps;
                for(double X:{3110.,3250.})for(double Y:{535.,1025.})Lamps.Add(Above(X,Y,274,95));
                if(Lamps.Num()!=4 || Lamps.Contains(INDEX_NONE))return false;
                TSet<int> Planters;
                for(double Y:{160.,1470.})
                {
                    const int Pair=Above(2945,Y,130,24);
                    if(!A.IsLive(Pair) || Pair!=Above(3210,Y,130,24))return false;
                    Planters.Add(Pair);
                }
                for(double Y:{255.,1315.})Planters.Add(Above(3235,Y,130,24));
                if(Planters.Num()!=4 || Planters.Contains(INDEX_NONE))return false;
                for(int Plant:Planters)if(!A.IsLive(Plant) || A.Panels[Plant].Type!=ENightPart::Prop)return false;
                const int First=Above(3110,535,274,95);
                const int Feature=Side>0?Above(2980,303,370,274):Above(2960,300,254,127);
                if(!A.IsLive(Feature) || !Land->Strike(First,A.Panels[First].Strength,Place(3110,535,140),V::UpVector) ||
                    Above(3110,535,274,95)!=INDEX_NONE || !A.IsLive(Slab) || !A.IsLive(Feature))return false;
                for(int Lamp:Lamps)if(A.IsLive(Lamp)!=(Lamp!=First))return false;
                const int Pair=Above(3210,1470,130,24);
                if(!A.IsLive(Pair) || !Land->Strike(Pair,A.Panels[Pair].Strength,Place(3210,1470,55),V::UpVector) ||
                   Above(2945,1470,130,24)!=INDEX_NONE || Above(3210,1470,130,24)!=INDEX_NONE)return false;
                for(int Plant:Planters)if(A.IsLive(Plant)!=(Plant!=Pair))return false;
                if(!Land->Strike(Slab,A.Panels[Slab].Strength,Place(3010,780,0),V::UpVector) ||
                    A.IsLive(Feature) || Above(3010,780,86,-5)!=INDEX_NONE)return false;
                for(int Lamp:Lamps)if(A.IsLive(Lamp))return false;
                for(int Plant:Planters)if(A.IsLive(Plant))return false;
                State->Damage.Clear();
                Land->Restore();
                for(int Lamp:Lamps)if(!A.IsLive(Lamp))return false;
                for(int Plant:Planters)if(!A.IsLive(Plant))return false;
                if(Above(3010,780,86,-5)!=Slab || !A.IsLive(Feature) || Above(3210,1470,130,24)!=Pair)return false;
            }
            // Shoot the nameboard, then shoot just one pier each time.
            // The other side must stay standing and keep its collision.
            const FTransform Gate=NightSkyDrive::Gateway();
            auto GatePanel=[&](double Across,double Up)
            {
                FHitResult Hit;
                const V From=Gate.TransformPosition(V(140.,Across,Up));
                const V To=Gate.TransformPosition(V(-140.,Across,Up));
                return World->LineTraceSingleByChannel(Hit,From,To,ECC_Visibility)?Land->Breakable(Hit):INDEX_NONE;
            };
            const int Beam=GatePanel(0,526),L=GatePanel(-523,282),R=GatePanel(523,282);
            if(!A.IsLive(Beam) || !A.IsLive(L) || !A.IsLive(R) || L==R ||
                GatePanel(0,686)!=Beam || GatePanel(-523,695)!=L || GatePanel(523,695)!=R)return false;
            for(int Target:{Beam,L,R})
            {
                const V Hit=Gate.TransformPosition(Target==Beam?V(0,0,526):V(0,Target==L?-523.:523.,282));
                if(!Land->Strike(Target,A.Panels[Target].Strength,Hit,V::UpVector) ||
                    GatePanel(0,526)!=INDEX_NONE || GatePanel(0,686)!=INDEX_NONE || A.IsLive(Beam) ||
                    GatePanel(-523,282)!=(Target==L?INDEX_NONE:L) || GatePanel(523,282)!=(Target==R?INDEX_NONE:R))return false;
                State->Damage.Clear();
                Land->Restore();
                if(GatePanel(0,526)!=Beam || GatePanel(-523,282)!=L || GatePanel(523,282)!=R)return false;
            }
            UE_LOG(LogTemp,Display,TEXT("Sunspire gate. Three support and reset cases passed"));
            UE_LOG(LogTemp,Display,TEXT("Sunspire entrances. Two clear approaches, eight independent lamps, eight planters and both aprons restored"));
            UE_LOG(LogTemp,Display,TEXT("Sunspire teardown. %d suites, %d balconies, %d checks, %d issues"),
                   Suites,Terraces,Checks,Failures);
            return Failures==0;
        }
    }

    // Place *every* possible chest before walking. This tests the worst
    // case, including paths to a second floor through a stocked room.
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FCollisionObjectQueryParams Fixed(ECC_WorldStatic);
    TArray<int> GroupSize;
    GroupSize.Init(0,N);
    for(const auto& Socket:A.Rooms)if(GroupSize.IsValidIndex(Socket.Building))++GroupSize[Socket.Building];
    for(int I=0;I<N;++I)
    {
        const auto& Room=A.Rooms[I];
        const V Spot=Room.Foot;
        FHitResult Hit;
        const bool Sole=Room.Building==I && GroupSize[I]==1;
        if(Frequency[I]==0 || (Sole?Frequency[I]!=128:(Frequency[I]==128 && N>1)))
            Note(TEXT("constant"),I,Spot,Room.Floor);
        if(!World->LineTraceSingleByObjectType(Hit,Spot+V(0,0,15),Spot-V(0,0,32),Fixed)
          || FMath::Abs(Hit.ImpactPoint.Z-Spot.Z)>5. || Hit.ImpactNormal.Z<.97
          || Land->Breakable(Hit)!=Room.Floor)
        {
            UE_LOG(LogTemp,Display,TEXT("Chest %d building %d wayside %d hit %s at %s, normal %s, intended Z %.1f, terrain %.1f"),
                I,Room.Building,int(Room.Wayside),*GetNameSafe(Hit.GetComponent()),*Hit.ImpactPoint.ToCompactString(),
                *Hit.ImpactNormal.ToCompactString(),Spot.Z,ANightIsland::At(Spot.X,Spot.Y).Z);
            Note(TEXT("floor"),I,Spot,Room.Floor,Land->Breakable(Hit));
        }

        if(Room.Floor!=-1)++Upper;
        if(World->OverlapBlockingTestByChannel(Spot+V(0,0,44),Room.Facing,ECC_Pawn,FCollisionShape::MakeBox(V(44,52,39))))
            Note(TEXT("case"),I,Spot,Room.Floor);
        auto* Chest=World->SpawnActor<ANightChest>(Spot+V(0,0,1),Room.Facing.Rotator(),Spawn);
        if(!Chest)return false;
        Chest->Socket=I;
        Chest->Footing=Room.Floor;
        Mode->Chests.Add(Chest);
    }
    auto* Fighter=World->SpawnActor<ANightFighter>(V(0,0,20000),FRotator::ZeroRotator,Spawn);
    if(!Fighter)return false;
    Fighter->Enter(TEXT("tester"),TEXT("Builder"),TEXT("sol"),false,112);
    Fighter->EquipRangePistol();
    Fighter->Gliding=false;
    Fighter->GetCharacterMovement()->StopMovementImmediately();
    const FCollisionShape Body=FCollisionShape::MakeCapsule(38,88);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(Construction),false,Fighter);
    TArray<int> Visits;
    Visits.Init(0,N);
    for(int I=0;I<A.Walks.Num();++I)
    {
        const auto& Route=A.Walks[I];
        if(Route.Num()<2){Note(TEXT("empty"),I,V::ZeroVector,-1);continue;}
        int Room=-1;
        double Best=DBL_MAX;
        for(int R=0;R<N;++R)
        {
            const auto& Socket=A.Rooms[R];
            const double D=V::DistSquared(Socket.Foot+Socket.Facing.GetAxisX()*136.,Route.Last());
            if(D<Best){Best=D;Room=R;}
        }
        if(Room<0){Note(TEXT("orphan"),I,Route.Last(),-1);continue;}
        const auto& Socket=A.Rooms[Room];
        const V Offset=Route.Last()-Socket.Foot;
        ++Visits[Room];
        if(Offset.Length()>180. || Offset.Length()<94. || (Socket.Facing.GetAxisX()|Offset.GetSafeNormal())<.6)
            Note(TEXT("latch"),I,Route.Last(),Room,int(Offset.Length()));

        auto Walk=[&](V P,int Segment,bool Initial)
        {
            ++Steps;
            // Let the round foot rise over the leading edge of a stair.
            // Sweep the real capsule, then move the real pawn along that path.
            FHitResult Hit;
            const V Expect=P+V(0,0,88);
            if(!World->SweepSingleByObjectType(Hit,Expect+V(0,0,38),Expect-V(0,0,28),FQuat::Identity,Fixed,Body,Query)
              || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.69 || FMath::Abs(Hit.Location.Z-Expect.Z)>26)
            {
                if(Errors<3)UE_LOG(LogTemp,Display,TEXT("Loft sample %d z %.1f expect %.1f depth %.2f up %.3f"),int(Hit.bBlockingHit),Hit.Location.Z,Expect.Z,Hit.PenetrationDepth,Hit.ImpactNormal.Z);
                Note(TEXT("ground"),I,P,Land->Breakable(Hit),Segment);
                return false;
            }
            const V To=Hit.Location+V(0,0,5.5);
            if(Initial)
            {
                if(World->OverlapBlockingTestByChannel(To,FQuat::Identity,ECC_Pawn,Body,Query))
                {
                    Note(TEXT("start"),I,P,-1);
                    return false;
                }
                Fighter->SetActorLocation(To,false,nullptr,ETeleportType::TeleportPhysics);
            }
            else
            {
                Fighter->SetActorLocation(To,true,&Hit);
                if(!Fighter->GetActorLocation().Equals(To,.75))
                {
                    const auto* Other=Cast<ANightChest>(Hit.GetActor());
                    Note(Other?TEXT("chest"):TEXT("wall"),I,P,Other?Other->Socket:Land->Breakable(Hit),Segment);
                    return false;
                }
            }
            return true;
        };
        bool Clear=Walk(Route[0],0,true);
        for(int J=1;Clear && J<Route.Num();++J)
        {
            int Count=FMath::Max(1,FMath::CeilToInt(V::Distance(Route[J-1],Route[J])/10.));
            for(int K=1;Clear && K<=Count;++K)
                Clear=Walk(FMath::Lerp(Route[J-1],Route[J],double(K)/Count),J,false);
        }
        if(!Clear)continue;
        auto* Chest=Mode->Chests[Room].Get();
        if(!Chest->CanReach(*Fighter) || ANightChest::Nearby(*Fighter)!=Chest)
        {
            Note(TEXT("reach"),I,Route.Last(),Room);
            continue;
        }
        ++Reached;
        Note(TEXT("clear"),I,Route.Last(),Room,Route.Num(),false);
    }
    for(int I=0;I<N;++I)
    {
        if(Visits[I]<1)Note(TEXT("visits"),I,A.Rooms[I].Foot,I,Visits[I]);
    }
    if(Reference && N==2)
    {
        auto* High=Mode->Chests[1].Get();
        const V Start=High->GetActorLocation();
        if(!High->Open(Fighter) || High->Open(Fighter) || Mode->Items.Num()!=2)
            Note(TEXT("prizes"),1,Start,1);
        const int Floor=A.Rooms[1].Floor;
        const auto& Supports=A.Panels[Floor].Supports;
        auto Strike=[&](int Id,int Amount)
        {
            const auto& Shape=Land->Obstacles[A.Panels[Id].Boxes[0]];
            if(!Land->Strike(Id,Amount,Shape.Center,Shape.Rotation.GetAxisY()))Note(TEXT("strike"),Id,Shape.Center,Id);
        };
        const int Window=Supports[1];
        const auto& Datum=NightReach::Lots()[0];
        const FQuat Pose(V::UpVector,Datum.Yaw);
        Fighter->SetActorLocation(Datum.Origin+Pose.RotateVector(V(0,-300,91)),false,nullptr,ETeleportType::TeleportPhysics);
        Fighter->Bot=true;
        Fighter->BotLook=FRotator(0,FMath::RadiansToDegrees(Datum.Yaw)-90.,0);
        Fighter->SetActorRotation(Fighter->BotLook);
        Fighter->NextShot=0;
        const int HP=A.Panels[Window].Strength;
        const int Before=Fighter->Gear[Fighter->Gun].Loaded;
        Fighter->Fire();
        const int Shot=A.Panels[Window].Remaining;
        if(Before-Fighter->Gear[Fighter->Gun].Loaded!=1 || Shot>=HP || Shot<=90)
            Note(TEXT("shot"),Window,Fighter->GetActorLocation(),Window,Shot);
        Fighter->NextShot=0;
        Fighter->SelectTool(true);
        if(!Fighter->UsingTool() || Fighter->ToolTarget()!=Window)Note(TEXT("target"),Window,Fighter->GetActorLocation(),Window,Fighter->ToolTarget());
        Fighter->Swing();
        Fighter->ImpactTool();
        if(!Fighter->PendingBlow || A.Panels[Window].Remaining!=Shot)Note(TEXT("premature"),Window,Start,Window);
        Fighter->SwingAt-=FNightSwing::Seconds*FNightSwing::Impact+.01f;
        Fighter->ImpactTool();
        Fighter->ImpactTool();
        if(Fighter->PendingBlow || A.Panels[Window].Remaining!=Shot-90)Note(TEXT("contact"),Window,Start,Window,A.Panels[Window].Remaining);
        Fighter->SwingAt=-20.f;
        Fighter->NextShot=0;
        Fighter->Swing();
        Fighter->SwingAt-=FNightSwing::Seconds*FNightSwing::Impact+.01f;
        Fighter->ImpactTool();
        if(A.IsLive(Window) || Fighter->ToolTarget()==Window)Note(TEXT("window"),Window,Start,Window);
        UE_LOG(LogTemp,Display,TEXT("Loft common wall pool %d, pistol %d, first swing %d, second swing %d"),HP,Shot,Shot-90,A.Panels[Window].Remaining);
        int Wall=Supports[0];
        Strike(Wall,27);
        if(A.Panels[Wall].Remaining!=A.Panels[Wall].Strength-27)Note(TEXT("hp"),Wall,Start,Wall);
        for(int S=0;S<Supports.Num();++S)
        {
            int Id=Supports[S];
            if(!A.IsLive(Floor))Note(TEXT("early"),1,Start,Id);
            for(int K=0;A.IsLive(Id) && K<4;++K)Strike(Id,90);
            for(int Shape:A.Panels[Id].Boxes)if(!Land->Obstacles[Shape].Gone)Note(TEXT("collider"),1,Start,Id);
        }
        UE_LOG(LogTemp,Display,TEXT("Loft collapsed to %.1f"),High->GetActorLocation().Z);
        if(V::Dist2D(Mode->Chests[0]->GetActorLocation(),High->GetActorLocation())<100.)
            Note(TEXT("stacked"),1,High->GetActorLocation(),Floor);
        if(A.IsLive(Floor) || FMath::Abs(High->GetActorLocation().Z-A.Rooms[0].Foot.Z-1.)>5.)Note(TEXT("collapse"),1,Start,Floor);
        for(ANightSupply* Item:Mode->Items)if(Item->GetActorLocation().Z>=Start.Z-230.)Note(TEXT("float"),1,Start,Floor);
        Changes=State->Damage.Items.Num();
        if(Changes!=4)Note(TEXT("edits"),1,Start,Floor,Changes);
        Land->Restore();
        State->Damage.Clear();
        for(int Id=0;Id<A.Panels.Num();++Id)if(!A.IsLive(Id) || A.Panels[Id].Remaining!=A.Panels[Id].Strength)Note(TEXT("reset"),Id,Start,Id);
    }
    const bool Wrote=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/TEXT("Construction.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Construction tests. %d panels. %d paths to %d rooms. %d raised. %d capsule samples. %d edits. %d issues."),
        A.Panels.Num(),Reached,N,Upper,Steps,Changes,Errors);
    // Run the same probes in increasing order of disruption, on one
    // assembly. The walking test must see all supports restored.
    if(FParse::Param(FCommandLine::Get(),TEXT("NightHouseSuite")))
    {
        if(!Wrote || Errors || Reference)return false;
        Fighter->Destroy();
        for(auto& Box:Mode->Chests)if(IsValid(Box))Box->Destroy();
        Mode->Chests.Reset();
        return FNightHouseRoute::Rehearse(*Land)==0 && Demolish();
    }
    return Wrote && !Errors;
}
#endif
