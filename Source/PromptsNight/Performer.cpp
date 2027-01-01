#include "Performer.h"
#include "NightSupply.h"
#include "NightProfiling.h"
#include "NightMaul.h"
#include "NightTravelLab.h"
#include "NightGround.h"
#include "NightAim.h"
#include "NightFX.h"
#include "NightFiligree.h"
#include "NightRules.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"

namespace
{
    // A drop can put nearly every glider on the ground on adjacent frames.
    // Stage hidden prop sections a few at a time during descent. Revealing
    // existing sections needs no mesh rebuild or scene-proxy registration.
    bool AllowLoadout()
    {
#if !UE_BUILD_SHIPPING
        static const bool Cold=FParse::Param(FCommandLine::Get(),TEXT("NightColdLanding"));
        if(Cold)return false;
#endif
        check(IsInGameThread());
        static uint64 Last=MAX_uint64;
        static int Left=0;
        if(Last!=GFrameCounter){Last=GFrameCounter;Left=2;}
        if(!Left)return false;
        --Left;
        return true;
    }

    bool PresentImmediately()
    {
#if !UE_BUILD_SHIPPING
        static const bool Prior=FParse::Param(FCommandLine::Get(),TEXT("NightPriorPose"));
        return !Prior;
#else
        return true;
#endif
    }

    template<typename T>
    T* Part(USceneComponent* Parent)
    {
        T* C=NewObject<T>(Parent->GetOwner(),NAME_None,RF_Transient);
        C->SetupAttachment(Parent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(true);
        C->SetReceivesDecals(false);
        // Channel two is the soft skylight reflected onto moving characters.
        // The victory closeup switches from it to its own portrait lighting.
        C->SetLightingChannels(true,false,true);
        C->RegisterComponent();
        return C;
    }
}

bool UPerformer::Dress(const FString& Id)
{
    auto* Outfit=GetWorld()->GetSubsystem<UWardrobe>();
    auto Next=Outfit->Load(Id);
    if(Rig && Rig==Next)return true;
    const bool Visible=FApp::CanEverRender() && GetWorld()->GetNetMode()!=NM_DedicatedServer;
    if(!Next || (Visible && !Next->Skin.IsValid()))return false;
    FrameForScope(false);
    if(ScopeShadow)ScopeShadow->SetSkinnedAssetAndUpdate(nullptr);
    SurfacePose.Reset();
    Rig=Next;
    RehearsalGun=-1;
    Recorded.Reset();
    Motion.Reset(*Rig);
    if(Visible && !Skin)
    {
        Skin=Part<UPoseableMeshComponent>(this);
        Skin->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        // Distant fighters complete their solve after actor ticks. A
        // component tick would show last frame's limbs alongside this
        // frame's prop and hit surface. We own every bone on this mesh.
        if(PresentImmediately())Skin->SetComponentTickEnabled(false);
        else Skin->AddTickPrerequisiteActor(GetOwner());
        Prop=Part<UProceduralMeshComponent>(this);
        Cell=Part<UProceduralMeshComponent>(Prop);
        Slide=Part<UProceduralMeshComponent>(Prop);
        Connector=Part<UProceduralMeshComponent>(this);
    }
    if(Visible)
    {
        ShowZones(false);
        Skin->SetSkinnedAssetAndUpdate(Rig->Skin.Get());
        if(Rig->Eyes && !Cornea)
        {
            Cornea=Part<UProceduralMeshComponent>(this);
            Lids=Part<UProceduralMeshComponent>(this);
            Cornea->SetCastShadow(false);
            Lids->SetCastShadow(false);
        }
        FitEyes();
        FitThruster();
    }
    Space.SetNum(Rig->Parents.Num());
    if(PrimedWeapon>=0)
    {
        SetWeaponSectionsVisible(true);
        PrimedWeapon=-1;
    }
    Equipped=-2;
    Pose("idle",0.f);
    if(Visible)
        if(auto* FX=GetWorld()->GetSubsystem<UNightFX>())FX->Combat.Prime(*this);
    return true;
}

FBoxSphereBounds UPerformer::CalcBounds(const FTransform& LocalToWorld) const
{
    if(!FramingScope || !Rig)return Super::CalcBounds(LocalToWorld);
    // Culling uses the narrow world frustum before the GPU widens the
    // local player's view. Include the arm reach and a long gun as well.
    const double Reach=double(Rig->Dimensions.Size())+120.;
    return FBoxSphereBounds(FSphere(FVector(0.,0.,.5*Rig->Dimensions.Z),Reach)).TransformBy(LocalToWorld);
}

void UPerformer::FramePart(UPrimitiveComponent* Piece) const
{
    if(!Piece)return;
    Piece->bUseAttachParentBound=FramingScope;
    Piece->UpdateBounds();
    Piece->SetFirstPersonPrimitiveType(FramingScope?EFirstPersonPrimitiveType::FirstPerson:EFirstPersonPrimitiveType::None);
}

void UPerformer::FrameForScope(bool Active)
{
    if(!Skin)return;
    // Reuse the whole pickup mesh for a single world-space rifle shadow.
    // A tier or model change can happen while zoom is still settling.
    const bool Rifle=Active && Equipped==NightRules::Sniper && Prop->IsVisible();
    if(Rifle && (ShadowModel!=AppliedModel || ShadowRank!=AppliedRank))
    {
        if(!RifleShadow)
        {
            RifleShadow=Part<UProceduralMeshComponent>(Prop);
            RifleShadow->SetHiddenInGame(true);
            RifleShadow->SetCastHiddenShadow(true);
        }
        GetWorld()->GetSubsystem<UWardrobe>()->DressProp(RifleShadow,Equipped,AppliedRank,AppliedModel);
        ShadowModel=AppliedModel;
        ShadowRank=AppliedRank;
    }
    if(RifleShadow)RifleShadow->SetCastShadow(Rifle);

    if(FramingScope==Active)return;
    FramingScope=Active;
    UpdateBounds();
    // The body, eyes and held gun must share a projection. Never move a
    // bone or the physical muzzle, even for one frame. Update the prop
    // before its children so they inherit the wearer's culling bounds.
    UPrimitiveComponent* Parts[]={Skin,Cornea,Lids,Prop,Cell,Slide,Connector,Assist,Thruster};
    for(auto* Piece:Parts)FramePart(Piece);

    // First-person primitives lose their world shadows. Share the existing
    // posed bones with a hidden caster only on the local camera subject.
    if(Active)
    {
        if(!ScopeShadow)
        {
            ScopeShadow=Part<USkeletalMeshComponent>(Skin);
            ScopeShadow->SetComponentTickEnabled(false);
            ScopeShadow->SetHiddenInGame(true);
            ScopeShadow->SetCastHiddenShadow(true);
        }
        if(ScopeShadow->GetSkinnedAsset()!=Rig->Skin.Get())
            ScopeShadow->SetSkinnedAssetAndUpdate(Rig->Skin.Get());
    }
    if(ScopeShadow)
    {
        ScopeShadow->SetLeaderPoseComponent(Active?Skin.Get():nullptr);
        ScopeShadow->SetCastShadow(Active);
    }
}

#if !UE_BUILD_SHIPPING
bool UPerformer::CheckScopeParts(bool Active) const
{
    if(!Skin)return !FApp::CanEverRender();
    const auto Type=Active?EFirstPersonPrimitiveType::FirstPerson:EFirstPersonPrimitiveType::None;
    UPrimitiveComponent* Parts[]={Skin,Cornea,Lids,Prop,Cell,Slide,Connector,Assist,Thruster};
    for(const auto* Piece:Parts)
    {
        if(!Piece)continue;
        if(Piece->FirstPersonPrimitiveType!=Type || Piece->bUseAttachParentBound!=Active)return false;
        if(Active && (!Piece->Bounds.Origin.Equals(Bounds.Origin,.01) ||
                      !Piece->Bounds.BoxExtent.Equals(Bounds.BoxExtent,.01)))return false;
    }
    const bool Rifle=Active && Equipped==NightRules::Sniper && Prop->IsVisible();
    if((RifleShadow && RifleShadow->CastShadow)!=Rifle || (ScopeShadow && ScopeShadow->CastShadow)!=Active)return false;
    if(Active && (!ScopeShadow->bHiddenInGame || ScopeShadow->LeaderPoseComponent.Get()!=Skin.Get()))return false;
    return !Rifle || (RifleShadow->bHiddenInGame && RifleShadow->GetNumSections()>0 &&
                      ShadowModel==AppliedModel && ShadowRank==AppliedRank);
}
#endif

void UPerformer::ShowZones(bool Enabled)
{
    if(!Skin || Enabled==Zones)return;
    auto* Material=Enabled?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Zones.M_Zones")):nullptr;
    if(Enabled && !Material)return;
    Skin->SetMaterial(0,Material);
    Zones=Enabled;
    if(Enabled && Thruster)Thruster->SetVisibility(false);
    if(Enabled && Cornea)
    {
        Cornea->SetVisibility(false);
        Lids->SetVisibility(false);
    }
}

void UPerformer::Pose(FName Clip,float Phase)
{
    if(!Rig)return;
    auto* Track=Rig->Find(Clip);
    if(!Track)Track=Rig->Find("idle");
    Track->Sample(Phase,Display);
    if(Clip=="jump" && Track==Rig->Find("jump"))
    {
        // In-game travel is predicted by CharacterMovement. The isolated view
        // replays that same launch impulse for the duration of the filmed pose.
        float T=FMath::Clamp(Phase,0.f,1.f);
        Display.Root.Z+=4.f*98.f*T*(1.f-T);
    }
    // Isolated flight clips need room below their local origin. The
    // moving character carries this height in its world transform.
    if(Clip=="fall" || Clip=="glide")
        Display.Root.Z+=Rig->FlightRoom();
    if(Rig->Eyes)
    {
        // Time belongs to the clip when the editor is stepping or scrubbing.
        const float Local=Phase*Track->Duration;
        Look=Rig->Eyes->Read(Local);
        if(Track->Loop)
            Look*=FMath::SmoothStep(0.f,.113f,Local)*FMath::SmoothStep(0.f,.113f,Track->Duration-Local);
    }
    if(Rig->IsRigid())
    {
        Beat=Phase*FMath::Max(1.f,FMath::RoundToFloat(2.4f*Track->Duration));
        Thrust=Clip=="sprint" || Clip=="jump"?1.f:Clip=="run"?.83f:Clip=="walk"?.46f:.12f;
        Power=Clip=="down"?1.f-FMath::SmoothStep(.04f,.49f,Phase):1.f;
    }
    Present(Display,Track->Weapon,Clip=="swap"?Phase:-1.f);
}

// The first pass through a gameplay take records every simulated tick. Scrubbing
// later uses that same history, including plant locks, inertia and aim filtering.
void UPerformer::Rehearse(int Weapon,float Time,int Profile)
{
    if(!Rig)return;
    if(Weapon!=RehearsalGun || Profile!=RehearsalProfile)
    {
        Playback.Reset(*Rig);
        Recorded.Reset(721);
        RecordedEquipment.Reset(721);
        RehearsalProfile=Profile;
        RehearsalGun=Weapon;
    }
    const bool Trip=NightTravelLab::Has(Profile);
    FNightGround Ground;
    if(Trip)Ground.UsePlatform();
    const float Cursor=FMath::Clamp(60.f*Time,0.f,NightTravelLab::Duration(Profile)*60.f-.001f);
    const int Lower=FMath::FloorToInt(Cursor);
    while(Recorded.Num()<=Lower+1)
    {
        const float T=FMath::Min(11.99999f,Recorded.Num()/60.f);
        auto In=FNightDrive::Rehearsal(T,Weapon,Profile);
        if(Trip && !In.Airborne && !In.Seated)In.Ground=&Ground;
        auto& Sample=Recorded.AddDefaulted_GetRef();
        RecordedEquipment.Add(int8(Playback.Evaluate(*Rig,In,1.f/60.f,Sample)));
        if(In.Airborne && !Trip)
        {
            float F=(T-7.97f)/.8f;
            const float Rise=In.Gliding?Rig->FlightRoom()*(1.f-FMath::SmoothStep(.96f,1.4f,T)):4.f*94.6f*F*(1.f-F);
            Sample.Root.Z+=Rise;
            Sample.Prop.Z+=Rise;
        }
    }
    Display=Recorded[Lower];
    Display.Blend(Recorded[Lower+1],Cursor-Lower);
    const FNightDrive Sample=FNightDrive::Rehearsal(Cursor/60.f,Weapon,Profile);
    if(Rig->Eyes)
    {
        Look=Rig->Eyes->Read(Time);
        if(Sample.Aiming){Look.Y*=.16f;Look.Z*=.16f;}
    }
    Beat=Time*2.4f;
    Thrust=FMath::Clamp(Sample.Velocity.Size()/740.f,0.f,1.f);
    Power=Sample.Down<0?1.f:1.f-FMath::SmoothStep(.08f,.58f,Sample.Down);
    if(Profile==NightTravelLab::Recovery && Rig->IsRigid())
    {
        // Match ApplyDrive without depending on the previous scrub position.
        const float T=Cursor/60.f+1.f/60.f;
        Power=FMath::Clamp(Sample.Knocked?1.f-2.f*(T-NightTravelLab::DownAt):
            T>NightTravelLab::RevivedAt()?3.f*(T-NightTravelLab::RevivedAt()):1.f,0.f,1.f);
    }
    Present(Display,RecordedEquipment[Lower],Sample.Swap,&Sample);
}

void UPerformer::Drive(const FNightDrive& Driver,float Delta)
{
    if(!Rig)return;
    const int Weapon=Motion.Evaluate(*Rig,Driver,Delta,Display);
    ApplyDrive(Driver,Delta,Weapon);
}

void UPerformer::ApplyDrive(const FNightDrive& Driver,float Delta,int Weapon)
{
    if(Rig->Eyes)
    {
        LookTime+=FMath::Max(Delta,0.f);
        Look=Rig->Eyes->Read(LookTime);
        if(Driver.Aiming){Look.Y*=.16f;Look.Z*=.16f;}
    }
    if(Rig->IsRigid())
    {
        Thrust=FMath::Lerp(Thrust,FMath::Clamp(Driver.Velocity.Size()/740.f,0.f,1.f),1.f-FMath::Exp(-Delta*9.f));
        Beat=FMath::Fmod(Beat+Delta*(2.4f+Thrust*1.7f),1.f);
        Power=Driver.Knocked?FMath::Max(0.f,Power-2.f*Delta):
            Driver.Down<0?FMath::Min(1.f,Power+3.f*Delta):1.f-FMath::SmoothStep(.08f,.58f,Driver.Down);
    }
    Present(Display,Weapon,Driver.Swap,&Driver);
}

FVector UPerformer::Center(FName Bone) const
{
    int Index=Rig?Rig->Bone(Bone):INDEX_NONE;
    return Space.IsValidIndex(Index)?GetComponentTransform().TransformPosition(Space[Index].GetTranslation()):GetComponentLocation();
}

FVector UPerformer::Muzzle() const
{
    if(Equipped<0)return Center("head");
    if(Prop)return Prop->GetComponentTransform().TransformPosition(Barrel);
    const FTransform Socket(FQuat(Display.PropRotation),FVector(Display.Prop),FVector(Display.PropScale));
    return GetComponentTransform().TransformPosition(Socket.TransformPosition(Barrel));
}

void UPerformer::Unfold(float Phase,bool Changed)
{
    // Reversible, frame-addressable materialization. The stock and muzzle
    // dissolve into the palm before the replicated slot changes at 50%.
    const float Edge=FMath::Abs(Phase-.5f);
    const bool Active=Edge<.41f;
    if(!Active && !Projecting)return;
    if(!Sweep)
    {
        auto* Design=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Exchange.M_Exchange"));
        if(!Design)return;
        Sweep=UMaterialInstanceDynamic::Create(Design,this);
    }
    if(Active)
    {
        const float Extent=FMath::Max(31.f,float(Barrel.Size()))+19.f;
        Sweep->SetScalarParameterValue(TEXT("Reach"),FMath::Lerp(1.43f,Extent,FMath::SmoothStep(.004f,.392f,Edge)));
        Sweep->SetScalarParameterValue(TEXT("Unfold"),Phase<.5f?0.f:1.f);
    }
    if(Active!=Projecting || Changed)
    {
        UMaterialInterface* Cover=Active?static_cast<UMaterialInterface*>(Sweep.Get()):Enamel.Get();
        for(UProceduralMeshComponent* Piece:{Prop.Get(),Cell.Get(),Slide.Get()})
        {
            Piece->SetMaterial(0,Cover);
            if(Piece->GetNumSections()>1)Piece->SetMaterial(1,Active?Cover:Reef::Material(TEXT("Enamel")));
        }
        Projecting=Active;
    }
}

void UPerformer::AssembleWeapon(int Weapon,int Rank,int Model)
{
    NIGHT_TIMED_SCOPE(AssembleWeapon);
    if(Weapon==FNightSwing::VisualId)
    {
        // Tidebreaker has six finishes. Generate each set of vertices once
        // on first use. Sections copy them into per-actor animated pieces.
        check(IsInGameThread());
        struct FParts { Reef::FReefMesh Shape,Handgrip,Tube; };
        constexpr uint32 Hues[]={0x43d3d5,0xff9f54,0x78d3c2,0xb1a1ff,0xf87476,0xffcf62};
        static FParts Kits[UE_ARRAY_COUNT(Hues)];
        const uint32 I=GetTypeHash(Rig->Id)%UE_ARRAY_COUNT(Hues);
        FParts& Kit=Kits[I];
        if(Kit.Shape.P.IsEmpty())ShoalArt::Tidebreaker(Kit.Shape,Hues[I],Kit.Handgrip,Kit.Tube);
        for(auto* Piece:{Prop.Get(),Cell.Get(),Slide.Get()})
            if(Piece->GetNumSections()>1)Piece->ClearMeshSection(1);
        Kit.Handgrip.Section(Prop,0,TEXT("Lacquer"));
        Kit.Shape.Section(Cell,0,TEXT("Lacquer"));
        Kit.Tube.Section(Slide,0,TEXT("Lacquer"));
        Enamel=Prop->GetMaterial(0);
        return;
    }
    auto* Outfit=GetWorld()->GetSubsystem<UWardrobe>();
    const bool Moving=Outfit->Articulated();
    Outfit->DressProp(Prop,(Moving?6:0)+Weapon,Rank,Model);
    Enamel=Prop->GetMaterial(0);
    if(Moving)
    {
        Slide->SetRelativeScale3D(FVector::OneVector);
        Outfit->DressProp(Cell,11+Weapon,Rank,Model);
        Outfit->DressProp(Slide,16+Weapon,Rank,Model);
        CellRail=Outfit->Muzzle(11+Weapon);
        SlideRail=Outfit->Muzzle(16+Weapon);
    }
}

void UPerformer::SetWeaponSectionsVisible(bool Show)
{
    const bool Moving=PrimedWeapon==FNightSwing::VisualId || GetWorld()->GetSubsystem<UWardrobe>()->Articulated();
    for(auto* Piece:{Prop.Get(),Cell.Get(),Slide.Get()})
    {
        if(Piece!=Prop.Get() && !Moving)continue;
        for(int I=0;I<Piece->GetNumSections();++I)
        {
            Piece->SetMeshSectionVisible(I,Show);
            check(Piece->IsMeshSectionVisible(I)==Show);
        }
        if(!Show)Piece->SetVisibility(true);
    }
}

void UPerformer::Present(const FNightFrame& Frame,int Weapon,float Exchange,const FNightDrive* Action)
{
    if(!Rig)return;
    if(!ensure((!Skin || Skin->BoneSpaceTransforms.Num()==Rig->Rest.Num()) && Space.Num()==Frame.Rotations.Num()))return;
    RefreshSurface=true;
    for(int i=0;i<Space.Num();++i)
    {
        int Parent=Rig->Parents[i];
        FVector Bone=FVector(Parent<0?Frame.Root:Rig->Rest[i]-Rig->Rest[Parent]);
        const FTransform Local(FQuat(Frame.Rotations[i]),Bone);
        if(Skin)Skin->BoneSpaceTransforms[i]=Local;
        Space[i]=Parent<0?Local:Local*Space[Parent];
    }
    // On release, Equip returns the pistol grip for the first few frames
    // while the hammer draw is still folded away. Leave empty hands empty
    // until the actual tool is ready. Keep a real outgoing pistol on swaps.
    if(Equipped<0 && Action && Action->Mallet && Weapon==NightRules::Pistol)
        Weapon=INDEX_NONE;
    const bool Hammer=Weapon==FNightSwing::VisualId;
    if(Skin && (Assist || Rig->Harness.Gripper.Fitted()))Grippers(Action);
    if(!Skin)
    {
        if(Hammer)Barrel=FVector(0,0,65+Frame.Mechanism.X);
        else if(Equipped!=Weapon && Weapon>=0)Barrel=GetWorld()->GetSubsystem<UWardrobe>()->Muzzle(Weapon);
        Equipped=Weapon;
        return;
    }
    {
        NIGHT_TIMED_SCOPE(UploadBones);
        if(PresentImmediately())Skin->RefreshBoneTransforms();
        else Skin->MarkRefreshTransformDirty();
    }
    if(Rig->Eyes && !Zones)PerformEyes();
    if(Rig->IsRigid() && !Zones)PerformThrust();
    const bool Bracket=Rig->IsRay()||Rig->IsHound()||Rig->IsCrawler()||Rig->SideMount();
    const int Model=Weapon>=0 && Weapon<int(UE_ARRAY_COUNT(Models))?Models[Weapon]:0;
    const int Utility=Action && Weapon==NightRules::Pistol?Action->Utility:INDEX_NONE;
    const bool Carry=Utility!=INDEX_NONE;
    const bool Changed=Equipped!=Weapon || AppliedModel!=Model || AppliedUtility!=Utility;
    AppliedUtility=Utility;
    AppliedModel=Model;
    // The swap animation can still be drawing the previous weapon.
    const int Rank=Weapon>=0 && Weapon<int(UE_ARRAY_COUNT(Ranks))?Ranks[Weapon]:0;
    const bool Refinish=AppliedRank!=Rank;
    AppliedRank=Rank;
    if(Changed)
    {
        Equipped=Weapon;
        auto* Outfit=GetWorld()->GetSubsystem<UWardrobe>();
        Prop->SetVisibility(Weapon>=0);
        const bool Moving=!Carry && (Hammer || Outfit->Articulated());
        Cell->SetVisibility(Weapon>=0 && Moving);
        Slide->SetVisibility(Weapon>=0 && Moving);
        Connector->SetVisibility(Weapon>=0 && Bracket);
        if(Weapon>=0)
        {
            const bool Primed=PrimedWeapon==Weapon && PrimedModel==Model && PrimedRank==Rank;
#if !UE_BUILD_SHIPPING
            static const bool TraceDraw=FParse::Param(FCommandLine::Get(),TEXT("NightLandingTrace"));
            if(TraceDraw && PrimedWeapon>=0)
                UE_LOG(LogTemp,Display,TEXT("Night draw cached %d weapon %d match %d"),PrimedWeapon,Weapon,int(Primed));
#endif
            if(PrimedWeapon>=0)SetWeaponSectionsVisible(true);
            PrimedWeapon=-1;
            if(Carry)
            {
                ANightSupply::DressUtility(Prop,Utility);
                Enamel=Prop->GetMaterial(0);
            }
            else if(!Primed)AssembleWeapon(Weapon,Rank,Model);
            Barrel=Carry?FVector(5,0,9):Hammer?FVector(0.,0.,65.):Outfit->Muzzle(Weapon);
        }
    }
    if(Weapon<0)
    {
        if(Action && Action->Gliding && PrimedWeapon<0 && Action->Gun>=0 &&
            Action->Gun<int(UE_ARRAY_COUNT(Ranks)) && AllowLoadout())
        {
            // D.Gun identifies the grip track. The melee tool uses the
            // sidearm's grip, but has different geometry and no rarity.
            PrimedWeapon=Action->Mallet?FNightSwing::VisualId:Action->Gun;
            PrimedModel=Action->Mallet?0:Models[PrimedWeapon];
            PrimedRank=Action->Mallet?0:Ranks[PrimedWeapon];
            AssembleWeapon(PrimedWeapon,PrimedRank,PrimedModel);
            SetWeaponSectionsVisible(false);
        }
        return;
    }
    // Keep the empty-hand follow-through even after the last berry.
    if(Carry && Prop->IsVisible()==Action->ReleasedUtility)Prop->SetVisibility(!Action->ReleasedUtility);
    if(Refinish && !Changed && !Hammer && !Carry)
    {
        auto* Outfit=GetWorld()->GetSubsystem<UWardrobe>();
        Enamel=Outfit->FinishFor(Rank);
        for(auto* Piece:{Prop.Get(),Cell.Get(),Slide.Get()})Piece->SetMaterial(0,Enamel);
        NightFiligree::Fit(*Prop,(Outfit->Articulated()?6:0)+Weapon,Rank,Barrel);
        if(Outfit->Articulated())NightFiligree::Fit(*Slide,16+Weapon,Rank,Barrel);
    }
    Unfold(Exchange,Changed || Refinish);
    FTransform Location(FQuat(Frame.PropRotation),FVector(Frame.Prop),FVector(Frame.PropScale));
    Prop->SetRelativeTransform(Location);
    if(Weapon>=0 && !Hammer && !Carry && AppliedRank==NightRules::MaxTier && !Projecting)
        GetWorld()->GetSubsystem<UNightFX>()->Combat.Shine(*Prop,Barrel,false);
    if(Hammer)
    {
        const float Shift=Frame.Mechanism.X;
        Barrel=FVector(0,0,65.+Shift);
        Cell->SetRelativeLocationAndRotation(FVector(0,0,Shift),FQuat::Identity);
        Slide->SetRelativeTransform(FTransform(FQuat::Identity,FVector(0,0,34.9),FVector(1,1,(18.+Shift)/18.)));
    }
    else
    {
        // Only articulate hard parts. The hand contact stays on the
        // existing rail and all five families share the original pose.
        const double Lift=Frame.Mechanism.X;
        const double Press=Frame.Mechanism.Y;
        const int Family=FMath::Clamp(Weapon,0,NightRules::Sniper);
        Cell->SetRelativeLocationAndRotation(CellRail*Lift,UWardrobe::CellRotation(Family,Model,Lift));
        const double Angle=Family==NightRules::Sniper?-9.:Family==NightRules::Shotgun?3.5:0.;
        Slide->SetRelativeLocationAndRotation(SlideRail*Press,FRotator(0,0,Angle*Press));
    }
    if(Bracket || Rig->Harness.Paired())
    {
        NIGHT_TIMED_SCOPE(WeaponMount);
        const bool Old=SmallMount;
        SmallMount=Action && DistantMount();
        const bool Rebuild=Changed || Old!=SmallMount;
        if(Rig->Harness.Paired())Yoke(Location,Rebuild);
        else if(Rig->IsRay())Cradle(Location,Rebuild);
        else Saddle(Location,Rebuild);
    }
}

void UPerformer::Ward(FVector Point,float Progress,bool Broken,FVector Axis,float Heat)
{
    if(!Skin)return;
    if(Progress>=1.f)
    {
        if(Barrier && Skin->GetOverlayMaterial()==Barrier)Skin->SetOverlayMaterial(nullptr);
        return;
    }
    if(!Barrier)
    {
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Ward.M_Ward"));
        if(!Base)return;
        Barrier=UMaterialInstanceDynamic::Create(Base,this);
    }
    Barrier->SetVectorParameterValue(TEXT("Strike"),FLinearColor(Point.X,Point.Y,Point.Z,1.f));
    Barrier->SetVectorParameterValue(TEXT("Direction"),FLinearColor(Axis.X,Axis.Y,Axis.Z,1.f));
    Barrier->SetScalarParameterValue(TEXT("Heat"),Heat);
    Barrier->SetScalarParameterValue(TEXT("Age"),Progress);
    Barrier->SetScalarParameterValue(TEXT("Cracked"),Broken?1.f:0.f);
    if(Skin->GetOverlayMaterial()!=Barrier)Skin->SetOverlayMaterial(Barrier);
}

bool UPerformer::PrepareSurface()
{
    if(!Rig || Rig->Surface.Vertices.IsEmpty() || Space.IsEmpty())return false;
    if(RefreshSurface)
    {
        RefreshSurface=false;
        SurfacePose.Update(Rig->Surface,Space);
    }
    return true;
}

// A few dozen distributed mesh points distinguish a very tight
// over-shoulder shot from a camera that loses the player entirely.
double UPerformer::FrameFill(FVector Eye,FRotator RotationOfView,double HalfWidth)
{
    if(!PrepareSurface())return 1.;
    const FTransform& T=GetComponentTransform();
    const FQuat Basis=RotationOfView.Quaternion().Inverse()*T.GetRotation();
    const FVector Start=T.InverseTransformPositionNoScale(Eye);
    const auto& Mesh=Rig->Surface;
    int Visible=0;
    if(!Mesh.CameraSites.Num())return 1.;
    const int Need=FMath::Max(1,Mesh.CameraSites.Num()/7);
    for(int V:Mesh.CameraSites)
    {
        const FVector P=Basis.RotateVector(SurfacePose.Vertex(V,Mesh,Rig->Rest)-Start);
        const double Extent=HalfWidth*P.X;
        if(P.X>13. && FMath::Abs(P.Y)<Extent && FMath::Abs(P.Z)<Extent*.5625 && ++Visible>=Need)return 1.;
    }
    return double(Visible)/Need;
}

// Solve in view space after collision. Each probe gives the horizontal
// half-angle tangent needed to contain it at the reference 16:9 framing.
// As the rim darkens, reduce the normal FrameFill budget to a sliver.
// Sorting the same area-weighted sites once avoids repeated mesh queries.
float UPerformer::ScopeFov(FVector Eye,FRotator RotationOfView,float Scene,float Wide,float Progress)
{
    if(Scene>=Wide || !PrepareSurface())return Scene;
    const auto& Mesh=Rig->Surface;
    if(Mesh.CameraSites.IsEmpty())return Scene;
    const auto& T=GetComponentTransform();
    const FQuat Basis=RotationOfView.Quaternion().Inverse()*T.GetRotation();
    const FVector Start=T.InverseTransformPositionNoScale(Eye);
    TArray<double,TInlineAllocator<144>> Widths;
    for(int V:Mesh.CameraSites)
    {
        const FVector P=Basis.RotateVector(SurfacePose.Vertex(V,Mesh,Rig->Rest)-Start);
        if(P.X>13.)Widths.Add(FMath::Max(FMath::Abs(P.Y),FMath::Abs(P.Z)*16./9.)/P.X);
    }
    if(Widths.IsEmpty())return Scene;
    Widths.Sort();
    const double Fill=FMath::Lerp(1./7.,1./16.,FMath::SmoothStep(0.,1.,double(Progress)));
    const double Rank=FMath::Clamp(Mesh.CameraSites.Num()*Fill-1.,0.,double(Widths.Num()-1));
    const int Lower=FMath::FloorToInt(Rank);
    const double Width=FMath::Lerp(Widths[Lower],Widths[FMath::Min(Lower+1,Widths.Num()-1)],Rank-Lower);
    // A very short boom can lose a low body even at hip FOV. Permit up
    // to 2.5 times the hip span, easing back to unity at the end of release.
    const double Limit=FMath::Tan(Wide*PI/360.)*(1.+1.5*FMath::SmoothStep(0.,.7,double(Progress)));
    return FMath::Max(Scene,float(FMath::RadiansToDegrees(2.*FMath::Atan(FMath::Min(Width,Limit)))));
}

bool UPerformer::BelowLens(FVector Eye,FRotator RotationOfView)
{
    if(!PrepareSurface())return false;
    const FTransform& T=GetComponentTransform();
    return SurfacePose.BelowLens(Rig->Surface,Rig->Rest,T.InverseTransformPositionNoScale(Eye),
        T.InverseTransformVectorNoScale(RotationOfView.Vector()),
        T.InverseTransformVectorNoScale(FRotationMatrix(RotationOfView).GetUnitAxis(EAxis::Z)));
}

bool UPerformer::TraceBody(FVector Origin,FVector Direction,FNightContact& Hit)
{
    if(!PrepareSurface())return false;
    const FTransform& T=GetComponentTransform();
    // Cast in pose units. The incoming limit is the nearest world obstruction,
    // so scale both the limit and the winning contact, leaving misses untouched.
    const FVector LocalAxis=T.InverseTransformVector(Direction);
    const double Units=LocalAxis.Size();
    if(Units<=SMALL_NUMBER)return false;
    FNightContact Candidate=Hit;
    Candidate.Distance*=Units;
    if(!SurfacePose.Cast(Rig->Surface,Rig->Rest,T.InverseTransformPosition(Origin),
                         LocalAxis/Units,Candidate))return false;
    Hit=Candidate;
    Hit.Distance/=Units;
    Hit.Normal=T.TransformVectorNoScale(Hit.Normal/T.GetScale3D()).GetSafeNormal();
    return true;
}

FVector UPerformer::CenterMass() const
{
    if(!Rig || Space.IsEmpty())return GetComponentLocation()+FVector(0,0,90);
    return NightAim::Body(*Rig,[&](FName Zone){return Center(Zone);});
}

FVector UPerformer::Study(int Lens,double& Span) const
{
    Span=120.;
    if(!Rig || Space.IsEmpty())return FVector::ZeroVector;
    const auto& R=*Rig;
    auto Local=[&](FName Bone,const FVector& P=FVector::ZeroVector)
    {
        const int I=R.Bone(Bone);
        return Space.IsValidIndex(I)?Space[I].TransformPosition(P):Space[0].GetLocation();
    };
    auto Arm=[&](int I,int Joint)
    {
        return Local(FName(*FString::Printf(TEXT("t%d_%d"),R.Arms[I],Joint)));
    };
    if(Lens==1)
    {
        // Fit the actual face volume, from tiny robot visors to a broad mantle.
        FBox Head(ForceInit);
        for(const auto& V:R.Face)Head+=FVector(V);
        const FVector Ext=Head.IsValid?Head.GetSize():FVector(50.);
        Span=FMath::Clamp(2.06*FMath::Max3(Ext.Z,.85*Ext.X,.83*Ext.Y),48.,177.);
        return Local("head",Head.IsValid?Head.GetCenter():FVector::ZeroVector);
    }
    if((Lens==4 || Lens==5) && R.IsHuman())
    {
        const FName Hand=Lens==4?FName("wristL"):FName("wristR");
        Span=FMath::Clamp(.354*R.Dimensions.Z,40.,81.);
        return Local(Hand);
    }
    if(Lens==2)
    {
        if(Equipped>=0)
        {
            const FTransform Held(FQuat(Display.PropRotation),FVector(Display.Prop),FVector(Display.PropScale));
            if(Equipped==FNightSwing::VisualId)
            {
                // The hammer's split handle has no gun collision hull. Keep the grip
                // and the articulated connection together in the close-up.
                const FVector Handle=Held.TransformPosition(FVector(0.,0.,3.));
                const auto& Fit=R.Harness;
                Span=FMath::Clamp(58.*Display.PropScale,44.,79.);
                if(Fit.Base<0)return Handle;
                const FVector Shoe=R.IsRay() || Fit.Paired()?(Fit.Contact(R,Space,0)+Fit.Contact(R,Space,1))*.5:
                    Fit.Contact(R,Space,0);
                Span=FMath::Max(Span,(Shoe-Handle).Size()*2.35+20.);
                return FMath::Lerp(Handle,Shoe,.45);
            }
            // Stay close to the trigger and support, even on the long rifle.
            Span=FMath::Clamp(double(Display.PropScale)*(Equipped==0?53.:76.),42.,96.);
            const FVector Grip=Held.TransformPosition(FVector(Equipped==0?5.:12.,0.,3.));
            if(R.IsRay() || R.IsCrawler() || R.IsHound() || R.SideMount())
            {
                // Include the swivel's root, especially for a long belly mount.
                const FVector Pin=R.IsHover()?Local("pelvis",FVector(0.,.14*R.Dimensions.Y,0.)):
                                  R.IsSerpent()?Local("neck",FVector(0.,.083*R.Dimensions.Z,0.)):
                                  (R.IsRay() || R.Harness.Paired())?(R.Harness.Contact(R,Space,0)+R.Harness.Contact(R,Space,1))*.5:
                                  R.IsHound()?Local("chest",FVector(.025,.157,.081)*R.Dimensions.Z):
                                  Space[0].TransformPosition(FVector(0,0,R.Dorsal-4.4));
                FVector Focus=FMath::Lerp(Grip,Pin,R.IsHound()?.20:.40);
                Span=FMath::Max(Span*1.19,(Grip-Pin).Size()*2.33);
                // The lens normally studies the attachment. A high bank
                // during service puts the muzzle above it. Allow extra space
                // on that side without tracking the tip through a recoil.
                FBox Range(ForceInit);
                Range+=Pin;
                for(const auto& V:R.Harness.Carrier[Equipped])
                    Range+=Held.TransformPosition(FVector(V));
                Focus.Z=FMath::Lerp(Focus.Z,Range.GetCenter().Z,.79);
                Span=FMath::Max(Span,Range.GetSize().Z*1.49+12.);
                return Focus;
            }
            return Grip;
        }
        Span=R.IsOctopus()?89.:72.;
        if(R.IsHuman())return Local("palmR");
        if(R.IsOctopus())return Arm(0,7);
        if(R.IsHound())return Local("chest",FVector(.025,.157,.081)*R.Dimensions.Z);
        if(R.IsHover())return Local("pelvis",FVector(0.,.14*R.Dimensions.Y,0.));
        if(R.IsSerpent())return Local("neck",FVector(0.,.083*R.Dimensions.Z,0.));
        if(R.Harness.Paired())
        {
            Span=FMath::Max(102.,R.Dimensions.Y*.42);
            return (R.Harness.Contact(R,Space,0)+R.Harness.Contact(R,Space,1))*.5;
        }
        if(R.IsCrawler())return Space[0].TransformPosition(FVector(0,0,R.Dorsal));
        return Local("pelvis",FVector(.032,0,-.069)*R.Dimensions.Y);
    }
    // Always frame both sides of a step. Following an individual ankle masks slip.
    const auto Root=Space[0].GetTranslation();
    const double Rise=Root.Z-R.Rest[0].Z;
    if(R.IsSerpent())
    {
        Span=FMath::Max(115.,R.Dimensions.X*.81);
        return Local("tail5")+FVector(0.,0.,.07*R.Dimensions.Z);
    }
    if(R.IsHover())
    {
        Span=R.Dimensions.GetMax()*.89;
        return Local("finR1");
    }
    if(R.IsRay())
    {
        Span=R.Dimensions.Y*.64;
        return Local("finR3");
    }
    if(R.IsOctopus())
    {
        Span=FMath::Max(96.,R.Dimensions.Y*.52);
        return FVector(Root.X+R.Dimensions.X*.21,Root.Y,Span*.188+FMath::Max(0.,Rise));
    }
    if(R.IsCrawler())
    {
        Span=FMath::Clamp(.55*R.Dimensions.GetMax(),84.,140.);
        return FVector(Root.X+R.Dimensions.X*.22,Root.Y,Span*.207+FMath::Max(0.,Rise));
    }
    Span=FMath::Clamp((R.IsHound()?.93:.58)*R.Dimensions.Z,81.,121.);
    FVector Center=R.IsHound()?Local("chest"):Root;
    Center.Z=Span*.191+FMath::Max(0.,Rise);
    return Center;
}
