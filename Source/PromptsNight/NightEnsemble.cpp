#include "Wardrobe.h"
#include "NightProfiling.h"
#if !UE_BUILD_SHIPPING
#include "Components/PoseableMeshComponent.h"
#endif
#include "NightFighter.h"
#include "NightGround.h"
#include "NightRules.h"
#include "Performer.h"
#include "Async/ParallelFor.h"
#include "Async/Async.h"
#include "Misc/QueuedThreadPool.h"
#include <atomic>
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

// Preserve one complete pose per actor per frame. Sample the ground on
// the game thread and keep independent, numeric pose solves together.
// No worker follows a UObject, calls Chaos or touches the scene proxy.
struct FNightEnsemble
{
    struct FPart
    {
        TWeakObjectPtr<ANightFighter> Fighter;
        const FNightRig* Rig=nullptr;
        FNightAnimator* Animator=nullptr;
        FNightFrame* Output=nullptr;
        FNightDrive Pose;
        FNightGround Plane;
        bool Supported=false;
        float Delta=0.f;
        int Weapon=-1;
#if !UE_BUILD_SHIPPING
        double Begin=0,End=0;
#endif
    };
    TArray<FPart> Cast;
    TArray<FVector,TInlineAllocator<8>> Eyes;
    uint64 Frame=MAX_uint64;

    // The default game task pool has four workers even on large Macs.
    // At full Solo population run just this independent pass on a
    // bounded pool, leaving cores available for rendering and physics.
    TUniquePtr<FQueuedThreadPool> Pool;
    int Workers=-1;
    void Solve()
    {
#if !UE_BUILD_SHIPPING
        const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("NightCastTime"));
        const double Begin=Trace?FPlatformTime::Seconds():0.;
#endif
        auto Part=[&](int I)
        {
            auto& Row=Cast[I];
#if !UE_BUILD_SHIPPING
            if(Trace)Row.Begin=FPlatformTime::Seconds();
#endif
            if(Row.Animator)
                Row.Weapon=Row.Animator->Evaluate(*Row.Rig,Row.Pose,Row.Delta,*Row.Output);
#if !UE_BUILD_SHIPPING
            if(Trace)Row.End=FPlatformTime::Seconds();
#endif
        };
        if(Workers<0 && Cast.Num()>=32)
        {
            const int Cores=FPlatformMisc::NumberOfCores();
            Workers=Cores>=10 && FPlatformProcess::SupportsMultithreading()?FMath::Min(11,Cores/2):0;
#if !UE_BUILD_SHIPPING
            int Limit=Workers;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightPool="),Limit))
                Workers=FMath::Clamp(Limit,0,Workers);
#endif
            if(Workers)
            {
                Pool.Reset(FQueuedThreadPool::Allocate());
                if(!Pool || !Pool->Create(Workers,512*1024,TPri_Normal,TEXT("NightPose")))
                {
                    Pool.Reset();
                    Workers=0;
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Night animation on %d cores, %d dedicated workers."),Cores,Workers);
        }
        if(!Pool || Cast.Num()<22)
        {
            ParallelFor(Cast.Num(),Part,EParallelForFlags::Unbalanced);
            return;
        }
        // Some shapes have six stance contacts and others have none.
        // Give the next available actor to the first free worker.
        std::atomic<int> Next(0);
        auto Work=[&]()
        {
            for(;;)
            {
                const int I=Next.fetch_add(1,std::memory_order_relaxed);
                if(I>=Cast.Num())break;
                Part(I);
            }
        };
        TArray<TFuture<void>,TInlineAllocator<12>> Workloads;
        const int Count=FMath::Min(Workers,Cast.Num()/5);
        for(int I=0;I<Count;++I)Workloads.Add(AsyncPool(*Pool,Work));
        Work();
#if !UE_BUILD_SHIPPING
        const double Main=Trace?FPlatformTime::Seconds():0.;
#endif
        for(auto& Task:Workloads)Task.Wait();
#if !UE_BUILD_SHIPPING
        if(Trace)
        {
            const double Done=FPlatformTime::Seconds();
            if(Done-Begin>.004)
            {
                int Active=0,Last=0;
                double Sum=0,Max=0;
                for(int I=0;I<Cast.Num();++I)
                {
                    const auto& Job=Cast[I];
                    if(Job.End>Cast[Last].End)Last=I;
                    Max=FMath::Max(Max,Job.End-Job.Begin);
                    Sum+=Job.End-Job.Begin;
                    Active+=Job.Pose.Gliding?0:1;
                }
                UE_LOG(LogTemp,Display,TEXT("Night cast timing %llu n %d land %d total %.3f main %.3f finish %.3f longest %.3f work %.3f"),
                    (uint64)GFrameCounter,Cast.Num(),Active,1.e3*(Done-Begin),1.e3*(Main-Begin),
                    1.e3*(Cast[Last].End-Begin),1.e3*Max,1.e3*Sum);
            }
        }
#endif
    }

    void Watch(UWorld& World)
    {
        if(Frame==GFrameCounter)return;
        Frame=GFrameCounter;
        Eyes.Reset();
        for(auto It=World.GetPlayerControllerIterator();It;++It)
        {
            APlayerController* Viewer=It->Get();
            if(!Viewer)continue;
            const AActor* Target=Viewer->GetViewTarget();
            if(Target)Eyes.Add(Target->GetActorLocation());
        }
    }
};

bool UWardrobe::Queue(ANightFighter& Fighter,const FNightDrive& Pose,float Delta)
{
    UWorld* World=GetWorld();
    if(!World || !World->bInTick || !Fighter.Body || !Fighter.Body->Rig)return false;
    const auto* State=World->GetGameState<ANightState>();
    if(!State || (State->Phase!=ENightPhase::Drop && State->Phase!=ENightPhase::Battle))return false;
#if !UE_BUILD_SHIPPING
    static const bool Serial=FParse::Param(FCommandLine::Get(),TEXT("NightSerialCast"));
    if(Serial)return false;
#endif
    if(!Ensemble)
    {
        Ensemble=MakeShared<FNightEnsemble>();
        FWorldDelegates::OnWorldPostActorTick.AddUObject(this,&UWardrobe::FinishCast);
    }
    Ensemble->Watch(*World);
    // Anyone near a player still resolves each boot against individual
    // triangles, as do the human players themselves. At distance use
    // the traced normal and height under this particular capsule.
    for(const FVector& At:Ensemble->Eyes)
        if(FVector::DistSquared(At,Fighter.GetActorLocation())<FMath::Square(6800.))return false;
    auto* Existing=Ensemble->Cast.FindByPredicate([&](const FNightEnsemble::FPart& Row)
    {
        return Row.Fighter.Get()==&Fighter;
    });
    auto& Job=Existing?*Existing:Ensemble->Cast.AddDefaulted_GetRef();
    Job.Fighter=&Fighter;
    Job.Rig=Fighter.Body->Rig.Get();
    Job.Pose=Pose;
    Job.Delta=Delta;
    Job.Supported=Pose.Ground!=nullptr;
    if(Job.Supported)Job.Plane.UsePlatform(Pose.Ground->Normal());
    Job.Pose.Ground=nullptr;
    return true;
}

void UWardrobe::FinishCast(UWorld* World,ELevelTick TickType,float Delta)
{
    if(World!=GetWorld() || !Ensemble || !Ensemble->Cast.Num())return;
    NIGHT_TIMED_SCOPE(Ensemble);
    auto& Jobs=Ensemble->Cast;
    // A last hit, a level transition or a skin replacement can occur
    // between the actor tick and the end-of-world animation barrier.
    for(auto& Row:Jobs)
    {
        const auto* Fighter=Row.Fighter.Get();
        if(!Fighter || Fighter->Place>1 || !Fighter->Body || Fighter->Body->Rig.Get()!=Row.Rig)continue;
        Row.Animator=&Fighter->Body->Motion;
        Row.Output=&Fighter->Body->Display;
        // The array is now stable until every worker returns.
        if(Row.Supported)Row.Pose.Ground=&Row.Plane;
    }
    {
        NIGHT_TIMED_SCOPE(Solve);
        Ensemble->Solve();
    }
    NIGHT_TIMED_SCOPE(PublishPose);
#if !UE_BUILD_SHIPPING
    static const bool Audit=FParse::Param(FCommandLine::Get(),TEXT("NightPoseAudit"));
    double Worst=0.;
    int32 Bodies=0,Miss=0,Checked=0;
#endif
    for(auto& Row:Jobs)if(Row.Animator)
    {
        auto* Fighter=Row.Fighter.Get();
        if(!Fighter || Fighter->Place>1 || !Fighter->Body || Fighter->Body->Rig.Get()!=Row.Rig)continue;
        Fighter->Body->ApplyDrive(Row.Pose,Row.Delta,Row.Weapon);
        Fighter->PoseEffects(Row.Pose,Row.Delta);
#if !UE_BUILD_SHIPPING
        if(Audit && Fighter->Body->Skin)
        {
            const auto& Mesh=Fighter->Body->Skin->GetComponentSpaceTransforms();
            const auto Contact=Fighter->Body->Skeleton();
            if(!ensure(Mesh.Num()==Contact.Num()))continue;
            double Offset=0;
            for(int32 I=0;I<Mesh.Num();++I)
                Offset=FMath::Max(Offset,FVector::Dist(Mesh[I].GetTranslation(),Contact[I].GetTranslation()));
            Worst=FMath::Max(Worst,Offset);
            ++Bodies;
            Checked+=Mesh.Num();
            if(Offset>.025)++Miss;
        }
#endif
    }
#if !UE_BUILD_SHIPPING
    if(Audit && Bodies)UE_LOG(LogTemp,Display,TEXT("Night pose sync %d bodies %d bones %d late %.6f cm"),Bodies,Checked,Miss,Worst);
#endif
    Jobs.Reset();
}
