#include "NightExcursionCheck.h"
#if !UE_BUILD_SHIPPING
#include "NightEvents.h"
#include "NightMountainLines.h"
#include "NightDestinations.h"
#include "NightAtlas.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "NightIsland.h"
#include "NightChest.h"
#include "NightBuggy.h"
#include "NightMode.h"
#include "NightBook.h"
#include "NightUse.h"
#include "InputKeyEventArgs.h"
#include "NightRules.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"

namespace NightExcursionCheck
{
using V=FVector;
using K=ENightEvent;
struct FFieldTrip
{
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<ANightBuggy> Motor;
    TArray<ANightEvent*> All;
    TArray<ANightEvent*> Cables;
    int Failures=0;
    double Anchor=0;
    ANightEvent* Find(K Kind,int Number=INDEX_NONE)
    {
        for(auto* It:All)if(It->Kind==Kind && (Number==INDEX_NONE || It->Number==Number))return It;
        return nullptr;
    }
    int Count(K Kind)const
    {
        int N=0;
        for(auto* It:All)N+=It->Kind==Kind;
        return N;
    }
    void Check(bool OK,const FString& Step)
    {
        if(!OK)++Failures;
        UE_LOG(LogTemp,Display,TEXT("Excursion %s %s"),OK?TEXT("pass"):TEXT("FAIL"),*Step);
    }
    void TriggerCheck()
    {
        using namespace NightRules;
        int Pass=0;
        for(double Gravity:{730.,980.,1283.8,1620.,1283.8*NightRules::JumpPull})
        {
            auto Drop=[&](double Height,FVector Surface,double Along=0.,double Credit=0.)
            {
                return LandingLoss(FVector(Along,0.,-FMath::Sqrt(2.*Height*Gravity)),Surface,Gravity,Credit);
            };
            const FVector Slope(.6,0.,.8);
            Check(Drop(799.,V::UpVector)==0.f && Drop(800.,V::UpVector)==0.f && Drop(801.,V::UpVector)>0.f &&
                FMath::IsNearlyEqual(Drop(1200.,V::UpVector),25.f,.01f) &&
                FMath::IsNearlyEqual(Drop(1800.,V::UpVector),50.f,.01f) &&
                FMath::IsNearlyEqual(Drop(4000.,V::UpVector),100.f,.01f) &&
                Drop(1700.,V::UpVector,0.,980.)==0.f,TEXT("fall height and launch allowance"));
            Check(Drop(1200.,Slope,690.)<Drop(1200.,Slope) && Drop(1200.,Slope)>0 &&
                Drop(1200.,Slope,-690.)<Drop(1200.,V::UpVector),TEXT("slope and glancing impact"));
        }
        for(int GunId=0;GunId<Ammo;++GunId)for(int VId=0;VId<Variants;++VId)
        for(int Rate:{24,30,48,60,90,144})
        {
            const float Kick=Gun(GunId,VId).Kick;
            FNightRecoil Test;
            Test.Impulse(GunId,VId,Kick,0.f);
            FVector2D Cursor(0.,0.);
            double Peak=0.;
            for(int I=0;I<Rate*2;++I)
            {
                Cursor+=Test.Advance(1./Rate,FVector2D::ZeroVector);
                Peak=FMath::Max(Peak,Cursor.Y);
            }
            if(Peak>.465*Kick && Peak<.515*Kick && Cursor.IsNearlyZero(.00001))++Pass;
        }
        Check(Pass==90,FString::Printf(TEXT("recoil peak, full return %d/90 at 24 to 144 Hz"),Pass));
        FNightRecoil Manual;
        Manual.Impulse(Rifle,0,1.f,0.f);
        const FVector2D Aim=Manual.Advance(.06,FVector2D::ZeroVector);
        const auto Hold=Manual.Advance(.06,-Aim);
        Check((Aim+Hold).IsNearlyZero(.00001) && Manual.Offset.IsNearlyZero(.00001),TEXT("manual recoil control stops automatic return"));
        FNightBloom B;
        for(int Shot=0;Shot<9;++Shot)B.Spent(SMG,2,.07f*Shot);
        Check(B.Current(SMG,2,.57f)>.92f && B.Current(SMG,1,.57f)==0 && B.Current(SMG,2,1.f)==0,
            TEXT("burst spread recovery and model reset"));
    }
    void Scan(UWorld* World)
    {
        for(TActorIterator<ANightEvent> It(World);It;++It)
        {
            All.Add(*It);
            if(It->Kind==K::Cable)Cables.Add(*It);
        }
        UE_LOG(LogTemp,Display,TEXT("Excursion census coaches %d stops %d cables %d caravan %d drops %d garages %d caves %d pads %d crossings %d glass %d doors %d barrels %d"),
            Count(K::Coach),Count(K::Station),Count(K::Cable),Count(K::Caravan),Count(K::Airdrop),Count(K::Garage),Count(K::Cavern),Count(K::Pad),Count(K::Bridge),Count(K::Window),Count(K::Door),Count(K::Barrel));
    }
    void Lens(ANightPilot& Pilot,V Eye,V Focus,double Aperture=61.)
    {
        if(!FApp::CanEverRender())return;
        if(!Camera.IsValid())Camera=Pilot.GetWorld()->SpawnActor<ACameraActor>();
        auto* View=Camera->GetCameraComponent();
        View->bConstrainAspectRatio=false;
        View->FieldOfView=Aperture;
        auto& FX=View->PostProcessSettings;
        FX.bOverride_AutoExposureBias=FX.bOverride_MotionBlurAmount=FX.bOverride_BloomIntensity=true;
        FX.AutoExposureBias=-.65f;
        FX.MotionBlurAmount=0;
        FX.BloomIntensity=.30f;
        Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
        Pilot.SetViewTarget(Camera.Get());
    }
};
// Sample the usable floor around each terminal, including uphill approaches,
// the edge of the boarding prompt and diagonal approaches behind a mast.
static bool CheckBoarding(FFieldTrip& QA,ANightFighter& Hero,int Frame)
{
    static int Offered,Missed;
    if(!Frame)Offered=Missed=0;
    const bool Down=Frame%2!=0;
    const int Id=Frame/2;
    auto* Line=QA.Find(K::Cable,Id);
    if(!Line){FPlatformMisc::RequestExitWithStatus(false,41);return false;}
    const V Anchor=Down?Line->End:Line->Origin;
    if(Id>=NightLines::Stations)
    {
        // Check every possible chest, including the ones that did not roll
        // this match. A stocked socket at Firewatch used to intercept E.
        // Anchor is the boarding point at the outer end of the upper deck.
        // Check its own clearance independently of the shore-based placement.
        const double Radius=Down?500.:600.;
        for(TActorIterator<ANightIsland> Island(Hero.GetWorld());Island;++Island)
            for(const auto& Bed:Island->Architecture.Rooms)
                if(Bed.Wing==TEXT("TrailSupply") && V::DistSquared2D(Anchor,Bed.Foot)<=FMath::Square(Radius))
                {
                    ++Missed;
                    UE_LOG(LogTemp,Error,TEXT("Trail supply in boarding area %d descending %d"),Id,int(Down));
                }
    }
    const auto* Capsule=Hero.GetCapsuleComponent();
    auto* Walk=Hero.GetCharacterMovement();
    auto* World=Hero.GetWorld();
    const auto Shape=Capsule->GetCollisionShape();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BoardFloor),false,&Hero);
    int Starts=0;
    for(double Radius:{55.,90.,120.,145.,162.,185.,207.,224.,239.,255.,266.,272.})
    for(int Slot=0;Slot<48;Slot++)
    {
        const V XY=Anchor+FRotator(0.,Slot*7.5,0.).Vector()*Radius;
        FHitResult Floor;
        if(!World->SweepSingleByChannel(Floor,XY+V(0,0,320),XY-V(0,0,170),FQuat::Identity,ECC_Pawn,Shape,Params) ||
           !Floor.IsValidBlockingHit() || !Walk->IsWalkable(Floor))continue;
        const V Start=Floor.Location+V(0,0,2);
        Hero.SetActorLocation(Start,false,nullptr,ETeleportType::TeleportPhysics);
        if(!Line->Allows(Hero))continue;
        ++Offered;++Starts;
        Hero.StartCable(*Line,Down);
        if(Hero.Zipline())Hero.SlideCable(0.f);
        if(Hero.Cable!=Line)
        {
            ++Missed;
            const V Offset=Start-Anchor;
            UE_LOG(LogTemp,Warning,TEXT("Board missed %d descending %d offset %.0f %.0f %.0f"),Id,int(Down),Offset.X,Offset.Y,Offset.Z);
        }
        if(Hero.Zipline())Hero.EndCable();
    }
    if(!Starts)++Missed;
    UE_LOG(LogTemp,Display,TEXT("Board check %d descending %d offers %d"),Id,int(Down),Starts);
    if(Frame+1<NightLines::Total*2)return false;
    UE_LOG(LogTemp,Display,TEXT("Board result %d offers, %d failed"),Offered,Missed);
    if(Missed || !Offered){FPlatformMisc::RequestExitWithStatus(false,41);return false;}
    return true;
}
// Exercise the actual E binding, falling movement and jump on the long
// Lookout line, then test both velocity signs on every physical span.
struct FCatchCheck
{
    enum class EStep : uint8 {Drop,Wait,Release,Rejoin,Ride,Approach,Finish};
    EStep Step=EStep::Drop;
    int Sample=0;
    float Start=0.f,JumpTime=0.f;
    double Z=0.,Peak=0.;
    int InitialHP=0;
    bool Run(FFieldTrip& QA,ANightPilot& Pilot,ANightFighter& Hero)
    {
        auto* Move=Hero.GetCharacterMovement();
        const V Half(0,0,Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        const V P=Hero.GetActorLocation();
        const double Time=Hero.Now();
        auto Fail=[&](const TCHAR* What)
        {
            UE_LOG(LogTemp,Error,TEXT("Cable grip failed %s state %d sample %d at %.2f %.2f %.2f"),What,int(Step),Sample,P.X,P.Y,P.Z);
            FPlatformMisc::RequestExitWithStatus(false,41);
            return false;
        };
        auto Key=[&](FKey K,bool Down)
        {
            FInputKeyEventArgs Input{};
            Input.Key=K;Input.Event=Down?IE_Pressed:IE_Released;Input.AmountDepressed=Down?1.f:0.f;
            Pilot.InputKey(Input);
        };
        auto Fall=[&](V At,V Velocity)
        {
            Hero.SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
            Move->SetMovementMode(MOVE_Falling);
            Hero.SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
            Move->Velocity=Velocity;
        };
        const int Lookout=NightLines::Stations+8;
        auto* Line=QA.Find(K::Cable,Lookout);
        if(!Line || !Hero.Standing())return Fail(TEXT("initial rider"));
        const V Axis=(Line->End-Line->Origin).GetSafeNormal2D();
        const double Span=V::Dist2D(Line->Origin,Line->End);
        const double Along=((P-Line->Origin)|Axis)/Span;
        auto View=[&](double Pitch)
        {
            auto R=Axis.Rotation();
            R.Yaw+=169.;R.Pitch=Pitch;
            Pilot.SetControlRotation(R);
        };
        if(Step==EStep::Drop)
        {
            InitialHP=Hero.Health;
            Start=float(Time);
            // Falling nearly at terminal velocity with no horizontal input.
            Fall(Line->CablePoint(.64)+Half+V(0,0,1730),V(0,0,-3660));
            View(-61.);
            Key(EKeys::E,true);
            if(!Hero.WantsCable)return Fail(TEXT("held E"));
            Step=EStep::Wait;
            return false;
        }
        if(Time-Start>16.)return Fail(TEXT("timeout"));
        if(Step==EStep::Wait)
        {
            if(!Hero.Zipline())return Time-Start>1.?Fail(TEXT("missed fall")):false;
            if(Hero.Cable!=Line || !Hero.FromHigh || FMath::Abs(Along-.64)>.06)return Fail(TEXT("wrong first catch"));
            Key(EKeys::E,false);
            if(Hero.WantsCable)return Fail(TEXT("key up"));
            UE_LOG(LogTemp,Display,TEXT("Cable grip first contact %.4f downhill"),Along);
            Step=EStep::Release;
        }
        if(Step==EStep::Release)
        {
            View(-17.);
            if(Along>.48)return false;
            Z=Peak=P.Z;
            JumpTime=float(Time);
            Key(EKeys::SpaceBar,true);
            Key(EKeys::SpaceBar,false);
            if(!Hero.CableJump || Hero.Zipline())return Fail(TEXT("jump off"));
            Step=EStep::Rejoin;
            return false;
        }
        if(Step==EStep::Rejoin)
        {
            View(-31.);
            Peak=FMath::Max(Peak,P.Z);
            if(!Hero.WantsCable && Time-JumpTime>.30)Key(EKeys::E,true);
            if(!Hero.Zipline())return Time-JumpTime>2.5?Fail(TEXT("missed rejoin")):false;
            if(Along>.47 || Along<.16 || !Hero.FromHigh || Hero.Cable!=Line || Hero.CableJump || Peak-Z<115.)return Fail(TEXT("second catch"));
            UE_LOG(LogTemp,Display,TEXT("Cable grip rejoined %.4f after %.1f cm lift"),Along,Peak-Z);
            Step=EStep::Ride;
        }
        if(Step==EStep::Ride)
        {
            View(-15.);
            if(Hero.Zipline())return false;
            if(!Move->IsMovingOnGround())return false;
            if(Hero.Health!=InitialHP || Hero.CableJump || V::Dist2D(P,Line->Origin)>300.)return Fail(TEXT("touchdown"));
            // Keep E down through the landing. Run back into reach of
            // the trolley without sending another interact or jumping.
            Step=EStep::Approach;
            Start=float(Time);
            UE_LOG(LogTemp,Display,TEXT("Cable grip two catches, launch, landing HP %d"),Hero.Health);
            return false;
        }
        if(Step==EStep::Approach)
        {
            if(Hero.Zipline())
            {
                if(Hero.Cable!=Line || Hero.FromHigh)return Fail(TEXT("ground direction"));
                Key(EKeys::E,false);
                Hero.EndCable();
                Step=EStep::Finish;
                UE_LOG(LogTemp,Display,TEXT("Cable grip reboarded on foot, E held"));
            }
            else
            {
                if(Time-Start>2.0)return Fail(TEXT("ran past"));
                if(Time-Start>.35)Hero.AddMovementInput(Axis,1.f,true);
            }
            return false;
        }
        if(Time-Start<.70)return false;
        // Alternate the line on every test, so that no forced cooldown expires
        // between pairs. Projected velocity rather than camera determines travel.
        for(int I=0;I<12;++I)
        {
            const int Id=Sample%NightLines::Total,Test=Sample/NightLines::Total;
            const bool Down=Test%2!=0;
            const double T=.20+.30*(Test/2);
            auto* Wire=QA.Find(K::Cable,Id);
            const V At=Wire->CablePoint(T)+Half;
            const V Forward=(Wire->End-Wire->Origin).GetSafeNormal();
            const V Vel=Forward*(Down?-865.:865.);
            Fall(At,Vel);
            Hero.WantsCable=false;
            if(Hero.CatchCable(At-Vel*.02))return Fail(TEXT("released"));
            Hero.WantsCable=true;
            if(!Hero.CatchCable(At-Vel*.02) || Hero.Cable!=Wire || Hero.FromHigh!=Down)return Fail(TEXT("velocity"));
            Hero.SlideCable(0.f);
            if(!Hero.Zipline() || V::Dist(At,Hero.GetActorLocation())>35.)return Fail(TEXT("along span"));
            Hero.EndCable();
            if(++Sample==6*NightLines::Total)
            {
                Hero.WantsCable=false;
                UE_LOG(LogTemp,Display,TEXT("Cable grip passed %d direction and release checks"),Sample);
                return true;
            }
        }
        return false;
    }
};
// -NightExercise=sights -NightExcursion -NightCliffRide. Start each leg on
// foot, use the actual interaction selection and let movement carry the
// rider. A bare capsule sweep cannot catch an inaccessible E prompt.
struct FAscentCheck
{
    enum class EStep : uint8 { Place, Board, Ride, Land, Rest, Shore, Drop };
    EStep Step=EStep::Place;
    int Leg=0,Health=0,Shield=0;
    int Shot=INDEX_NONE;
    float HoldUntil=0.f;
    float Since=0.f;
    double ReleaseZ=0.,MinCarry=DBL_MAX,MaxCarry=0.;
    bool Rail=false,Airborne=false,MastApproach=false;
    bool Run(FFieldTrip& QA,ANightPilot& Pilot,ANightFighter& Hero)
    {
        if(Shot!=INDEX_NONE && Leg!=Shot)return Hero.Now()>HoldUntil;
        const bool Jump=Leg==(Rail?NightLines::Stations:NightLines::Count)*2;
        // Jump above the middle of the long east-west gully crossing.
        const int Id=Jump?NightLines::Stations+8:(Rail?0:NightLines::Stations)+Leg/2;
        const bool Down=Jump || Leg%2;
        ANightEvent* Line=QA.Find(K::Cable,Id);
        const float Now=Hero.Now();
        const V P=Hero.GetActorLocation();
        auto* Walk=Hero.GetCharacterMovement();
        auto Fail=[&](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("Ascent failed at %d descending %d stage %d (%s), %.0f %.0f %.0f, HP %d"),
                   Id,int(Down),int(Step),Why,P.X,P.Y,P.Z,Hero.Health);
            FPlatformMisc::RequestExitWithStatus(false,41);
            return false;
        };
        if(!Line || !Hero.Standing())return Fail(TEXT("line or rider missing"));
        const V A=Down?Line->End:Line->Origin,B=Down?Line->Origin:Line->End;
        auto To=[&](EStep Next){Step=Next;Since=Now;};
        auto Tap=[&](const FKey& Key)
        {
            FInputKeyEventArgs Args{};
            Args.Key=Key;Args.Event=IE_Pressed;Args.AmountDepressed=1.f;
            Pilot.InputKey(Args);
            Args.Event=IE_Released;Args.AmountDepressed=0.f;
            Pilot.InputKey(Args);
        };
        auto Place=[&](V At)
        {
            Hero.SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
            Walk->StopMovementImmediately();
            Walk->SetMovementMode(MOVE_Falling);
            Hero.SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
        };
        if(Step==EStep::Place)
        {
            // A player may press E from the far side of the post. The
            // deck is 163 cm wide on this side and the mast is at 93 cm.
            V Start=A;
            if(MastApproach)
            {
                Start+=Line->GetActorRightVector()*(Down?157.:180.);
                if(!Down)Start=ANightIsland::At(Start.X,Start.Y);
            }
            Place(Start+V(0,0,118));
            Pilot.SetControlRotation(FRotator(-5.,(B-A).Rotation().Yaw,0.));
            To(EStep::Board);
            return false;
        }
        if(Shot!=INDEX_NONE)
        {
            // Record one actual crossing with a view of takeoff and landing.
            const float T=FVector::Dist2D(A,P)/FVector::Dist2D(A,B);
            const float Approach=FMath::SmoothStep(.52f,1.f,T);
            float Pitch=Down?-18.f:FMath::Clamp(float((B-A).Rotation().Pitch)*.78f,2.f,46.f);
            const double StartYaw=(B-A).Rotation().Yaw;
            const float Turn=Jump?FMath::SmoothStep(.15f,.75f,T):FMath::SmoothStep(.02f,.88f,T);
            const float Offset=Jump?FMath::Lerp(-15.f,7.f,Turn):FMath::Lerp(-12.f,4.f,Turn);
            if(Jump)Pitch=-21.f-32.f*FMath::SmoothStep(.23f,.66f,T);
            const float Exit=Jump?FMath::SmoothStep(.695f,.87f,T):Approach;
            Pilot.SetControlRotation(FRotator(FMath::Lerp(Pitch,-10.f,Exit),StartYaw+Offset,0.));
            HoldUntil=Now+.85f;
        }
        const float Elapsed=Now-Since;
        if(Elapsed>14.f)return Fail(TEXT("timeout"));
        if(Step==EStep::Board)
        {
            if(!Walk->IsMovingOnGround() || Elapsed<(Shot!=INDEX_NONE?1.8f:.34f))return false;
            const FNightUse Use(Hero);
            if(Use.Action!=Line)
            {
                FHitResult Obstruction;
                FCollisionQueryParams Check(SCENE_QUERY_STAT(BoardAccess),false,&Hero);
                Check.AddIgnoredActor(Line);
                Hero.GetWorld()->LineTraceSingleByChannel(Obstruction,P,A+V(0,0,90),ECC_Visibility,Check);
                UE_LOG(LogTemp,Error,TEXT("Ascent access line %d allows=%d delta=%s floor=%s blocker=%s/%s action=%s chest=%d item=%d patient=%d van=%d"),
                       Id,int(Line->Allows(Hero)),*(P-A).ToCompactString(),*GetNameSafe(Walk->CurrentFloor.HitResult.GetActor()),
                       *GetNameSafe(Obstruction.GetActor()),*GetNameSafe(Obstruction.GetComponent()),*GetNameSafe(Use.Action),
                       int(Use.Chest!=nullptr),int(Use.Item!=nullptr),int(Use.Patient!=nullptr),int(Use.Van!=nullptr));
                return Fail(TEXT("no ride prompt"));
            }
            Health=Hero.Health;Shield=Hero.Shield;
            Tap(EKeys::E);
            if(Hero.Cable!=Line || Hero.FromHigh!=Down)return Fail(TEXT("boarding"));
            To(EStep::Ride);
            return false;
        }
        if(Step==EStep::Ride)
        {
            if(MastApproach)
                for(const auto* Ignored:Hero.GetCapsuleComponent()->GetMoveIgnoreComponents())
                    if(Ignored && Ignored->ComponentHasTag(NightLines::MastTag))return Fail(TEXT("post collision not restored"));
            if(Jump && FVector::Dist2D(A,P)>=FVector::Dist2D(A,B)*.32)
            {
                ReleaseZ=P.Z;
                Tap(EKeys::SpaceBar);
                if(Hero.Zipline() || !Hero.CableJump || !Hero.Armed())return Fail(TEXT("jump"));
                To(EStep::Land);
            }
            else if(!Hero.Zipline())
            {
                if(Jump || V::Dist2D(P,B)>50. || !Hero.CableJump)return Fail(TEXT("short ride"));
                Airborne=false;
                To(EStep::Land);
            }
            return false;
        }
        if(Step==EStep::Rest)
        {
            if(Elapsed<.4f)return false;
            if(!Walk->IsMovingOnGround() || FNightUse(Hero).Action!=Line)return Fail(TEXT("return trip at rest"));
            if(!Down && !Rail){To(EStep::Shore);return false;}
            ++Leg;
            To(EStep::Place);
            return false;
        }
        if(Step==EStep::Shore)
        {
            const V Forward=(B-A).GetSafeNormal2D();
            const double Out=(P-B)|Forward;
            const double Run=NightLines::Routes[Id-NightLines::Stations].Deck;
            if(Out<Run+85.)
            {
                if(Elapsed>4.)return Fail(TEXT("obstructed walkway"));
                Hero.AddMovementInput(Forward,1.f,true);
                return false;
            }
            if(!Walk->IsMovingOnGround() && Elapsed<2.8f)return false;
            const V Bed=ANightIsland::At(P.X,P.Y);
            if(!Walk->IsMovingOnGround() || FMath::Abs(Walk->GetActorFeetLocation().Z-Bed.Z)>32.
               || Health!=Hero.Health)return Fail(TEXT("no solid ground behind landing"));
            ++Leg;
            To(EStep::Place);
            return false;
        }
        if(!Walk->IsMovingOnGround())
        {
            if(!Hero.CableJump && Step==EStep::Land)return Fail(TEXT("fall credit lost in air"));
            if(!Jump && Hero.CableJump && Walk->Velocity.Z>0. && (Walk->Velocity|(B-A).GetSafeNormal2D())>375.)
                Airborne=true;
            return false;
        }
        if(Hero.CableJump)return Fail(TEXT("fall credit survived touchdown"));
        if(Step==EStep::Drop)
        {
            if(Hero.Health>=Health || Hero.Shield!=Shield)return Fail(TEXT("ordinary fall"));
            UE_LOG(LogTemp,Display,TEXT("Ascent passed %d rides and all shelf exits, dismount safe, next fall cost %d HP, carry %.0f..%.0f cm"),Leg,Health-Hero.Health,MinCarry,MaxCarry);
            return true;
        }
        if(Hero.Health!=Health || Hero.Shield!=Shield)return Fail(TEXT("landing damage"));
        if(Jump)
        {
            UE_LOG(LogTemp,Display,TEXT("Ascent jump %.1f m, HP %d to %d"),(ReleaseZ-P.Z)*.01,Health,Hero.Health);
            if(ReleaseZ-P.Z<1500.)return Fail(TEXT("short drop"));
            if(Shot!=INDEX_NONE){++Leg;return false;}
            // Repeat on the same ground. The gully floor straddles two
            // triangles, one close to the walkable slope limit. An 18 m
            // drop still clears the 8 m damage threshold on either side.
            Place(P+V(0,0,1800));
            To(EStep::Drop);
            return false;
        }
        const double Carry=(P-B)|(B-A).GetSafeNormal2D();
        MinCarry=FMath::Min(MinCarry,Carry);MaxCarry=FMath::Max(MaxCarry,Carry);
        UE_LOG(LogTemp,Display,TEXT("Ascent arrival %d descending %d air %d carry %.0f cm height %.0f cm"),Id,int(Down),int(Airborne),Carry,Walk->GetActorFeetLocation().Z-B.Z);
        if(!Airborne || Carry<100. || Carry>300.)return Fail(TEXT("end launch"));
        if(FNightUse(Hero).Action!=Line)return Fail(TEXT("return trip"));
        To(EStep::Rest);
        return false;
    }
};
bool Visit(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture)
{
    static FFieldTrip QA;
    auto* World=Pilot.GetWorld();
    auto* Mode=World->GetAuthGameMode<ANightMode>();
    if(Frame==0)
    {
        QA=FFieldTrip{};
        QA.Scan(World);
        QA.TriggerCheck();
        QA.Check(QA.Count(K::Coach)==4 && QA.Count(K::Station)==NightLines::Stations &&
                 QA.Count(K::Cable)==NightLines::Total,TEXT("four coaches, rail and mountain lines"));
        QA.Check(QA.Count(K::Garage)==8 && QA.Count(K::Cavern)==8 && QA.Count(K::Bridge)==8,TEXT("all eight regional workshop, grotto and crossing sites"));
        QA.Check(QA.Count(K::Caravan)==1 && QA.Count(K::Airdrop)>=5,TEXT("scheduled prizes"));
        for(auto* It:QA.All)if(It->Kind==K::Airdrop && It->VisibleOnChart())QA.Check(false,TEXT("future drop visible"));
        for(auto Group:{K::Coach,K::Station,K::Cable,K::Caravan,K::Airdrop,K::Garage,K::Cavern,K::Pad,K::Bridge,K::Barrel,K::Door,K::Window})
            if(!QA.Find(Group)){FPlatformMisc::RequestExitWithStatus(false,41);return false;}
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightGripCheck")))
    {
        static FCatchCheck Grip;
        if(!Frame){Grip=FCatchCheck{};Mode->Match->Tempo=.03f;}
        const bool Done=Grip.Run(QA,Pilot,Hero);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightGripMovie")) && Grip.Step!=FCatchCheck::EStep::Finish)
            Capture(*FString::Printf(TEXT("f%04d"),Frame));
        return Done;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("NightBoardChecks")))return CheckBoarding(QA,Hero,Frame);
    if(FParse::Param(FCommandLine::Get(),TEXT("NightCliffRide")))
    {
        static FAscentCheck Ascent;
        if(!Frame)
        {
            Ascent=FAscentCheck{};
            Ascent.Rail=FParse::Param(FCommandLine::Get(),TEXT("NightStationRide"));
            Ascent.MastApproach=FParse::Param(FCommandLine::Get(),TEXT("NightMastApproach"));
            Mode->Match->Tempo=.03f;
            int Shot=0;
            if(FParse::Value(FCommandLine::Get(),TEXT("NightRideShot="),Shot) && Shot>=0 && Shot<=NightLines::Count*2)
                Ascent.Leg=Ascent.Shot=Shot;
        }
        const bool Done=Ascent.Run(QA,Pilot,Hero);
        if(!Done && Ascent.Shot!=INDEX_NONE && Frame>=20)Capture(*FString::Printf(TEXT("f%04d"),Frame-20));
        return Done;
    }
    auto Move=[&](V P)
    {
        Hero.EndCable();
        Hero.SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
        Hero.GetCharacterMovement()->StopMovementImmediately();
        Hero.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        Hero.SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
    };
    auto* Shop=QA.Find(K::Garage);
    auto* Door=QA.Find(K::Door,Shop->Number);
    auto* Train=QA.Find(K::Coach,1);
    auto* Line=QA.Find(K::Cable,0);
    if(!Line){FPlatformMisc::RequestExitWithStatus(false,41);return false;}
    auto* Pad=QA.Find(K::Pad);
    auto* Drop=QA.Find(K::Airdrop);
    if(Frame<49)
    {
        QA.Lens(Pilot,Shop->WorldPoint(V(-1196,973,392)),Shop->WorldPoint(V(0,0,187)),77.);
        if(!Frame)Move(Door->WorldPoint(V(-135,0,106)));
        if(Frame==8)QA.Check(FNightUse(Hero).Action==Door && Door->Use(Hero) && Door->Active,TEXT("E opens workshop"));
        if(Frame==26)
        {
            if(FApp::CanEverRender() && Train->Reward &&
                V::Dist(Train->Reward->GetActorLocation(),Pilot.GetViewTarget()->GetActorLocation())>30000.)
                QA.Check(Train->Reward->PrimaryActorTick.TickInterval>0.f,TEXT("distant train chest asleep"));
            Capture(TEXT("Garage"));
        }
        if(Frame==34)
        {
            Move(Door->WorldPoint(V(0,0,98)));
            QA.Check(!Door->Use(Hero) && Door->Active,TEXT("shutter interlock protects player"));
        }
        if(Frame==42)
        {
            auto* Glass=QA.Find(K::Window,Shop->Number);
            Glass->Strike(&Hero,22,Glass->Origin,V::RightVector);
            FHitResult Trace;
            const bool Metal=World->LineTraceSingleByChannel(Trace,Glass->WorldPoint(V(0,-84,94)),Glass->WorldPoint(V(0,84,94)),ECC_Visibility);
            QA.Check(Glass->Wrecked() && (!Metal || Trace.GetActor()!=Glass),TEXT("glass clears collision"));
            auto* Crossing=QA.Find(K::Bridge);
            Crossing->Strike(&Hero,200,Crossing->Origin,V::UpVector);
            QA.Check(!Crossing->Wrecked() && Crossing->HP==80,TEXT("bridge shares hit pool"));
            Crossing->Strike(&Hero,90,Crossing->Origin,V::UpVector);
            QA.Check(Crossing->Wrecked(),TEXT("bridge collapse"));
        }
    }
    if(Frame==49)
    {
        auto* Car=World->SpawnActor<ANightBuggy>(Shop->WorldPoint(V(15,0,9)),Shop->GetActorRotation());
        if(Car)
        {
            Car->HP=200;Car->SetLayout(2);
            Mode->Motors.Add(Car);QA.Motor=Car;
        }
        Move(Shop->WorldPoint(V(82,136,104)));
    }
    if(Frame==63)QA.Check(QA.Motor.IsValid() && QA.Motor->Board(Hero),TEXT("enter damaged runner"));
    if(Frame==105 && QA.Motor.IsValid())
    {
        auto* Car=QA.Motor.Get();
        QA.Check(Car->HP>240 && Car->HP<ANightBuggy::MaxHP && Shop->Active,FString::Printf(TEXT("service over time HP %d"),Car->HP));
        Car->LeaveRider(Hero,true);
    }
    if(Frame==112)
    {
        Move(Pad->Origin+V(0,0,125));
        QA.Anchor=Pad->Origin.Z;
    }
    if(Frame==120)
    {
        QA.Check(ANightEvent::Springboard(Hero)==Pad && !Pad->Use(Hero) && FNightUse(Hero).Action!=Pad,
            TEXT("pad is a jump surface, never an interact target"));
        Hero.Jump();
    }
    if(Frame==122)
    {
        Hero.StopJumping();
        QA.Check(Hero.GetVelocity().Z>1000. && Hero.SpringCredit>500. && !ANightEvent::Springboard(Hero),
            TEXT("springboard takeoff from jump"));
    }
    if(Frame==142)QA.Check(Hero.GetActorLocation().Z>QA.Anchor+570,TEXT("airborne without pose generation"));
    if(Frame==146)
    {
        Move(Line->Origin+V(0,0,96));
        QA.Check(Line->Use(Hero),TEXT("board cable"));
    }
    if(Frame>=146 && Frame<342)
    {
        const V P=Hero.GetActorLocation();
        QA.Lens(Pilot,P+Line->GetActorRightVector()*630.+V(81,0,129),P);
        if(Frame==184)Capture(TEXT("Zip"));
        if(Frame==328)QA.Check(!Hero.Zipline() && Hero.GetCharacterMovement()->IsMovingOnGround() && Line->Allows(Hero) && V::Dist2D(P,Line->End)>95.,FString::Printf(TEXT("cable reaches platform gap %.1f"),V::Dist(P,Line->End)));
        if(Frame==330)QA.Check(Line->Use(Hero) && Hero.FromHigh,TEXT("ride down"));
        if(Frame==335)
        {
            Pilot.SetControlRotation(FRotator(-7.,43.,0.));
            Pilot.AimOffset=FVector2D(68.,21.);
            Pilot.FieldControls(1.f/30.f);
            const FRotator Face=Pilot.GetControlRotation();
            QA.Check(Hero.Zipline() && Pilot.AimOffset.IsNearlyZero() &&
                FMath::Abs(Face.Yaw-43.)>1. && FMath::Abs(Face.Pitch+7.)>.2,TEXT("free horizontal and vertical look on cable"));
        }
        if(Frame==340)
        {
            FInputKeyEventArgs Key{};
            Key.Key=EKeys::SpaceBar;Key.Event=IE_Pressed;Key.AmountDepressed=1.f;
            Pilot.InputKey(Key);
            Key.Event=IE_Released;Key.AmountDepressed=0.f;
            Pilot.InputKey(Key);
            QA.Check(!Hero.Zipline() && Hero.GetCharacterMovement()->IsFalling(),TEXT("jump key dismounts"));
        }
        if(Frame==341)
        {
            QA.Check(Hero.GetVelocity().Z>0. && (Hero.GetVelocity()|(Line->Origin-Line->End).GetSafeNormal2D())>500.,
                TEXT("dismount carries ride momentum"));
            QA.Check(Hero.CableJump && Hero.Armed(),TEXT("dismount starts a protected fall"));
            const int Before=Hero.Health,Armour=Hero.Shield;
            auto* Movement=Hero.GetCharacterMovement();
            const V Saved=Movement->Velocity;
            FHitResult Contact;
            Contact.Normal=Contact.ImpactNormal=V::UpVector;
            Contact.ImpactPoint=P-V(0,0,87);
            Movement->Velocity=V(0.,0.,-FMath::Sqrt(12000.*FMath::Abs(Movement->GetGravityZ())));
            Hero.Landed(Contact);
            QA.Check(!Hero.CableJump && Hero.Health==Before && Hero.Shield==Armour,
                TEXT("60 metre zipline jump protects just the first landing"));
            Movement->Velocity=Saved;
        }
    }
    if(Frame==343)Move(Train->WorldPoint(V(286,0,211)));
    if(Frame>=343 && Frame<755)
    {
        QA.Lens(Pilot,Train->WorldPoint(V(1351,1524,733)),Train->WorldPoint(V(-203,0,212)),78.);
        if(Frame==369 || Frame==554 || Frame==743)
        {
            const V Error=Train->GetActorTransform().InverseTransformPosition(Hero.GetActorLocation())-V(286,0,190);
            const double Drift=Error.Size();
            QA.Check(Drift<71. && Hero.GetCharacterMovement()->IsMovingOnGround(),
                FString::Printf(TEXT("riding train frame %d speed %.1f displacement %.2f"),Frame,Train->TravelSpeed,Drift));
            QA.Check(Train->Reward && V::Dist(Train->Reward->GetActorLocation(),Train->WorldPoint(V(-435,0,103)))<6.,
                TEXT("attached chest"));
            if(FApp::CanEverRender() && Train->Reward)
                QA.Check(Train->Reward->DrawingCase() && Train->Reward->PrimaryActorTick.TickInterval==0.f,
                    TEXT("train chest awake after changing camera"));
            Capture(*FString::Printf(TEXT("Ride%d"),Frame));
        }
    }
    if(Frame==755)
    {
        auto* Barrel=QA.Find(K::Barrel);
        Move(Barrel->WorldPoint(V(135,0,108)));
        Hero.Health=100;
        Barrel->Strike(&Hero,90,Barrel->Origin,V::UpVector);
        QA.Check(Barrel->Wrecked() && Hero.Health<100,FString::Printf(TEXT("local explosion HP %d armed %d practice %d"),Hero.Health,Hero.Armed(),Mode->Match->Practice));
        Mode->Match->BattleStart=Hero.Now()-Drop->Start-14;
    }
    if(Frame==760)QA.Check(Drop->VisibleOnChart() && !Drop->Reward && Drop->GetActorLocation().Z-Drop->Origin.Z>250.,TEXT("falling crate visible, no loot yet"));
    if(Frame==762)Mode->Match->BattleStart=Hero.Now()-Drop->Start-23.2;
    if(Frame==770)QA.Check(Drop->Reward && Drop->Reward->Closed() && Drop->Reward->IsLegendary(),TEXT("landed prize"));
    if(Frame==771 && Mode->Fighters.Num()>1)
    {
        auto* Target=Mode->Fighters[1].Get();
        const V Position=Train->WorldPoint(V(0,0,813));
        Move(Position);
        Target->Gliding=false;
        Target->SetActorLocation(Position+V(81,0,0),false,nullptr,ETeleportType::TeleportPhysics);
        Target->GetCharacterMovement()->StopMovementImmediately();
        const int Before=Target->Health;
        QA.Check(!Hero.ShoulderCheck(V(411.,0,0)) && !Hero.ShoulderCheck(V(-750.,0,0)),
            TEXT("no slide contact at low speed or while moving away"));
        QA.Check(Hero.ShoulderCheck(V(720.,0,0)) && Target->LastBump==Hero.Now() &&
            !Hero.ShoulderCheck(V(720.,0,0)) && Before==Target->Health,TEXT("slide delivers one non-damaging knockback"));
    }
    if(Frame==768)
    {
        auto* Movement=Hero.GetCharacterMovement();
        const int SavedShield=Hero.Shield;
        Hero.Health=100;Hero.SpringCredit=0.;
        FHitResult Contact;
        Contact.Normal=Contact.ImpactNormal=V::UpVector;
        Contact.ImpactPoint=Hero.GetActorLocation()-V(0,0,87);
        Movement->Velocity=V(0.,0.,-FMath::Sqrt(2400.*FMath::Abs(Movement->GetGravityZ())));
        Hero.Landed(Contact);
        QA.Check(Hero.Shield==SavedShield && Hero.Health==75,TEXT("12 metre fall costs 25 HP and bypasses shields"));
        Movement->Velocity=V::ZeroVector;
    }
    if(Frame==772 && FParse::Param(FCommandLine::Get(),TEXT("NightReclaim")))
    {
        int Targets=0;
        ANightFighter *Rival=nullptr,*Copy=nullptr;
        for(ANightFighter* F:Mode->Fighters)
        {
            if(!F || !F->Bot)continue;
            if(F->PursuedBy==Hero.User && F->Skin==TEXT("sumi")){Rival=F; ++Targets;}
            else if(F->Skin==TEXT("sumi"))Copy=F;
        }
        QA.Check(Targets==1 && Rival && Copy && Pilot.Book->Committed(),TEXT("one Sumi marked among identical bots"));
        if(Rival && Copy)
        {
            Pilot.RecoveredSkin.Reset();
            Mode->Death(Copy,&Hero,NightRules::Sniper);
            QA.Check(Pilot.RecoveredSkin.IsEmpty(),TEXT("the duplicate earns no rematch"));
            Mode->Death(Rival,&Hero,NightRules::Sniper);
            QA.Check(Pilot.RecoveredSkin==TEXT("sumi") && Hero.Takedowns>=2,TEXT("the marked opponent earns a rematch"));
            Mode->Death(&Hero,nullptr,NightRules::DeepWater);
            const auto* Model=Pilot.Book->Find(TEXT("sumi"));
            QA.Check(!Pilot.Book->Committed() && Pilot.Book->Rematch==TEXT("sumi") &&
                Pilot.Book->Assigned()==TEXT("sumi") && Pilot.Book->Selected==TEXT("sumi") &&
                Model && !Model->Kept() && Pilot.Book->Games==2,TEXT("second chance selected as a trial after settlement"));
        }
    }
    if(Frame<773)return false;
    UE_LOG(LogTemp,Display,TEXT("Excursion finished, failures %d"),QA.Failures);
    if(QA.Failures)FPlatformMisc::RequestExitWithStatus(false,42);
    return QA.Failures==0;
}

struct FCapturePoint
{
    FString Label;
    V Eye,Target;
    double Angle=66.;
    AActor* Follow=nullptr;
};
struct FIslandAlbum final : FFieldTrip
{
    TArray<FCapturePoint> View;
    int Frames=14,Initial=0,Limit=1000;
    void Add(const TCHAR* Name,int Index,int Shot,V Eye,V Target,double Angle=66.,AActor* Ride=nullptr)
    {
        View.Add(FCapturePoint{FString::Printf(TEXT("%s_%03d_%d"),Name,Index,Shot),Eye,Target,Angle,Ride});
    }
    void Plan(UWorld* World)
    {
        Scan(World);
        const TCHAR* Command=FCommandLine::Get();
        FParse::Value(Command,TEXT("NightDelay="),Frames);
        FParse::Value(Command,TEXT("NightFirst="),Initial);
        FParse::Value(Command,TEXT("NightViews="),Limit);
        Frames=FMath::Clamp(Frames,6,40);
        if(FParse::Param(Command,TEXT("NightPadStudy")))
        {
            int Index=0;
            for(auto* It:All)if(It->Kind==K::Pad)
            {
                Add(TEXT("Launch"),Index,0,V(337,-231,272),V(0,0,18),46.,It);
                Add(TEXT("Launch"),Index,1,V(-545,158,161),V(0,0,46),53.,It);
                UE_LOG(LogTemp,Display,TEXT("Pad %d at %s"),Index,*It->Origin.ToString());
                if(++Index==6)break;
            }
            return;
        }
        auto* Mode=World->GetAuthGameMode<ANightMode>();
        for(auto* It:All)
        {
            const int N=It->Number;
            switch(It->Kind)
            {
                case K::Coach:
                    Add(TEXT("Limited"),N,0,V(1820,-1570,691),V(0,0,240),62.,It);
                    if(N==3||N==1)Add(TEXT("Carriage"),N,1,V(771,0,254),V(-492,0,203),85.,It);
                    break;
                case K::Caravan:
                    Add(TEXT("Wagon"),N,0,V(685,-827,348),V(0,0,191),58.,It);
                    Add(TEXT("Wagon"),N,1,V(-725,472,206),V(-67,0,139),65.,It);
                    break;
                case K::Station:
                    Add(TEXT("Platform"),N,0,V(1231,2412,427),V(-238,0,10),69.,It);
                    break;
                case K::Cable:
                    Add(TEXT("Post"),N,0,V(-530,-417,208),V(0,72,173),59.,It);
                    break;
                default:break;
            }
        }
        // View an actual spawned example of each body. Match the gameplay
        // camera, even when approaching from the far side of the island.
        for(bool Edition:{false,true})for(int Seats:{1,2,4})
        {
            for(ANightBuggy* Car:Mode->Motors)
                if(IsValid(Car) && Car->Edition==Edition && Car->Seats()==Seats)
                {
                    const int Index=Seats+(Edition?10:0);
                    Add(TEXT("GarageLine"),Index,0,V(477,498,203),V(0,0,70),54.,Car);
                    Add(TEXT("GarageLine"),Index,1,V(-560,-521,267),V(0,0,72),51.,Car);
                    break;
                }
        }
        for(auto* It:All)
        {
            const int N=It->Number;
            switch(It->Kind)
            {
                case K::Garage:
                    Add(TEXT("Workshop"),N,0,V(-1540,-1085,391),V(0,0,205),65.,It);
                    Add(TEXT("Bay"),N,1,V(-812,88,161),V(438,45,137),84.,It);
                    break;
                case K::Cavern:
                    Add(TEXT("Grotto"),N,0,V(3012,-834,471),V(572,0,238),63.,It);
                    Add(TEXT("Vault"),N,1,V(-1080,27,196),V(31,101,167),81.,It);
                    if(FParse::Param(Command,TEXT("NightGrotto")))
                    {
                        Add(TEXT("Crown"),N,2,V(3964,1750,1256),V(580,0,476),61.,It);
                        Add(TEXT("Back"),N,3,V(-3561,-2178,596),V(-214,0,425),65.,It);
                    }
                    break;
                case K::Bridge:
                    Add(TEXT("Span"),N,0,V(-3674,1713,770),V(-1360,0,10),63.,It);
                    break;
                case K::Pad: if(N<2)Add(TEXT("Launch"),View.Num(),0,V(349,-246,266),V(0,0,20),51.,It);break;
                default:break;
            }
        }
        int District=0;
        for(const auto& Site:NightDestinations::Districts())
        {
            const auto Center=ANightIsland::At(Site.At.X,Site.At.Y,313);
            const double R=FMath::Clamp(Site.Flatten*1.48,3940.,11200.);
            Add(TEXT("District"),District++,0,Center+V(-R*.91,R*.73,R*.86),Center,69.);
        }
        TMap<int,int> Times;
        int Index=0;
        for(const auto& Site:NightReach::Lots())
        {
            ++Index;
            const int Biome=NightReach::Climate(FVector2D(Site.Origin)).Region();
            const int Key=Site.Kind*100+Biome;
            if(++Times.FindOrAdd(Key)>2 && Site.Kind<40)continue;
            const double R=FMath::Max(Site.Radius,530.f);
            const double Elev=FMath::Clamp(R*.34,181.,1670.);
            const V Target=Site.Origin+V(0,0,Elev);
            const int Shots=Site.Kind<40?1:Site.Kind<48?4:2;
            for(int K0=0;K0<Shots;++K0)
            {
                V Eye=Target;
                double Best=-1.e9;
                for(int Try=0;Try<7;++Try)
                {
                    const double A=Site.Yaw+K0*.51*PI+(Try&1?-1:1)*.19*Try;
                    const double D=R*(K0==2?1.94:1.59)+439.;
                    V C=Target+V(cos(A)*D,sin(A)*D,0);
                    C.Z=FMath::Max(ANightIsland::Height(C.X,C.Y)+(K0?241.:159.),
                                   Site.Origin.Z+(K0==2?D*.6:K0?Elev*1.4:196.));
                    FHitResult Hit;
                    World->LineTraceSingleByChannel(Hit,C,Target,ECC_Visibility);
                    const double Sight=Hit.bBlockingHit?Hit.Distance:D;
                    const double Grade=FMath::Min(D*.61,Sight)-Try*29.;
                    if(Grade>Best){Best=Grade;Eye=C;}
                    if(Sight>D*.52)break;
                }
                Add(Site.Kind>=50?TEXT("Ridge"):Site.Kind>=40?TEXT("Keep"):TEXT("House"),Index,K0,Eye,Target,K0==2?75.:66.);
            }
        }
        for(int N=0;N<8;++N)
        {
            int Seen=0;
            for(const auto& Bed:Mode->Match->Island->Architecture.Rooms)
            {
                if(Bed.Wayside || NightReach::Climate(FVector2D(Bed.Foot)).Region()!=N)continue;
                if(++Seen>9)break;
                const V Center=Bed.Foot+V(0,0,97);
                V Eye=Center+V(247,0,56);
                double Best=0.;
                for(int A=0;A<18;++A)
                {
                    const double Phi=A*PI/9.;
                    V Candidate=Center+V(422*cos(Phi),422*sin(Phi),64.);
                    FHitResult Hit;
                    const double D=World->LineTraceSingleByChannel(Hit,Center,Candidate,ECC_Visibility)?
                        FMath::Max(Hit.Distance-38.,0.):426.;
                    if(D>Best)
                    {
                        Best=D;
                        Eye=Center+(Candidate-Center).GetSafeNormal()*D;
                    }
                }
                if(Best>169.)Add(TEXT("Room"),N,Seen,Eye,Center,87.);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Album %d views, first %d limit %d"),View.Num(),Initial,Limit);
    }
};
bool Album(ANightPilot& Pilot,ANightFighter& Hero,int Frame,TFunctionRef<void(const TCHAR*)> Capture)
{
    static FIslandAlbum Film;
    if(Frame==0)
    {
        Film=FIslandAlbum{};
        Hero.SetActorHiddenInGame(true);
        Hero.SetActorEnableCollision(false);
        Hero.GetCharacterMovement()->DisableMovement();
        if(auto* Hud=Pilot.GetHUD())Hud->bShowHUD=false;
        Film.Plan(Pilot.GetWorld());
    }
    const int Index=Film.Initial+Frame/Film.Frames;
    const int Step=Frame%Film.Frames;
    if(!Film.View.IsValidIndex(Index) || Index-Film.Initial>=Film.Limit)
    {
        UE_LOG(LogTemp,Display,TEXT("Album complete. Captured %d"),Index-Film.Initial);
        return true;
    }
    const auto& Vantage=Film.View[Index];
    V From=Vantage.Eye,To=Vantage.Target;
    if(IsValid(Vantage.Follow))
    {
        const auto T=Vantage.Follow->GetActorTransform();
        From=T.TransformPosition(From);
        To=T.TransformPosition(To);
    }
    Hero.SetActorLocation(From,false,nullptr,ETeleportType::TeleportPhysics);
    Film.Lens(Pilot,From,To,Vantage.Angle);
    if(Step==Film.Frames-2)
    {
        const FString Name=FString::Printf(TEXT("%03d_%s"),Index,*Vantage.Label);
        UE_LOG(LogTemp,Display,TEXT("Album camera %s %.0f %.0f %.0f to %.0f %.0f %.0f"),*Name,From.X,From.Y,From.Z,To.X,To.Y,To.Z);
        Capture(*Name);
    }
    return false;
}
}
#endif
