#include "NightCombatCheck.h"
#if !UE_BUILD_SHIPPING
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/HUD.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NightPilot.h"
#include "NightBook.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "NightBuggy.h"
#include "NightAtlas.h"
#include "NightTracer.h"
#include "NightFighter.h"
#include "NightMode.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "NightSupply.h"
#include "NightUse.h"
#include "Performer.h"
#include "NightProjection.h"

namespace
{
    // The exercise is only reached in a temporary standalone profile.
    struct FTrial
    {
        TWeakObjectPtr<ACameraActor> Camera;
        TWeakObjectPtr<ANightFighter> Target;
        FVector Origin;
        int Pop=0;
        int StartRounds=0;
        int StartTags=0;
        TArray<TWeakObjectPtr<ANightSupply>> Loot;
        TArray<TWeakObjectPtr<ANightFighter>> Group;

        void Lens(ANightPilot& Pilot,FVector Eye,FVector Focus,double Angle)
        {
            if(!Camera.IsValid())Camera=Pilot.GetWorld()->SpawnActor<ACameraActor>();
            auto* Lens=Camera->GetCameraComponent();
            Lens->bConstrainAspectRatio=false;
            Lens->FieldOfView=Angle;
            auto& FX=Lens->PostProcessSettings;
            FX.bOverride_AutoExposureBias=FX.bOverride_MotionBlurAmount=FX.bOverride_BloomIntensity=true;
            FX.AutoExposureBias=-.65f;
            FX.MotionBlurAmount=0;
            FX.BloomIntensity=.28f;
            Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
            Pilot.SetViewTarget(Camera.Get());
        }

        static bool Fail(const TCHAR* Error)
        {
            UE_LOG(LogTemp,Error,TEXT("Combat check failed. %s"),Error);
            FPlatformMisc::RequestExitWithStatus(false,21);
            return false;
        }

        // Use actual manual drops, the live local view and E. Run at 60 Hz.
        bool ClosePlay(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture)
        {
            using namespace NightRules;
            auto* Mode=Pilot.GetWorld()->GetAuthGameMode<ANightMode>();
            if(!Frame)
            {
                Pilot.SetViewTarget(&Hero);
                Hero.GetCharacterMovement()->StopMovementImmediately();
                Hero.Gun=Pistol;
                Hero.Mallet=false;
                Pilot.SetControlRotation(FRotator(-26.,0.,0.));
                for(auto& S:Hero.Gear){S.Equipped=true;S.Variant=0;S.Tier=S.Type%4;}
            }
            if(Frame>=20 && Frame<=80 && Frame%20==0)
            {
                const int Before=Mode->Items.Num();
                Hero.DropHeld(Frame/20,false,true);
                if(Mode->Items.Num()!=Before+1)return Fail(TEXT("drop"));
                Loot.Add(Mode->Items.Last().Get());
            }
            if(Frame==121)
            {
                double Gap=1.e5;
                for(int I=0;I<Loot.Num();++I)for(int J=0;J<I;++J)
                    Gap=FMath::Min(Gap,FVector::Dist2D(Loot[I]->GetActorLocation(),Loot[J]->GetActorLocation()));
                UE_LOG(LogTemp,Display,TEXT("Close play drop gap %.1f cm"),Gap);
                if(Gap<78.)return Fail(TEXT("stacked weapons"));
                Capture(TEXT("Drops"));
            }
            if(Frame>=130 && Frame<250)
            {
                const int Index=(Frame-130)/30;
                auto* TargetGun=Loot[Index].Get();
                const FVector To=TargetGun->GetActorLocation()+FVector(0,0,50);
                FVector Eye;
                FRotator Face;
                Pilot.GetPlayerViewPoint(Eye,Face);
                const auto Want=(To-Eye).Rotation();
                const auto Aim=Hero.Sight()+(Want-Face).GetNormalized()*1.65;
                Pilot.SetControlRotation(Aim);
                if((Frame-130)%30==29)
                {
                    const auto* Chosen=FNightUse(Hero).Item;
                    UE_LOG(LogTemp,Display,TEXT("Close play focus gun=%d chosen=%d angle=%.3f"),TargetGun->Kind,
                        Chosen?Chosen->Kind:-1,double((Want.Vector()-Face.Vector()).Size()*180./PI));
                    Capture(*FString::Printf(TEXT("Pick%d"),Index));
                    if(Chosen!=TargetGun || FNightUse(Hero,TargetGun).Item!=TargetGun ||
                        FVector::DotProduct(Want.Vector(),Face.Vector())<.999)return Fail(TEXT("focus"));
                    if(Hero.ClosestSupply(10.f,true,TargetGun))return Fail(TEXT("pickup beyond reach"));
                }
            }
            if(Frame==250)
            {
                // Simulate another drop at the player's feet. The local
                // prompt and E must agree even when pure proximity differs.
                auto* Near=Loot[0].Get();
                Near->SetActorLocation(Hero.GetActorLocation()+FVector(11.,0.,-94.));
                if(Hero.ClosestSupply()!=Near || FNightUse(Hero).Item!=Loot.Last().Get() ||
                    FNightUse(Hero,Loot.Last().Get()).Item!=Loot.Last().Get())return Fail(TEXT("nearer distraction"));
                FInputKeyEventArgs Key{};
                Key.Key=EKeys::E;Key.Event=IE_Pressed;Key.AmountDepressed=1.f;
                Pilot.InputKey(Key);
                Key.Event=IE_Released;Key.AmountDepressed=0.f;
                Pilot.InputKey(Key);
                if(!Hero.Gear[Sniper].Equipped || Loot.Last().IsValid() || !Loot[0].IsValid())return Fail(TEXT("wrong gun"));
                UE_LOG(LogTemp,Display,TEXT("Close play E took aimed weapon over nearer drop"));
            }
            if(Frame==300)
            {
                for(auto& Item:Loot)if(Item.IsValid())Item->Destroy();
                Hero.Gun=Shotgun;
                Hero.Gear[Shotgun].Equipped=true;
                Hero.Gear[Shotgun].Loaded=6;
                Hero.Mallet=false;
                Hero.GetCharacterMovement()->DisableMovement();
                const auto* Hotel=NightReach::Lots().FindByPredicate([](const auto& Lot){return Lot.Kind==68;});
                if(!Hotel)return Fail(TEXT("balcony"));
                const FQuat Yaw(FVector::UpVector,Hotel->Yaw);
                Hero.SetActorLocationAndRotation(Hotel->Origin+Yaw.RotateVector(FVector(-123.,1373.,2005.)),Yaw,
                    false,nullptr,ETeleportType::TeleportPhysics);
                Origin=Yaw.Rotator().Vector();
            }
            if(Frame>=300 && Frame<570)
            {
                const int T=Frame-330;
                const FRotator R(-8.,Origin.Rotation().Yaw+FMath::Max(0,T)*1.5,0.);
                Pilot.SetControlRotation(R);
                const FVector Eye=Hero.CameraPoint(R,0.f);
                const FVector Shift=R.UnrotateVector(Eye-Hero.GetActorLocation());
                if(T>=0)
                {
                    if(T)LargestStep=FMath::Max(LargestStep,FVector2D(Shift.Y-Hip.Y,Shift.Z-Hip.Z).Size());
                    if(FParse::Param(FCommandLine::Get(),TEXT("NightArmTrace")))
                        UE_LOG(LogTemp,Display,TEXT("Turn sample %d %.3f %.3f %.3f %d"),T,Shift.X,Shift.Y,Shift.Z,
                            int(Hero.HidesWearer(Eye,R)));
                    Hip=Shift;
                    Framed+=Shift.Y<0.;
                    if(T%60==0)Capture(*FString::Printf(TEXT("Close%d"),T));
                }
                if(T==239)
                {
                    UE_LOG(LogTemp,Display,TEXT("Close play 240 views, left=%d worst transverse step=%.2f cm"),Framed,LargestStep);
                    if(Framed || LargestStep>15.)return Fail(TEXT("shoulder reversal or jump"));
                }
            }
            if(Frame>=570 && Frame<750)
            {
                const int I=(Frame-570)/60,T=(Frame-570)%60;
                Pilot.SetControlRotation(FRotator(-7.,Origin.Rotation().Yaw,0.));
                if(!T)
                {
                    Hero.Gun=I;
                    Hero.Gear[I].Equipped=true;
                    Hero.Gear[I].Tier=I==SMG?3:2;
                    Hero.Gear[I].Loaded=8;
                }
                if(T==12 || T==44)
                {
                    FInputKeyEventArgs Key{};
                    Key.Key=EKeys::RightMouseButton;
                    Key.Event=T==12?IE_Pressed:IE_Released;
                    Key.AmountDepressed=T==12?1.f:0.f;
                    Pilot.InputKey(Key);
                }
                if(T==35)
                {
                    if(!Hero.ThroughGlass() || !Hero.CameraPoint(Hero.Sight(),Hero.LocalZoom).Equals(Hero.GlassEye(),.01))
                        return Fail(TEXT("sight alignment"));
                    auto* GunMesh=Hero.SightGun.Get();
                    if(!GunMesh || !GunMesh->IsVisible() || GunMesh->GetNumSections()!=2 ||
                        GunMesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)return Fail(TEXT("missing receiver"));
                    // A correctly aligned shot can still have a carry
                    // handle or an opaque world lens covering the glass.
                    const auto& Transform=GunMesh->GetComponentTransform();
                    const FVector Start=Transform.InverseTransformPosition(Hero.GlassEye());
                    for(int Part:{0,1})
                    {
                        const auto* Mesh=GunMesh->GetProcMeshSection(Part);
                        if(!Mesh || Mesh->ProcIndexBuffer.IsEmpty())return Fail(TEXT("empty sight section"));
                        const auto& Faces=Mesh->ProcIndexBuffer;
                        auto At=[&](int K){return Mesh->ProcVertexBuffer[Faces[K]].Position;};
                        for(FVector Ray:{FVector(1,0,0),FVector(1,0,-.065),FVector(1,0,.065),FVector(1,.065,0),FVector(1,-.065,0)})
                        {
                            const FVector End=Transform.InverseTransformPosition(Hero.GlassEye()+Hero.Sight().RotateVector(Ray)*128.);
                            FVector Hit,Normal;
                            for(int J=0;J<Faces.Num();J+=3)
                                if(FMath::SegmentTriangleIntersection(Start,End,At(J),At(J+1),At(J+2),Hit,Normal))
                                    return Fail(TEXT("sight obstructed by weapon"));
                        }
                    }
                    Capture(*FString::Printf(TEXT("Glass%d"),I));
                }
                if(FParse::Param(FCommandLine::Get(),TEXT("NightSightFrames")) && T>=12 && T<=54 && T!=35)
                    Capture(*FString::Printf(TEXT("Sight%d_%02d"),I,T));
                if(T==37)Hero.Trigger(true);
                if(T==38)Hero.Trigger(false);
            }
            // Record the hand drops and the complete turn at 30 fps.
            // The named stills above use odd frames or the same turn frames.
            if(FParse::Param(FCommandLine::Get(),TEXT("NightCloseFrames")) && Frame%2==0 &&
                ((Frame>=16 && Frame<250) || (Frame>=330 && Frame<570 && (Frame-330)%60!=0)))
                Capture(*FString::Printf(TEXT("Take%03d"),Frame));
            if(Frame==755)
            {
                if(Hero.SightGun && Hero.SightGun->IsVisible())return Fail(TEXT("sight left in third person"));
                UE_LOG(LogTemp,Display,TEXT("Close play complete"));
            }
            return Frame>=755;
        }

        // Measure a hip-centred point 20 m ahead, with look input held level.
        // The full forward dolly is intentional. A sideways detour is not.
        FVector Hip;
        FVector2D PreviousAim;
        FNightProjection Projection;
        double LargestStep=0.;
        int Framed=0;
        bool AimTransition(ANightPilot& Pilot,ANightFighter& Hero,int Frame,int Hz)
        {
            using namespace NightRules;
            if(!FApp::UseFixedTimeStep() || Hz<24 || Hz>240 || !Pilot.Book)return Fail(TEXT("aim settings"));
            constexpr int Guns[]={Shotgun,Rifle,Sniper,Sniper,Sniper};
            constexpr int Models[]={2,0,0,1,2};
            const int I=Frame/(4*Hz),T=Frame%(4*Hz);
            if(I>=int(UE_ARRAY_COUNT(Guns)))return true;
            if(!Frame)
            {
                Pilot.SetViewTarget(&Hero);
                Framed=0;
                Hero.GetCharacterMovement()->StopMovementImmediately();
                Hero.GetCharacterMovement()->DisableMovement();
                Hero.SetActorLocationAndRotation(FVector(0.,0.,18000.),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
            }
            Pilot.SetControlRotation(FRotator::ZeroRotator);
            if(!T)
            {
                if(FParse::Param(FCommandLine::Get(),TEXT("NightAimBalcony")))
                {
                    // One shoulder beside a low rail and one by the HOTEL
                    // sign. Keep the full lens cycle identical to open air.
                    const auto* Hotel=NightReach::Lots().FindByPredicate([](const auto& Lot){return Lot.Kind==68;});
                    if(!Hotel)return Fail(TEXT("aim balcony missing"));
                    const bool Rail=I==1 || I==2 || I==4;
                    const FVector Offset=Rail?FVector(-123.,1373.,2005.):FVector(-4608.,-98.,1949.);
                    const FQuat Yaw(FVector::UpVector,Hotel->Yaw);
                    Hero.SetActorLocationAndRotation(Hotel->Origin+Yaw.RotateVector(Offset),Yaw,
                        false,nullptr,ETeleportType::TeleportPhysics);
                }
                Hero.Gun=Guns[I];
                auto& Slot=Hero.Gear[Hero.Gun];
                Slot.Equipped=true;
                Slot.Tier=0;
                Slot.Variant=Models[I];
                Slot.Loaded=Hero.WeaponStats().Magazine;
            }
            // Let the initial hip-fire landing bob decay before measuring
            // the reference. Exercise the actual landing again during ADS.
            const int Touch=Hz+Hz/3;
            const bool Press=T==Hz || T==2*Hz || T==2*Hz+Hz/8;
            if(Press || !T || T==3*Hz/2 || T==2*Hz+Hz/12 || T==3*Hz)
            {
                FInputKeyEventArgs Key{};
                Key.Key=EKeys::RightMouseButton;
                Key.Event=Press?IE_Pressed:IE_Released;
                Key.AmountDepressed=Press?1.f:0.f;
                Pilot.InputKey(Key);
            }
            if(T<Hz-1)return false;
            if(T==Touch)
            {
                FHitResult Ground;
                Ground.ImpactPoint=Hero.GetActorLocation();
                Ground.Normal=Ground.ImpactNormal=FVector::UpVector;
                Hero.Landed(Ground);
            }
            TGuardValue<bool> Shake(Pilot.Book->Shake,true);
            FMinimalViewInfo View;
            Hero.CalcCamera(0.f,View);
            const auto Eye=Hero.CameraPoint(Hero.Sight(),Hero.LocalZoom);
            if(!View.Location.Equals(Eye,.01) || !View.Rotation.Vector().Equals(FVector::ForwardVector,.00001))
            {
                UE_LOG(LogTemp,Error,TEXT("Aim frame %d, progress %.3f, origin delta %.4f cm, axis %s"),
                    Frame,Hero.LocalZoom,FVector::Dist(View.Location,Eye),*View.Rotation.Vector().ToString());
                return Fail(TEXT("aim origin or direction"));
            }
            if(T==Hz-1)
            {
                Hip=Eye;
                PreviousAim=FVector2D::ZeroVector;
                LargestStep=0.;
            }
            const auto Stats=Hero.WeaponStats();
            const double Scale=800./tan(View.FOV*PI/360.)/(2000.+Hero.GetActorLocation().X-Eye.X);
            // Remove intentional translation onto the axis from the
            // jump budget. Count the complete residual, including release.
            const double Weight=NightHandling::Align(Hero.GlassProgress());
            const auto Expected=FMath::Lerp(Hip,Hero.GlassEye(),Weight);
            if(Weight>=1. && !Eye.Equals(Expected,.01))return Fail(TEXT("eye not on bore"));
            const FVector2D Point=FVector2D(Expected.Y-Eye.Y,Eye.Z-Expected.Z)*Scale;
            LargestStep=FMath::Max(LargestStep,(Point-PreviousAim).Size());
            PreviousAim=Point;
            if(Hero.ScopeProgress()!=(Hero.Gun==Sniper?Hero.LocalZoom:0.f))return Fail(TEXT("wrong optic"));
            if(!Hero.Body || !Hero.Body->Rig || Hero.Body->Skeleton().IsEmpty())return Fail(TEXT("missing aim rig"));
            const bool Transition=Hero.Gun==Sniper && Hero.LocalZoom>0.f && !Hero.Scoped();
            if(FMath::Abs(View.FOV-NightHandling::AimFov(83.f,Stats.Lens,NightHandling::LensTime(Hero.LocalZoom,Hero.HasGlass())))>.01f)
                return Fail(TEXT("scene magnification changed"));
            if(View.bUseFirstPersonParameters && (!Transition || View.FirstPersonScale!=1.f ||
               View.FirstPersonFOV<View.FOV || View.FirstPersonFOV>135.f))
                return Fail(TEXT("wearer lens outside scope transition"));
            if(Pilot.GetViewTarget()!=&Hero || !Hero.Body->CheckScopeParts(View.bUseFirstPersonParameters))
                return Fail(TEXT("scope attachment bounds or shadow"));
            // Switch spectators during a live correction. Neither player
            // should inherit the previous target's projection or shadows.
            if(View.bUseFirstPersonParameters && FApp::CanEverRender() && ++Framed==1)
            {
                Pilot.SetViewTarget(Target.Get());
                if(!Hero.Body->CheckScopeParts(false))return Fail(TEXT("scope state after view change"));
                Pilot.SetViewTarget(&Hero);
                FMinimalViewInfo Again;
                Hero.CalcCamera(0.f,Again);
                if(!Hero.Body->CheckScopeParts(true) || !FMath::IsNearlyEqual(Again.FirstPersonFOV,View.FirstPersonFOV))
                    return Fail(TEXT("scope state after returning"));
            }
            if(Transition && !Hero.HidesWearer(Eye,Hero.Sight()))
            {
                // Sample the silhouette independently of the runtime sites.
                // Compare with what this pose can show at the hip lens.
                Projection.Measure(*Hero.Body,View.Rotation);
                const FVector3f Start(Projection.Facing.RotateVector(Eye-Projection.Reference));
                const double Lens=View.bUseFirstPersonParameters?View.FirstPersonFOV:View.FOV;
                const double Width=tan(Lens*PI/360.),Wide=tan(83.*PI/360.);
                int Possible=0,Visible=0;
                for(auto P:Projection.Points)
                {
                    P-=Start;
                    if(P.X<10.f)continue;
                    const double Edge=FMath::Max(double(FMath::Abs(P.Y)),FMath::Abs(P.Z)*16./9.)/P.X;
                    Possible+=Edge<=Wide;
                    Visible+=Edge<=Width;
                }
                if(Projection.Points.IsEmpty() || Visible<FMath::Min(Possible,8))return Fail(TEXT("wearer cropped before scope"));
            }
            if(Hero.Scoped() && tan(Stats.Lens*PI/360.)/tan(View.FOV*PI/360.)<.95)
                return Fail(TEXT("scope before magnification"));
            if(T==Touch || T==3*Hz-1)
            {
                if(Hero.LocalZoom<.999f || Hero.Scoped()!=(Hero.Gun==Sniper) || FMath::Abs(View.FOV-Stats.Lens)>.01)
                    return Fail(TEXT("aim did not settle"));
                if(T==Touch)UE_LOG(LogTemp,Display,TEXT("Aim transition %s %s at %d Hz, centred point shifted %.2f px, largest entry step %.2f px"),
                    *Hero.Skin,Stats.Name,Hz,Point.Size(),LargestStep);
            }
            if(T!=4*Hz-1)return false;
            if(Hero.Scoped() || Hero.LocalZoom>.001f || !Eye.Equals(Hip,.2) || FMath::Abs(View.FOV-83.f)>.01)
                return Fail(TEXT("aim did not release"));
            // Bound the largest single-frame correction on every rig.
            const bool Balcony=FParse::Param(FCommandLine::Get(),TEXT("NightAimBalcony"));
            if(Balcony)UE_LOG(LogTemp,Display,TEXT("Balcony %s %s at %d Hz, largest step in either direction %.2f px"),
                *Hero.Skin,Stats.Name,Hz,LargestStep);
            if(Hero.Gun==Sniper && LargestStep*Hz>180.)
                return Fail(TEXT("scope shoulder jump"));
            if(I+1<int(UE_ARRAY_COUNT(Guns)))return false;
            UE_LOG(LogTemp,Display,TEXT("Aim transition passed %s at %d Hz, 5 lenses, landing, release and re-aim, %d rendered corrections"),*Hero.Skin,Hz,Framed);
            return true;
        }

        // Check the real scene components, including their collision and
        // removal. A successful effect log alone cannot detect leaked actors.
        static int Figures(UWorld* World)
        {
            int Count=0;
            for(TActorIterator<AActor> It(World);It;++It)
            {
                if(It->GetClass()!=AActor::StaticClass())continue;
                auto* Mesh=Cast<UPoseableMeshComponent>(It->GetRootComponent());
                if(!Mesh)continue;
                auto* Material=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
                if(!Mesh->IsRegistered() || !Mesh->GetSkinnedAsset() || !Material ||
                   Material->K2_GetScalarParameterValue(TEXT("Rows"))<=0 ||
                   Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision ||
                   Mesh->GetGenerateOverlapEvents() || Mesh->CastShadow)return -1;
                ++Count;
            }
            return Count;
        }

        // Select ordinary island geometry and fire through the live host.
        // No test targets, damage hooks or test-only launch messages.
        FVector TraceAim=FVector::ZeroVector;
        bool Gunfire(ANightPilot& Pilot,ANightFighter& Hero,int Frame,int Scale,TFunctionRef<void(const TCHAR*)> Capture)
        {
            using namespace NightRules;
            using V=FVector;
            auto* World=Pilot.GetWorld();
            auto& Island=*World->GetAuthGameMode<ANightMode>()->Match->Island;
            constexpr int Span=66;
            const int Take=Frame/(Span*Scale);
            const int Step=Frame%(Span*Scale);
            const int Beat=Step/Scale;
            constexpr int Guns[]={Rifle,Pistol,SMG,Shotgun,Sniper,Shotgun,Shotgun,Pistol};
            static const TCHAR* Shots[]={TEXT("Wall"),TEXT("Earth"),TEXT("Snow"),TEXT("Steel"),TEXT("Scope"),TEXT("Riptide"),TEXT("RiptideADS"),TEXT("Cross")};
            if(Take>=int(UE_ARRAY_COUNT(Guns)))
            {
                UE_LOG(LogTemp,Display,TEXT("Tracer captures complete"));
                return true;
            }
            if(Frame==0)
            {
                if(!FNightTracerFX::Check(*World))return Fail(TEXT("trajectory or contact geometry"));
                Origin=Hero.GetActorLocation();
            }
            if(!Step)
            {
                Hero.Gun=Guns[Take];
                auto& Load=Hero.Gear[Hero.Gun];
                Load.Variant=Take==5 || Take==6?2:0;
                Load.Loaded=Gun(Hero.Gun,Load.Variant).Magazine;
                Hero.Mallet=false;
                const bool Wall=Take==0,Ice=Take==2,Car=Take==3,Far=Take==4 || Take==7;
                V Spot=Origin;
                double Best=1.e9;
                FCollisionQueryParams Q(SCENE_QUERY_STAT(TracerReview),false,&Hero);
                auto Probe=[&](V Foot,V To,double Desired)
                {
                    if(!Island.Room(Foot,98.))return;
                    const V At=Foot+V(0,0,140);
                    FHitResult Hit;
                    if(!World->LineTraceSingleByChannel(Hit,At,To,ECC_Visibility,Q))return;
                    if(Car)
                    {
                        if(!Cast<ANightBuggy>(Hit.GetActor()))return;
                    }
                    else if(Wall)
                    {
                        if(Island.Breakable(Hit)==INDEX_NONE || FMath::Abs(Hit.ImpactNormal.Z)>.1f)return;
                        if(((At-Hit.ImpactPoint).GetSafeNormal()|Hit.ImpactNormal)<.85)return;
                    }
                    else if(Island.Breakable(Hit)!=INDEX_NONE || Hit.ImpactNormal.Z<.91 ||
                        FMath::Abs(Hit.ImpactPoint.Z-ANightIsland::Height(Hit.ImpactPoint.X,Hit.ImpactPoint.Y))>19.)return;
                    const double Score=FMath::Abs(Hit.Distance-Desired);
                    if(Score<Best && Hit.Distance>390.)
                    {
                        Best=Score;
                        Spot=Foot+V(0,0,100);
                        TraceAim=Hit.ImpactPoint;
                    }
                };
                if(Car)
                {
                    for(TActorIterator<ANightBuggy> It(World);It && Best>16.;++It)
                    {
                        const V Hub=It->GetActorLocation();
                        for(double Sign:{1.,-1.})
                        {
                            const V Where=Hub+It->GetActorRightVector()*Sign*996.;
                            Probe(ANightIsland::At(Where.X,Where.Y),Hub+V(0,0,27.),892.);
                        }
                    }
                }
                else
                {
                    FRandomStream Scan(Ice?273:610);
                    for(int I=0;I<300 && Best>4.;++I)
                    {
                        const double R=Ice?Scan.FRandRange(38000,147000):I<6?0.:Scan.FRandRange(1200,20500);
                        const double Angle=I*2.39996;
                        const V F=ANightIsland::At(Origin.X+cos(Angle)*R,Origin.Y+sin(Angle)*R);
                        if(Ice && NightReach::Climate(FVector2D(F)).Weight[1]<.96f)continue;
                        for(int K=0;K<20;++K)
                        {
                            const double Az=Angle+K*PI/10.;
                            const V Dir(cos(Az),sin(Az),0.);
                            const double Distance=Far?8800.:Take==5 || Take==6?2720.:Ice?1880.:1360.;
                            V End=F+Dir*(Wall?4400.:Distance);
                            End.Z=Wall?F.Z+168.:ANightIsland::Height(End.X,End.Y)-4.;
                            Probe(F,End,Wall?820.:Distance);
                        }
                    }
                }
                if(Best>=1.e9)return Fail(TEXT("surface unavailable"));
                Hero.SetActorLocationAndRotation(Spot,FRotator(0,(TraceAim-Spot).Rotation().Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
                Hero.GetCharacterMovement()->StopMovementImmediately();
                Hero.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
                UE_LOG(LogTemp,Display,TEXT("Tracer take %s, %.1f m"),Shots[Take],V::Distance(Spot,TraceAim)*.01);
            }
            FRotator Aim=(TraceAim-Hero.GetActorLocation()).Rotation();
            for(int K=0;K<4;++K)Aim=(TraceAim-Hero.CameraPoint(Aim,Hero.LocalZoom)).Rotation();
            Pilot.SetControlRotation(Aim);
            Hero.SetControls(Take==4 || Take==6,false,false,false);
            if(Take==7)
            {
                if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=false;
                Hero.SetControls(false,false,false,false);
                const V Focus=FMath::Lerp(Hero.GetActorLocation()+V(0,0,60),TraceAim,.47);
                const V Side=((TraceAim-Hero.GetActorLocation())^V::UpVector).GetSafeNormal();
                Lens(Pilot,Focus+Side*5160.+V(0,0,1340.),Focus,83.);
            }
            if(Step==23*Scale || (Take==2 && (Step==27*Scale || Step==31*Scale || Step==35*Scale)))
            {
                const int Before=Hero.Gear[Hero.Gun].Loaded;
                Hero.Fire();
                if(Hero.Gear[Hero.Gun].Loaded!=Before-1)return Fail(TEXT("no live round"));
            }
            if((Beat>=21 && Beat<=39) || (Step%Scale==0 && (Beat==18 || Beat==42 || Beat==50 || Beat==56)))
                Capture(*FString::Printf(TEXT("%s_%03d"),Shots[Take],Step));
            return false;
        }

        bool Crowd(ANightPilot& Pilot,ANightFighter& Hero,int Frame,int Scale,TFunctionRef<void(const TCHAR*)> Capture)
        {
            using namespace NightRules;
            // Process two offscreen bodies first. These must never steal
            // one of the eight available slots from the visible group.
            static const TCHAR* Names[]={TEXT("guest_pea"),TEXT("guest_cabinet"),
                TEXT("sol"),TEXT("sumi"),TEXT("dash"),TEXT("kite"),
                TEXT("kiko"),TEXT("guest_bulk"),TEXT("guest_shellseek"),TEXT("guest_fox")};
            constexpr int Count=int(UE_ARRAY_COUNT(Names));
            constexpr int Fatal=28;
            const int Beat=Frame/Scale;
            if(Frame%Scale)return false;
            auto* World=Pilot.GetWorld();
            auto* Host=World->GetAuthGameMode<ANightMode>();
            const FVector Focus=ANightIsland::At(6949,267,104);
            Lens(Pilot,Focus+FVector(1530.,-76.,790.),Focus,50.);
            if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=false;
            if(!Beat)
            {
                if(Figures(World)!=0)return Fail(TEXT("fracture from previous take survived"));
                Pop=Host->Match->Alive;
                StartTags=Hero.Takedowns;
                Hero.SetActorLocation(ANightIsland::At(8400,2200,100),false,nullptr,ETeleportType::TeleportPhysics);
                for(auto Other:Host->Fighters)if(Other!=&Hero && Other->Alive())
                {
                    auto& F=*Other;
                    const int I=Group.Add(&F);
                    F.Bot=F.Staged=F.Gliding=F.Mallet=false;
                    F.SetActorHiddenInGame(false);
                    F.SetActorEnableCollision(true);
                    F.SetActorTickEnabled(true);
                    F.Skin=Names[I];
                    if(!F.Body->Dress(F.Skin))return Fail(TEXT("missing crowd skin"));
                    F.Gun=Rifle;
                    F.Tonics=F.Shield=0;
                    F.Health=100;
                    for(auto& Slot:F.Gear)
                    {
                        Slot.Equipped=Slot.Type==Rifle;
                        Slot.Loaded=Slot.Equipped?I+1:0;
                        Slot.Spare=Slot.Equipped?I+10:0;
                        Slot.Tier=Slot.Equipped?I%5:0;
                    }
                    const int J=I-2;
                    const FVector At=J<0?ANightIsland::At(9549.,267.+(I-.5)*300.,100.):
                        ANightIsland::At(6949.+(J<4?-226.:226.),267.+(J%4-1.5)*277.,100.);
                    F.SetActorLocationAndRotation(At,FRotator(0.,(J%4-1.5)*-14.,0.),false,nullptr,ETeleportType::TeleportPhysics);
                    F.GetCharacterMovement()->StopMovementImmediately();
                    F.GetCharacterMovement()->GravityScale=1.31f;
                    F.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
                    if(Group.Num()==Count)break;
                }
                if(Group.Num()!=Count)return Fail(TEXT("crowd roster"));
            }
            if(Beat==Fatal)
            {
                const int First=Host->Items.Num();
                for(auto Entry:Group)
                {
                    if(!Entry.IsValid())return Fail(TEXT("missing crowd target"));
                    Entry->Hurt(180.f,&Hero,Rifle,Entry->Body->CenterMass(),FVector::ForwardVector,false);
                }
                if(Host->Items.Num()-First!=2*Count || Host->Match->Alive!=Pop-Count ||
                   Hero.Takedowns!=StartTags+Count)return Fail(TEXT("simultaneous settlement"));
                for(int I=0;I<Count;++I)
                {
                    auto* Item=Host->Items[First+2*I].Get();
                    auto* Stack=Host->Items[First+2*I+1].Get();
                    if(!IsValid(Item) || Item->Kind!=Rifle || Item->Cargo.Loaded!=I+1 ||
                       Item->Cargo.Reserve!=0 || Item->Cargo.Tier!=I%5 || !Item->InFlight() ||
                       !IsValid(Stack) || Stack->Kind!=Ammo || Stack->Cargo.AmmoFor!=Rifle ||
                       Stack->Cargo.Reserve!=I+10 || !Stack->InFlight())
                        return Fail(TEXT("overlapping loot payload"));
                    Loot.Add(Item);
                    Loot.Add(Stack);
                }
            }
            if(Beat==Fatal+7)
            {
                const int Active=Figures(World);
                UE_LOG(LogTemp,Display,TEXT("Fracture crowd %d simultaneous deaths, %d figures, %d drops"),Count,Active,Loot.Num());
                if(Active!=8)return Fail(TEXT("concurrent fracture limit or collision"));
                for(int I=2;I<Group.Num();++I)
                {
                    if(!Group[I].IsValid())return Fail(TEXT("missing visible player"));
                    bool Found=false;
                    for(TActorIterator<AActor> It(World);It;++It)
                        if(It->GetClass()==AActor::StaticClass() && Cast<UPoseableMeshComponent>(It->GetRootComponent()) &&
                            It->GetActorLocation().Equals(Group[I]->Body->GetComponentLocation(),2.))Found=true;
                    if(!Found)return Fail(TEXT("offscreen death stole a visible fracture"));
                }
                for(auto Entry:Group)if(!Entry.IsValid() || !Entry->IsHidden() ||
                    Entry->GetCapsuleComponent()->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)
                    return Fail(TEXT("crowd fighter still solid"));
            }
            if(Beat==Fatal-5 || Beat==Fatal+7 || Beat==Fatal+11 || Beat==Fatal+17 || Beat==Fatal+36)
                Capture(*FString::Printf(TEXT("Crowd_%02d"),Beat));
            if(Beat==Fatal+38)
            {
                if(Figures(World)!=0)return Fail(TEXT("leaked fracture actor"));
                for(auto Entry:Loot)if(!Entry.IsValid() || Entry->InFlight())return Fail(TEXT("crowd loot in flight"));
                UE_LOG(LogTemp,Display,TEXT("Fracture crowd passed. 0 figures, %d settled gun/ammo drops, %d live players"),Loot.Num(),Host->Match->Alive);
                return true;
            }
            return false;
        }

        bool Shatter(ANightPilot& Pilot,ANightFighter& Hero,int Frame,int Scale,TFunctionRef<void(const TCHAR*)> Capture)
        {
            using namespace NightRules;
            // Test the actual death path on five unrelated skeletons. Match
            // time, simulation and shader time all advance at their normal rate.
            static const TCHAR* Skins[]={TEXT("sol"),TEXT("sumi"),TEXT("dash"),TEXT("kite"),TEXT("kiko")};
            constexpr int Guns[]={Rifle,Shotgun,Pistol,Sniper,SMG};
            constexpr int Span=67;
            constexpr int Fatal=28;
            const int Take=Frame/(Span*Scale);
            const bool Scoped=FParse::Param(FCommandLine::Get(),TEXT("NightScopeFracture"));
            const int EndTake=Scoped?1:int(UE_ARRAY_COUNT(Skins));
            if(Take>=EndTake)
            {
                if(FParse::Param(FCommandLine::Get(),TEXT("NightFractureCrowd")))
                    return Crowd(Pilot,Hero,Frame-Span*Scale*EndTake,Scale,Capture);
                return true;
            }
            const int Step=Frame%(Span*Scale);
            const float T=float(Step)/(Span*Scale);
            auto* Host=Pilot.GetWorld()->GetAuthGameMode<ANightMode>();
            if(!Step)
            {
                if(!Take){Pop=Host->Match->Alive;StartTags=Hero.Takedowns;}
                Target.Reset();
                for(auto Other:Host->Fighters)if(Other!=&Hero && Other->Alive())
                {
                    Target=Other.Get();
                    break;
                }
                if(!Target.IsValid())return Fail(TEXT("missing fracture target"));
                auto& F=*Target.Get();
                F.Bot=F.Staged=F.Gliding=F.Mallet=false;
                F.SetActorHiddenInGame(false);
                F.SetActorEnableCollision(true);
                F.SetActorTickEnabled(true);
                F.Skin=Skins[Take];
                if(!F.Body->Dress(F.Skin))return Fail(TEXT("missing fracture skin"));
                F.Gun=Guns[Take];
                F.Tonics=0;
                F.Shield=0;
                F.Health=100;
                for(auto& Slot:F.Gear)
                {
                    Slot.Equipped=Slot.Type==F.Gun;
                    Slot.Loaded=Slot.Equipped?3:0;
                    Slot.Spare=Slot.Equipped?9:0;
                    Slot.Tier=Slot.Equipped?3:0;
                }
                const FVector Here=ANightIsland::At(6949,267,96);
                F.SetActorLocationAndRotation(Here,FRotator(0,0,0),false,nullptr,ETeleportType::TeleportPhysics);
                F.GetCharacterMovement()->StopMovementImmediately();
                F.GetCharacterMovement()->GravityScale=1.31f;
                F.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
                Hero.Gun=Rifle;
                Pilot.SetControlRotation(FRotator(-5.,180.,0.));
                Hero.SetActorRotation(FRotator(0.,180.,0.));
            }
            if(!Target.IsValid())return Fail(TEXT("lost fracture target"));
            auto& F=*Target.Get();
            if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=false;
            // Keep the shooting geometry real while recording two poses that
            // cannot be reproduced by the stationary turntable.
            if(Take==2 && Step>=6*Scale && Step<=Fatal*Scale)
                F.GetCharacterMovement()->Velocity.X=334.;
            if(Take==4 && Step==17*Scale)
            {
                auto* Move=F.GetCharacterMovement();
                Move->SetMovementMode(MOVE_Falling);
                Move->Velocity=FVector(84.,-52.,Move->JumpZVelocity);
            }
            // Ease the lens outwards as the last plates leave the silhouette.
            const auto& Size=F.Body->Rig->Dimensions;
            const double Height=FMath::Clamp(double(Size.Z),85.,238.);
            const double Breadth=FMath::Max(Size.X,Size.Y);
            const double Pull=FMath::SmoothStep(.36,.79,double(T));
            const double Side=Take%2?1.:-1.;
            const double Angle=Side*((Take==2?1.45:Take==3?.56:.82)-.56*T);
            const double SpanCM=FMath::Max(Height*1.35,Breadth*.85)+61.*Pull+(Take==4?71.:Take==3?24.:0.);
            const double Back=SpanCM*2.6;
            FVector Center=F.Body->GetComponentLocation()+FVector(0,0,Height*.51+23.*Pull+(Take==3?38.:0.));
            if(Take==4)
            {
                const double Floor=ANightIsland::At(6949,267,0).Z;
                Center.Z=FMath::Lerp(Center.Z,Floor+Height*.51+55.+12.*Pull,.57);
            }
            const FVector Eye=Center+FVector(cos(Angle),sin(Angle),.115+T*.075)*Back;
            if(Scoped)Lens(Pilot,Center+FVector(12000.,-2900.,6600.),Center,Gun(Sniper).Lens);
            else Lens(Pilot,Eye,Center,37.7);
            if(Step==Fatal*Scale)
            {
                const FVector At=Hero.Body->Muzzle();
                const FVector To=F.Body->CenterMass();
                const FVector Ray=(To-At).GetSafeNormal();
                FNightContact Hit;
                Hit.Distance=2000.;
                const bool Found=F.Body->TraceBody(At,Ray,Hit);
                const FVector Site=Found?At+Ray*Hit.Distance:To;
                const FVector Normal=Found?Hit.Normal:-Ray;
                Hero.BroadcastShot(Rifle,2,0,At,Site,Normal,817+Take,ENightStrike::Body);
                if(Scoped)
                {
                    const auto* View=Pilot.PlayerCameraManager.Get();
                    const double Range=FVector::Dist(View->GetCameraLocation(),To);
                    if(Range<13000. || FMath::Abs(View->GetFOVAngle()-Gun(Sniper).Lens)>.1f)
                        return Fail(TEXT("scope view"));
                    UE_LOG(LogTemp,Display,TEXT("Fracture scope %.1f cm at %.1f deg"),Range,View->GetFOVAngle());
                }
                const auto Velocity=F.GetVelocity();
                if((Take==2 && Velocity.Size2D()<180.) || (Take==4 && !F.GetCharacterMovement()->IsFalling()))
                    return Fail(TEXT("expected moving pose"));
                UE_LOG(LogTemp,Display,TEXT("Fracture contact %s, speed %.1f, airborne %d"),Skins[Take],Velocity.Size(),
                    F.GetCharacterMovement()->IsFalling()?1:0);
                F.Hurt(170.f,&Hero,Rifle,Site,Normal,false);
            }
            if(Step%Scale==0)
            {
                const int Beat=Step/Scale;
                if(Beat==Fatal+7 && Figures(Pilot.GetWorld())!=1)
                    return Fail(TEXT("missing fracture figure or unexpected collision"));
                if(Beat==Fatal+9 && (!F.IsHidden() || F.Place!=Pop-Take || F.Health ||
                    Hero.Takedowns!=StartTags+Take+1))return Fail(TEXT("fracture changed elimination timing"));
                if(Beat==4 || Beat==23 || Beat==Fatal+2 || Beat==Fatal+5 || Beat==Fatal+7 ||
                    Beat==Fatal+9 || Beat==Fatal+11 || Beat==Fatal+14 || Beat==Fatal+19 || Beat==Fatal+32)
                    Capture(*FString::Printf(TEXT("Fracture_%s_%02d"),Skins[Take],Beat));
                if(Beat==Span-1)
                {
                    for(auto Item:Host->Items)if(IsValid(Item) && FVector::Dist2D(Item->GetActorLocation(),F.GetActorLocation())<240.)
                    {
                        if(Item->InFlight())return Fail(TEXT("moving loot after fracture"));
                        Item->SetActorHiddenInGame(true);
                        Item->SetActorEnableCollision(false);
                    }
                    if(Take==EndTake-1)
                        UE_LOG(LogTemp,Display,TEXT("Fracture check passed. %d poses, %d live players"),Take+1,Host->Match->Alive);
                }
            }
            return false;
        }

        bool Finishes(ANightPilot& Pilot,ANightFighter& Hero,int Frame,int Scale,TFunctionRef<void(const TCHAR*)> Capture)
        {
            // Regular skeletal controller, exactly the same weapon and
            // pose across ranks. Camera follows the grip, never the flash.
            constexpr int Weapons[]={2,2,2,2,2,0,1,3,4};
            const int Clock=Frame/Scale;
            const int Take=Clock/54;
            if(Take>=int(UE_ARRAY_COUNT(Weapons)))return true;
            const int Kind=Weapons[Take];
            const int Rank=FMath::Min(Take,NightRules::MaxTier);
            const int Age=Clock%54;
            if(Frame%(54*Scale)==0)
            {
                Hero.Gun=Kind;
                Hero.Gear[Kind].Tier=Rank;
                Hero.Mallet=false;
                Hero.SwapAt=Hero.ReloadAt=-20;
                Pilot.SetControlRotation(FRotator(-3.,180.,0.));
                Hero.SetActorRotation(FRotator(0.,180.,0.));
            }
            if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=false;
            const auto& Pose=Hero.Body->CurrentPose();
            const FTransform Gun(FQuat(Pose.PropRotation),FVector(Pose.Prop),FVector(Pose.PropScale));
            const FVector Tip=Pilot.GetWorld()->GetSubsystem<UWardrobe>()->Muzzle(Kind);
            constexpr double Back[]={5.,17.,28.,30.,32.};
            const FVector Center=Hero.Body->GetComponentTransform().TransformPosition(
                Gun.TransformPosition(FVector(.5*(Tip.X-Back[Kind]),0.,Kind==NightRules::Sniper?9.:6.2)));
            const double Span=(49.+Tip.X*.91);
            const FVector CameraAt=Center+FVector(-.38*Span,-1.86*Span,.45*Span);
            Lens(Pilot,CameraAt,Center,36.);
            if(Frame%Scale==0 && (Age==34 || Age==48))
            {
                if(Hero.Body->PropId()!=Kind || Hero.Body->PropTier()!=Rank)return Fail(TEXT("moving weapon kept a previous rank"));
                const auto Name=FString::Printf(TEXT("Finish_%d_%d_%02d"),Kind,Rank,Age);
                Capture(*Name);
            }
            return false;
        }
    };
}

bool NightCombatCheck::Visit(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture)
{
    using namespace NightRules;
    static FTrial Check;
    if(Frame==0)Check=FTrial{};
    int Hz=30;
    const TCHAR* Cmd=FCommandLine::Get();
    FParse::Value(Cmd,TEXT("NightHz="),Hz);
    const int Scale=Hz==60?2:1;
    const int Beat=Frame/Scale;
    const bool Start=Frame%Scale==0;
    if(FParse::Param(Cmd,TEXT("NightClosePlay")))return Check.ClosePlay(Pilot,Hero,Frame,Capture);
    if(FParse::Param(Cmd,TEXT("NightAmmoArt")))
    {
        const FVector Center=ANightIsland::At(6949,267,0);
        auto* Mode=Pilot.GetWorld()->GetAuthGameMode<ANightMode>();
        if(Frame==0)
        {
            if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=false;
            Hero.SetActorHiddenInGame(true);
            for(int Family=0;Family<Ammo;++Family)
            {
                const auto Spot=ANightIsland::At(Center.X,Center.Y+(Family-2)*93.,1.);
                auto* Stack=Mode->TestParcel(Spot,Ammo);
                if(!Stack)return FTrial::Fail(TEXT("ammo preview spawn"));
                Check.Loot.Add(Stack);
            }
        }
        if(Start && Beat==10)for(int Family=0;Family<Ammo;++Family)
        {
            auto* Stack=Check.Loot[Family].Get();
            if(!Stack)return FTrial::Fail(TEXT("ammo preview lost"));
            Stack->Cargo.AmmoFor=Family;
            Stack->Cargo.Reserve=17;
            Stack->Assemble();
        }
        const FVector Focus=Center+FVector(0,0,48);
        const FVector Eye=Focus+(Beat<70?FVector(-438,0,125):FVector(-295,0,350));
        Check.Lens(Pilot,Eye,Focus,58.);
        if(Start && (Beat==45 || Beat==65 || Beat==94 || Beat==119))
            Capture(*FString::Printf(TEXT("Ammo%02d"),Beat));
        return Beat>=127;
    }
    if(FParse::Param(Cmd,TEXT("NightTraceCheck")))return Check.Gunfire(Pilot,Hero,Frame,Scale,Capture);
    if(FParse::Param(Cmd,TEXT("NightShatter")))return Check.Shatter(Pilot,Hero,Frame,Scale,Capture);
    if(FParse::Param(Cmd,TEXT("NightFinishes")))return Check.Finishes(Pilot,Hero,Frame,Scale,Capture);
    auto* Host=Pilot.GetWorld()->GetAuthGameMode<ANightMode>();
    auto* Play=Host->Match.Get();
    if(Frame==0)
    {
        Check.Pop=Play->Alive;
        Check.StartTags=Hero.Takedowns;
        Check.Origin=Hero.GetActorLocation();
        for(auto Other:Host->Fighters)if(Other!=&Hero && Other->Alive())
        {
            Check.Target=Other.Get();
            break;
        }
        if(!Check.Target.IsValid())return FTrial::Fail(TEXT("no opponent"));
        auto& Enemy=*Check.Target.Get();
        Enemy.Bot=false;
        Enemy.Staged=Enemy.Gliding=Enemy.Mallet=false;
        Enemy.SetActorHiddenInGame(false);
        Enemy.SetActorEnableCollision(true);
        Enemy.SetActorTickEnabled(true);
        const FVector Here=ANightIsland::At(6949,267,96);
        Enemy.SetActorLocationAndRotation(Here,FRotator(0,0,0),false,nullptr,ETeleportType::TeleportPhysics);
        Enemy.GetCharacterMovement()->StopMovementImmediately();
        Enemy.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        FString Costume=TEXT("sumi");
        FParse::Value(Cmd,TEXT("NightRival="),Costume);
        Enemy.Skin=Costume;
        if(!Enemy.Body->Dress(Costume))return FTrial::Fail(TEXT("opponent wardrobe"));
        Enemy.Gun=Shotgun;
        Enemy.Tonics=2;
        Enemy.Shield=75;
        Enemy.Health=100;
        for(auto& Slot:Enemy.Gear)
        {
            Slot.Equipped=Slot.Type==Shotgun || Slot.Type==Rifle || Slot.Type==Pistol;
            Slot.Loaded=Slot.Equipped?3:0;
            Slot.Spare=Slot.Equipped?9:0;
            Slot.Tier=Slot.Type==Shotgun?MaxTier:Slot.Type==Rifle?2:0;
        }
        Hero.Gun=Rifle;
        Hero.Shield=50;
        Hero.Health=100;
        Hero.Tonics=0;
        for(auto& Slot:Hero.Gear)
        {
            Slot.Equipped=Slot.Type==Rifle;
            Slot.Tier=Slot.Equipped?1:0;
            Slot.Loaded=Slot.Equipped?12:0;
            Slot.Spare=Slot.Equipped?20:0;
        }
        Hero.Mallet=false;
        Pilot.SetControlRotation(FRotator(-5.,180.,0.));
        Hero.SetActorRotation(FRotator(0.,180.,0.));
        UE_LOG(LogTemp,Display,TEXT("Combat check. %s versus %s, %d fighters"),*Hero.Skin,*Enemy.Skin,Check.Pop);
    }
    if(!Check.Target.IsValid())return FTrial::Fail(TEXT("opponent gone"));
    auto& Enemy=*Check.Target.Get();
    if(FParse::Param(Cmd,TEXT("NightAimTransition")))
        return Check.AimTransition(Pilot,Hero,Frame,FMath::RoundToInt(1./FApp::GetFixedDeltaTime()));
    if(FParse::Param(Cmd,TEXT("NightHandling")))
        return Handling(Pilot,Hero,Enemy,Frame,Scale,Capture);
    auto Hit=[&](ANightFighter& Victim,ANightFighter& Attacker,int Amount)
    {
        const FVector At=Attacker.Body->Muzzle();
        const FVector Aim=Victim.Body->CenterMass();
        const FVector Axis=(Aim-At).GetSafeNormal();
        FNightContact Contact;
        Contact.Distance=2000.;
        const bool Found=Victim.Body->TraceBody(At,Axis,Contact);
        const FVector Site=Found?At+Axis*Contact.Distance:Aim;
        const FVector Normal=Found?Contact.Normal:-Axis;
        Attacker.BroadcastShot(Attacker.Gun,Attacker.Gear[Attacker.Gun].Tier,Attacker.Gear[Attacker.Gun].Variant,At,Site,Normal,194+Beat,ENightStrike::Body);
        Victim.Hurt(Amount,&Attacker,Attacker.Gun,Site,Normal,false);
    };
    if(Beat<222)
    {
        FRotator Aim=Hero.Sight();
        for(int Step=0;Step<4;++Step)
            Aim=(Enemy.Body->CenterMass()-Hero.CameraPoint(Aim,Hero.LocalZoom)).Rotation();
        Pilot.SetControlRotation(Aim);
    }
    if(Start && Beat>32 && Beat<=43 && Beat!=35 && FParse::Param(Cmd,TEXT("NightWardFrames")))
        Capture(*FString::Printf(TEXT("Pulse%02d"),Beat-32));
    if(Start)switch(Beat)
    {
        case 16:Capture(TEXT("Duel"));break;
        case 32:Hit(Hero,Enemy,17);break;
        case 35:
            if(Hero.Shield!=33 || Hero.Health!=100 || Hero.Wound.Lost!=0 || Hero.Wound.Breaks!=0)
                return FTrial::Fail(TEXT("shield leaked"));
            Capture(TEXT("Ward"));break;
        case 53:Hit(Hero,Enemy,33);break;
        case 58:
            if(Hero.Shield!=0 || Hero.Wound.Breaks!=1 || Hero.Wound.Lost!=0)return FTrial::Fail(TEXT("shield boundary"));
            Capture(TEXT("Crack"));break;
        case 83:Hit(Hero,Enemy,18);break;
        case 86:
            if(Hero.Health!=82 || Hero.Wound.Lost!=18 || Hero.Wound.Breaks!=1)return FTrial::Fail(TEXT("lost HP"));
            Capture(TEXT("Wound"));break;
        case 111:
        {
            const auto& Bag=Hero.Gear[Rifle];
            Check.StartRounds=Bag.Loaded;
            Hero.Fire();
            if(Bag.Loaded!=Check.StartRounds-1 || Enemy.Wound.Blocked)
                return FTrial::Fail(TEXT("rifle skipped flight"));
            break;
        }
        case 114:
            if(!Enemy.Wound.Blocked || Enemy.Health!=100)return FTrial::Fail(TEXT("live rifle impact"));
            Capture(TEXT("Return"));break;
        case 142:Hit(Enemy,Hero,Enemy.Shield+9);break;
        case 146:
            if(Enemy.Shield!=0 || Enemy.Health!=91 || Enemy.Wound.Breaks!=1 || Enemy.Wound.Lost!=9 ||
               Pilot.DamageNumber!=9 || Pilot.ShieldNumber<=0 || Pilot.HitTarget.Get()!=&Enemy)
                return FTrial::Fail(TEXT("carry through"));
            Capture(TEXT("Shatter"));break;
        case 174:Hit(Enemy,Hero,36);break;
        case 177:Capture(TEXT("Direct"));break;
        case 204:
        {
            Hit(Enemy,Hero,144);
            const int Before=Host->Items.Num();
            Host->Death(&Enemy,&Hero,Rifle);
            if(Host->Items.Num()!=Before || Hero.Takedowns!=Check.StartTags+1 || Play->Alive!=Check.Pop-1 ||
               Enemy.Tonics!=0 || Enemy.Place!=Check.Pop || Enemy.Health || Enemy.Wound.Lost!=100)
                return FTrial::Fail(TEXT("death must resolve exactly once"));
            if(Play->Feed.IsEmpty() || Play->Feed.Last().Cause!=Rifle || Play->Feed.Last().Tier!=Hero.Gear[Rifle].Tier)
                return FTrial::Fail(TEXT("elimination finish"));
            for(auto& Slot:Enemy.Gear)if(Slot.Equipped || Slot.Spare || Slot.Loaded || Slot.Tier)return FTrial::Fail(TEXT("unsurrendered gun"));
            for(auto Item:Host->Items)if(IsValid(Item) && FVector::Dist2D(Item->GetActorLocation(),Enemy.GetActorLocation())<229.)
            {
                if(!Item->InFlight() || Hero.CanTake(*Item))return FTrial::Fail(TEXT("picked up during toss"));
                Check.Loot.Add(Item.Get());
            }
            if(Check.Loot.Num()!=8)return FTrial::Fail(TEXT("loot count"));
            break;
        }
        case 206:Capture(TEXT("Burst"));break;
        case 211:
            if(!Enemy.IsHidden())return FTrial::Fail(TEXT("eliminated mesh still visible"));
            Capture(TEXT("Scatter"));break;
        case 218:Capture(TEXT("Stardust"));break;
        case 245:Capture(TEXT("Spoils"));break;
        case 267:
        {
            for(auto Item:Check.Loot)
            {
                if(!Item.IsValid() || Item->InFlight())return FTrial::Fail(TEXT("loot did not settle"));
                if(Item->Kind==Shotgun)
                {
                    if(Item->Cargo.Loaded!=3 || Item->Cargo.Reserve!=0 || Item->Cargo.Tier!=MaxTier)return FTrial::Fail(TEXT("lost rank or rounds"));
                    Hero.SetActorLocation(Item->GetActorLocation()+FVector(10,0,94),false,nullptr,ETeleportType::TeleportPhysics);
                }
            }
            Pilot.SetControlRotation(FRotator(-29.,180.,0.));
            break;
        }
        case 278:Capture(TEXT("Collect"));break;
        case 286:
        {
            const FNightUse Use(Hero);
            if(!Use.Item || Use.Item->Kind!=Shotgun)return FTrial::Fail(TEXT("pick up nearest"));
            Pilot.Interact();
            const auto& Bag=Hero.Gear[Shotgun];
            // Loose shells may reach the low soft cap before the gun.
            int Left=0;
            for(auto Item:Check.Loot)if(Item.IsValid() && Item->Cargo.AmmoFor==Shotgun)Left+=Item->Cargo.Reserve;
            if(!Bag.Equipped || Bag.Tier!=MaxTier || Bag.Loaded!=3 || Bag.Spare+Left!=9)
                return FTrial::Fail(TEXT("legendary pickup"));
            break;
        }
        case 294:
            for(auto Item:Check.Loot)if(Item.IsValid() && Item->Kind==Ammo && Item->Cargo.AmmoFor==Shotgun)
            {
                Hero.SetActorLocation(Item->GetActorLocation()+FVector(0,0,94));
                Hero.Pickup(Item.Get());
            }
            if(Hero.Gear[Shotgun].Spare!=9 || Hero.Gear[Shotgun].Loaded!=3)
                return FTrial::Fail(TEXT("independent shell pile"));
            break;
        case 304:
        {
            for(auto Item:Check.Loot)if(Item.IsValid() && Item->Kind==Rifle)
            {
                Hero.SetActorLocation(Item->GetActorLocation()+FVector(0,0,94));
                Hero.RequestTrade(Item.Get(),false);
                Hero.RequestTrade(Item.Get(),true);
            }
            break;
        }
        case 326:
        {
            const auto& Bag=Hero.Gear[Rifle];
            int Left=0;
            for(auto Item:Check.Loot)if(Item.IsValid() && Item->Cargo.AmmoFor==Rifle)Left+=Item->Cargo.Reserve;
            if(Bag.Tier!=3 || Bag.Loaded!=Check.StartRounds-1+3 || Bag.Spare+Left!=29)
                return FTrial::Fail(TEXT("combining a recovered weapon"));
            break;
        }
        case 327:
        {
            for(auto Item:Check.Loot)if(Item.IsValid() && Item->Kind==Ammo && Item->Cargo.AmmoFor==Rifle)
            {
                Hero.SetActorLocation(Item->GetActorLocation()+FVector(0,0,94));
                Hero.Pickup(Item.Get());
            }
            const auto& Bag=Hero.Gear[Rifle];
            if(Bag.Spare!=29 || Bag.Loaded!=Check.StartRounds-1+3)
                return FTrial::Fail(TEXT("independent rifle reserve"));
            Pilot.SetControlRotation(FRotator(-3.,180.,0.));
            break;
        }
        case 331:
            if(Hero.Gun!=Shotgun || Hero.Gear[Shotgun].Tier!=MaxTier)return FTrial::Fail(TEXT("selected rank"));
            if(FApp::CanEverRender() && Hero.Body->PropTier()!=MaxTier)return FTrial::Fail(TEXT("drawn rank"));
            Capture(TEXT("Gold"));break;
    }

    if(Beat>=222 && Beat<267)
    {
        const FVector Center=Enemy.GetActorLocation()-FVector(0,0,40);
        Check.Lens(Pilot,Center+FVector(356.,-74.+(Beat-222)*2.,139.),Center,44.);
    }
    if(auto* HUD=Pilot.GetHUD())HUD->bShowHUD=!(Beat>=222 && Beat<267) && !(Beat>=315 && Beat<361);
    if(Beat>=315 && Beat<361)
    {
        const FVector M=Hero.Body->Muzzle();
        const FVector Focus=M+FVector(41.,0,4.);
        Check.Lens(Pilot,Focus+FVector(-66.+(Beat-315)*.94,-170.,26.),Focus,39.);
    }
    if(Start && Beat==370)
    {
        // Force the last point of health off a shielded player with a
        // storm tick. No weapon sound or phantom shield break here.
        Hero.Shield=45;
        Hero.Hurt(450.f,nullptr,-1);
        if(Hero.Shield!=45 || Hero.Wound.Breaks!=1 || Hero.Wound.Lost!=100 || !Pilot.ShowingBurst())
            return FTrial::Fail(TEXT("storm bypass or results cut"));
    }
    if(Start && Beat==376)Capture(TEXT("Farewell"));
    if(Start && Beat==403)
    {
        if(!Hero.IsHidden() || Pilot.ShowingBurst() || Pilot.Position!=Check.Pop-1)
            return FTrial::Fail(TEXT("results transition"));
        Capture(TEXT("Outcome"));
        UE_LOG(LogTemp,Display,TEXT("Combat check passed. %d placed, %d drops, %d shield breaks, %d HP lost per fighter"),
            Pilot.Position,Check.Loot.Num(),int(Hero.Wound.Breaks)+int(Enemy.Wound.Breaks),int(Hero.Wound.Lost));
    }
    return Beat>=410;
}
#endif
