#include "NightOrchard.h"
#include "NightAtlas.h"
#include "NightBrooks.h"
#include "NightBounce.h"
#include "NightBuggy.h"
#include "NightFighter.h"
#include "NightFX.h"
#include "NightFruitArt.h"
#include "NightIsland.h"
#include "NightLandscape.h"
#include "NightMode.h"
#include "NightPilot.h"
#include "NightSound.h"
#include "Engine/World.h"

namespace NightOrchard
{
using namespace Reef;
constexpr int PotGain=35;
constexpr double SplashReach=475.,HandReach=213.;

static void Vessel(FNightBuild& Place,int Panel)
{
    // A squat glazed nectar jar in a brass cradle. The cross is a raised
    // inlay on four sides so a player approaching from any path can read it.
    Place.Block(Panel,V(0,0,55),V(41,41,58));
    if(!FApp::CanEverRender())return;
    auto& Body=Place.Art(Panel);
    const V Foot=Place.Origin;
    const FPaint Ink(0x133540,.48),Jade(0x259975,.26),Mint(0x86f689,.3,0,.42),
        Juice(0x62ea60,.25,0,.38),Brass(0xffbe52,.31,.52),Light(0xf4ffde,.32,.04,.66);
    constexpr int N=20;
    Body.Drum(Foot+V(0,0,1),37,25,Ink,N);
    Body.Lathe(Foot,8,25,36,45,Jade,N);
    Body.Lathe(Foot,25,84,45,45,Juice,N);
    Body.Lathe(Foot,84,96,45,33,Mint,N);
    Body.Lathe(Foot,96,105,33,27,Jade,N);
    Body.Drum(Foot+V(0,0,106),28,8,Ink,N);
    Body.Drum(Foot+V(0,0,113),23,9,FPaint(0xb96a38,.84),N);
    Body.Drum(Foot+V(0,0,118),20,2,Brass,N);
    for(double Z:{21.,87.})
    {
        Body.Drum(Foot+V(0,0,Z),46,10,Ink,N);
        Body.Drum(Foot+V(0,0,Z),46.7,5,Brass,N);
    }
    for(int I=0;I<4;++I)
    {
        const double A=I*.5*UE_DOUBLE_PI;
        const V Side=Place.At(V(45*cos(A),45*sin(A),54));
        const FQuat R=Place.Turn(FQuat(V::UpVector,A));
        Body.Drum(Side,21,6,Ink,16,R*FQuat(V::RightVector,UE_DOUBLE_HALF_PI));
        Body.Box(Side+R.GetAxisX()*4,V(1.8,5,15),Light,R);
        Body.Box(Side+R.GetAxisX()*4,V(1.8,15,5),Light,R);
        const V Post=Place.At(V(45*cos(A+.7854),45*sin(A+.7854),54));
        Body.Box(Post,V(3,4.5,31),Ink,R*FQuat(V::UpVector,.7854));
        Body.Box(Post,V(3.6,2.2,30),Brass,R*FQuat(V::UpVector,.7854));
    }
    Place.Kindle(Panel,Foot+V(0,0,106),186.,0x4aff91);
}

static bool Visible(const UWorld* World,V From,V To,const AActor* Ignore)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrchardReach),false,Ignore);
    return !World->LineTraceTestByChannel(From,To,ECC_Visibility,Query);
}

// Hand picking and a vehicle impact share the same remainder and timer.
static void Harvest(ANightState& State,int Id,int Remaining)
{
    const uint32 Stamp=State.RoundStamp();
    auto* Prior=State.Harvest.FindByPredicate([=](const FNightHarvest& H){return H.Id==Id && H.Round==Stamp;});
    auto& Taken=Prior?*Prior:State.Harvest.AddDefaulted_GetRef();
    Taken.Remaining=Remaining;
    Taken.Id=Id;
    Taken.Until=NightRules::Now(State.GetWorld())+FNightFruit::Regrow;
    Taken.Round=Stamp;
    State.ForceNetUpdate();
    State.Harvested(Stamp,Id);
}
}

// Mark the bins touched by broad-phase bounds once. Testing every island
// block for every planting candidate would add millions of distance checks.
void FNightOrchard::Sow(FNightLandscape& Site)
{
    using namespace NightOrchard;
    Beds.SetNum(Side*Side);
    TArray<TArray<int>> Bins;
    Bins.SetNum(Beds.Num());
    for(int I=0;I<Site.Obstacles.Num();++I)
    {
        const auto& Block=Site.Obstacles[I];
        const V P=Block.Center;
        const double Radius=Block.Extent.Size()+380.;
        const int Right=FMath::Min(Side-1,Bin(P.X+Radius));
        const int Bottom=FMath::Min(Side-1,Bin(P.Y+Radius));
        for(int J=FMath::Max(0,Bin(P.Y-Radius));J<=Bottom;++J)
            for(int K=FMath::Max(0,Bin(P.X-Radius));K<=Right;++K)
                Bins[Index(K,J)].Add(I);
    }
    auto Clear=[&](int Cell,V Feet,double Pad)
    {
        if(Feet.Z<73. || Site.Normal(Feet.X,Feet.Y).Z<.916 || Site.RoadDistance(FVector2D(Feet))<710.)return false;
        if(NightBrooks::BankDistance(FVector2D(Feet),Pad,true)<Pad)return false;
        for(int I:Bins[Cell])if(Site.Obstacles[I].Stops(Feet,Pad))return false;
        return true;
    };
    int Total=0,Blue=0,Purple=0;
    for(int Cell=0;Cell<Beds.Num();++Cell)
    {
        FRandomStream R(3907+Cell*113);
        const double X=(Cell%Side-Side/2+.5)*Spacing,Y=(Cell/Side-Side/2+.5)*Spacing;
        // A sheltered roadside here and there holds an emergency jar.
        // Keep it clear of traffic, doors, chest approaches and cover.
        const bool Jar=R.FRand()<.105f;
        bool Placed=false;
        for(int Shot=0;Shot<6;++Shot)
        {
            // Keep draw order identical for Clang and MSVC. The plant ID is sent over the network.
            const double OffsetX=R.FRandRange(-2240.f,2240.f);
            const double OffsetY=R.FRandRange(-2240.f,2240.f);
            const V Soil=Site.At(X+OffsetX,Y+OffsetY);
            if(!Clear(Cell,Soil,176.))continue;
            const double Facing=R.FRand()*2.*UE_DOUBLE_PI;
            if(Jar && !Placed && Site.Normal(Soil.X,Soil.Y).Z>.979)
            {
                // A jar can block the door before the driver can even board.
                // Try the next site in this cell. Bushes have no solid body.
                if(Site.Architecture.InRunUp(FVector2D(Soil),58.))continue;
                FNightBuild Kit(Site,Soil,Facing);
                const int Panel=Kit.Panel(ENightPart::Prop,40);
                Vessel(Kit,Panel);
                Pots.Add(Panel);
                Placed=true;
                continue;
            }
            if(Placed && FVector::DistSquared2D(Soil,Site.Obstacles.Last().Center)<FMath::Square(650.))continue;
            FRoot& Plant=Beds[Cell];
            Plant.Id=Cell;
            Plant.Region=uint8(NightReach::Climate(FVector2D(Soil)).Region());
            // Every 2 by 2 group alternates colours with a small shield bias.
            Plant.Blue=((Cell/Side+Cell%Side)&1)!=0 || R.FRand()<.16f;
            const V Normal=Site.Normal(Soil.X,Soil.Y);
            const auto Tilt=FQuat::FindBetweenNormals(V::UpVector,(Normal+V::UpVector*.42).GetSafeNormal());
            Plant.At=FTransform(Tilt*FQuat(V::UpVector,Facing),Soil-V(0,0,3),V(R.FRandRange(.92f,1.13f)));
            // Last draw in this cell, after placement and plant scale.
            Plant.Bounce=R.FRand()<.205f;
            if(Plant.Bounce){Plant.Region=1;Plant.Blue=false;++Purple;}
            ++Total;
            Blue+=Plant.Blue?1:0;
            break;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Island harvest. %d plants, %d blue, %d green, %d purple, %d breakable jars."),Total,Blue,Total-Blue-Purple,Purple,Pots.Num());
}

FNightFruit FNightFruit::FromKind(int Kind)
{
    if(!IsFruit(Kind))return {};
    if(Kind==BounceKind)return {INDEX_NONE,1,false,false,true};
    const int Species=Kind-FirstKind;
    return {INDEX_NONE,uint8(Species/2),bool(Species%2),false};
}

const TCHAR* FNightFruit::Name() const
{
    if(Bounce)return TEXT("BOUNCEBERRY");
    static constexpr const TCHAR* Names[]={
        TEXT("KETTLE GOURD"),TEXT("RIMEBERRY"),TEXT("TWINHEART CHERRY"),TEXT("KEYWING PLUM"),
        TEXT("FLAREPEAR"),TEXT("PINWHEEL MELON"),TEXT("GEODE POMEGRANATE"),TEXT("MOONCRADLE")
    };
    return Names[FMath::Clamp(int(Region),0,7)];
}

int FNightOrchard::Remaining(const ANightState& State,int Id) const
{
    if(!Beds.IsValidIndex(Id) || Beds[Id].Id!=Id)return 0;
    for(const FNightHarvest& Item:State.Harvest)
        if(Item.Id==Id && Item.Round==State.RoundStamp() && Item.Until>NightRules::Now(State.GetWorld()))
            return Item.Remaining;
    return Beds[Id].Bounce?FNightFruit::Bunch:1;
}

FNightFruit FNightFruit::Near(const ANightFighter& Fighter)
{
    if(!Fighter.Standing() || Fighter.HandsBusy() || Fighter.Gliding || Fighter.Staged ||
       Fighter.HealAt>=0 || !Fighter.Armed())return {};
    const UWorld* World=Fighter.GetWorld();
    const auto* State=World->GetGameState<ANightState>();
    if(!State || !State->Island || !State->Island->Ready())return {};
    const auto& Orchard=State->Island->Orchard;
    const auto From=Fighter.GetActorLocation();
    // The margin from a plant to the edge of its cell exceeds hand reach.
    const int Id=FNightOrchard::Index(FNightOrchard::Bin(From.X),FNightOrchard::Bin(From.Y));
    if(!Orchard.Beds.IsValidIndex(Id))return {};
    const auto& Plant=Orchard.Beds[Id];
    if(Plant.Id!=Id || FVector::DistSquared(From,Plant.Reach())>FMath::Square(NightOrchard::HandReach) ||
        !NightOrchard::Visible(World,From,Plant.Reach(),&Fighter))return {};
    const int Count=Orchard.Remaining(*State,Id);
    if(!Count)return {};
    return {Id,Plant.Region,Plant.Blue,!Plant.Bounce && (Plant.Blue?Fighter.Shield:Fighter.Health)>=100,Plant.Bounce,Count};
}

bool FNightFruit::Eat(ANightFighter& Fighter,int32 Expected)
{
    return Pick(Fighter,Expected,false);
}

bool FNightFruit::Stow(ANightFighter& Fighter,int32 Expected)
{
    return Pick(Fighter,Expected,true);
}

bool FNightFruit::Restore(ANightFighter& Fighter) const
{
    if(!Fighter.HasAuthority())return false;
    int32& Meter=Blue?Fighter.Shield:Fighter.Health;
    if(Meter>=100)return false;
    const int More=FMath::Min(Gain,100-Meter);
    Meter+=More;
    if(Fighter.Pilot)Fighter.Pilot->ClientPickup(FString::Printf(TEXT("+%d %s"),More,
        Blue?TEXT("shield"):TEXT("health")),false);
    return true;
}

bool FNightFruit::Pick(ANightFighter& Fighter,int32 Expected,bool Save)
{
    if(!Fighter.HasAuthority() || Expected<0)return false;
    const FNightFruit Choice=Near(Fighter);
    if(Choice.Id!=Expected)return false;
    int Quantity=1;
    if(Save)
    {
        if(!Fighter.CanPack(Choice.Blue,Choice.Bounce))return false;
        if(Choice.Bounce)Quantity=FMath::Min(Choice.Available,Bunch-Fighter.StackSize(Fighter.BounceStack));
        for(int I=0;I<Quantity;++I)Fighter.PackFruit(Choice.Kind());
        if(Fighter.Pilot)Fighter.Pilot->ClientPickup(Choice.Bounce?
            FString::Printf(TEXT("+%d Bounceberr%s"),Quantity,Quantity==1?TEXT("y"):TEXT("ies")):
            FString::Printf(TEXT("Stowed %s"),Choice.Name()),false);
    }
    else if(Choice.Bounce || !Choice.Restore(Fighter))return false;
    NightOrchard::Harvest(*Fighter.GetWorld()->GetGameState<ANightState>(),Choice.Id,Choice.Available-Quantity);
    Fighter.ForceNetUpdate();
    return true;
}

void FNightOrchard::DriveThrough(ANightState& State,ANightBuggy& Car,const FTransform& From,const FTransform& To,FVector Extent) const
{
    // One plant per 60 m cell, at least 7.6 m inside it. Even the longest
    // chassis plus one motor substep fits in that margin.
    const FVector End=To.GetLocation();
    const int Id=Index(Bin(End.X),Bin(End.Y));
    if(!Beds.IsValidIndex(Id))return;
    const auto& Plant=Beds[Id];
    if(Plant.Id!=Id || Plant.Bounce)return;
    const FVector Point=Plant.Reach();
    const FVector A=From.InverseTransformPosition(Point),B=To.InverseTransformPosition(Point);
    const FBox Hull(-Extent,Extent);
    // Only an entry counts. Staying over a regrowing plant cannot farm it.
    if(Hull.IsInsideOrOn(A) || !FMath::LineBoxIntersection(Hull,A,B,B-A) || !Ripe(State,Id))return;
    const FNightFruit Fruit{Id,Plant.Region,Plant.Blue};
    if(!ANightBounce::Crush(Car,Point,Fruit.Kind()))return;
    NightOrchard::Harvest(State,Id,0);
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp,Display,TEXT("Bush splash bush=%d kind=%d %s"),Id,Fruit.Kind(),*Point.ToString());
#endif
}

void FNightOrchard::Splash(ANightIsland& Island,int Panel) const
{
    using namespace NightOrchard;
    UWorld* World=Island.GetWorld();
    auto* Host=World->GetAuthGameMode<ANightMode>();
    if(!Host)return;
    const V Origin=Island.Obstacles[Island.Architecture.Panels[Panel].Boxes[0]].Center;
    for(ANightFighter* Fighter:Host->Fighters)
    {
        if(!IsValid(Fighter) || !Fighter->Standing() || Fighter->Gliding || Fighter->Staged || Fighter->Health>=100)continue;
        const V To=Fighter->GetActorLocation();
        if(V::DistSquared(Origin,To)>FMath::Square(SplashReach) || !Visible(World,Origin,To,Fighter))continue;
        const int More=FMath::Min(100-Fighter->Health,PotGain);
        Fighter->Health+=More;
        Fighter->ForceNetUpdate();
        if(Fighter->Pilot)Fighter->Pilot->ClientPickup(FString::Printf(TEXT("Nectar jar  +%d health"),More),false);
    }
}

void ANightState::Harvested_Implementation(uint32 Round,int32 Bed)
{
    if(GetNetMode()==NM_DedicatedServer || Round!=RoundStamp() || !Island || !Island->Orchard.Beds.IsValidIndex(Bed))return;
    const auto& Plant=Island->Orchard.Beds[Bed];
    if(Plant.Id==Bed)FNightOrchard::Shine(*GetWorld(),Plant.Reach(),Plant.Blue,false,Plant.Bounce);
}

void FNightOrchard::Shine(UWorld& World,FVector Point,bool Blue,bool Pot,bool Bounce)
{
    if(!FApp::CanEverRender())return;
    using namespace Reef;
    if(auto* Mixer=World.GetSubsystem<UNightSound>())
        Mixer->At(nullptr,"Heal",Point,Pot?.55f:.38f,Blue?1.2f:1.f);
    auto* FX=World.GetSubsystem<UNightFX>();
    if(!FX)return;
    FRandomStream R(3342);
    const uint32 Hue=Bounce?0xc179ff:Blue?0x55dfff:0x8dff63;
    FX->Burst(Point,V::UpVector,Pot?28:13,Hue,Pot?250.f:93.f,Pot?11.f:7.f,.57f);
    const int Rays=Pot?52:21;
    for(int I=0;I<Rays;++I)
    {
        const double A=2.*UE_DOUBLE_PI*I/Rays;
        const V Out(cos(A),sin(A),0);
        const V Place=Point+Out*(Pot?48.:17.);
        const V Speed=Out*(Pot?760.:113.)+V::UpVector*R.FRandRange(110.f,280.f);
        FX->Spark(Place,Speed,Dye(I%3?Hue:0xf8ffe5),R.FRandRange(3.f,8.f),.64f,.024f,1.f,470.f);
    }
}

// Keep a small ring of components around the camera. A picked fruit
// vanishes independently of the stem. Reuse the exact same spot and
// orientation when it regrows. None of these meshes generate collision.
void FNightOrchard::Tend(ANightIsland& Island,const ANightState& State,FVector Camera,float Dt)
{
    using namespace Reef;
    NextPass-=Dt;
    if(NextPass>0 && LastPicked==State.Harvest.Num() && V::DistSquared(LastEye,Camera)<FMath::Square(580.))return;
    LastPicked=State.Harvest.Num();
    LastEye=Camera;
    NextPass=.12f;
    auto Art=[&](int Region,int Part)->const FReefMesh&
    {
        auto& Stored=Stock[Region][Part];
        if(!Stored)
        {
            Stored=MakeShared<FReefMesh>();
            NightFruitArt::Build(*Stored,Region,Part);
        }
        return *Stored;
    };
    constexpr double Range=11900.;
    TArray<int,TInlineAllocator<32>> VisibleBeds;
    for(int Y=Bin(Camera.Y-Range);Y<=Bin(Camera.Y+Range);++Y)
        for(int X=Bin(Camera.X-Range);X<=Bin(Camera.X+Range);++X)
        {
            const int Id=Index(X,Y);
            if(Beds.IsValidIndex(Id) && Beds[Id].Id==Id && V::DistSquared(Camera,Beds[Id].Reach())<Range*Range)
                VisibleBeds.Add(Id);
        }
    const int Pulse=FMath::FloorToInt(NightRules::Now(Island.GetWorld())*4.f);
    auto* Glow=Pulse==LastPulse?nullptr:Island.GetWorld()->GetSubsystem<UNightFX>();
    LastPulse=Pulse;
    for(auto& Slot:Pool)
    {
        if(Slot.Root==INDEX_NONE)continue;
        if(!Slot.Stem.IsValid() || !Slot.Fruit.IsValid() || !VisibleBeds.RemoveSingleSwap(Slot.Root))
        {
            if(Slot.Stem.IsValid())Slot.Stem->SetVisibility(false);
            if(Slot.Fruit.IsValid())Slot.Fruit->SetVisibility(false);
            Slot.Root=INDEX_NONE;
            continue;
        }
        const bool Fresh=Ripe(State,Slot.Root);
        // A few moving glints on a ripe cluster help separate it from
        // colored leaves at a glance. No per-plant tick, light or sound.
        if(Fresh && Glow)
        {
            const FRoot& Bed=Beds[Slot.Root];
            const double Distance=V::DistSquared(Bed.Reach(),Camera);
            if(Distance<4400.*4400.)
            {
                const double Phase=2.399963*(Pulse%997)+.73*Slot.Root;
                const V Radial(cos(Phase),sin(Phase),0);
                const V At=Bed.Reach()+Radial*(24.+14.*cos(Phase*2.))+V::UpVector*(33.+28.*sin(Phase*3.));
                Glow->Spark(At,V(-Radial.Y*10.,Radial.X*10.,38.),Dye(Bed.Bounce?0xbe66ff:Bed.Blue?0x58eaff:0xb8ff5d,.89f),
                    2.4f+.0011f*float(FMath::Sqrt(Distance)),.85f,.019f,1.25f,1.8f);
            }
        }
        if(Slot.Visible!=Fresh)
        {
            Slot.Fruit->SetVisibility(Fresh);
            Slot.Visible=Fresh;
        }
    }
    VisibleBeds.Sort([&](int A,int B)
    {
        return V::DistSquared(Camera,Beds[A].Reach())<V::DistSquared(Camera,Beds[B].Reach());
    });
    int Added=0;
    for(int Id:VisibleBeds)
    {
        if(Added++>=2){NextPass=0;break;}
        const FRoot& Bed=Beds[Id];
        const int Species=Bed.Bounce?16:Bed.Region*2+int(Bed.Blue);
        auto* Existing=Pool.FindByPredicate([&](const FDisplay& Item){return Item.Root<0 && Item.Species==Species;});
        if(!Existing)Existing=Pool.FindByPredicate([](const FDisplay& Item){return Item.Root<0;});
        FDisplay& Slot=Existing?*Existing:Pool.AddDefaulted_GetRef();
        auto Show=[&](TWeakObjectPtr<UProceduralMeshComponent>& Part,int Which,bool ShowNow)
        {
            if(!Part.IsValid())Part=Art(Bed.Region,Which).Render(Island.Landscape,TEXT("Enamel"),true);
            else if(Slot.Species!=Species)Art(Bed.Region,Which).Section(Part.Get(),0,TEXT("Enamel"));
            Part->SetWorldTransform(Bed.At);
            Part->SetVisibility(ShowNow);
        };
        Slot.Visible=Ripe(State,Id);
        Show(Slot.Stem,0,true);
        Show(Slot.Fruit,Bed.Bounce?3:Bed.Blue?2:1,Slot.Visible);
        Slot.Root=Id;
        Slot.Species=Species;
    }
}
