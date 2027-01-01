#include "NightMode.h"
#include "NightAtlas.h"
#include "NightBuggy.h"
#include "NightCabin.h"
#include "NightChest.h"
#include "NightDestinations.h"
#include "NightFighter.h"
#include "NightPilot.h"
#include "NightRules.h"
#include "NightTraversal.h"
#include "Performer.h"
#include "Wardrobe.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

// A local practice session still uses the real game mode, loot and world.
// Neither entry point is an RPC. A listen host cannot move another player.
namespace
{
    // A straight run can point the driver into a cliff hidden by the loft.
    // Sample the rise over a buggy length through the normal landing zone.
    // Keep the usual line unless a shallow turn gives a gentler landing.
    FVector2D JumpHeading(const FNightPavilion& Loft)
    {
        auto Grade=[&](FVector2D Along)
        {
            auto Height=[&](double Range)
            {
                const auto P=Loft.Toe+Along*Range;
                return ANightIsland::Height(P.X,P.Y);
            };
            double Last=Height(3000.),Rise=0.;
            for(double Range=3200.;Range<=6200.;Range+=200.)
            {
                const double Next=Height(Range);
                Rise=FMath::Max(Rise,(Next-Last)/200.);
                Last=Next;
            }
            return Rise;
        };
        const FVector2D Straight=-Loft.Out;
        if(Grade(Straight)<=1.)return Straight;
        // At 16 degrees a centred entry still crosses the top within
        // the breakable span. Favour a clear side on either handed mill.
        const FVector2D Left=Straight.GetRotated(-16.),Right=Straight.GetRotated(16.);
        const double A=Grade(Left),B=Grade(Right);
        return FMath::Min(A,B)<.65?(A<B?Left:Right):Straight;
    }

    bool CanPractice(const ANightMode& Session,ANightPilot* Pilot)
    {
        const ANightState* State=Session.Match;
        return Pilot && State && State->Practice && State->Phase==ENightPhase::Battle &&
               Session.GetNetMode()==NM_Standalone && !Session.Online && Session.Pilots.Num()==1 &&
               Session.Pilots[0]==Pilot && Pilot->IsLocalController() && Pilot->ActiveRound &&
               State->Island && State->Island->Ready() && Session.Fighters.Num()==1 &&
               Session.Fighters[0] && Pilot->Fighter()==Session.Fighters[0];
    }
}


// The passengers on the standalone course are performers attached to
// the suspension. They use the real seated animation and cushion fit.
// They never join the roster, aim at a player or own a locker trial.
void ANightBuggy::FillPracticeRover(const FString& DriverSkin,int Target)
{
    const auto* State=GetWorld()->GetGameState<ANightState>();
    if(!State || !State->Practice || GetNetMode()!=NM_Standalone || Capacity!=4 ||
       !PracticeSkins.IsEmpty() || HasDriver() || Target==INDEX_NONE)return;
    PracticePanel=Target;
    for(const TCHAR* Id:{TEXT("sumi"),TEXT("dash"),TEXT("kiko"),TEXT("sol")})
    {
        if(DriverSkin!=Id)PracticeSkins.Emplace(Id);
        if(PracticeSkins.Num()==3)break;
    }
    if(FApp::CanEverRender())GetWorld()->GetSubsystem<UWardrobe>()->Prime(PracticeSkins);
}

void ANightBuggy::ShowPracticeCrew(float Dt,bool Show)
{
    if(Show && PracticeCrew.Num()<PracticeSkins.Num())
    {
        auto* Rack=GetWorld()->GetSubsystem<UWardrobe>();
        Rack->Prime(PracticeSkins);
        const int I=PracticeCrew.Num();
        const auto& Key=PracticeSkins[I];
        if(Rack->Loaded(Key))
        {
            auto* Model=NewObject<UPerformer>(this);
            Model->SetupAttachment(Paint);
            Model->SetRelativeLocation(NightCabin::Hip+NightCabin::Station(Capacity,I+1)-FVector(0,0,88.));
            Model->RegisterComponent();
            if(Model->Dress(Key))PracticeCrew.Add(Model);
            else Model->DestroyComponent();
        }
    }
    for(int I=0;I<PracticeCrew.Num();++I)
    {
        auto* Model=PracticeCrew[I].Get();
        if(Model->bHiddenInGame==Show)Model->SetHiddenInGame(!Show,true);
        if(!Show)continue;
        FNightDrive D;
        D.Crouching=D.Seated=true;
        D.Inboard=I%2?1:-1;
        D.Throttle=FMath::Clamp(FMath::Abs(Pace/Limit),0.f,1.f);
        Model->Drive(D,Dt);
    }
}

void ANightBuggy::PracticeImpact(double Speed,int Damage,int Remaining)
{
    if(auto* Pilot=Cast<ANightPilot>(Driver->GetController()))
    {
        const FString Result=Remaining>0?FString::Printf(TEXT("%d HP left"),Remaining):FString(TEXT("Wall down"));
        Pilot->Toast(FString::Printf(TEXT("%s    •    %d km/h    •    %d damage"),*Result,FMath::RoundToInt32(Speed*.036),Damage),3.8f);
    }
}

void ANightMode::Weather(ANightPilot* Pilot,bool Rain)
{
    if(!CanPractice(*this,Pilot))return;
    Match->PracticeRain=Rain;
    if(!Rain)return;
    // Start 15 m outside the rain line, facing a safe patch. Keep the
    // circle stationary so the player can cross either way at will.
    const auto* Hero=Pilot->Fighter();
    const FVector2D Aim(FRotator(0,Pilot->GetControlRotation().Yaw,0).Vector());
    Match->PracticeShelter=FVector2D(Hero->GetActorLocation())+Aim*6000.;
}

bool ANightMode::Visit(ANightPilot* Pilot,int Destination)
{
    if(!CanPractice(*this,Pilot))return false;
    auto* Hero=Pilot->Fighter();
    if(Hero->Ride)
    {
        Pilot->Toast(TEXT("Step out of the vehicle to travel."));
        return false;
    }
    const int Capacity=NightDestinations::Seats(Destination);
    const bool Wall=Destination==NightDestinations::WallRun;
    const bool Jump=Destination==NightDestinations::RoofJump;
    if(Destination<0 || (Destination>NightDestinations::SnowSlide && !Capacity && !Wall && !Jump))return false;
    const bool Up=Destination==NightDestinations::SnowDrive;
    const bool Course=Jump || Wall || Up || Destination==NightDestinations::SnowSlide;
    const auto* Land=Match->Island.Get();
    const auto* Shape=Hero->GetCapsuleComponent();
    const double Half=Shape->GetUnscaledCapsuleHalfHeight()*Shape->GetShapeScale();
    const double Radius=Shape->GetScaledCapsuleRadius();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NightPractice),false,Hero);
    const FCollisionShape Test=FCollisionShape::MakeCapsule(Radius+3.,Half+4.);
    FVector Position=FVector::ZeroVector;
    double DesiredYaw=Pilot->GetControlRotation().Yaw;
    auto Place=[&](FVector2D P,FVector2D Face)
    {
        if(!NightRules::CanMark(P))return false;
        const FVector Foot=ANightIsland::At(P.X,P.Y);
        if(!Land->Room(Foot,Radius+12.))return false;
        const FVector At=Foot+FVector(0,0,Half+13.);
        if(GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,Test,Query))return false;
        Position=At;
        if((Face-P).SizeSquared()>16.)DesiredYaw=FVector(Face-P,0).Rotation().Yaw;
        return true;
    };
    bool Found=false;
    if(Destination<NightDestinations::FortCount)
    {
        // Use the lot bearing so the gate is in front of the player.
        for(const auto& Site:NightReach::Lots())if(Site.Kind==40+Destination)
        {
            const FVector2D Center(Site.Origin);
            for(int I=0;I<160 && !Found;++I)
            {
                const double Bearing=Site.Yaw+((I&1)?1.:-1.)*((I%40+1)/2)*.148;
                const double Reach=Site.Radius+445.+380.*(I/40);
                Found=Place(Center+FVector2D(FMath::Cos(Bearing),FMath::Sin(Bearing))*Reach,Center);
            }
            if(Found)ReturnFort=Destination;
            break;
        }
    }
    else if(Course)
    {
        // Each run uses the current island. Leave all previous damage,
        // chest states and ordinary parked vehicles in place.
        int Panel=INDEX_NONE;
        const auto* Run=Wall?NightDestinations::NextWall(*Land,&Panel):nullptr;
        if(Wall && !Run)
        {
            Pilot->Toast(TEXT("All four walls are down. Restart practice to try them again."));
            return false;
        }
        const bool Driving=Up || Wall || Jump;
        if(CourseCar.IsValid())Query.AddIgnoredActor(CourseCar.Get());
        FVector2D End;
        FVector Ground;
        FRotator Rot;
        bool Occupied=false;
        auto LineUp=[&](FVector2D Start,FVector2D Goal)
        {
            End=Goal;
            const FVector Line((End-Start).GetSafeNormal(),0.);
            const FVector2D Side(-Line.Y,Line.X);
            const double Step=Wall?249.:183.;
            const FVector2D Door=Start+(Wall?FVector2D(Line)*90.:FVector2D::ZeroVector);
            if(Driving?(!Place(Door-Step*Side,End) && !Place(Door+Step*Side,End)):!Place(Start,End))return false;
            DesiredYaw=Line.Rotation().Yaw;
            if(!Driving)return true;
            Ground=ANightIsland::At(Start.X,Start.Y);
            const FVector Surface=ANightIsland::Normal(Start.X,Start.Y);
            const FVector Forward=(FVector::UpVector^Line)^Surface;
            Rot=FRotationMatrix::MakeFromZX(Surface,Forward).Rotator();
            const auto Bounds=FCollisionShape::MakeBox(NightCabin::Bounds(Wall?4:1)+FVector(52.,48.,56.));
            Occupied=!Land->Room(Ground,Wall?330.:262.) || GetWorld()->OverlapBlockingTestByChannel(
                Ground+FVector(0,0,146),Rot.Quaternion(),ECC_Pawn,Bounds,Query);
            return !Occupied;
        };
        if(Jump)
        {
            // Pick from the current practice island. Repeating after a miss
            // lines up the same roof. A hit leaves the deck and prizes behind.
            TSet<int> Stocked;
            for(const ANightChest* Chest:Chests)
                if(IsValid(Chest) && Chest->Closed() && !Chest->Locked && !Chest->InFlight())
                    Stocked.Add(Chest->Footing);
            const auto& Plan=Land->Architecture;
            auto Spent=[&](int Part){return !Plan.IsLive(Part);};
            for(bool Prize:{true,false})
            {
                for(const auto& Loft:Plan.Pavilions)
                {
                    if(Stocked.Contains(Loft.Deck)!=Prize || Spent(Loft.Deck) ||
                       Loft.Ramp.ContainsByPredicate(Spent) || Loft.Members.ContainsByPredicate(Spent))continue;
                    auto TryLine=[&](FVector2D Along)
                    {
                        for(double RunUp:{1900.,900.})
                            if(LineUp(Loft.Toe-Along*RunUp,Loft.Toe+Along*950.))return true;
                        return false;
                    };
                    const FVector2D Approach=JumpHeading(Loft);
                    Found=TryLine(Approach) || (!Approach.Equals(-Loft.Out) && TryLine(-Loft.Out));
                    if(Found)break;
                }
                if(Found)break;
            }
            if(!Found){Pilot->Toast(TEXT("No clear roof jumps left. Restart practice to ride again."));return false;}
        }
        else
        {
            Found=Run?LineUp(Run->Start,Run->Mark()):Up?
                LineUp(FVector2D(NightDestinations::SnowFoot),FVector2D(NightDestinations::SnowCrest)):
                LineUp(FVector2D(NightDestinations::SnowCrest),FVector2D(NightDestinations::SnowFoot));
            if(!Found)
            {
                Pilot->Toast(Occupied?TEXT("Move the other vehicle away from the start."):TEXT("The start of this run is blocked."));
                return false;
            }
        }
        ANightBuggy* Next=nullptr;
        if(Driving)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Next=GetWorld()->SpawnActor<ANightBuggy>(Ground+FVector(0,0,2),Rot,Params);
            if(!Next)return false;
            if(Wall)
            {
                Next->SetLayout(4);
                Next->Livery=4;
                Next->FillPracticeRover(Hero->Skin,Panel);
            }
            Motors.Add(Next);
        }
        if(auto* Old=CourseCar.Get())
        {
            Motors.RemoveSingle(Old);
            Old->Destroy();
        }
        CourseCar=Next;
        Pilot->Mark=End;
    }
    else if(Capacity>0)
    {
        // Bring the player to an actual empty seat. Vehicles are never
        // duplicated, repaired or pulled out of a fight by this option.
        TArray<ANightBuggy*> Cars;
        for(ANightBuggy* Car:Motors)if(IsValid(Car) && Car->Parked(Capacity))Cars.Add(Car);
        const FVector From=Hero->GetActorLocation();
        // Leave room for the standing capsule at the actual door.
        // The four-seat hull is almost 60 cm wider on each side.
        const double Offset=NightCabin::Bounds(Capacity).Y+Radius+49.;
        Cars.Sort([&](const ANightBuggy& A,const ANightBuggy& B)
        {
            return FVector::DistSquared2D(From,A.GetActorLocation())<FVector::DistSquared2D(From,B.GetActorLocation());
        });
        for(const auto* Car:Cars)
        {
            const FVector2D Center(Car->GetActorLocation());
            const FVector2D Side(Car->GetActorRightVector());
            const FVector2D Along(Car->GetActorForwardVector());
            for(double Shift:{0.,96.,-96.})
            {
                Found=Place(Center+Along*Shift-Side*Offset,Center) || Place(Center+Along*Shift+Side*Offset,Center);
                if(Found)break;
            }
            if(Found)break;
        }
        if(!Found){Pilot->Toast(TEXT("No parked vehicle of this type is accessible."));return false;}
    }
    else if(Pilot->HasMark)
    {
        // Search outwards from the chosen mark for a legal patch of dry
        // ground. No hidden fallback to another district on a bad click.
        const FVector2D Aim=Pilot->Mark;
        for(int I=0;I<768 && !Found;++I)
        {
            const double Angle=I*2.39996323;
            const double Reach=143.*FMath::Sqrt(double(I));
            Found=Place(Aim+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Reach,Aim);
        }
    }
    if(!Found){Pilot->Toast(TEXT("Pick a clear spot on land."));return false;}
    Hero->Release();
    Hero->SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
    Hero->Staged=Hero->Gliding=false;
    // Hide both pre-existing pieces before skipping the fold animation.
    Hero->GliderFold=1.;
    Hero->PresentGlider(0.f);
    Hero->GliderFold=2.;
    auto* Travel=Hero->Travel();
    Travel->ResetMotion();
    Travel->StopMovementImmediately();
    Travel->GravityScale=1.31f;
    Travel->SetMovementMode(MOVE_Falling);
    Hero->SetActorLocationAndRotation(Position,FRotator(0,DesiredYaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    Hero->UnCrouch();
    const double Pitch=Capacity>0?-22.:(Wall || Jump)?-10.:Course?(Up?-12.:-21.):-9.;
    Pilot->SetControlRotation(FRotator(Pitch,DesiredYaw,0));
    Pilot->HasMark=Course;
    if(Match->PracticeRain)Weather(Pilot,true);
    if(Pilot->TravelTip)Pilot->Toast(FString(),0.f);
    if(Wall)Pilot->Toast(TEXT("E   Drive     •     Hold W straight through the wall"));
    else if(Jump)Pilot->Toast(FString::Printf(TEXT("E   Drive     •     W + Shift   Hit the ramp at %d+ km/h"),ANightBuggy::RampKmh));
    else if(Course)Pilot->Toast(Up?TEXT("E   Get in     •     Hold W to drive up the pass"):TEXT("Hold W to run     •     Tap C on the slope to slide"));
    if(Capacity>0)Pilot->Toast(TEXT("E   Drive     •     Space   Brake     •     E   Exit"));
    Pilot->TravelTip=Course || Capacity>0;
    UE_LOG(LogTemp,Display,TEXT("Night practice visit %d at %.1f %.1f %.1f"),Destination,Position.X,Position.Y,Position.Z);
    return true;
}
