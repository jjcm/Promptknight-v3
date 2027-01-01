#include "NightIsland.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void ANightIsland::Douse(int Panel)
{
    for(auto& Slot:Spill)
    {
        if(Slot.Index==INDEX_NONE)continue;
        if(Panel!=INDEX_NONE && Architecture.Lamps.IsValidIndex(Slot.Index) &&
            Architecture.Lamps[Slot.Index].Panel!=Panel)continue;
        if(auto* Light=Slot.Light.Get())
        {
            UE_LOG(LogTemp,Verbose,TEXT("Night lamp %d off"),Slot.Index);
            Light->SetVisibility(false);
        }
        Slot.Index=INDEX_NONE;
        Slot.Blend=0;
    }
}

// Sources follow the art. A client walking through a gate should see the
// same warmth inside each room, even with the time of day held at noon.
// Spill starts with six slots, each with a light to lend. A fading source
// keeps its position until it is out, so two nearby windows can't exchange
// colours mid-frame. The entries after the slots have no light. They note
// which nearby lamps are in view, with Blend at one while a lamp is seen.
// Pools cast no shadows, so a lamp behind a wall or a floor stays dark.
void ANightIsland::LightNear(const FVector& Eye,const FVector& Forward,float Dt)
{
    const auto& Lamps=Architecture.Lamps;
    if(!FApp::CanEverRender() || GetNetMode()==NM_DedicatedServer || Lamps.IsEmpty())return;
    // The camera asks first in a frame. A recorded walk asks again from the
    // feet. Serving both would run each fade twice and trade lamps every frame.
    static TWeakObjectPtr<const ANightIsland> Served;
    static uint64 ServedAt=0;
    if(ServedAt==GFrameCounter && Served.Get()==this)return;
    Served=this;
    ServedAt=GFrameCounter;

    constexpr int Budget=6;
    constexpr int Bright=4;
    constexpr int Watched=12;
    constexpr double Reach=1000.; // under one lamp cell, so nine cells cover it
    const float Step=FMath::Clamp(Dt,0.f,.05f); // a hitch can't finish a fade
    auto Size=[](const FNightLantern& L){return FMath::Clamp(L.Radius,10.f,28.f);};
    auto Find=[this](int Id,int From,int End)->FSpill*
    {
        for(int N=From;N<End;++N)if(Spill[N].Index==Id)return &Spill[N];
        return nullptr;
    };

    if(Spill.Num()<Budget)Spill.SetNum(Budget);
    for(int N=0;N<Budget;++N)
    {
        auto& Slot=Spill[N];
        if(Slot.Light.IsValid())continue;
        // All six exist before the drop, so no doorway pays for one. A light is
        // born a ten metre shadow caster. Set it up before the scene sees it.
        auto* Light=NewObject<UPointLightComponent>(this,NAME_None,RF_Transient);
        Light->SetupAttachment(GetRootComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetCanEverAffectNavigation(false);
        Light->SetVisibility(false);
        Light->SetCastShadows(false);
        // Lumens burn out the wall behind a sconce and leave the floor dark.
        // This falloff spreads the same warmth across the whole pool. Its glint
        // on a polished floor is held back, since nothing can shadow that either.
        Light->bUseInverseSquaredFalloff=false;
        Light->LightFalloffExponent=2.f;
        Light->SpecularScale=.45f;
        Light->RegisterComponent();
        Slot.Light=Light;
        Slot.Index=INDEX_NONE;
        Slot.Blend=0.f;
    }

    const FVector Focus=Eye+Forward*216.;
    const auto Cell=FNightArchitecture::LampCell(Focus);
    struct FChoice { int Index; double Rank; float Gain; };
    TArray<FChoice,TInlineAllocator<32>> Near;
    for(int Y=-1;Y<=1;++Y)for(int X=-1;X<=1;++X)
    {
        auto* Bucket=Architecture.LampCells.Find(Cell+FIntPoint(X,Y));
        if(!Bucket)continue;
        for(int Id:*Bucket)
        {
            const auto& L=Lamps[Id];
            if(!Architecture.IsLive(L.Panel))continue;
            const double Range=(L.Center-Focus).SizeSquared();
            if(Range>=FMath::Square(Reach))continue;
            // A lit lamp only yields to one that is clearly closer.
            const double Cost=Range+.205*(L.Center-Eye).SizeSquared();
            const double Rank=Cost*(Find(Id,0,Budget)?.72:1.)/(1.+.01*FMath::Min(30.f,L.Radius));
            Near.Add({Id,Rank,float(FMath::Min(1.,(Reach-FMath::Sqrt(Range))/440.))});
        }
    }
    Near.Sort([](const FChoice& A,const FChoice& B){return A.Rank<B.Rank;});
    if(Near.Num()>Watched)Near.SetNum(Watched,EAllowShrinking::No);

    // Forget the lamps left behind. Newcomers go to the front of the queue,
    // the nearest of them first.
    for(int N=Spill.Num()-1;N>=Budget;--N)
        if(!Near.ContainsByPredicate([&](const FChoice& C){return C.Index==Spill[N].Index;}))
            Spill.RemoveAt(N,1,EAllowShrinking::No);
    for(int N=Near.Num()-1;N>=0;--N)
    {
        if(Find(Near[N].Index,Budget,Spill.Num()))continue;
        FSpill Note;
        Note.Index=Near[N].Index;
        Spill.Insert(Note,Budget);
    }

    // Only a broad face hides a lamp. Posts, rails and glass let it through.
    auto Hides=[this](const FHitResult& Hit)
    {
        if(Hit.bStartPenetrating)return false;
        const UPrimitiveComponent* Shape=Hit.GetComponent();
        FVector Half;
        int Panel=INDEX_NONE;
        if(const int* First=FirstByGroup.Find(Shape))
        {
            const int Id=*First+Hit.Item;
            if(Hit.Item<0 || !Obstacles.IsValidIndex(Id))return false;
            Half=Obstacles[Id].Extent;
            Panel=Obstacles[Id].Panel;
        }
        else if(const auto* Box=Cast<UBoxComponent>(Shape))
        {
            if(const int* Id=PanelByShape.Find(Shape))Panel=*Id;
            Half=Box->GetScaledBoxExtent();
        }
        else return true; // the ground
        if(Architecture.Panels.IsValidIndex(Panel) && Architecture.Panels[Panel].Type==ENightPart::Glass)return false;
        return Half.X+Half.Y+Half.Z-Half.GetMin()-Half.GetMax()>32.;
    };
    // Trace outwards, so a lantern is never hidden by its own housing.
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(NightLampView),false);
    TArray<FHitResult> Hits;
    auto Sees=[&](const FVector& Lamp,const FVector& From)
    {
        GetWorld()->LineTraceMultiByObjectType(Hits,Lamp,From,FCollisionObjectQueryParams(ECC_WorldStatic),Query);
        return !Hits.ContainsByPredicate(Hides);
    };
    // The wearer enters a room well before the camera does. Asking for both
    // has the room lit by the time it comes into view, and keeps the lamps at
    // the door while the camera is still outside. Four short rays at most.
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const AActor* Subject=PC?PC->GetViewTarget():nullptr;
    const FVector Body=Subject?Subject->GetActorLocation():Eye;
    const double Arm=FVector::DistSquared(Body,Eye);
    const bool Apart=Arm>FMath::Square(60.) && Arm<FMath::Square(900.);
    for(int N=FMath::Min(2,Spill.Num()-Budget);N>0;--N)
    {
        FSpill Note=Spill[Budget];
        Spill.RemoveAt(Budget,1,EAllowShrinking::No);
        const FVector& Heart=Lamps[Note.Index].Center;
        const bool Seen=Sees(Heart,Eye) || (Apart && Sees(Heart,Body));
        Note.Blend=Seen?1.f:FMath::Min(Note.Blend,.999f);
        Spill.Add(Note);
    }
    // Allow 0.4 s out of view. Running past the wall between two windows
    // takes less, and the room behind them should not blink.
    for(int N=Budget;N<Spill.Num();++N)
        if(Spill[N].Blend<1.f)Spill[N].Blend=FMath::Max(0.f,Spill[N].Blend-2.5f*Step);

    Near.RemoveAll([&](const FChoice& C)
    {
        const auto* Note=Find(C.Index,Budget,Spill.Num());
        return !Note || Note->Blend<=0.f;
    });
    if(Near.Num()>Bright)Near.SetNum(Bright,EAllowShrinking::No);
    for(const auto& Choice:Near)
    {
        if(Find(Choice.Index,0,Budget))continue;
        auto* Slot=Find(INDEX_NONE,0,Budget);
        if(!Slot)break;
        const auto& L=Lamps[Choice.Index];
        auto* Light=Slot->Light.Get();
        Slot->Index=Choice.Index;
        Slot->Blend=0.f;
        Light->SetWorldLocation(L.Center);
        Light->SetSourceRadius(Size(L));
        Light->SetSourceLength(Size(L)*1.25f);
        Light->SetAttenuationRadius(240.f+Size(L)*5.5f);
        // Reflected light is softer and less saturated than the paper.
        Light->SetLightColor(FMath::Lerp(Reef::Dye(0xffe7be),Reef::Dye(L.Dye),.38f));
        Light->SetVisibility(true);
        UE_LOG(LogTemp,Verbose,TEXT("Night lamp %d on"),Choice.Index);
    }
    for(int N=0;N<Budget;++N)
    {
        auto& Slot=Spill[N];
        if(Slot.Index==INDEX_NONE)continue;
        auto* Light=Slot.Light.Get();
        const auto& L=Lamps[Slot.Index];
        const auto* Choice=Near.FindByPredicate([&](const FChoice& C){return C.Index==Slot.Index;});
        const float Target=Choice?Choice->Gain:0.f;
        Slot.Blend=FMath::FInterpConstantTo(Slot.Blend,Target,Step,Target>Slot.Blend?3.2f:2.6f);
        // After a cut the old rooms are far away. Free their lights at once.
        const bool Left=!Architecture.IsLive(L.Panel) || FVector::DistSquared(L.Center,Focus)>FMath::Square(1.5*Reach);
        if(Left || (!Choice && Slot.Blend<=0.f))
        {
            UE_LOG(LogTemp,Verbose,TEXT("Night lamp %d off"),Slot.Index);
            Light->SetVisibility(false);
            Slot.Index=INDEX_NONE;
            Slot.Blend=0.f;
            continue;
        }
        // Without inverse squares this is on the scale of the sun, which is 5.4.
        float Intensity=3.f+.07f*Size(L);
        if(L.Flicker>0.f)
        {
            // Share the driver's time and phase with Fire.ush. Only the
            // existing nearby light pool follows the volume on the CPU.
            const float A=3.12f*(GetWorld()->GetTimeSeconds()*L.Rate+61.41f*L.Flicker);
            Intensity*=1.f+.105f*FMath::Sin(A)+.043f*FMath::Sin(2.71f*A+8.f*L.Flicker);
        }
        else Intensity*=LightRig.LanternGain;
        Light->SetIntensity(FMath::SmoothStep(0.f,1.f,Slot.Blend)*Intensity);
    }
}
