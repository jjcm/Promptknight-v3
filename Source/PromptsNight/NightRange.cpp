#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightFighter.h"
#include "NightMode.h"
#include "NightSurface.h"
#include "Components/SkeletalMeshComponent.h"
#include "NightRules.h"
#include "Performer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Misc/FileHelper.h"

namespace NightChecks::Range
{
using namespace NightRules;
using V=FVector;
const V RangeAxis=V::ForwardVector;
const V Mark(0.,0.,18000.);

// Find two aim points inside the character's visible silhouette. Exposed
// patches can be very small, or either side of a hole in the character.
static bool Seat(ANightFighter* Target,bool Head,V& Focus)
{
    V Ideal=Head?Target->Body->Center("head"):Target->Body->CenterMass();
    auto Inside=[&](V Spot)
    {
        FNightContact Hit;
        Hit.Distance=3000;
        return Target->Body->TraceBody(Spot-RangeAxis*1000.,RangeAxis,Hit) && Hit.Critical==Head;
    };
    double Best=-BIG_NUMBER;
    for(int Radius=0;Radius<54;++Radius)
    {
        for(int Y=-Radius;Y<=Radius;++Y)
            for(int Z=-Radius;Z<=Radius;++Z)
            {
                if(FMath::Max(FMath::Abs(Y),FMath::Abs(Z))!=Radius)continue;
                const V Spot=Ideal+V(0.,Y*3.4,Z*3.4);
                if(!Inside(Spot))continue;
                double Room=0;
                for(double Pad:{1.2,3.,6.,10.})
                {
                    if(!Inside(Spot+V(0,Pad,0)) || !Inside(Spot-V(0,Pad,0)) ||
                       !Inside(Spot+V(0,0,Pad)) || !Inside(Spot-V(0,0,Pad)))break;
                    Room=Pad;
                }
                const double Value=Room-.088*Radius;
                if(Value>Best){Focus=Spot;Best=Value;}
                if(Room>=6.)return true;
            }
        if(Best>1.4 && Radius>6)return true;
    }
    return Best>-BIG_NUMBER;
}

static ANightFighter* Make(UWorld* World,const FString& Name,V Where,bool Target,bool IsBot)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ANightFighter* F=World->SpawnActor<ANightFighter>(Where,FRotator(0.,Target?180.:0.,0.),Params);
    if(!F)return nullptr;
    // The same costume can be worn by two opponents. Account identity
    // must remain distinct so this also tests mirror matchups.
    F->Enter(Target?TEXT("range_target"):TEXT("range_shooter"),Name,Name,IsBot,303);
    F->EquipRangePistol();
    F->Gliding=false;
    F->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    F->GetCharacterMovement()->Velocity=V::ZeroVector;
    if(!F->Body->Dress(Name))return nullptr;
    return F;
}

// Place real collision surfaces against the boom, including a narrow door
// that blocks the diagonal to the camera while leaving the shoulder clear.
static bool Obstacles(UWorld* World,const TArray<FString>& Keys,const FString& Label)
{
    FString CSV=TEXT("skin,gun,zoom,pitch,scene,x,y,z,hit,hidden,blocked,passed\n");
    auto* Fixture=World->SpawnActor<AActor>();
    auto* Screen=NewObject<UBoxComponent>(Fixture);
    Fixture->SetRootComponent(Screen);
    Screen->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Screen->SetCollisionResponseToAllChannels(ECR_Ignore);
    Screen->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    Screen->RegisterComponent();
    struct FScenario { const TCHAR* Name; V Center,Span; };
    const FScenario Scenes[]={
        {TEXT("open"),V(1000,0,0),V(5,700,700)},
        {TEXT("left_jamb"),V(-76,-273,0),V(9,315,235)},
        {TEXT("niche"),V(-116,202,0),V(17,178,245)},
        {TEXT("back"),V(-58,0,0),V(8,540,440)},
        {TEXT("right"),V(0,53,0),V(640,5,440)},
        {TEXT("fence"),V(0,84,0),V(640,6,440)},
        {TEXT("side"),V(0,115,0),V(640,9,440)},
        {TEXT("ceiling"),V(0,0,176),V(640,540,12)},
        {TEXT("ground"),V(0,0,-102),V(640,540,12)}
    };
    bool Pass=true;
    for(const auto& Key:Keys)
    {
        auto* Shooter=Make(World,Key,Mark,false,false);
        if(!Shooter)return false;
        for(int Kind=0;Kind<5;++Kind)
        for(int Zoom:{0,1})
        for(int Pitch:{-65,-22,-2,33,64})
        {
            FRotator Look(Pitch,0.,0.);
            Shooter->IsAiming=Zoom!=0;
            Shooter->LocalZoom=Zoom;
            Shooter->Gun=Kind;
            FNightDrive D;
            D.Gun=Kind; D.Aiming=Zoom!=0; D.AimPitch=Pitch;
            D.Velocity=FVector3f(0.,-175.,0.);
            Shooter->Body->Motion.Reset(*Shooter->Body->Rig);
            for(int T=0;T<42;++T)Shooter->Body->Drive(D,1.f/60.f);
            const auto Plan=FNightView::Plan(Shooter->Body->Rig.Get(),Pitch,Zoom,0.f);
            const V Top=Shooter->GetMesh()->GetComponentLocation()+V(0.,0.,Plan.Height);
            for(const auto& Scene:Scenes)
            {
                Screen->SetBoxExtent(Scene.Span,false);
                Screen->SetWorldLocation(Mark+Scene.Center);
                const V Eye=Shooter->CameraPoint(Look,Zoom);
                const V Delta=Eye-Mark;
                const bool Hidden=Shooter->HidesWearer(Eye,Look);
                FNightContact Self;
                Self.Distance=1600.;
                const bool Hit=Shooter->Body->TraceBody(Eye,Look.Vector(),Self);
                const bool Blocked=World->LineTraceTestByChannel(Top,Eye,ECC_Camera);
                const bool Scope=Kind==Sniper && Zoom!=0;
                const bool Open=&Scene==&Scenes[0];
                bool OK=!Blocked && !Eye.ContainsNaN() && (!(Scope || Hit) || Hidden) && (!Open || Hidden==Scope);
                if(Open)
                {
                    const V Expected=Scope?Shooter->AimOrigin():Top+V(0.,Plan.Offset,Plan.Raise)-Look.Vector()*Plan.Arm;
                    OK&=(Eye-Expected).Size()<.1;
                }
                Pass&=OK;
                CSV+=FString::Printf(TEXT("%s,%d,%d,%d,%s,%.3f,%.3f,%.3f,%d,%d,%d,%d\n"),*Key,Kind,Zoom,Pitch,
                    Scene.Name,Delta.X,Delta.Y,Delta.Z,int(Hit),int(Hidden),int(Blocked),int(OK));
            }
        }
        Shooter->Destroy();
    }
    Fixture->Destroy();
    Pass&=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Label+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Camera collision checks %s"),Pass?TEXT("passed"):TEXT("failed"));
    return Pass;
}

// Cover and the defender change AFTER the trigger. This catches both
// immediate hitscan and implementations that merely delay the damage.
static bool Moving(UWorld* World,UBoxComponent* Screen)
{
    auto* Server=World->GetAuthGameMode<ANightMode>();
    int Cases=0;
    bool OK=true;
    // Check the production table independently of the moving-target test.
    constexpr double Prior[Ammo][Variants]={
        {285.,360.,255.},{365.,320.,420.},{650.,760.,585.},
        {325.,375.,300.},{820.,925.,775.}
    };
    constexpr double Reach[Ammo]={250.,225.,420.,115.,560.};
    for(int Kind=0;Kind<Ammo;++Kind)for(int Model=0;Model<Variants;++Model)
    {
        const auto Path=Flight(Kind,Model);
        if(Path.Speed!=Prior[Kind][Model]*120. || Path.Range!=Reach[Kind]*100. || Path.Gravity!=980.)
            return false;
    }
    for(int Hz:{24,60,144})for(int TestId=0;TestId<5;++TestId)
    {
        auto* Attacker=Make(World,TEXT("sol"),Mark-V(10400,0,0),false,false);
        auto* Rival=Make(World,TEXT("sol"),Mark,true,true);
        Server->Fighters={Attacker,Rival};
        Rival->Health=500;
        Attacker->IsAiming=true;
        Attacker->LocalZoom=1.f;
        Attacker->Gun=Sniper;
        Attacker->Gear[Sniper].Equipped=true;
        Attacker->Gear[Sniper].Loaded=1;
        Attacker->Body->Pose(FName(GunKey(Sniper)),.38f);
        Rival->Body->Pose(FName("run"),.37f);
        V Focus;
        if(!Seat(Rival,false,Focus))return false;
        V Offset=Focus-Attacker->CameraPoint(FRotator::ZeroRotator,1.);
        Offset.X=0;
        Attacker->SetActorLocation(Attacker->GetActorLocation()+Offset);
        const V Aside(0,172,0);
        if(TestId==1 || TestId==3)Rival->SetActorLocation(Mark+Aside);
        const double Birth=World->GetTimeSeconds();
        Attacker->Fire();
        bool Good=Server->InFlight()==1;
        // Mutate the inventory immediately. The bullet still has the speed,
        // reach and power of the original sniper shot.
        Attacker->Gun=Pistol;
        double FirstHit=-1;
        for(int Frame=1;Frame<=Hz;++Frame)
        {
            const double T=double(Frame)/Hz;
            if(T>.052)
            {
                if(TestId==0)Rival->SetActorLocation(Mark+Aside);
                if(TestId==1)Rival->SetActorLocation(Mark);
                if(TestId==2)Screen->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                if(TestId==4)Rival->SetActorLocation(Mark+Aside*3.);
            }
            Server->AdvanceRounds(Birth+T);
            if(FirstHit<0 && Rival->Shield<50)FirstHit=T;
        }
        Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const bool Landed=TestId==1,Heard=TestId==0 || TestId==3;
        Good&=(!Server->InFlight() && (FirstHit>0)==Landed &&
            (Rival->FlinchUntil>0)==Heard && !Rival->Quarry.IsValid() &&
            Attacker->Performance.Shots==1 && Attacker->Performance.Hits==int(Landed));
        // Target is 104 m from the pawn. Allow 2 m for the muzzle and
        // target depth plus one simulation tick before the hit is observed.
        const double Expected=10400./Flight(Sniper,0).Speed;
        if(Landed)Good&=FirstHit>=Expected-.0021 && FirstHit<=Expected+.0021+1./Hz &&
            Attacker->Performance.Damage>50;
        if(!Good)UE_LOG(LogTemp,Error,TEXT("Flight check %d @%d arrived %.3f alert %.2f damage %d"),
            TestId,Hz,FirstHit,Rival->FlinchUntil,Attacker->Performance.Damage);
        OK&=Good;
        ++Cases;
        Attacker->Destroy();Rival->Destroy();
        Server->Fighters.Reset();
    }
    UE_LOG(LogTemp,Display,TEXT("Night flight %d cases of moving defenders, delayed cover and near misses. Pass %d"),Cases,int(OK));
    return OK;
}

// Fire the real gameplay weapon. Predict its rays separately from its
// deterministic first-shot spread and the exact deformed target surface.
// Health and shield values are read after the production damage code.
static bool Test(UWorld* World,ANightFighter* Target,int Kind,V Focus,bool High,
                 const FString& Case,FString& CSV,UBoxComponent* Screen,const FString& Source)
{
    auto* Server=World->GetAuthGameMode<ANightMode>();
    const auto& W=Gun(Kind);
    const bool NearWall=Case==TEXT("near_wall");
    const bool Wall=NearWall || Case==TEXT("blocked");
    const bool Bot=Case==TEXT("bot");
    const bool Far=Case==TEXT("far");
    const bool Miss=Case==TEXT("miss");
    const double Range=Far?W.Falloff*1.62:Kind==Shotgun?481.:745.;
    auto* Shooter=Make(World,Source,Mark-RangeAxis*Range,false,Bot);
    if(!Shooter)return false;
    Shooter->IsAiming=true;
    Shooter->LocalZoom=1.f;
    Shooter->Gun=Kind;
    Shooter->Gear[Kind].Loaded=W.Magazine;
    Shooter->Gear[Kind].Equipped=true;
    Shooter->Body->Pose(FName(GunKey(Kind)),.38f);
    if(Shooter->Body->PropId()!=Kind || !Shooter->ReadyToFire())return false;
    auto Eye=[&](){return Bot?Shooter->AimOrigin():Shooter->CameraPoint(FRotator::ZeroRotator,1.);};
    V Offset=Focus-Eye();
    Offset.X=0;
    if(Miss)Offset.Z+=500.;
    Shooter->SetActorLocation(Shooter->GetActorLocation()+Offset);
    Target->Health=500; // allow an over-150 critical to be observed without eliminating the fixture
    Target->Shield=50;
    Server->Fighters={Shooter,Target};
    const V Start=!Bot && Kind==Sniper?Shooter->AimOrigin()+RangeAxis*Shooter->BarrelReach():Shooter->Body->Muzzle();
    FNightContact Fix;
    const auto Ball=Flight(Kind,0);
    Fix.Distance=Ball.Range;
    const V From=Eye();
    bool Lock=Target->Body->TraceBody(From,RangeAxis,Fix);
    if(Lock==Miss || (Lock && Fix.Critical!=High))return false;
    if(Wall)
    {
        Screen->SetWorldLocation(NearWall?From+RangeAxis*24.:Mark-RangeAxis*312.);
        Screen->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    }
    if(Kind==Sniper && !Bot)
    {
        bool Obstructed=false;
        int Metres=-1;
        const auto* Seen=Shooter->SightTarget(From,RangeAxis,Metres,Obstructed);
        if(Obstructed!=NearWall || (Wall && Seen))return false;
    }
    const V Axis=(From+RangeAxis*Fix.Distance-Start).GetSafeNormal();
    const int32 Seed=int32(Shooter->GetUniqueID()*196613U+439681U);
    FRandomStream Noise(Seed);
    float Cone=W.Spread*(Kind==Sniper?.01f:.29f);
    if(Shooter->GetCharacterMovement()->IsFalling())Cone*=1.9f;
    // Every fixture fires the first round of a fresh magazine with zero
    // heat. Verify the cone directly, even for shots far from an edge.
    if(!Bot && Kind!=Shotgun && Kind!=Sniper)Cone*=.79f;
    if(Bot)Cone=FMath::Max(Kind==Shotgun?5.5f:1.23f,Cone);
    if(Kind==Shotgun)Cone=FMath::Max(W.Spread*.71f,Cone);
    const bool Fresh=FMath::IsNearlyEqual(Cone,Shooter->FiringCone(),.00001f);
    // The server resolves simultaneous pellets together and applies
    // integer damage at each arrival step. A shell can span two steps.
    TMap<int,float> Arrivals;
    float Sum=0;
    int Body=0,Crit=0;
    if(!Wall)for(int I=0;I<W.Pellets;++I)
    {
        FNightContact Contact;
        const V Path=Noise.VRandCone(Axis,FMath::DegreesToRadians(Cone));
        // Independent closed form sampled at the range clock. A ray from
        // the muzzle all the way to the target would miss the drop.
        bool Landed=false;
        int Step=0;
        for(double Sec=0;Sec<Ball.Lifetime();Sec+=1./128.,++Step)
        {
            const double At=FMath::Min(Ball.Lifetime(),Sec+1./128.);
            if(FMath::Abs(Sec*Ball.Speed-Range)>Ball.Speed/128.+610)continue;
            const V P=Start+(Path*Ball.Speed-V(0,0,490.*Sec))*Sec;
            const V D=Start+(Path*Ball.Speed-V(0,0,490.*At))*At-P;
            Contact.Distance=D.Size();
            if(Target->Body->TraceBody(P,D.GetSafeNormal(),Contact))
            {
                Contact.Distance+=Ball.Speed*Sec;
                Landed=true;
                break;
            }
        }
        if(!Landed)continue;
        if(Contact.Critical)++Crit;else ++Body;
        const auto& M=Target->Body->Rig->Balance;
        const float Zone=Contact.Critical?M.Critical:M.Body;
        const float Beyond=float(Contact.Distance)/W.Falloff-1.f;
        const float T=FMath::Clamp(.5f*Beyond,0.f,1.f);
        const float Drop=Kind==Shotgun?.92f*T*T*(3.f-2.f*T):FMath::Clamp(Beyond*.36f,0.f,.68f);
        const float Loss=W.Damage*Zone*(1.f-Drop)*(Bot?.79f:1.f);
        Sum+=Loss;
        Arrivals.FindOrAdd(Step)+=Loss;
    }
    Shooter->Fire();
    const double Birth=World->GetTimeSeconds();
    const bool Launched=Server->InFlight()==W.Pellets && Target->Health==500 && Target->Shield==50;
    Server->AdvanceRounds(Birth+FMath::Max(0.,(Range-650.)/Ball.Speed));
    const bool Early=Target->Health!=500 || Target->Shield!=50;
    Server->AdvanceRounds(Birth+Ball.Lifetime()+.01);
    Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const int Used=W.Magazine-Shooter->Gear[Kind].Loaded;
    int Damage=0;
    for(const auto& Pair:Arrivals)Damage+=FMath::Max(1,FMath::RoundToInt(Pair.Value));
    const int Shield=50-Target->Shield, Health=500-Target->Health;
    const bool Precision=Case==TEXT("close") && Kind==Sniper;
    const bool Passed=Fresh && Launched && !Early && !Server->InFlight() && Used==1 && Health+Shield==Damage && Shield==FMath::Min(50,Damage) &&
        (!Precision || (High?Crit:Body)==1) && (!(Miss || Wall) || !Damage);
    CSV+=FString::Printf(TEXT("%s,%s,%s,%d,%d,%d,%d,%d,%d,%.5f,%d,%d,%d,%d,%s\n"),
        *Target->Skin,*Case,W.Class,int(High),Used,W.Pellets,Body,Crit,W.Pellets-Body-Crit,Sum,Damage,Shield,Health,int(Passed),*Source);
    if(!Passed)UE_LOG(LogTemp,Error,TEXT("Range %s vs %s %s %s high %d expected %d got %d + %d"),
        *Source,*Target->Skin,*Case,W.Class,int(High),Damage,Shield,Health);
    Shooter->Destroy();
    return Passed;
}
}

bool NightChecks::FireTest(UWorld* World,const TArray<FString>& Keys,const FString& Label)
{
    using namespace Range;
    auto* Server=World->GetAuthGameMode<ANightMode>();
    if(!Server || !Server->Match || !UWardrobe::IsKey(Label) || Keys.IsEmpty())return false;
    Server->Match->Phase=ENightPhase::Battle;
    if(FParse::Param(FCommandLine::Get(),TEXT("NightObstacles")))return Obstacles(World,Keys,Label);
    FString CSV=TEXT("skin,test,gun,high,spent,pellets,body,critical,miss,expected_float,expected,shield,health,passed,shooter\n");
    TArray<FString> Shooters={TEXT("sol")};
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCross")))Shooters=Keys;
    auto* Fixture=World->SpawnActor<AActor>();
    auto* Screen=NewObject<UBoxComponent>(Fixture);
    Fixture->SetRootComponent(Screen);
    Screen->InitBoxExtent(V(5,450,560));
    Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Screen->SetCollisionResponseToAllChannels(ECR_Ignore);
    Screen->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Screen->RegisterComponent();
    Screen->SetWorldLocation(Mark-RangeAxis*312.);
    bool Valid=Moving(World,Screen);
    for(auto& Key:Keys)
    {
        auto* Target=Make(World,Key,Mark,true,false);
        if(!Target)return false;
        for(int H:{0,1})
        {
            Target->Body->Pose(H?FName("walk"):FName("run"),H?.355f:.73f);
            V Focus;
            if(!Seat(Target,H!=0,Focus))
            {
                UE_LOG(LogTemp,Error,TEXT("Missing exposed target %s zone %d"),*Key,H);
                Valid=false;
                continue;
            }
            // Test the rendered muzzle and the sight together. A tall
            // octopus and a crouching dog can share a reticle direction
            // while firing from different heights and lateral offsets.
            for(const auto& Shooter:Shooters)
            {
                for(int I=0;I<5;++I)
                    Valid&=Test(World,Target,I,Focus,H!=0,TEXT("close"),CSV,Screen,Shooter);
                Valid&=Test(World,Target,Pistol,Focus,H!=0,TEXT("bot"),CSV,Screen,Shooter);
                Valid&=Test(World,Target,Sniper,Focus,H!=0,TEXT("blocked"),CSV,Screen,Shooter);
                Valid&=Test(World,Target,Sniper,Focus,H!=0,TEXT("near_wall"),CSV,Screen,Shooter);
                Valid&=Test(World,Target,Sniper,Focus,H!=0,TEXT("miss"),CSV,Screen,Shooter);
                Valid&=Test(World,Target,Sniper,Focus,H!=0,TEXT("far"),CSV,Screen,Shooter);
            }
        }
        Target->Health=100;
        Target->Shield=50;
        Target->Hurt(7.f,nullptr,-1);
        const int Health=100-Target->Health,Shield=50-Target->Shield;
        const bool Passed=Health==7 && Shield==0;
        CSV+=FString::Printf(TEXT("%s,storm,None,0,0,0,0,0,0,7,7,%d,%d,%d,\n"),*Key,Shield,Health,int(Passed));
        Valid&=Passed;
        Server->Fighters.Reset();
        Target->Destroy();
    }
    Fixture->Destroy();
    const bool Recorded=FFileHelper::SaveStringToFile(CSV,*(FPaths::ProjectSavedDir()/(Label+TEXT(".csv"))),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("Range checks %s"),Valid && Recorded?TEXT("passed"):TEXT("failed"));
    return Valid && Recorded;
}
#endif
