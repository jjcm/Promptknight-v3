#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "NightAtlas.h"
#include "NightIsland.h"
#include "NightRules.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Misc/FileHelper.h"

// Find playable outside approaches from the actual collision slabs. This
// avoids hand-placing a second stand-in for each balcony. The trace pass
// only nominates routes. Each result comes from ticking character movement.
bool NightChecks::Terraces(UWorld* World,const FString& Name)
{
    using V=FVector;
    auto* State=World->GetGameState<ANightState>();
    if(!State)return false;
    State->Phase=ENightPhase::Battle;
    State->Match=TEXT("Terraces");
    State->Seed=4259;
    auto* Land=State->Prepare();
    if(!Land || !Land->Ready())return false;
    const V Up=V::UpVector;
    const auto Cmd=FCommandLine::Get();
    const bool Matrix=FParse::Param(Cmd,TEXT("NightAllApproaches"));
    int Filter=-1;
    FParse::Value(Cmd,TEXT("NightTerrace="),Filter);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Hero=World->SpawnActor<ANightFighter>(V(0,0,22000),FRotator::ZeroRotator,Params);
    Hero->Enter(TEXT("runner"),TEXT("Courier"),TEXT("sol"),true,7123);
    Hero->Gliding=false;
    auto* M=Hero->Travel();
    M->GravityScale=1.31f;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NightTerrace),false,Hero);
    const auto Shape=FCollisionShape::MakeCapsule(35.,86.);
    auto Floor=[&](V A,double Span,V& Foot)
    {
        FHitResult H;
        if(!World->LineTraceSingleByChannel(H,A,A-Up*Span,ECC_Pawn,Query) ||
           H.bStartPenetrating || !M->IsWalkable(H))return false;
        Foot=H.ImpactPoint;
        return true;
    };
    auto Free=[&](V F)
    {
        return !World->OverlapBlockingTestByChannel(F+Up*90.,FQuat::Identity,ECC_Pawn,Shape,Query);
    };
    FString Rows=TEXT("kind,edition,panel,x,y,z,yaw,start,height,grabbed,landed,success,hz,held,sprint,px,py,pz,lift,dx,dy,dz,rise,wall,frames,outside,terrace,eave,back\n");
    int Sites=0,Good=0,Total=0,Won=0;
    for(const auto& Lot:NightReach::Lots())
    {
        const int Kind=Lot.Kind;
        if((Kind<40 || Kind>=48) && (Kind<60 || Kind>=68))continue;
        if(Filter>=0 && Filter!=Kind)continue;
        ++Sites;
        int Success=0,Trials=0,Spots=0;
        TArray<V> Seen;
        for(const auto& Box:Land->Obstacles)
        {
            if(Box.Gone || Box.Panel<0 || Box.Extent.Z>44. || FMath::Min(Box.Extent.X,Box.Extent.Y)<41. ||
               V::DistSquared2D(Box.Center,Lot.Origin)>FMath::Square(Lot.Radius) ||
               Box.Rotation.GetUpVector().Z<.9999)continue;
            const auto& P=Land->Architecture.Panels[Box.Panel];
            if(P.Wild || P.Bedrock || P.Type==ENightPart::Stair)continue;
            const V Top=Box.Center+Up*Box.Extent.Z;
            if(Top.Z<Lot.Origin.Z+173. || Top.Z>Lot.Origin.Z+393.)continue;
            for(int Side=0;Side<4;++Side)
            {
                const V Out=(Side%2?Box.Rotation.GetRightVector():Box.Rotation.GetForwardVector())*(Side<2?1.:-1.);
                const V Along=Up^Out;
                const double Half=Side%2?Box.Extent.X:Box.Extent.Y;
                const int N=FMath::Max(1,FMath::RoundToInt(Half*2./98.));
                for(int K=0;K<N;++K)
                {
                    const V Rim=Top+Out*(Side%2?Box.Extent.Y:Box.Extent.X)+Along*(Half*((2.*K+1.)/N-1.));
                    if(Seen.ContainsByPredicate([&](V A){return V::DistSquared(A,Rim)<61.*61.;}))continue;
                    V Foot,Near,At;
                    if(!Floor(Rim-Out*104.+Up*17.,40.,At) || !Free(At) ||
                       !Floor(Rim+Out*68.+Up*31.,440.,Near) || Rim.Z-Near.Z<161. ||
                       !Floor(Rim+Out*345.+Up*31.,440.,Foot) ||
                       FMath::Abs(Foot.Z-Near.Z)>37. || !Free(Foot) || !Free(Near))continue;
                    const auto OpenSky=[&](V Ground)
                    {
                        return !World->LineTraceTestByChannel(Ground+Up*115.,Ground+Up*2220.,ECC_Pawn,Query);
                    };
                    const bool Sky=OpenSky(Foot),Terrace=OpenSky(At),Eave=OpenSky(Near);
                    const bool Back=!World->SweepTestByChannel(Foot+Up*140.,Foot+Out*495.+Up*140.,FQuat::Identity,
                                                                ECC_Camera,FCollisionShape::MakeSphere(28.),Query);
                    Seen.Add(Rim);
                    ++Spots;
                    const V Dir=-Out;
                    for(int Hz : {30,24,45,60,90,120})
                    {
                    if(!Matrix && Hz!=30)break;
                    const float Dt=1.f/Hz;
                    for(int Way=0;Way<(Matrix?4:2);++Way)
                    {
                        const bool Held=Way%2==0,Sprint=Way>=2;
                        Hero->StopJumping();
                        Hero->SetActorLocationAndRotation(Foot+Up*90.25,Dir.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
                        Hero->SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
                        M->ResetMotion();
                        M->StopMovementImmediately();
                        M->SetMovementMode(MOVE_Walking);
                        M->Reach=false;
                        Hero->SetControls(false,Sprint,false,false);
                        bool Started=false,Grab=false,Landed=false;
                        V Lip=V::ZeroVector;
                        int Frame=0;
                        double Lift=0.;
                        for(;Frame<Hz*4;++Frame)
                        {
                            const V Now=Hero->GetActorLocation();
                            Lift=FMath::Max(Lift,Now.Z-Foot.Z-90.);
                            // A missed run-up through a covered entrance can
                            // carry on through a hall and catch its far door.
                            // Only accept a grip on this edge, then give the
                            // character time to complete the pull.
                            if(!Grab && (((Now-Rim)|Dir)>66. || Frame>Hz*3))break;
                            if(!Started && (Held || ((Rim-Now)|Dir)<177.))
                            {
                                Started=M->Reach=true;
                                if(!Held)Hero->Jump();
                            }
                            if(Grab)M->Reach=false;
                            if(!Grab || ((Now-Rim)|Dir)<92.)Hero->AddMovementInput(Dir,1,true);
                            M->TickComponent(Dt,LEVELTICK_All,&M->PrimaryComponentTick);
                            if(Hero->PullProgress()>=0)
                            {
                                if(!Grab)Lip=M->Motion.Lip;
                                Grab=true;
                            }
                            else if(Grab && M->IsMovingOnGround())
                            {
                                Landed=true;
                                break;
                            }
                        }
                        const V End=Hero->GetActorLocation()-Up*90.;
                        const bool OK=Landed && FMath::Abs(End.Z-Rim.Z)<12. && ((End-Rim)|Dir)>24.;
                        ++Trials;
                        if(OK)++Success;
                        Rows+=FString::Printf(TEXT("%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%d,%d\n"),
                            Kind,Lot.Edition,Box.Panel,Foot.X,Foot.Y,Foot.Z,Dir.Rotation().Yaw,345.,Rim.Z-Foot.Z,
                            int(Grab),int(Landed),int(OK),Hz,int(Held),int(Sprint),Rim.X,Rim.Y,Rim.Z,Lift,End.X,End.Y,End.Z,
                            End.Z-Foot.Z,Grab?Lip.Z-Foot.Z:0.,Frame,int(Sky),int(Terrace),int(Eave),int(Back));
                    }
                    }
                }
            }
        }
        Total+=Trials;Won+=Success;
        if(Success)++Good;
        UE_LOG(LogTemp,Display,TEXT("Terrace %d edition %d edges %d, reached %d/%d"),Kind,Lot.Edition,Spots,Success,Trials);
    }
    Hero->Destroy();
    if(!FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv")))))return false;
    UE_LOG(LogTemp,Display,TEXT("Terrace visits %d/%d on %d/%d buildings"),Won,Total,Good,Sites);
    return Good==Sites && Sites>0;
}
#endif
