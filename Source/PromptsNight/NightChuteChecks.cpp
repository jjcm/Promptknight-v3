#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "Components/CapsuleComponent.h"
#include "NightRules.h"
#include "NightIsland.h"
#include "NightTile.h"
#include "NightAtlas.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"

// Build the routes from the actual collision triangles, without consulting
// the movement component. Every rate must cover the same piece of ground
// after one crouch pulse and no further input.
bool NightChecks::Chutes(UWorld* World,const FString& Report,TConstArrayView<float> Rates)
{
    using V=FVector;
    auto* State=World->GetGameState<ANightState>();
    if(!State || Report.IsEmpty() || Rates.IsEmpty())return false;
    State->Phase=ENightPhase::Battle;
    auto* Land=State->Prepare();
    if(!Land || !Land->Ready())return false;
    FCollisionQueryParams Filter(SCENE_QUERY_STAT(NightChuteClear),false);
    TInlineComponentArray<UNightTile*> Ground(Land);
    for(auto* Section:Ground)Filter.AddIgnoredComponent(Section);
    if(Ground.IsEmpty())return false;

    const bool Landings=FParse::Param(FCommandLine::Get(),TEXT("NightLandings"));
    struct FRun { V Start,Line; double Length,Peak; int Band; };
    TArray<FRun> Runs;
    constexpr int Groups=5,PerGroup=24;
    int Counts[Groups]={};
    // Visit both triangle centroids of every cell once in a fixed permutation.
    constexpr int Grid=NightReach::Grid,Cells=2*Grid*Grid;
    for(int T=0;T<Cells && Runs.Num()<Groups*PerGroup;++T)
    {
        const int Index=int((T*739391ll+18799)%Cells);
        const double A=(1.+(Index%2))/3.;
        const V Mid=ANightIsland::At(((Index/2)%Grid+A)*NightReach::Pitch-NightReach::Half,
                                   (Index/(2*Grid)+1.-A)*NightReach::Pitch-NightReach::Half);
        if(Mid.Z<1600.)continue;
        const V Normal=ANightIsland::Normal(Mid.X,Mid.Y);
        if(Landings)
        {
            // Flat, downhill and uphill approaches with room for the whole arc.
            const int Band=Runs.Num()%3;
            const V Line=Band==0?V::ForwardVector:Normal.GetSafeNormal2D()*(Band==1?1.:-1.);
            bool Clear=true;
            for(int S=0;S<=1300;S+=75)
            {
                const V P=Mid+Line*S;
                const V Floor=ANightIsland::Normal(P.X,P.Y);
                const double Grade=(Floor|Line)/FMath::Max(.5,Floor.Z);
                if(Floor.Z<.95 || (Band==0?FMath::Abs(Grade)>.03:Band==1?Grade<.19:Grade>-.12) ||
                    World->OverlapBlockingTestByChannel(ANightIsland::At(P.X,P.Y,190),FQuat::Identity,ECC_Pawn,
                        FCollisionShape::MakeCapsule(85.f,220.f),Filter)){Clear=false;break;}
            }
            if(Clear)Runs.Add({Mid,Line,1300.,0.,Band});
            continue;
        }
        if(Normal.Z>.91)continue;
        const double Degrees=FMath::RadiansToDegrees(FMath::Acos(Normal.Z));
        const int Band=Degrees<36.?0:Degrees<45.?1:Degrees<49.?2:Degrees<53.?3:4;
        if((Degrees>=45. && Degrees<46.25) || Counts[Band]>=PerGroup)continue;
        if(Runs.ContainsByPredicate([&](const FRun& R){return V::DistSquared2D(R.Start,Mid)<FMath::Square(1500.);}))continue;
        const V Dir=Normal.GetSafeNormal2D();
        // Back up until there's room to run into the chute from a walkable slope.
        int RunUp=0;
        double Peak=Degrees;
        for(int S=700,Easy=0;S>=-4500;S-=50)
        {
            const V Point=Mid+Dir*S;
            const V N=ANightIsland::Normal(Point.X,Point.Y);
            if((N|Dir)<.23*N.Z || (N.GetSafeNormal2D()|Dir)<.83 || ANightIsland::Height(Point.X,Point.Y)<100.)break;
            Peak=FMath::Max(Peak,FMath::RadiansToDegrees(FMath::Acos(N.Z)));
            Easy=S<=-300 && N.Z>.782?Easy+50:0;
            if(Easy>=600){RunUp=-S;break;}
        }
        if(!RunUp || (Band<=1 && Peak>45.))continue;
        const V Foot=Mid-Dir*RunUp;
        const V Start=ANightIsland::At(Foot.X,Foot.Y);
        bool Free=true;
        for(int S=0;S<=RunUp+800;S+=80)
        {
            const V P=Start+Dir*S;
            if(World->OverlapBlockingTestByChannel(ANightIsland::At(P.X,P.Y,93),FQuat::Identity,ECC_Pawn,
                FCollisionShape::MakeCapsule(122.f,156.f),Filter)){Free=false;break;}
        }
        if(!Free)continue;
        ++Counts[Band];
        Runs.Add({Start,Dir,RunUp+600.,Peak,Band});
    }
    FString Log=TEXT("lane,band,hz,x,y,z,yaw,course_cm,degrees,start_cm,finish_cm,drop_cm,peak_contact,seconds,slowest,entered,airborne,broken,restarted,passed\n");
    const bool Jump=FParse::Param(FCommandLine::Get(),TEXT("NightSlideJump"));
    if(Jump)Log=TEXT("lane,hz,held,entered,pre_cm_s,horizontal_cm_s,vertical_cm_s,apex_cm,passed\n");
    if(Landings)Log=TEXT("lane,band,hz,sprint,held,before,entry,passed\n");
    int Bad=0,Probes=0,Assisted=0,Exceptions=0,LeadCount=0,LeadErrors=0,ExitErrors=0,Retained=0;
    for(int K=0;K<Runs.Num();++K)for(float Hz:Rates)
    {
        const auto& Route=Runs[K];
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const V N=ANightIsland::Normal(Route.Start.X,Route.Start.Y);
        const V Origin=Route.Start+V(0,0,90.2+38.*(1./N.Z-1.));
        auto* Hero=World->SpawnActor<ANightFighter>(Origin,Route.Line.Rotation(),Spawn);
        Hero->Enter(TEXT("runner"),TEXT("Courier"),TEXT("sol"),true,7123);
        Hero->Gliding=false;
        auto* M=Hero->Travel();
        M->GravityScale=1.31f;
        M->SetMovementMode(MOVE_Walking);
        const float Dt=1.f/Hz;
        const auto Step=[&](){M->TickComponent(Dt,LEVELTICK_All,&M->PrimaryComponentTick);};
        const auto Distance=[&](){return (Hero->GetActorLocation()-Origin)|Route.Line;};
        if(Landings)
        {
            const bool Sprint=K%2==0,Held=K%4<2;
            auto Advance=[&](bool Low)
            {
                Hero->SetControls(false,Sprint,false,Low);
                Hero->AddMovementInput(Route.Line,1,true);
                Step();
            };
            for(int I=0;I<int(Hz*.55);++I)Advance(false);
            Hero->Jump();
            Advance(false);
            Hero->StopJumping();
            const bool Air=M->IsFalling();
            for(int I=0;I<int(Hz*2) && M->IsFalling();++I)Advance(I==1 || (Held && I>1));
            const double Before=M->Velocity.Size2D();
            Advance(Held);
            const double Speed=M->Velocity.Size2D();
            const double Base=FMath::Clamp(Before+155.,477.,853.);
            const bool Boost=Sprint || Route.Band==1;
            const bool Good=Air && Hero->SlideProgress()>=0 && !M->Motion.SlideQueued &&
                (Boost?Speed>Base+55.-950.*Dt:Speed<=Base+1.) && Speed<=925.;
            Bad+=!Good;
            Log.Appendf(TEXT("%d,%d,%.0f,%d,%d,%.1f,%.1f,%d\n"),K,Route.Band,Hz,int(Sprint),int(Held),Before,Speed,int(Good));
            Hero->Destroy();
            continue;
        }
        Hero->SetControls(false,true,false,false);
        for(int I=0;I<FMath::RoundToInt(Hz*.55);++I){Hero->AddMovementInput(Route.Line,1,true); Step();}
        // A firearm must never pick up the unrequested sprint lead. A
        // manual change with the hammer stays put on the following tick.
        FRotator RunView=Route.Line.Rotation();
        RunView.Pitch=-6.;
        const bool PriorTool=Hero->Mallet;
        Hero->Mallet=false;
        LeadErrors+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(RunView,Dt,false),-6.,.0001));
        Hero->Mallet=true;
        RunView.Pitch=Hero->FollowSlide(RunView,Dt,false);
        LeadCount+=int(RunView.Pitch< -6.01);
        LeadErrors+=int(RunView.Pitch> -5.999 || RunView.Pitch< -6.001-57.*Dt);
        RunView.Pitch=-3.;
        LeadErrors+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(RunView,Dt,true),-3.,.0001));
        LeadErrors+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(RunView,Dt,false),-3.,.0001));
        Hero->Mallet=PriorTool;
        Hero->SetControls(false,false,false,false);
        Hero->FollowSlide(RunView,0.f,false);
        const double Entry=Distance();
        const V Top=Hero->GetActorLocation();
        Hero->SetControls(false,false,false,true);
        Step();
        const bool Entered=Hero->SlideProgress()>=0;
        Hero->SetControls(false,false,false,false);
        if(Jump)
        {
            const bool Held=K%2==0;
            Hero->SetControls(false,false,false,Held);
            for(int I=0;I<FMath::RoundToInt(Hz*(.11+.14*(K%4)));++I)Step();
            const bool Low=Hero->SlideProgress()>=0 && Hero->IsCrouched();
            const double Before=M->Velocity.Size2D();
            const double Feet=Hero->GetActorLocation().Z-Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            Hero->Jump();
            Step();
            const V Push=M->Velocity;
            const bool Launched=Hero->SlideProgress()<0 && !Hero->IsCrouched() && M->IsFalling();
            double Apex=0;
            for(int I=0;I<int(Hz*.58);++I)
            {
                if(I==1)Hero->StopJumping();
                Apex=FMath::Max(Apex,Hero->GetActorLocation().Z-Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-Feet);
                Step();
            }
            const bool Good=Entered && Low && Launched && Push.Size2D()>.85*Before && Push.Z>380 && Apex>70.;
            if(!Good)++Bad;
            Log.Appendf(TEXT("%d,%.0f,%d,%d,%.1f,%.1f,%.1f,%.1f,%d\n"),K,Hz,int(Held),int(Entered && Low),
                Before,Push.Size2D(),Push.Z,Apex,int(Good));
            Hero->Destroy();
            continue;
        }
        bool Air=false,Lost=false,Again=false,Probed=false;
        int Frames=1;
        double Peak=0.,Speed=M->Velocity.Size2D();
        while(Frames<=Hz*8 && Distance()<Route.Length)
        {
            Air|=M->IsFalling();
            if(Hero->SlideProgress()<0 || !Hero->bIsCrouched){Lost=true;break;}
            if(Frames>.95*Hz && Hero->SlideProgress()<.3f)Again=true;
            if(M->CurrentFloor.IsWalkableFloor())
                Peak=FMath::Max(Peak,FMath::RadiansToDegrees(FMath::Acos(M->CurrentFloor.HitResult.ImpactNormal.Z)));
            if(!Probed && M->CurrentFloor.IsWalkableFloor())
            {
                const auto& Hit=M->CurrentFloor.HitResult;
                if(Hit.ImpactNormal.Z<M->GetWalkableFloorZ()-.003 && M->IsWalkable(Hit))
                {
                    Probed=true;
                    ++Probes;
                    int Missed=0;
                    // Reuse this exact floor and player. Remove only one
                    // prerequisite at a time, then restore live input.
                    {
                        TGuardValue<float> Plain(M->Motion.Slide,0.f);
                        Missed+=int(M->IsWalkable(Hit));
                    }
                    {
                        TGuardValue<V> Climb(M->Motion.Heading,-M->Motion.Heading);
                        Missed+=int(M->IsWalkable(Hit));
                    }
                    {
                        TGuardValue<V> Across(M->Motion.Heading,(V::UpVector^Hit.ImpactNormal).GetSafeNormal());
                        Missed+=int(M->IsWalkable(Hit));
                    }
                    auto Wall=Hit;
                    Wall.Normal=Wall.ImpactNormal=V(Hit.ImpactNormal).GetSafeNormal2D();
                    Missed+=int(M->IsWalkable(Wall));
                    auto Shape=Hit;
                    Shape.Component=Hero->GetCapsuleComponent();
                    Missed+=int(M->IsWalkable(Shape));
                    Missed+=int(!M->IsWalkable(Hit));
                    // The user's first pitch input must pass through on
                    // that frame and stay theirs after they release it.
                    FRotator View=Route.Line.Rotation();
                    View.Pitch=-6.;
                    View.Pitch=Hero->FollowSlide(View,Dt,false);
                    if(View.Pitch< -6.01)++Assisted;
                    Missed+=int(View.Pitch> -5.999 || View.Pitch< -6.001-185.*Dt);
                    {
                        // Stop against an obstacle, drop on its far side,
                        // then look up. The camera may retain downhill
                        // pitch through a brief drop but never increase it.
                        TGuardValue<float> End(M->Motion.Slide,0.f);
                        TGuardValue<bool> Walking(M->Motion.Running,false);
                        const double Last=View.Pitch;
                        View.Pitch=Hero->FollowSlide(View,Dt,false);
                        ExitErrors+=int(View.Pitch<Last-.0001 || View.Pitch> -5.999);
                        TGuardValue<decltype(M->MovementMode)> Fall(M->MovementMode,MOVE_Falling);
                        TGuardValue<V> Drop(M->Velocity,V(0.,0.,-115.));
                        const double Standing=View.Pitch;
                        View.Pitch=Hero->FollowSlide(View,Dt,false);
                        ExitErrors+=int(View.Pitch<Standing-.0001 || View.Pitch> -5.999);
                        Retained+=int(View.Pitch< -6.01);
                        View.Pitch=9.;
                        ExitErrors+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(View,Dt,true),9.,.0001));
                        ExitErrors+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(View,Dt,false),9.,.0001));
                    }
                    View.Pitch=11.;
                    Missed+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(View,Dt,true),11.,.0001));
                    Missed+=int(!FMath::IsNearlyEqual(Hero->FollowSlide(View,Dt,false),11.,.0001));
                    Exceptions+=Missed;
                }
            }
            Speed=FMath::Min(Speed,M->Velocity.Size2D());
            Step();
            ++Frames;
        }
        const bool Good=Entered && !Lost && !Air && !Again && Distance()>=Route.Length && Hero->SlideProgress()>=0;
        if(!Good)++Bad;
        Log+=FString::Printf(TEXT("%d,%d,%.0f,%.2f,%.2f,%.2f,%.3f,%.1f,%.2f,%.1f,%.1f,%.1f,%.2f,%.4f,%.1f,%d,%d,%d,%d,%d\n"),
            K,Route.Band,Hz,Route.Start.X,Route.Start.Y,Route.Start.Z,Route.Line.Rotation().Yaw,Route.Length,Route.Peak,Entry,Distance(),
            Top.Z-Hero->GetActorLocation().Z-28.,Peak,Frames*Dt,Speed,int(Entered),int(Air),int(Lost),int(Again),int(Good));
        Hero->Destroy();
    }
    if(Landings)
    {
        UE_LOG(LogTemp,Display,TEXT("Night landings %d jumps, %d failures"),Runs.Num()*Rates.Num(),Bad);
        return FFileHelper::SaveStringToFile(Log,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Runs.Num()==Groups*PerGroup && !Bad;
    }
    if(Jump)
    {
        UE_LOG(LogTemp,Display,TEXT("Night slide jumps %d jumps, %d failures"),Runs.Num()*Rates.Num(),Bad);
        return FFileHelper::SaveStringToFile(Log,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Runs.Num()>=80 && !Bad;
    }
    UE_LOG(LogTemp,Display,TEXT("Night chutes %d routes (%d %d %d %d %d), %d slides, %d interrupted"),
        Runs.Num(),Counts[0],Counts[1],Counts[2],Counts[3],Counts[4],Runs.Num()*Rates.Num(),Bad);
    UE_LOG(LogTemp,Display,TEXT("Night bank controls %d steep floors, %d adjusted views, %d checks, %d failures"),
        Probes,Assisted,9*Probes,Exceptions);
    UE_LOG(LogTemp,Display,TEXT("Night downhill approach %d adjusted, %d checks, %d failures"),
        LeadCount,4*Runs.Num()*Rates.Num(),LeadErrors);
    UE_LOG(LogTemp,Display,TEXT("Night slide exit %d retained, %d checks, %d failures"),
        Retained,4*Probes,ExitErrors);
    return FFileHelper::SaveStringToFile(Log,*(FPaths::ProjectSavedDir()/(Report+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Runs.Num()>=80 && !Bad && Probes>=Rates.Num() && Assisted>=Rates.Num() && !Exceptions && LeadCount>=Rates.Num() && !LeadErrors && Retained>=Rates.Num() && !ExitErrors;
}
#endif
