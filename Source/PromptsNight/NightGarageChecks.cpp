#include "NightChecks.h"
#if !UE_BUILD_SHIPPING
#include "NightBuggy.h"
#include "NightCabin.h"
#include "NightRadio.h"
#include "NightUse.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NightMotorTune.h"
#include "NightSupply.h"
#include "Camera/CameraTypes.h"
#include "NightFighter.h"
#include "NightView.h"
#include "NightProjection.h"
#include "Components/SkeletalMeshComponent.h"
#include "Performer.h"
#include "NightAtlas.h"
#include "NightSkyDrive.h"
#include "NightWind.h"
#include "NightVideo.h"
#include "NightDestinations.h"
#include "NightMode.h"
#include "NightRules.h"
#include "NightIsland.h"
#include "Misc/FileHelper.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

struct FNightMotorCourse
{
    // Pick long straight fall lines on the actual island, then send those
    // to NightCrossing in both directions. Test paths only. No terrain edits.
    static bool Courses(UWorld* World)
    {
        using V=FVector;
        auto* Match=World->GetGameState<ANightState>();
        if(!Match)return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        FRandomStream Dice(895112);
        struct FHill
        {
            V Start,Finish;
            double Angle,Length,Grade;
        };
        TArray<FHill> Lines[8];
        for(int Sample=0;Sample<67000;++Sample)
        {
            const double X=Dice.FRandRange(-152000.f,152000.f);
            const V C=ANightIsland::At(X,Dice.FRandRange(-152000.f,152000.f));
            if(C.Z<820.)continue;
            const V N=ANightIsland::Normal(C.X,C.Y);
            if(N.Z>.971 || N.Z<.862)continue;
            const int Region=NightReach::Climate(FVector2D(C)).Region();
            auto& Prior=Lines[Region];
            const V Heading=N.GetSafeNormal2D();
            auto Trace=[&](double Step,int Distance)
            {
                int End=0;
                for(int S=100;S<Distance;S+=100)
                {
                    const V P=C+Heading*(S*Step);
                    const V Normal=ANightIsland::Normal(P.X,P.Y);
                    if((Normal|Heading)<Normal.Z*.211 || Normal.Z<.855 || ANightIsland::Height(P.X,P.Y)<=290.)break;
                    End=S;
                }
                return End;
            };
            const int Up=Trace(-1.,9200),Down=Trace(1.,9200);
            if(Up+Down<1800)continue;
            const V A=C-Heading*(Up+625.);
            const V B=C+Heading*(Down+1125.);
            const V Start=ANightIsland::At(A.X,A.Y);
            const V Finish=ANightIsland::At(B.X,B.Y);
            if(Finish.Z<=128. || (ANightIsland::Normal(B.X,B.Y)|Heading)>.13)continue;
            const double Run=Up+Down;
            const int Near=Prior.IndexOfByPredicate([&](const FHill& H){return V::DistSquared2D(H.Start,Start)<FMath::Square(2290.);});
            if(Near!=INDEX_NONE && Prior[Near].Length>=Run)continue;
            bool Valid=true;
            for(int S=-300;S<=Run+2000;S+=90)
            {
                const V P=Start+Heading*S;
                if(!Land->Room(ANightIsland::At(P.X,P.Y),246.f)){Valid=false;break;}
            }
            if(!Valid)continue;
            FHill Hill{Start,Finish,Heading.Rotation().Yaw,Run,(Start.Z-Finish.Z)/(.01*(Run+1750.))};
            if(Near!=INDEX_NONE)Prior[Near]=Hill;
            else Prior.Add(Hill);
        }
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Views");
        IFileManager::Get().MakeDirectory(*Dir,true);
        FString Coast,Climb,Details=TEXT("key,x,y,z,ex,ey,ez,yaw,sustained_cm,mean_grade\n");
        int Count=0;
        for(int Region=0;Region<8;++Region)
        {
            auto& Peaks=Lines[Region];
            Peaks.Sort([](const auto& L,const auto& R){return L.Length>R.Length;});
            for(int I=0;I<FMath::Min(Peaks.Num(),16);++I)
            {
                const auto& H=Peaks[I];
                const FString Id=FString::Printf(TEXT("peak%d%02d"),Region,I);
                const V& A=H.Start;const V& B=H.Finish;
                Coast+=FString::Printf(TEXT("%s,%.3f,%.3f,%.5f,%.1f\n"),*Id,A.X,A.Y,H.Angle,H.Length+1750.);
                Climb+=FString::Printf(TEXT("%s,%.3f,%.3f,%.5f,%.1f\n"),*Id,B.X,B.Y,H.Angle+180.,H.Length+1750.);
                Details+=FString::Printf(TEXT("%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%.1f,%.2f\n"),*Id,
                    A.X,A.Y,A.Z,B.X,B.Y,B.Z,H.Angle,H.Length,H.Grade);
                ++Count;
            }
            UE_LOG(LogTemp,Display,TEXT("Peak survey region %d found %d slopes, longest %.1f m"),Region,Peaks.Num(),Peaks.IsEmpty()?0.:.01*Peaks[0].Length);
        }
        auto Write=[&](const FString& Name,const FString& Data)
        {
            return FFileHelper::SaveStringToFile(Data,*(Dir/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        };
        return Count>=8 && Write(TEXT("uphills"),Climb) && Write(TEXT("downhills"),Coast) && Write(TEXT("hills"),Details);
    }
    // Play the new taxi spur with driver inputs. No lateral correction,
    // steering override, disabled collision or per-seat lane exemptions.
    static bool SunDrive(UWorld* World)
    {
        using V=FVector;
        using Motor=ANightBuggy;
        auto* Match=World->GetGameState<ANightState>();
        if(!Match)return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const auto Base=NightSkyDrive::Hotel().Origin;
        constexpr int First=6,Last=UE_ARRAY_COUNT(NightSkyDrive::Way)-1;
        FString Report=TEXT("seats,direction,hz,target,seconds,slowest,peak_offset,lowest_grip,flying,health,x,y,ok\n");
        int Good=0,Runs=0;
        for(int Count:{1,2,4})for(int Sign:{1,-1})for(int Hz:{24,60,120})for(int Target:{940,1360,1640})
        {
            const int From=Sign>0?First:Last,End=Sign>0?Last:First;
            auto Point=[&](int I){return Base+V(NightSkyDrive::Point(I),0.);};
            const V A=Point(From);
            const auto Aim=(Point(From+Sign*3)-A).Rotation();
            auto* Car=World->SpawnActor<Motor>(ANightIsland::At(A.X,A.Y)+V(0,0,2),Aim,Spawn);
            if(!Car)return false;
            Car->SetLayout(Count);
            double Level;
            FRotator Slope;
            float Springs[4];int Contact;
            if(!Car->SampleWheels(Car->Hub,Aim.Yaw,Level,Slope,Springs,Contact))return false;
            Car->Hub.Z=Level;
            Car->Angle=Slope;
            Car->SetActorLocationAndRotation(Car->Hub,Slope);
            const V By=Car->Hub+Slope.RotateVector(V(0,-190,88));
            auto* Hero=World->SpawnActor<ANightFighter>(By,Aim,Spawn);
            if(!Hero)return false;
            Hero->Enter(TEXT("driver"),TEXT("Taxi"),TEXT("sol"),true,752);
            Hero->Gliding=false;
            Hero->Travel()->StopMovementImmediately();
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            const bool Boarded=Car->Board(*Hero);
            int At=From,Steps=0,Air=0;
            double Offset=0.,Low=MAX_dbl,Grip=1.;
            const double Look=Target*.41;
            while(Boarded && At!=End && Steps<Hz*15 && Car->HP>0)
            {
                int Lead=At;
                while(Lead!=End && V::DistSquared2D(Car->Hub,Point(Lead))<Look*Look)Lead+=Sign;
                const V Goal=Point(Lead)-Car->Hub;
                const double Delta=FRotator::NormalizeAxis(Goal.Rotation().Yaw-Car->Angle.Yaw)
                    -Car->Steering*5.;
                uint8 Controls=Car->Pace<Target?Motor::Gas:0;
                if(FMath::Abs(Delta)>2.)Controls|=(Delta>0?Motor::Right:Motor::Left);
                Car->SetPedals(Controls);
                Car->Tick(1.f/Hz);
                ++Steps;
                if(Steps>=Hz)Low=FMath::Min(Low,double(Car->Pace));
                if(Car->Air)++Air;
                Grip=FMath::Min(Grip,double(Car->Grip));
                while(At!=End && V::DistSquared2D(Car->Hub,Point(At+Sign))<
                    V::DistSquared2D(Car->Hub,Point(At)))At+=Sign;
                Offset=FMath::Max(Offset,V::Dist2D(Car->Hub,Point(At)));
            }
            const bool Passed=Boarded && Car->Seats()==Count && Contact==4 && At==End &&
                Offset<230. && Low>400. && Car->HP==Motor::MaxHP && !Car->FirstBlock.IsSet() &&
                Grip>.08 && Air==0;
            Report+=FString::Printf(TEXT("%d,%d,%d,%d,%.3f,%.1f,%.1f,%.3f,%d,%d,%.1f,%.1f,%d\n"),
                Count,Sign,Hz,Target,double(Steps)/Hz,Low,Offset,Grip,Air,Car->HP,Car->Hub.X-Base.X,Car->Hub.Y-Base.Y,int(Passed));
            ++Runs;
            if(Passed)++Good;
            if(Boarded)Car->Leave(true);
            Hero->Destroy();
            Car->Destroy();
            if(!Match->Damage.Indices.IsEmpty()){Match->Damage.Clear();Land->Restore();}
        }
        UE_LOG(LogTemp,Display,TEXT("Sunspire drive %d/%d passes in both directions from a standing start"),Good,Runs);
        return FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/TEXT("SunDrive.csv")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Good==Runs;
    }

    static bool Roads(UWorld* World)
    {
        using V=FVector;
        using Motor=ANightBuggy;
        auto* Match=World->GetGameState<ANightState>();
        if(!Match)return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        const bool Crown=FParse::Param(FCommandLine::Get(),TEXT("NightSnowCrown"));
        const bool Scenery=FParse::Param(FCommandLine::Get(),TEXT("NightSnowObstacles"));
        const bool Saddle=Crown || Scenery || FParse::Param(FCommandLine::Get(),TEXT("NightSnowPass"));
        const bool LongRun=Saddle || FParse::Param(FCommandLine::Get(),TEXT("NightApproach"));
        int32 Seed=258361;
        FParse::Value(FCommandLine::Get(),TEXT("NightRoadSeed="),Seed);
        FRandomStream Dice(Seed);
        const int PerRegion=LongRun?96:18;
        constexpr int Rates[]={24,30,45,60,90,120};
        constexpr int RunsPerTrack=UE_ARRAY_COUNT(Rates)*4;
        int32 Wings=1;
        FParse::Value(FCommandLine::Get(),TEXT("NightSnowLanes="),Wings);
        if(Scenery)
        {
            if(Crown)return false;
            Wings=8;
        }
        if(Wings<0 || Wings>32)return false;
        const int Lanes=2*Wings+1;
        const int PassCases=RunsPerTrack*Lanes*2;
        // The two outer tree stands end below y=864 m. Separately
        // exercise the open steeper shoulders above them, including
        // cold starts on the side slope at the crest.
        const V PassFoot=NightDestinations::SnowFoot+(Crown?V(925.,7400.,0.):V::ZeroVector);
        const V PassVector=NightDestinations::SnowCrest-PassFoot;
        const int Target=Saddle?PassCases:PerRegion*8;
        const double Run=Saddle?PassVector.Size():LongRun?4120.:2680.;
        int Tried[8]{},Total=0,Bad=0;
        FString Report=TEXT("region,hz,x,y,yaw,lift,grade,bank,travelled,duration,min_speed,slow_ticks,air_ticks,hp,safe,launch,peak_loss,loss_at,clearance\n");
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(Scenery)
        {
            Report.RemoveFromEnd(TEXT("\n"));
            Report+=TEXT(",lane,obstacle_expected,first_panel,material,expected_result\n");
        }
        for(int J=0;J<(Saddle?Target:LongRun?280000:52000) && Total<Target;++J)
        {
            V Center,Path;
            int Climate,Hz,Entry;
            if(Saddle)
            {
                // Six clocks, four launch speeds and both directions on
                // parallel tracks from the pines to the crown. No seed filter.
                const V Offset(160.*((J/RunsPerTrack)%Lanes-Wings),0.,0.);
                Center=PassFoot+Offset+PassVector*.5;
                Path=PassVector.GetSafeNormal()*(J<PassCases/2?1.:-1.);
                Climate=NightReach::Climate(FVector2D(Center)).Region();
                Hz=Rates[J%UE_ARRAY_COUNT(Rates)];
                Entry=(J/UE_ARRAY_COUNT(Rates))%4;
            }
            else
            {
                // Independent X and Y draws keep the old survey replayable.
                const double X=Dice.FRandRange(-149000.f,149000.f);
                Center=ANightIsland::At(X,Dice.FRandRange(-149000.f,149000.f));
                if(Center.Z<270.)continue;
                Climate=NightReach::Climate(FVector2D(Center)).Region();
                if(Tried[Climate]>=PerRegion)continue;
                const V Normal=ANightIsland::Normal(Center.X,Center.Y);
                if(Normal.Z>.994 || Normal.Z<.852)continue;
                const V Uphill=-Normal.GetSafeNormal2D();
                const float Spread=LongRun?68.f:35.f;
                Path=Uphill.RotateAngleAxis(Dice.FRandRange(-Spread,Spread),V::UpVector);
                constexpr int SurveyRates[]={24,60,120};
                Hz=SurveyRates[Tried[Climate]%UE_ARRAY_COUNT(SurveyRates)];
                Entry=LongRun?Tried[Climate]%4:0;
            }
            const V Side=V::UpVector^Path;
            const V Foot=Center-Path*(Run*.5);
            const V Low=ANightIsland::At(Foot.X,Foot.Y);
            const V High=ANightIsland::At(Foot.X+Run*Path.X,Foot.Y+Run*Path.Y);
            if(!Saddle && High.Z-Low.Z<220.)continue;
            bool Clear=true;
            double Grade=0.,Bank=0.;
            for(double S=-210.;S<=Run+290.;S+=105.)
            {
                const V Place=Low+Path*S;
                const V P=ANightIsland::At(Place.X,Place.Y);
                if(!Saddle && (!Land->Room(P,LongRun?256.f:264.f) || P.Z<=108.)){Clear=false;break;}
                const V N=ANightIsland::Normal(P.X,P.Y);
                Grade=FMath::Max(Grade,-(Path|N)/N.Z);
                Bank=FMath::Max(Bank,FMath::Abs(Side|N)/N.Z);
            }
            if(!Clear)continue;
            const float Dt=1.f/Hz;
            const bool Reverse=Entry==3;
            const float StartPace=Entry==0?0.f:Entry==1?1120.f:Entry==2?Motor::Limit:-714.f;
            const FRotator Facing=(Reverse?-Path:Path).Rotation();
            auto* Car=World->SpawnActor<Motor>(Low+V(0,0,2),Facing,Params);
            if(!Car)return false;
            // Allow neutral suspension contact just as on the first tick
            // after boarding. Use real static geometry and all four tyres.
            double Level;
            FRotator Slope;
            float Springs[4];int Contact;
            Car->SampleWheels(Car->Hub,Car->Angle.Yaw,Level,Slope,Springs,Contact);
            Car->Hub.Z=Level;
            Car->Angle=Slope;
            Car->SetActorLocationAndRotation(Car->Hub,Slope);
            const V By=Car->Hub+Slope.RotateVector(V(0,-190,88));
            auto* Hero=World->SpawnActor<ANightFighter>(By,Path.Rotation(),Params);
            if(!Hero)return false;
            Hero->Enter(TEXT("driver"),TEXT("Grade"),TEXT("sol"),true,752);
            Hero->Gliding=false;
            Hero->Travel()->StopMovementImmediately();
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            const bool Boarded=Car->Board(*Hero);
            Car->Pace=StartPace;
            double Least=MAX_dbl,Distance=0.,PeakLoss=0.,LossAt=0.,Lowest=MAX_dbl;
            int Slow=0,Flying=0,Steps=0;
            while(Boarded && Distance<Run && Steps<(Saddle?24:6)*Hz)
            {
                const double Sign=Reverse?-1.:1.;
                const double Pace=Sign*Car->Pace;
                Car->SetPedals(Reverse?Motor::Back:Motor::Gas);
                Car->Tick(Dt);
                Distance=(Car->Hub-Low)|Path;
                const double Loss=Pace-Sign*Car->Pace;
                if(Loss>PeakLoss){PeakLoss=Loss;LossAt=Distance;}
                Lowest=FMath::Min(Lowest,Car->Hub.Z-ANightIsland::Height(Car->Hub.X,Car->Hub.Y));
                if(Entry || Steps>=Hz/2)
                {
                    Least=FMath::Min(Least,Sign*Car->Pace);
                    Slow+=Sign*Car->Pace<180.?1:0;
                }
                Flying+=Car->Air?1:0;
                ++Steps;
            }
            ++Tried[Climate];++Total;
            const bool OK=Boarded && Distance>=Run && !Slow && Car->HP==Motor::MaxHP && Contact==4 && PeakLoss<185.;
            const int Lane=J/RunsPerTrack%Lanes-Wings;
            // The outer six lines intersect three trees and one boulder
            // near the foot. The westernmost line meets the tree first
            // on descent and the boulder first going up.
            const bool Solid=Scenery && FMath::Abs(Lane)>5;
            const bool Stone=Lane<0 && (Lane!=-8 || J<PassCases/2);
            int Part=Car->FirstBlock.Get(INDEX_NONE);
            const auto& Panels=Land->Architecture.Panels;
            // Only the outer eastern lane runs through a 155 HP birch.
            // Full forward speed must break its trunk. Reversing into it
            // and hitting heavier trees or rocks must still stop the car.
            const bool FellTree=Scenery && Lane==8 && !Reverse;
            bool Cleared=false;
            if(FellTree && !Car->FirstBlock.IsSet() && Match->Damage.Items.Num()==1)
            {
                Part=Match->Damage.Items[0].Panel();
                if(Panels.IsValidIndex(Part) && Panels[Part].Strength==155 && !Panels[Part].Remaining &&
                   !Panels[Part].Boxes.IsEmpty() && !Match->Damage.Items[0].Health() &&
                   Car->HP==Motor::MaxHP-FMath::RoundToInt(155*.16))
                {
                    Cleared=true;
                    for(int Index:Panels[Part].Boxes)Cleared&=Land->Obstacles[Index].Gone && Land->CheckBody(Index,false);
                }
            }
            const int Material=Panels.IsValidIndex(Part) && Panels[Part].Wild?int(Panels[Part].Type):INDEX_NONE;
            const bool Expected=Solid?(Boarded && Contact==4 && Material==int(Stone?ENightPart::Masonry:ENightPart::Timber) &&
                (FellTree?(Cleared && !Slow && Distance>=Run):(Slow && Distance<Run))):(OK && !Car->FirstBlock.IsSet());
            if(!Expected)++Bad;
            Report+=FString::Printf(TEXT("%d,%d,%.3f,%.3f,%.5f,%.1f,%.4f,%.4f,%.1f,%.4f,%.1f,%d,%d,%d,%d,%.1f,%.1f,%.1f,%.2f\n"),
                Climate,Hz,Low.X,Low.Y,Path.Rotation().Yaw,High.Z-Low.Z,Grade,Bank,Distance,
                Steps*Dt,Boarded?Least:0.,Slow,Flying,Car->HP,OK?1:0,StartPace,PeakLoss,LossAt,Boarded?Lowest:0.);
            if(Scenery)
            {
                Report.RemoveFromEnd(TEXT("\n"));
                Report+=FString::Printf(TEXT(",%d,%d,%d,%d,%d\n"),Lane,int(Solid),Part,Material,int(Expected));
            }
            if(Boarded)Car->Leave(true);
            Hero->Destroy();
            Car->Destroy();
            // Each replay starts with the same undamaged obstacle course.
            // Two consecutive fast runs can otherwise destroy the birch
            // or rock and leave the other clocks with an empty lane.
            if(!Match->Damage.Indices.IsEmpty())
            {
                Match->Damage.Clear();
                Land->Restore();
            }
        }
        FString Name(TEXT("GradeTour"));
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Name);
        if(Name!=FPaths::GetCleanFilename(Name))return false;
        if(!FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            return false;
        UE_LOG(LogTemp,Display,TEXT("Buggy survey %d/%d island climbs, %d failed. By region %d %d %d %d %d %d %d %d"),
            Total,Target,Bad,Tried[0],Tried[1],Tried[2],Tried[3],Tried[4],Tried[5],Tried[6],Tried[7]);
        return Total==Target && Bad==0;
    }
    // Start across a bank, turn into the climb and come to a full stop.
    // Replay the same sites at every clock rate. Choose the empty strip
    // from the map before spawning the buggy, irrespective of the outcome.
    static bool Switchbacks(UWorld* World)
    {
        using V=FVector;
        using Motor=ANightBuggy;
        auto* Match=World->GetGameState<ANightState>();
        if(!Match)return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        int32 Seed=412095,Count=8;
        FParse::Value(FCommandLine::Get(),TEXT("NightRoadSeed="),Seed);
        FParse::Value(FCommandLine::Get(),TEXT("NightBends="),Count);
        if(Count<1 || Count>128)return false;
        FRandomStream Dice(Seed);
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        constexpr int Rates[]={24,30,45,60,90,120};
        int Sites[8]{},Taken=0,Bad=0;
        FString Report=TEXT("region,site,hz,hand,x,y,yaw,start_grade,turn,stop_x,stop_y,stop_grade,still,launch_cm_s,restart_cm,rise_cm,loss_cm_s,air,hp,safe\n");
        for(int Sample=0;Sample<Count*50000 && Taken<Count*8;++Sample)
        {
            const double X=Dice.FRandRange(-149000.f,149000.f);
            const V C=ANightIsland::At(X,Dice.FRandRange(-149000.f,149000.f));
            if(C.Z<240.)continue;
            const int Climate=NightReach::Climate(FVector2D(C)).Region();
            const int Site=Sites[Climate];
            if(Site>=Count)continue;
            const V N=ANightIsland::Normal(C.X,C.Y);
            if(N.Z>.987 || N.Z<.85)continue;
            const double Hand=Site%2?1.:-1.;
            const V Up=-N.GetSafeNormal2D(),Side=V(-Up.Y,Up.X,0)*Hand;
            const V Begin=C-Up*850.-Side*390.;
            bool Clear=true;
            for(int I=-1;I<=8 && Clear;++I)for(int J=-1;J<=3 && Clear;++J)
            {
                const V P=Begin+Up*(340.*I)+Side*(340.*J);
                const V Foot=ANightIsland::At(P.X,P.Y);
                Clear=Foot.Z>94. && Land->Room(Foot,256.f);
            }
            if(!Clear)continue;
            const V Low=ANightIsland::At(Begin.X,Begin.Y);
            const V Out=Begin+Up*2110.+Side*390.;
            if(ANightIsland::Height(Out.X,Out.Y)-C.Z<138.)continue;
            ++Sites[Climate];++Taken;
            const FRotator Facing=Up.RotateAngleAxis(68.*Hand,V::UpVector).Rotation();
            const V StartNormal=ANightIsland::Normal(Low.X,Low.Y);
            for(int Hz:Rates)
            {
                const float Dt=1.f/Hz;
                auto* Car=World->SpawnActor<Motor>(Low,Facing,Params);
                if(!Car)return false;
                double Height;
                FRotator Slope;
                float Springs[4];int Wheels;
                Car->SampleWheels(Car->Hub,Car->Angle.Yaw,Height,Slope,Springs,Wheels);
                Car->Hub.Z=Height;
                Car->Angle=Slope;
                Car->SetActorLocationAndRotation(Car->Hub,Slope);
                auto* Hero=World->SpawnActor<ANightFighter>(Car->Hub+Slope.RotateVector(V(0,-190,88)),Facing,Params);
                if(!Hero)return false;
                Hero->Enter(TEXT("driver"),TEXT("Hill start"),TEXT("sol"),true,752);
                Hero->Gliding=false;
                Hero->Travel()->StopMovementImmediately();
                Hero->Travel()->SetMovementMode(MOVE_Walking);
                const bool Boarded=Car->Board(*Hero);
                float Loss=0,Speed=0;
                int Air=0;
                auto Step=[&](uint8 Pedal)
                {
                    const float Before=Car->Pace;
                    Car->SetPedals(Pedal);
                    Car->Tick(Dt);
                    if(!(Pedal&Motor::Brake))Loss=FMath::Max(Loss,Before-Car->Pace);
                    Air+=Car->Air?1:0;
                };
                auto Turn=[&](){return FRotator::NormalizeAxis(Facing.Yaw-Car->Angle.Yaw)*Hand;};
                for(int Frame=0;Boarded && Frame<2*Hz && Turn()<61.;++Frame)
                    Step(Motor::Gas|(Hand>0?Motor::Left:Motor::Right));
                for(int Frame=0;Boarded && Frame<Hz;++Frame)Step(Motor::Brake);
                const bool Still=FMath::Abs(Car->Pace)<.01;
                const double Angle=Turn();
                const V Stop=Car->Hub,Fwd=Car->Angle.Vector().GetSafeNormal2D();
                const V SN=ANightIsland::Normal(Stop.X,Stop.Y);
                for(int Frame=1;Boarded && Frame<=FMath::CeilToInt(Hz*1.65);++Frame)
                {
                    Step(Motor::Gas);
                    if(Frame==(Hz+1)/2)Speed=Car->Pace;
                }
                const double Run=(Car->Hub-Stop)|Fwd;
                const bool OK=Boarded && Wheels==4 && Angle>59. && Angle<82. && Still && Speed>250.f &&
                    Run>706. && Loss<185.f && Car->HP==Motor::MaxHP;
                if(!OK)++Bad;
                Report+=FString::Printf(TEXT("%d,%d,%d,%.0f,%.2f,%.2f,%.3f,%.4f,%.3f,%.2f,%.2f,%.4f,%d,%.1f,%.1f,%.1f,%.1f,%d,%d,%d\n"),
                    Climate,Site,Hz,Hand,Low.X,Low.Y,Facing.Yaw,-(Facing.Vector()|StartNormal)/StartNormal.Z,
                    Angle,Stop.X,Stop.Y,-(Fwd|SN)/SN.Z,int(Still),Speed,Run,Car->Hub.Z-Stop.Z,Loss,Air,Car->HP,int(OK));
                if(Boarded)Car->Leave(true);
                Hero->Destroy();
                Car->Destroy();
            }
        }
        FString Name(TEXT("Switchbacks"));
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Name);
        if(Name!=FPaths::GetCleanFilename(Name))return false;
        if(!FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            return false;
        UE_LOG(LogTemp,Display,TEXT("Switchbacks %d/%d sites, %d tests, %d failed. By region %d %d %d %d %d %d %d %d"),
            Taken,Count*8,Taken*int(UE_ARRAY_COUNT(Rates)),Bad,Sites[0],Sites[1],Sites[2],Sites[3],Sites[4],Sites[5],Sites[6],Sites[7]);
        return Taken==8*Count && Bad==0;
    }

    // Check the exit independently of steering and acceleration so the
    // exact same parking places are evaluated in both directions.
    static bool BankDoors(UWorld* World)
    {
        using V=FVector;
        using Motor=ANightBuggy;
        auto* Match=World->GetGameState<ANightState>();
        if(!Match)return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FString Report=TEXT("offset,station,direction,x,y,z,pitch,roll,seated,left,clear,access,walkable,ground_z,to_x,to_y,to_z,normal_z,upright,landed,dx,dy,dz,visible,final_x,final_y,final_z,hz\n");
        int32 Hz=60;
        FParse::Value(FCommandLine::Get(),TEXT("NightHz="),Hz);
        if(Hz<15 || Hz>240)return false;
        const V Up=(NightDestinations::SnowCrest-NightDestinations::SnowFoot).GetSafeNormal();
        int Total=0,Bad=0,Stuck=0,Trapped=0,Far=0,Slide=0;
        for(int Wing=-8;Wing<=8;++Wing)for(int Step=0;Step<=33;++Step)for(int Sign:{1,-1})
        {
            const V P=NightDestinations::SnowCrest+V(160.*Wing-25.*Step,-200.*Step,0.);
            const FRotator Look=(Up*double(Sign)).Rotation();
            auto* Car=World->SpawnActor<Motor>(ANightIsland::At(P.X,P.Y,2.),Look,Params);
            if(!Car)return false;
            double Height;
            FRotator Slope;
            float Springs[4];int Wheels;
            const bool Ground=Car->SampleWheels(Car->Hub,Car->Angle.Yaw,Height,Slope,Springs,Wheels);
            Car->Hub.Z=Height;
            Car->Angle=Slope;
            Car->SetActorLocationAndRotation(Car->Hub,Slope);
            auto* Hero=World->SpawnActor<ANightFighter>(Car->Seat().GetLocation(),Look,Params);
            if(!Hero)return false;
            Hero->Enter(TEXT("passenger"),TEXT("Doors"),TEXT("kiko"),true,752);
            Hero->Gliding=false;
            Hero->Travel()->StopMovementImmediately();
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            const bool Seated=Car->Board(*Hero);
            const bool Out=Seated && Car->Leave();
            const V At=Hero->GetActorLocation();
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NightParkDoors),false,Hero);
            const bool Erect=Hero->GetActorUpVector().Z>.99999;
            const bool Clear=Out && !World->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,
                Hero->GetCapsuleComponent()->GetCollisionShape(),Q);
            FHitResult Floor;
            const bool Below=Out && World->LineTraceSingleByChannel(Floor,At,At-V(0,0,192.),ECC_Pawn,Q);
            const bool Walkable=Below && Floor.ImpactNormal.Z>=Hero->Travel()->GetWalkableFloorZ();
            // Let the capsule finish settling on a seam, including a
            // quarter second of walking physics after the first landing.
            int Steps=0;
            for(int J=0;Out && J<Hz && Steps<(Hz+3)/4;++J)
            {
                Hero->Travel()->TickComponent(1.f/Hz,LEVELTICK_All,&Hero->Travel()->PrimaryComponentTick);
                Steps=Hero->Travel()->IsMovingOnGround()?Steps+1:0;
            }
            const bool Landed=Steps>=(Hz+3)/4;
            const V End=Hero->GetActorLocation();
            const V Local=Car->Hull->GetComponentTransform().InverseTransformPosition(End);
            Q.AddIgnoredActor(Car);
            const bool Visible=!World->LineTraceTestByChannel(End,Car->Seat().GetLocation(),ECC_Visibility,Q);
            const bool Return=Clear && Car->CanUse(*Hero) && Car->Board(*Hero);
            ++Total;
            if(!Ground || !Erect || !Clear || !Walkable || !Landed || !Return)++Bad;
            if(!Out)++Stuck;
            if(Out && !Clear)++Trapped;
            if(Out && !Walkable)++Slide;
            if(Clear && !Return)++Far;
            Report+=FString::Printf(TEXT("%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.4f,%d,%d,%.2f,%.2f,%.2f,%d,%.2f,%.2f,%.2f,%d\n"),
                160*Wing,200*Step,Sign,P.X,P.Y,Car->Hub.Z,Slope.Pitch,Slope.Roll,int(Seated),int(Out),int(Clear),
                int(Return),int(Walkable),Floor.ImpactPoint.Z,At.X,At.Y,At.Z,Floor.ImpactNormal.Z,int(Erect),int(Landed),
                Local.X,Local.Y,Local.Z,int(Visible),End.X,End.Y,End.Z,Hz);
            if(Car->HasDriver())Car->Leave(true);
            Hero->Destroy();
            Car->Destroy();
        }
        FString Name(TEXT("BankDoors"));
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Name);
        if(Name!=FPaths::GetCleanFilename(Name))return false;
        if(!FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            return false;
        UE_LOG(LogTemp,Display,TEXT("Parked exits %d, %d faults. %d stuck, %d blocked, %d no return, %d sliding."),Total,Bad,Stuck,Trapped,Far,Slide);
        return Total>0 && Bad==0;
    }

    // Start at live match locations. Drive every car without applying
    // the long slope survey's filter to its departure path.
    static bool Parking(UWorld* World)
    {
        using V=FVector;
        auto* Mode=World->GetAuthGameMode<ANightMode>();
        auto* Match=World->GetGameState<ANightState>();
        if(!Mode || !Match || Mode->Match!=Match || !Mode->Motors.IsEmpty())return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        int32 First=1,Rounds=8;
        FParse::Value(FCommandLine::Get(),TEXT("NightRoadSeed="),First);
        FParse::Value(FCommandLine::Get(),TEXT("NightBays="),Rounds);
        if(First<=0 || First>MAX_int32-64 || Rounds<1 || Rounds>64)return false;
        FString Name(TEXT("Parking"));
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Name);
        if(Name!=FPaths::GetCleanFilename(Name))return false;
        FString Report=TEXT("seed,index,biome,x,y,z,yaw,hz,board,stopped,exit,pace,travel,rise,hp,grade,slow,safe,door,reenter\n");
        int Bad=0,Tested=0;
        for(int J=0;J<Rounds;++J)
        {
            Match->Seed=First+J;
            ANightBuggy::Park(*Mode,*Land);
            if(Mode->Motors.IsEmpty())return false;
            for(int K=0;K<Mode->Motors.Num();++K)
            {
                auto* Car=Mode->Motors[K].Get();
                if(!IsValid(Car))return false;
                const int Hz=K%3==0?24:K%3==1?60:120;
                const float Dt=1.f/Hz;
                const V From=Car->Hub;
                const FRotator Flat(0,Car->Angle.Yaw,0);
                const V Right=Flat.RotateVector(V(0,-190,0)),Side=From+Right;
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* Hero=World->SpawnActor<ANightFighter>(ANightIsland::At(Side.X,Side.Y)+V(0,0,91),Flat,Params);
                if(!Hero)return false;
                Hero->Enter(TEXT("driver"),TEXT("Bays"),TEXT("kiko"),true,752);
                Hero->Gliding=false;
                Hero->Travel()->StopMovementImmediately();
                Hero->Travel()->SetMovementMode(MOVE_Walking);
                const bool Boarded=Car->Board(*Hero);
                V Stand;
                const bool AtRest=Boarded && Car->FindExit(Stand,false);
                const double Reach=AtRest?V::Dist2D(Stand,From):0.;
                bool Reentered=false;
                if(AtRest && Car->Leave())
                {
                    for(int Jostle=0;Jostle<Hz && Hero->Travel()->IsFalling();++Jostle)
                        Hero->Travel()->TickComponent(Dt,LEVELTICK_All,&Hero->Travel()->PrimaryComponentTick);
                    Reentered=Car->CanUse(*Hero) && Car->Board(*Hero);
                }
                double Travel=0.,Slope=0.;
                int Slow=0;
                for(int Frame=0;Reentered && Frame<Hz*2 && Travel<350.;++Frame)
                {
                    Car->SetPedals(ANightBuggy::Gas);
                    Car->Tick(Dt);
                    const V N=ANightIsland::Normal(Car->Hub.X,Car->Hub.Y);
                    Slope=FMath::Max(Slope,-(N|Flat.Vector())/FMath::Max(.1,N.Z));
                    Travel=(Car->Hub-From)|Flat.Vector();
                    if(Frame>=Hz/3 && Car->Pace<100.f)++Slow;
                }
                const double Pace=Car->Pace;
                const bool GotOut=Boarded && Car->Leave();
                const bool Good=Boarded && AtRest && Reentered && GotOut && !Slow && Travel>=350. && Car->HP==ANightBuggy::MaxHP;
                Report+=FString::Printf(TEXT("%d,%d,%d,%.2f,%.2f,%.2f,%.3f,%d,%d,%d,%d,%.3f,%.2f,%.2f,%d,%.5f,%d,%d,%.2f,%d\n"),
                    Match->Seed,K,int(Car->Livery),From.X,From.Y,From.Z,Flat.Yaw,Hz,int(Boarded),int(AtRest),int(GotOut),
                    Pace,Travel,Car->Hub.Z-From.Z,Car->HP,Slope,Slow,int(Good),Reach,int(Reentered));
                if(!Good)++Bad;
                ++Tested;
                if(Car->HasDriver())Car->Leave(true);
                Hero->Destroy();
            }
            for(auto& Car:Mode->Motors)Car->Destroy();
            Mode->Motors.Reset();
        }
        if(!FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            return false;
        UE_LOG(LogTemp,Display,TEXT("Night parking survey %d real starts across %d rounds, %d failed."),Tested,Rounds,Bad);
        return Bad==0 && Tested>0;
    }
    // Circle the two real step-out positions with the visible, posed rig.
    // The isolated chassis above the island keeps level scenery out of these
    // measurements. NightSnowRun covers the player inputs and terrain.
    static bool DoorView(UWorld* World)
    {
        using V=FVector;
        const V Hub(0,0,30000.);
        auto* Car=World->SpawnActor<ANightBuggy>(Hub,FRotator::ZeroRotator);
        if(!Car)return false;
        auto* Match=World->GetGameState<ANightState>();
        if(!Match)return false;
        Match->Phase=ENightPhase::Battle;
        auto* Land=Match->Prepare();
        if(!Land || !Land->Ready())return false;
        FString Tag;
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Tag);
        if(Tag.IsEmpty() || Tag!=FPaths::GetCleanFilename(Tag))return false;
        FString Sheet=TEXT("key,side,slope,pitch,yaw,tool,ads,arm,lateral,rise,above,hide,blocked,step,dx,dy,dz,walk\n");
        FString Frame=TEXT("frame,lens,hide,climb,in_frame,total,head,heads,core,trunks,near\n");
        double Distance=232.;
        FParse::Value(FCommandLine::Get(),TEXT("NightStepOut="),Distance);
        const bool Approach=FParse::Param(FCommandLine::Get(),TEXT("NightDoorApproach"));
        int Total=0,Inside=0,Hidden=0;
        for(const TCHAR* Key:{TEXT("kiko"),TEXT("dash"),TEXT("sol"),TEXT("sumi"),TEXT("kite")})
        {
            FActorSpawnParameters Args;
            Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Hero=World->SpawnActor<ANightFighter>(Hub+V(0,-187.,90.),FRotator::ZeroRotator,Args);
            if(!Hero)return false;
            Hero->Enter(TEXT("lens"),TEXT("Camera"),Key,false,752);
            Hero->Gliding=false;
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            if(!Hero->Body->Dress(Key))return false;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(NightCarLens),false,Hero);
            FNightProjection Framing;
            for(int Gear:{0,1,2})
            for(int Pitch:{-25,-12,0,8})
            {
                Hero->Mallet=Gear==0;
                Hero->Gun=1;
                Hero->IsAiming=Gear==2;
                Hero->LocalZoom=Gear==2;
                FNightDrive D;
                D.Mallet=Hero->Mallet;
                D.Gun=Hero->Gun;
                D.Aiming=Hero->IsAiming;
                D.AimPitch=Pitch;
                Hero->Body->Motion.Reset(*Hero->Body->Rig);
                for(int T=0;T<42;++T)Hero->Body->Drive(D,1.f/60.f);
                // Reuse the projected sample set for a rotation about the
                // same vertical axis. Only the eye coordinates change.
                Hero->SetActorRotation(FRotator::ZeroRotator);
                Framing.Measure(*Hero->Body,FRotator(Pitch,0,0));
                for(int Shift=0;Shift<=(Approach?580:0);Shift+=10)
                for(int Slope:{0,16,-16})
                for(int Side:{-1,1})
                {
                    if(Approach && Slope!=0)continue;
                    const V Here=Hub+V(0,Side*(Distance+Shift),90.);
                    Car->SetActorLocationAndRotation(Hub,FRotator(Slope,0,0),false,nullptr,ETeleportType::TeleportPhysics);
                    V Prev=V::ZeroVector;
                    for(int Yaw=-180;Yaw<=180;Yaw+=Approach?20:4)
                    {
                        Hero->SetActorLocationAndRotation(Here,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
                        const FRotator Look(Pitch,Yaw,0);
                        const V Eye=Hero->CameraPoint(Look,Hero->LocalZoom);
                        const V Top=Here+V(0,0,FNightView::Eye(Hero->Body->Rig.Get(),0.f)-Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
                        const bool Hide=Hero->HidesWearer(Eye,Look);
                        const V Probe=Framing.Reference+FRotator(0,Yaw,0).UnrotateVector(Eye-Hero->Body->GetComponentLocation());
                        Framing.Append(Frame,Total,0,Probe,Hide,false,Gear==2?NightRules::Gun(1).Lens:83.);
                        const bool Blocked=World->SweepTestByChannel(Top,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(12.f),Query);
                        const V Camera=Look.UnrotateVector(Eye-Top);
                        const double Step=Yaw==-180?0.:V::Dist(Eye,Prev);
                        Sheet.Appendf(TEXT("%s,%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%d,%d,%.3f,%.2f,%.2f,%.2f,%d\n"),
                            Key,Side,Slope,Pitch,Yaw,int(Hero->Mallet),int(Hero->IsAiming),-Camera.X,Camera.Y,Camera.Z,Eye.Z-Hub.Z,
                            int(Hide),int(Blocked),Step,Eye.X-Here.X,Eye.Y-Here.Y,Eye.Z-Here.Z,Shift);
                        Prev=Eye;
                        ++Total;
                        Inside+=int(Blocked);
                        Hidden+=int(Hide);
                    }
                }
            }
            Hero->Destroy();
        }
        Car->Destroy();
        if(!FFileHelper::SaveStringToFile(Frame,*(FPaths::ProjectSavedDir()/(Tag+TEXT("-pose.csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
        UE_LOG(LogTemp,Display,TEXT("Night buggy orbit %d views, %d hidden, %d blocked"),Total,Hidden,Inside);
        return FFileHelper::SaveStringToFile(Sheet,*(FPaths::ProjectSavedDir()/(Tag+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && !Inside;
    }
    // Approach authored walls from the clear side and use the same swept
    // chassis as a live game. This catches stale instance indices, walls
    // sharing a collision group and contacts missed at the bumper.
    static bool Impacts(UWorld* World)
    {
        using V=FVector;
        using Motor=ANightBuggy;
        auto* State=World->GetGameState<ANightState>();
        if(!State)return false;
        State->Phase=ENightPhase::Battle;
        auto* Land=State->Prepare();
        if(!Land || !Land->Ready())return false;
        FActorSpawnParameters Args;
        Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Pilot=World->SpawnActor<ANightFighter>(V(0,0,80000),FRotator::ZeroRotator,Args);
        Pilot->Enter(TEXT("driver"),TEXT("Pilot"),TEXT("sol"),true,752);
        Pilot->Gliding=false;
        Pilot->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        int Errors=0,Count=0,Through=0,Glancing=0,Reinforced=0,StairStops=0;
        FString Report=TEXT("capacity,hz,panel,type,x,y,z,heading,pace,HP,loss,carHP,exitSpeed,advance,open,clear,secondWall\n");
        for(int Seats:{1,2,4})
        for(int Hz:{24,30,60,120})
        for(int Test:{0,1,2,3})
        {
            const ENightPart Material=Test==3?ENightPart::Masonry:ENightPart::Timber;
            const int Strength=FNightArchitecture::Strength(Material);
            const int Pace=Test==0?253:Test==1?1090:Motor::Limit;
            const V Bounds=NightCabin::Bounds(Seats);
            const auto Shape=FCollisionShape::MakeBox(Bounds);
            const float Dt=1.f/Hz;
            const bool Punch=Test==2;
            int Attempts=0;
            for(const auto& Wall:Land->Obstacles)
            {
                if(Wall.Gone || Wall.Panel==INDEX_NONE || Wall.Extent.Z<93. ||
                    FMath::Max(Wall.Extent.X,Wall.Extent.Y)<125. || FMath::Min(Wall.Extent.X,Wall.Extent.Y)>29. ||
                    Wall.Rotation.GetUpVector().Z<.999)continue;
                const int Id=Wall.Panel;
                auto& P=Land->Architecture.Panels[Id];
                if(P.Type!=Material || P.Remaining!=Strength || P.Paving || P.Bedrock)continue;
                for(double Side:{1.,-1.})
                {
                    const bool Across=Wall.Extent.X<Wall.Extent.Y;
                    const V Out=Side*(Across?Wall.Rotation.GetForwardVector():Wall.Rotation.GetRightVector());
                    const V SideAt=Wall.Center+Out*(Bounds.X+(Across?Wall.Extent.X:Wall.Extent.Y)+FMath::Min(12.,Pace*Dt*.49));
                    const V Start=ANightIsland::At(SideAt.X,SideAt.Y,2.);
                    if(Start.Z<82 || FMath::Abs(Start.Z+79.-Wall.Center.Z)>Wall.Extent.Z-20. ||
                        ANightIsland::Normal(Start.X,Start.Y).Z<.999)continue;
                    const FRotator Angle(0,(-Out).Rotation().Yaw,0);
                    const V Front=Start+V(0,0,79.);
                    FHitResult Hit;
                    if(!World->SweepSingleByChannel(Hit,Front,Front-Out*90.,Angle.Quaternion(),ECC_Pawn,Shape) ||
                        !Hit.IsValidBlockingHit() || Land->Breakable(Hit)!=Id || (Hit.ImpactNormal|Out)<.996)continue;
                    auto* Car=World->SpawnActor<Motor>(Start,Angle,Args);
                    Car->SetLayout(Seats);
                    double Ground=0;
                    FRotator Grade;
                    float Suspension[4];
                    int Wheels=0;
                    Car->SampleWheels(Start,Angle.Yaw,Ground,Grade,Suspension,Wheels);
                    // Baseline requires four grounded wheels and no overlap
                    // when the car banks onto the local terrain plane.
                    if(Wheels!=4 || FMath::Abs(Ground-Start.Z)>4. || FMath::Abs(Grade.Pitch)>1.5 || FMath::Abs(Grade.Roll)>1.5 ||
                        World->OverlapBlockingTestByChannel(Start+Grade.RotateVector(V(0,0,79)),Grade.Quaternion(),ECC_Pawn,Shape,
                            FCollisionQueryParams(SCENE_QUERY_STAT(CrashFixture),false,Car)))
                    {Car->Destroy();continue;}
                    ++Attempts;
                    Car->Driver=Pilot;
                    Pilot->Ride=Car;
                    Car->Pace=Pace;
                    const float Before=Car->HP;
                    Car->SetPedals(Motor::Gas);
                    Car->Tick(Dt);
                    const int Loss=Strength-P.Remaining;
                    const bool Broken=!Land->Architecture.IsLive(Id);
                    const float Step=FMath::Min(Dt,.016667f);
                    const int Expected=Motor::ImpactDamage(FMath::Min(float(Motor::Limit),Pace+Step*(1020.f-365.f*Pace/Motor::Limit)),Seats);
                    bool Clear=true;
                    for(int Index:P.Boxes)Clear&=Land->Obstacles[Index].Gone==Punch && Land->CheckBody(Index,!Punch);
                    // An adjacent stone jamb can share the bumper at
                    // the seam. A stairwell can also stop the car beyond the
                    // opening. Check each surviving barrier independently
                    // and require the original wall to be completely gone.
                    int Second=INDEX_NONE;
                    if(Punch && Car->FirstBlock.IsSet())
                    {
                        const int Extra=Car->FirstBlock.GetValue();
                        if(Extra!=Id && Land->Architecture.IsLive(Extra))
                        {
                            const auto& Partner=Land->Architecture.Panels[Extra];
                            if(Partner.Type==ENightPart::Masonry && Partner.Strength==260 &&
                                Partner.Remaining==Partner.Strength-Expected && Car->Speed()<=0.f)
                                Second=Extra;
                            // The stairwell is set back behind the wall. Require a
                            // new sweep to confirm the obstacle independently,
                            // and charge only the residual normal speed.
                            if(Partner.Type==ENightPart::Stair && !Partner.Paving && !Partner.Bedrock &&
                               Partner.Strength==FNightArchitecture::Strength(ENightPart::Stair) && Car->Speed()<=0.f)
                            {
                                FHitResult Follow;
                                const int Reduced=Motor::ImpactDamage(Car->BlockSpeed,Seats);
                                if(Reduced>0 && Reduced<Expected && Partner.Remaining==Partner.Strength-Reduced &&
                                   World->SweepSingleByChannel(Follow,Front,Front-Out*90.,Angle.Quaternion(),ECC_Pawn,Shape,
                                        FCollisionQueryParams(SCENE_QUERY_STAT(CrashStep),false,Car)) &&
                                   Follow.IsValidBlockingHit() && Land->Breakable(Follow)==Extra &&
                                   Follow.Distance>Hit.Distance+8. && (Follow.ImpactNormal|Out)>.996)
                                {
                                    ++StairStops;
                                    Second=Extra;
                                    UE_LOG(LogTemp,Display,TEXT("Impact step %d follows %d by %.1f cm at %.2f cm/s. %d damage and %d HP left."),
                                        Extra,Id,Follow.Distance-Hit.Distance,Car->BlockSpeed,Reduced,Partner.Remaining);
                                }
                            }
                        }
                    }
                    const bool Opened=Punch && Clear && Broken;
                    bool Good=Clear && Broken==Punch && (Punch || FMath::Abs(Loss-Expected)<=1);
                    if(Punch)
                    {
                        Good&=(Car->Speed()>800.f || Second!=INDEX_NONE) && Car->Speed()<Pace && Car->HP<Before;
                        if(Opened && Second==INDEX_NONE)++Through;
                        if(Opened && Second!=INDEX_NONE)
                        {
                            // In addition to the composite hit, run the
                            // full quota through unobstructed weak walls.
                            ++Reinforced;
                            --Attempts;
                        }
                    }
                    else Good&=Car->Speed()<=26.f && (Test==0?Car->HP==Before:Car->HP<Before);
                    const double Advance=(Start-Car->Hub)|Out;
                    Report+=FString::Printf(TEXT("%d,%d,%d,%d,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%d,%.2f,%.2f,%d,%d,%d\n"),
                        Seats,Hz,Id,int(Material),Start.X,Start.Y,Start.Z,Angle.Yaw,Pace,Strength,Loss,Car->HP,Car->Speed(),Advance,int(Broken),int(Clear),Second);
                    ++Count;
                    if(!Good)
                    {
                        ++Errors;
                        FHitResult Follow;
                        if(World->SweepSingleByChannel(Follow,Front,Front-Out*90.,Angle.Quaternion(),ECC_Pawn,Shape,
                            FCollisionQueryParams(SCENE_QUERY_STAT(CrashFollow),false,Car)))
                        {
                            const int After=Land->Breakable(Follow);
                            const auto* Source=Land->Architecture.Panels.IsValidIndex(After)?&Land->Architecture.Panels[After]:nullptr;
                            UE_LOG(LogTemp,Display,TEXT("Impact inspection %d follow %d material %d paving %d bedrock %d hp %d/%d at %.3f delta %.3f shape %s item %d same %d"),
                                Id,After,Source?int(Source->Type):-1,Source?int(Source->Paving):0,Source?int(Source->Bedrock):0,
                                Source?Source->Remaining:0,Source?Source->Strength:0,Follow.Distance,Follow.Distance-Hit.Distance,*GetNameSafe(Follow.GetComponent()),Follow.Item,
                                Car->FirstBlock.IsSet() && Car->FirstBlock.GetValue()==After?1:0);
                        }
                        UE_LOG(LogTemp,Error,TEXT("Impact failed %d Hz %d seats panel %d test %d speed %.2f expected %d loss %d wall %d car %d clear %d"),
                            Hz,Seats,Id,Test,Car->Speed(),Expected,Loss,P.Remaining,Car->HP,int(Clear));
                    }
                    Pilot->Ride=nullptr;
                    Car->Driver=nullptr;
                    Car->Destroy();
                    break;
                }
                if(Attempts>=4)break;
            }
            if(Attempts<4)
            {
                ++Errors;
                UE_LOG(LogTemp,Error,TEXT("Missing %d seats %d Hz test %d, found %d walls"),Seats,Hz,Test,Attempts);
            }
            if(Test==2 && Motor::ImpactDamage(Pace*.5,Seats)<Strength && Motor::ImpactDamage(Pace,Seats)>=Strength)++Glancing;
        }
        // No terrain in this strip of sky. The car and capsule are the
        // actual collision bodies and the sweeps run at the live substep.
        int Passed=0;
        for(const int Seats:{1,2,4})for(const int Hz:{30,60,120})
        {
            int Last=0;
            double Prior=0.;
            for(const int Pace:{-900,610,1500,2200,3050})
            {
                const double Sign=Pace<0?-1.:1.;
                const V Start(9400+double(Passed)*2200,0,84000.);
                auto* Car=World->SpawnActor<Motor>(Start,FRotator::ZeroRotator,Args);
                Car->SetLayout(Seats);
                const V At=Start+V(Sign*(NightCabin::Bounds(Seats).X+41.),0,86);
                auto* Target=World->SpawnActor<ANightFighter>(At,FRotator::ZeroRotator,Args);
                Target->Enter(TEXT("walker"),TEXT("Walker"),TEXT("sol"),true,813);
                Target->Gliding=false;
                Target->Shield=Target->Health=100;
                Car->Pace=Pace;
                Car->Driver=Pilot;
                Pilot->Ride=Car;
                Car->Air=true;
                Car->SetPedals(Pace<0?Motor::Back:Motor::Gas);
                Car->Tick(1.f/Hz);
                const auto Kick=Target->GetCharacterMovement()->PendingLaunchVelocity;
                const int Damage=200-Target->Shield-Target->Health;
                const float After=Car->Pace;
                bool Ok=Damage>0 && Damage<200 && Kick.X*Sign>0. && Kick.Z>0. &&
                    After*Sign>FMath::Abs(Pace)*.70 && After*Sign<FMath::Abs(Pace);
                if(Pace>0)
                {
                    Ok&=Damage>Last && Kick.Size()>Prior;
                    Last=Damage;
                    Prior=Kick.Size();
                }
                // The pawn has not processed its launch yet. No repeat
                // damage and no instantaneous stop on the next sweep.
                Car->Tick(1.f/Hz);
                Ok&=Damage==200-Target->Shield-Target->Health && Car->Pace*Sign>FMath::Abs(Pace)*.64;
                if(!Ok)++Errors;else ++Passed;
                UE_LOG(LogTemp,Display,TEXT("Impact runner %d seats %d Hz %d in %.1f out %d hit %.1f ahead %.1f up OK %d"),
                    Seats,Hz,Pace,After,Damage,Kick.X,Kick.Z,int(Ok));
                Pilot->Ride=nullptr;
                Car->Driver=nullptr;
                Target->Destroy();
                Car->Destroy();
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Impact runners passed %d of 45"),Passed);
        // Keep pedestrians, allies and solid obstacles distinct in the
        // very same substep. Never let a cleared capsule hide a wall.
        int Checks=0;
        for(const int Seats:{1,2,4})for(int Case=0;Case<6;++Case)
        {
            const V Start(3500.+2200.*Checks,9800.,80000.);
            const V Bounds=NightCabin::Bounds(Seats);
            auto* Car=World->SpawnActor<Motor>(Start,FRotator::ZeroRotator,Args);
            Car->SetLayout(Seats);
            const bool Slow=Case==0,Edge=Case==1,Friend=Case==2,Overlap=Case==3,Wall=Case==4,Pair=Case==5;
            auto Place=[&](double Y)
            {
                const V At=Start+V(Bounds.X+(Edge?26.:Overlap?31.:39.),Y,86.);
                auto* Target=World->SpawnActor<ANightFighter>(At,FRotator::ZeroRotator,Args);
                Target->Enter(Y<0.?TEXT("other"):TEXT("walker"),TEXT("Walker"),TEXT("sol"),true,813);
                Target->Gliding=false;
                Target->Shield=Target->Health=100;
                Target->BotSquad=Friend?7:8;
                return Target;
            };
            auto* Target=Place(Edge?Bounds.Y+31.:55.);
            auto* Other=Pair?Place(-55.):nullptr;
            AActor* Stop=nullptr;
            if(Wall)
            {
                Stop=World->SpawnActor<AActor>();
                auto* Shape=NewObject<UBoxComponent>(Stop);
                Shape->SetMobility(EComponentMobility::Static);
                Shape->SetBoxExtent(V(15.,23.,170.));
                Shape->SetWorldLocation(Start+V(Bounds.X+24.,-55.,79.));
                Shape->SetCollisionProfileName(TEXT("BlockAll"));
                Shape->SetGenerateOverlapEvents(false);
                Shape->RegisterComponent();
            }
            Pilot->BotSquad=7;
            Car->Pace=Slow?245.f:1500.f;
            Car->Driver=Pilot;
            Pilot->Ride=Car;
            Car->Air=true;
            Car->SetPedals(Motor::Gas);
            Car->Tick(1.f/60.f);
            const auto Kick=Target->GetCharacterMovement()->PendingLaunchVelocity;
            const int Damage=200-Target->Shield-Target->Health;
            const float After=Car->Pace;
            bool Ok=false;
            if(Slow)Ok=!Damage && Kick.X>0. && After>170 && After<245;
            if(Edge)Ok=Damage>0 && Damage<48 && Kick.Y>0. && After>1300 && After<1500;
            if(Friend || Overlap)Ok=!Damage && Kick.IsNearlyZero() && After>1450;
            if(Wall)Ok=Damage>48 && Car->FirstBlock.IsSet() && Car->Hub.X-Start.X<10. && After<1000;
            if(Pair)Ok=Damage>0 && Other->Shield<100 && After>900 && After<1190;
            UE_LOG(LogTemp,Display,TEXT("Impact case %d seats %d out %.0f damage %d push %.1f,%.1f OK %d"),
                Case,Seats,After,Damage,Kick.X,Kick.Y,int(Ok));
            if(!Ok)++Errors;
            ++Checks;
            Pilot->Ride=nullptr;
            Car->Driver=nullptr;
            Target->Destroy();
            if(Other)Other->Destroy();
            if(Stop)Stop->Destroy();
            Car->Destroy();
        }
        Pilot->Destroy();
        FString Name(TEXT("Impacts"));
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Name);
        if(Name!=FPaths::GetCleanFilename(Name))return false;
        UE_LOG(LogTemp,Display,TEXT("Impact course %d walls, %d breaches, %d masonry stops after timber, %d glancing checks, %d failures, %d stair stops"),Count,Through,Reinforced-StairStops,Glancing,Errors,StairStops);
        return FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
            !Errors && Count==192+Reinforced && Through==48 && Glancing==12;
    }
    // Discover waist-high cover in the actual match layout. Records can
    // be replayed from either direction with any performer and camera.
    static bool Rails(UWorld* World)
    {
        using V=FVector;
        auto* State=World->GetGameState<ANightState>();
        if(!State)return false;
        State->Phase=ENightPhase::Battle;
        auto* Land=State->Prepare();
        if(!Land || !Land->Ready())return false;
        FString Report;
        int Count=0;
        const bool Tall=FParse::Param(FCommandLine::Get(),TEXT("NightHighVault"));
        for(const auto& Wall:Land->Obstacles)
        {
            if(Wall.Gone || Wall.Panel==INDEX_NONE || Wall.Extent.Z<32. || Wall.Extent.Z>(Tall?145.:80.) ||
                FMath::Max(Wall.Extent.X,Wall.Extent.Y)<64. || FMath::Min(Wall.Extent.X,Wall.Extent.Y)>77. ||
                Wall.Rotation.GetUpVector().Z<.999)continue;
            for(double Hand:{1.,-1.})
            {
                const V Out=Hand*(Wall.Extent.X<Wall.Extent.Y?Wall.Rotation.GetForwardVector():Wall.Rotation.GetRightVector());
                const V Lip=Wall.Center+Out*FMath::Min(Wall.Extent.X,Wall.Extent.Y);
                const V From=Lip+Out*855.;
                const V Start=ANightIsland::At(From.X,From.Y);
                const double Height=Wall.Center.Z+Wall.Extent.Z-Start.Z;
                if(Start.Z<45. || (Tall?(Height<=146. || Height>238.):(Height<70. || Height>146.)))continue;
                const V End=Start-Out*1320.;
                const V Rise(0,0,115.);
                const auto Feet=FCollisionShape::MakeCapsule(39.,86.);
                if(World->SweepTestByChannel(Start+Rise,Start+Rise-Out*805.,FQuat::Identity,ECC_Pawn,Feet) ||
                   World->SweepTestByChannel(Start+Rise-Out*715.+V(0,0,Height),End+Rise+V(0,0,Height),FQuat::Identity,ECC_Pawn,Feet))continue;
                bool Good=true;
                for(double Distance:{0.,200.,370.,520.,810.,1070.,1260.})
                {
                    const V Probe=Start-Out*Distance;
                    FHitResult Hit;
                    Good&=World->LineTraceSingleByChannel(Hit,Probe+V(0,0,Tall?275:200),Probe-V(0,0,35),ECC_Pawn) &&
                        Hit.ImpactNormal.Z>.87 && FMath::Abs(Hit.ImpactPoint.Z-Start.Z)<22.;
                }
                if(!Good)continue;
                Report+=FString::Printf(TEXT("v%d_%d,%.4f,%.4f,%.6f,1270\n"),Wall.Panel,Count,Start.X,Start.Y,(-Out).Rotation().Yaw);
                ++Count;
            }
        }
        FString Name(TEXT("Rails"));
        FParse::Value(FCommandLine::Get(),TEXT("NightOut="),Name);
        if(Name!=FPaths::GetCleanFilename(Name))return false;
        UE_LOG(LogTemp,Display,TEXT("Found %d low walls"),Count);
        return FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/(Name+TEXT(".csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Count>0;
    }
    static bool Run(UWorld* World)
    {
        if(FParse::Param(FCommandLine::Get(),TEXT("NightVaultScan")))return Rails(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightCrash")))return Impacts(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightDoorLens")))return DoorView(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPickHills")))return Courses(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightSunDrive")))return SunDrive(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightGradeTour")))return Roads(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightSwitchbacks")))return Switchbacks(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightBankDoors")))return BankDoors(World);
        if(FParse::Param(FCommandLine::Get(),TEXT("NightParkingTour")))return Parking(World);
        using V=FVector;
        using Motor=ANightBuggy;
        int Total=0,Bad=0;
        auto* Arena=World->SpawnActor<AActor>();
        const V Origin(0,0,40399.);
        auto Box=[&](V Center,V Extent,FRotator Rot=FRotator::ZeroRotator)
        {
            auto* Shape=NewObject<UBoxComponent>(Arena);
            Shape->SetMobility(EComponentMobility::Static);
            Shape->SetBoxExtent(Extent);
            Shape->SetWorldLocationAndRotation(Center+Origin,Rot);
            Shape->SetCollisionProfileName(TEXT("BlockAll"));
            Shape->SetGenerateOverlapEvents(false);
            Shape->RegisterComponent();
            return Shape;
        };
        Box(V(0,0,-60),V(20000,8400,60));
        Box(V(7380,0,190),V(20,720,190));
        auto Spawn=[&](V From)
        {
            auto* Hero=World->SpawnActor<ANightFighter>(Origin+From,FRotator::ZeroRotator);
            Hero->Enter(TEXT("driver"),TEXT("Pilot"),TEXT("sol"),true,752);
            Hero->Gliding=false;
            Hero->Travel()->StopMovementImmediately();
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            Hero->Travel()->GravityScale=1.31f;
            return Hero;
        };
        for(int Hz:{24,30,60,120,144})
        {
            const float Dt=1.f/Hz;
            auto* Car=World->SpawnActor<Motor>(Origin+V(0,0,2),FRotator::ZeroRotator);
            auto* Hero=Spawn(V(0,-190,90.2));
            auto* Rival=Spawn(V(-570,0,90.2));
            auto Check=[&](bool OK,const TCHAR* Label)
            {
                ++Total;
                if(OK)return;
                ++Bad;
                UE_LOG(LogTemp,Error,TEXT("Garage %d Hz failed %s xy %.1f %.1f speed %.1f hp %d"),Hz,Label,Car->Hub.X,Car->Hub.Y,Car->Pace,Car->HP);
            };
            auto Step=[&](int N,uint8 Keys)
            {
                for(int I=0;I<N;++I)
                {
                    Car->SetPedals(Keys);
                    Car->Tick(Dt);
                }
            };
            // The same pull over one wheel step must buy the same
            // forecast distance even if an input divides the step.
            {
                FNightRunUp Run;
                constexpr float Span=FNightRunUp::Step;
                const float First=FMath::Min(Span,Dt*.35f);
                constexpr float Speed=500.f;
                constexpr float Gain=18.f;
                const float Mid=Speed+Gain*(First/Span);
                Run.Advance(Speed,Mid,First);
                Run.Advance(Mid,Speed+Gain,Span-First);
                const float Travel=Mid*First+(Speed+Gain)*(Span-First);
                Check(Run.Gap>0.f && FMath::IsNearlyEqual(Travel+Run.Gap,(Speed+Gain)*Span,.0001f),
                    TEXT("a split pull has the same forecast range"));
                Run.Advance(Speed+Gain,Speed,First);
                Check(Run.Gap==0.f,TEXT("slowing clears the run-up"));
                Run.Advance(0.f,Gain,Span);
                Check(Run.Gap==0.f,TEXT("a full step needs no adjustment"));
                Run.Advance(-Gain,0.f,First);
                Check(Run.Gap==0.f,TEXT("reverse adds no run-up"));
                const int Mark=FMath::RoundToInt(Motor::RampKmh/.036);
                Check(Motor::AtRampSpeed(Mark-.49) && !Motor::AtRampSpeed(Mark-.51),
                    TEXT("forecast uses the same cm/s rounding as the motor"));
            }
            {
                FNightRampPrediction View;
                constexpr float TickSpan=FNightRunUp::Step;
                Check(View.Travel(TickSpan,410.,1800.)==TickSpan && !View.Easing,
                    TEXT("an early approach retains its full travel"));
                View.Receive(3);
                View.BeginTick(3);
                View.Receive(3);
                View.Receive(3);
                Check(View.Ready==0 && View.Shown==3,TEXT("replayed packets cannot acknowledge a new call"));
                double Left=180.;
                for(int J=0;J<36;++J)Left-=1800.*View.Travel(TickSpan,Left,1800.);
                Check(View.Easing && Left>0. && Left<10.,TEXT("an unconfirmed bumper approaches the lip without crossing"));
                View.BeginTick(3);
                Check(View.Ready==3,TEXT("the next driver tick can cross"));
                View.Receive(-3);
                Check(!View.Ready && !View.Shown,TEXT("changing outcome revokes the old call immediately"));
                View.BeginTick(-3);
                View.BeginTick(-3);
                Check(View.Ready==-3,TEXT("short runs follow the same notice rule"));
                View.Receive(0);
                Check(!View.Ready && !View.Shown,TEXT("leaving the approach clears the decision"));
                Check(View.Travel(TickSpan,-1.,1800.)==0.f && View.Travel(TickSpan,0.,-150.)==TickSpan,
                    TEXT("no extra forward travel at the lip and no restriction on backing out"));
            }
            // A delayed frame straddles a turn and brake, with a repeated
            // datagram, sequence wrap, and then a new owner for this seat.
            {
                FNightSteeringHistory Tape;
                Tape.Record(4,Motor::Gas);
                Tape.LocalTime=.09;
                Tape.Record(4,Motor::Gas);
                Tape.LocalTime=.17;
                Tape.Record(4,Motor::Gas|Motor::Left);
                Tape.LocalTime=.31;
                Tape.Record(4,Motor::Brake);
                Tape.LocalTime=.42;
                float Throttle=0.f,Corner=0.f,Stop=0.f;
                auto Replay=[&](uint8 Keys,float Time)
                {
                    ((Keys&Motor::Brake)?Stop:((Keys&Motor::Left)?Corner:Throttle))+=Time;
                };
                Check(Tape.Replay(4,120,Replay) && FMath::IsNearlyEqual(Throttle,.05f) &&
                    FMath::IsNearlyEqual(Corner,.14f) && FMath::IsNearlyEqual(Stop,.11f),TEXT("input replay order"));
                Check(!Tape.Replay(3,0,Replay),TEXT("old driver inputs discarded"));
                Tape.Record(5,Motor::Gas);
                Check(Tape.Changes.Num()==1 && Tape.LocalTime==0.,TEXT("new seat drops old steering"));
                FNightSteeringHistory Start;
                Start.Record(7,0);
                Start.LocalTime=.1;
                Start.Record(7,Motor::Gas,.3);
                Start.Record(7,Motor::Gas,.35);
                Check(NightWheelTime(Start.AtInput())==400 && Start.HeldMs()==0,TEXT("new gas follows a parked hitch"));
                float Premature=0.f;
                Start.Replay(7,100,[&](uint8,float Time){Premature+=Time;});
                Check(Premature==0.f,TEXT("no unelapsed history on the first frame"));
                Start.LocalTime=.45;
                float Powered=0.f,Idle=0.f;
                Start.Replay(7,100,[&](uint8 Keys,float Time){(Keys?Powered:Idle)+=Time;});
                Check(Start.HeldMs()==50 && FMath::IsNearlyEqual(Powered,.05f) && FMath::IsNearlyEqual(Idle,.3f),
                    TEXT("replay keeps the idle part of a stalled start"));
                FNightSteeringBuffer Timeline;
                uint8 Pedals=0;
                Timeline.Accept(5,65512,0,Motor::Gas,Pedals);
                float Left=0.f;
                for(int I=0;I<90;++I)
                {
                    // Cross the uint16 wrap, then lose the first turn packet.
                    if(I==20)Timeline.Accept(5,146,30,Motor::Gas|Motor::Left,Pedals);
                    if(I==33)Timeline.Accept(5,318,0,Motor::Gas,Pedals);
                    for(float Remaining=.01f;Remaining>.00001f;)
                    {
                        const float Span=Timeline.Step(Remaining,Pedals);
                        if(Pedals&Motor::Left)Left+=Span;
                        Remaining-=Span;
                    }
                }
                Check(FMath::Abs(Left-.202f)<.001f,TEXT("late steering stays on the input timeline"));
                // The seat can be idle for a long frame before W. In a
                // network run, a 251 ms lead got clipped to 150 ms and
                // replay applied the extra 101 ms of throttle twice.
                for(int Lead:{251,-157})
                {
                    constexpr uint16 Press=65520;
                    auto& Buffer=Car->Inputs;
                    Buffer.Reset();
                    Buffer.Ticket=8;
                    Buffer.Cursor=.001*(int(Press)-Lead);
                    Car->QueuePedals(Motor::Gas,8,Press,0);
                    Check(Buffer.Pending.Num()==1 && NightWheelTime(Buffer.Pending[0].At)==Press,
                        TEXT("parked throttle starts at the driver timestamp"));
                    Car->QueuePedals(Motor::Gas,8,17,33);
                    Check(Buffer.Pending.Num()==1 && NightWheelTime(Buffer.Pending[0].At)==Press,
                        TEXT("repeated throttle leaves the queued start intact"));
                    uint8 Held=0;
                    float Running=0.f;
                    for(float Elapsed=0.f;Elapsed<.36f;)
                    {
                        if(Elapsed>=.21f && Buffer.Pending.IsEmpty() && Held==Motor::Gas)
                            Buffer.Accept(8,184,0,Motor::Brake,Held);
                        const float Span=Buffer.Step(Dt,Held);
                        Elapsed+=Span;
                        if(Held==Motor::Gas)Running+=Span;
                    }
                    Check(Held==Motor::Brake && FMath::Abs(Running-.2f)<.001f,
                        TEXT("braking preserves powered time across clock wrap"));
                }
                Car->Inputs.Reset();
                FNightMotorSmoothing Spring;
                V Error(230.,-45.,5.);
                FRotator Lean(0.,21.,0.);
                double PeakCorrection=0.;
                for(int I=0;I<Hz;++I)
                {
                    const V Was=Error;
                    Spring.Step(Dt,Error,Lean,true);
                    PeakCorrection=FMath::Max(PeakCorrection,V::Dist(Was,Error));
                }
                Check(PeakCorrection<18.01,TEXT("correction stays bounded across long frames"));
                Check(Error.Size()<.03 && Lean.IsNearlyZero(.003),TEXT("car correction settles at rest"));
                Spring.Reset();
                Error=V(160.,0.,0.);
                for(int I=0;I<4;++I)
                {
                    const double Seen=Error.X;
                    Spring.Step(.12f,Error,Lean,true,128.);
                    Check(Error.X>=0. && Error.X+128.-Seen>=38.,TEXT("short run keeps moving toward the rail"));
                }
                Check(Error.X<5.,TEXT("no camera lunge through the sill"));
            }
            // Collect real supplies on the authority, including a full
            // reserve. At Legendary allow ammo only if it can be used.
            for(int Kind=0;Kind<=NightRules::Sniper;++Kind)
            {
                auto& Slot=Rival->Gear[Kind];
                const auto& Base=NightRules::Gun(Kind);
                int ExpectedMagazine=Base.Magazine;
                for(int Level=0;Level<=NightRules::MaxTier;++Level)
                {
                    Rival->NextAction=0.f;
                    auto* Item=World->SpawnActor<ANightSupply>(Rival->GetActorLocation()+V(0,82,-90),FRotator::ZeroRotator);
                    Item->Kind=Kind;
                    Check(Rival->Usable(Kind),TEXT("can claim duplicate"));
                    Rival->Pickup(Item);
                    Check(!IsValid(Item) && Slot.Equipped && Slot.Tier==Level,TEXT("pickup changes tier"));
                    Slot.Spare=Base.Supply*4;
                    const auto Stats=NightRules::RankedGun(Kind,Slot.Tier);
                    Check(FMath::IsNearlyEqual(Stats.Impact(1.f),Base.Damage*(1.f+.08f*Level),.0001f),TEXT("tier damage"));
                    if(Level>0)
                    {
                        // Only the advertised part changes at this tier. A normal pickup
                        // supplies the extra magazine capacity but never refills spent rounds.
                        using PartType=NightRules::EPart;
                        const auto Part=NightRules::Part(Kind,Level);
                        const auto Prior=NightRules::RankedGun(Kind,Level-1);
                        const auto Rate=[&](PartType Type){return Part.Type==Type?Part.Amount/100.f:0.f;};
                        if(Part.Type==PartType::Magazine)ExpectedMagazine+=Part.Amount;
                        Check(!Part.Benefit().IsEmpty() && Stats.Magazine==ExpectedMagazine &&
                            FMath::IsNearlyEqual(Stats.Reload,Prior.Reload*(1.f-Rate(PartType::Reload)),.0001f) &&
                            FMath::IsNearlyEqual(Stats.Spread,Prior.Spread*(1.f-Rate(PartType::Spread)),.0001f) &&
                            FMath::IsNearlyEqual(Stats.Interval,Prior.Interval*(1.f-Rate(PartType::Cycle)),.0001f) &&
                            FMath::IsNearlyEqual(Stats.Falloff,Prior.Falloff*(1.f+Rate(PartType::Range)),.01f) &&
                            Stats.Rangefinder==(Prior.Rangefinder || Part.Type==PartType::Finder) &&
                            Stats.Optic==(Prior.Optic || Part.Type==PartType::Optic) &&
                            FMath::IsNearlyEqual(FMath::Tan(FMath::DegreesToRadians(.5f*Stats.Lens))*(1.f+Rate(PartType::Optic)),
                                FMath::Tan(FMath::DegreesToRadians(.5f*Prior.Lens)),.0001f),TEXT("advertised tier effect"));
                    }
                    Check(Slot.Loaded==ExpectedMagazine-(Level>0?1:0),TEXT("duplicate preserves spent rounds"));
                    if(Level==0)--Slot.Loaded;
                }
                Check(!Rival->Usable(Kind),TEXT("full legendary"));
                --Slot.Spare;
                Check(Rival->Usable(Kind),TEXT("legendary can take ammo"));
            }
            FNightGunfire Cues;
            Cues.Hear(V(0,105,0),0.f);
            Cues.Hear(V(0,NightRules::ShotRange+1,0),0.f);
            Check(Cues.Bursts.IsEmpty(),TEXT("bearing range"));
            Cues.Hear(V(-5200,20,0),0.f);
            Cues.Hear(V(-5200,-20,0),.1f);
            Check(Cues.Bursts.Num()==1 && Cues.Bursts[0].At==.1f,TEXT("merged shots"));
            Cues.Hear(V(0,56500,0),.2f);
            Check(Cues.Bursts.Num()==2 && FMath::IsNearlyEqual(Cues.Bursts.Last().Yaw,90.,.01),TEXT("east shot"));
            Check(Cues.Bursts.Num()==2 && Cues.Bursts[0].Strength>.90f &&
                Cues.Bursts[1].Strength<.30f && Cues.Bursts[1].Strength>.15f,TEXT("gunfire distance contrast"));
            Cues.Hear(V(0,-15500,0),3.f);
            Check(Cues.Bursts.Num()==1 && FMath::IsNearlyEqual(Cues.Bursts[0].Yaw,-90.,.01),TEXT("bearing lifetime"));
            Check(!Car->Board(*Rival),TEXT("out of range"));
            auto* Wall=Box(V(0,-138,114),V(80,4,114));
            Check(!Car->Board(*Hero),TEXT("through wall"));
            Wall->DestroyComponent();
            FNightVideo Details;
            Details.Draft=Details.Current;
            Details.Pick(TEXT("video.tracks"));
            Check(!Details.Draft.Tracks && Details.Draft.Scenery && Details.Current.Tracks,TEXT("draft tracks only"));
            Details.Pick(TEXT("video.scenery"));
            Check(!Details.Draft.Scenery && Details.Draft.Flecks,TEXT("cloth independent of air"));
            Details.Pick(TEXT("video.scenery"));
            Details.Pick(TEXT("video.tracks"));
            Check(!Details.Changed(),TEXT("reversible details"));
            FPostProcessSettings Air;
            const V Snow=ANightIsland::At(-56000,51900,223);
            const V Wheat=ANightIsland::At(128100,36625,230);
            NightWeather::Grade(Air,Snow,true);
            Check(Air.bOverride_ColorGain && Air.ColorGain.Z>Air.ColorGain.X,TEXT("cool mountain"));
            NightWeather::Grade(Air,Wheat,true);
            const auto Warm=Air.ColorGain;
            NightWeather::Grade(Air,Wheat,true);
            Check(Warm.X>Warm.Z && Warm==Air.ColorGain,TEXT("stable downs grade"));
            NightWeather::Grade(Air,Wheat+V(0.,0.,12000.),true);
            Check(Air.ColorGain==FVector4(1.,1.,1.,1.),TEXT("neutral above cloud"));
            NightWeather::Grade(Air,Snow,false);
            Check(!Air.bOverride_ColorGain && !Air.bOverride_ColorGamma,TEXT("ungraded camera"));
            FMinimalViewInfo Foot,Seat;
            Hero->CalcCamera(Dt,Foot);
            Check(ANightBuggy::Nearby(*Hero)==Car && Car->Board(*Hero),TEXT("enter"));
            Hero->CalcCamera(Dt,Seat);
            const auto& A=Foot.PostProcessSettings;
            const auto& B=Seat.PostProcessSettings;
            Check(Seat.PostProcessBlendWeight==Foot.PostProcessBlendWeight && B.bOverride_AutoExposureBias &&
                A.AutoExposureBias==B.AutoExposureBias && A.BloomIntensity==B.BloomIntensity &&
                A.ColorContrast==B.ColorContrast && A.ColorSaturation==B.ColorSaturation &&
                A.MotionBlurAmount==B.MotionBlurAmount,TEXT("seat grade"));
            Check(Hero->Ride==Car && Car->Driver==Hero && Hero->HandsBusy() && Hero->Travel()->MovementMode==MOVE_None,TEXT("seat"));
            Rival->SetActorLocation(Origin+V(0,176,90.2),false);
            Check(!Car->Board(*Rival),TEXT("exclusive"));
            Rival->Destroy();
            Step(Hz*3,Motor::Gas);
            Check(NightWind::Travel(*Hero).X>2160.,TEXT("driver feels road speed"));
            {
                TGuardValue<bool> HoldAim(Hero->IsAiming,true);
                Check(NightWind::Travel(*Hero).IsZero(),TEXT("no streaks during aim"));
            }
            {
                TGuardValue<float> HoldLens(Hero->LocalZoom,.3f);
                Check(NightWind::Travel(*Hero).IsZero(),TEXT("no streaks during zoom out"));
            }
            const double Straight=Car->Hub.X;
            Check(Straight>=3550. && Straight<=4400. && Car->Speed()>2160.f && FMath::Abs(Car->Hub.Z-Origin.Z-2.)<1.,TEXT("accelerate"));
            Step(Hz*2,Motor::Gas);
            // A solid head-on strike should leave the nose short of the
            // barrier with a few metres of suspension recoil.
            Check(Car->Hub.X<7178. && Car->Hub.X>6680. && Car->HP<Motor::MaxHP && Car->HP>0 && Car->FirstBlock.IsSet(),TEXT("barrier"));
            Step(Hz,Motor::Back);
            Check(NightWind::Travel(*Hero).X<-755.,TEXT("reverse airflow"));
            Check(Car->Pace<-755. && Car->Hub.X<6900.,TEXT("reverse"));
            Step(Hz,Motor::Brake);
            Check(FMath::Abs(Car->Pace)<1.f,TEXT("brake"));
            Step(Hz,Motor::Back|Motor::Right);
            Check(Car->Angle.Yaw<-21. && Car->Hub.Y>61.,TEXT("turn"));
            Step(Hz,Motor::Brake);
            Hero->SetActorTransform(Car->Seat());
            const V Left=Car->Seat().TransformPosition(V(0,-188,0));
            auto* Block=Box(Left-Origin,V(33,33,117));
            Check(Car->Leave() && Hero->Ride==nullptr && !Car->HasDriver() && Hero->GetActorEnableCollision() &&
                Hero->Travel()->IsComponentTickEnabled() && Hero->GetCapsuleComponent()->IsCollisionEnabled(),TEXT("exit"));
            Check(V::Dist2D(Left,Hero->GetActorLocation())>174.,TEXT("alternate exit"));
            Block->DestroyComponent();
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            Check(Car->Board(*Hero),TEXT("re-enter"));
            // Two walls leave capsule clearance for the original close
            // step-out, but the new wider position would overlap a wall.
            const FRotator Heading(0.,Car->Angle.Yaw,0.);
            auto SideWall=[&](double Direction)
            {
                return Box(Car->Hub-Origin+Heading.RotateVector(V(0.,Direction*255.,144.)),V(515.,12.,150.),Heading);
            };
            auto* LeftWall=SideWall(-1.);
            auto* RightWall=SideWall(1.);
            Check(Car->Leave() && FMath::IsNearlyEqual(V::Dist2D(Car->Hub,Hero->GetActorLocation()),187.,.5),
                TEXT("narrow alley uses a closer exit"));
            Hero->Travel()->SetMovementMode(MOVE_Walking);
            Check(Car->Board(*Hero),TEXT("narrow alley re-entry"));
            LeftWall->DestroyComponent();
            RightWall->DestroyComponent();
            Car->Dent(Motor::MaxHP);
            Check(Car->HP==0 && !Car->HasDriver() && !Hero->Ride && Hero->GetCapsuleComponent()->IsCollisionEnabled(),TEXT("wreck eject"));
            UE_LOG(LogTemp,Display,TEXT("Garage %d Hz distance %.2f m at three seconds, angle %.2f"),Hz,Straight*.01,Car->Angle.Yaw);
            Hero->Destroy();
            Car->Destroy();
            // Exercise the same seat checks the HUD and authority use. A
            // passing doorway stays short range at any speed. Roof entry is
            // possible during suspension travel but not from high above.
            for(int Count:{1,2,4})
            {
                Car=World->SpawnActor<Motor>(Origin+V(0,0,2),FRotator::ZeroRotator);
                Car->SetLayout(Count);
                Car->Pace=Count==2?-930.f:1720.f;
                const auto Momentum=Car->Pace;
                auto* Driver=Spawn(V(0,-190,90.2));
                Check(ANightBuggy::Nearby(*Driver)==Car && Car->Board(*Driver) && Car->Pace==Momentum,
                    TEXT("moving door entry keeps speed"));
                auto* Roof=Spawn(V(0,0,221.));
                Roof->SetBase(Car->Hull);
                if(Count==1)
                    Check(!Car->CanUse(*Roof) && !Car->Board(*Roof),TEXT("full moving car"));
                else
                {
                    Check(FNightUse(*Roof).Car==Car,TEXT("prompt on moving roof"));
                    Roof->SetBase(static_cast<UPrimitiveComponent*>(nullptr));
                    Roof->Travel()->SetMovementMode(MOVE_Falling);
                    Roof->SetActorLocation(Origin+V(0,0,314.));
                    Check(!Car->CanUse(*Roof),TEXT("too high above moving roof"));
                    Roof->SetActorLocation(Origin+V(0,0,221.));
                    Car->Air=true;
                    Check(Car->CanUse(*Roof),TEXT("roof landing frame over a crest"));
                    Car->Air=false;
                    Roof->Travel()->SetMovementMode(MOVE_Walking);
                    Roof->SetBase(Car->Hull);
                    Check(Car->Board(*Roof) && Roof->Passenger() && Car->Rider(0)==Driver && Car->Rider(1)==Roof &&
                        Car->Pace==Momentum,TEXT("moving roof passenger keeps driver and speed"));
                }
                Roof->Destroy();
                Driver->Destroy();
                Car->Destroy();
            }
            for(int Count:{2,4})
            {
                Car=World->SpawnActor<Motor>(Origin+V(0,0,2),FRotator::ZeroRotator);
                Car->SetLayout(Count);
                TArray<ANightFighter*> Party;
                auto Enter=[&]
                {
                    auto* F=Spawn(V(0,-243,90.2));
                    Party.Add(F);
                    return Car->Board(*F);
                };
                for(int I=0;I<Count;++I)
                {
                    Check(Enter(),TEXT("crew boarding"));
                    Check(Car->Seat(Party[I]).GetLocation().Equals(Party[I]->GetActorLocation(),.01) &&
                        Car->Place(Party[I])==I && Car->Riders()==I+1 && Car->Rider(I)==Party[I],
                        TEXT("occupant at their own station"));
                    for(int J=0;J<I;++J)Check(V::Dist(Party[I]->GetActorLocation(),Party[J]->GetActorLocation())>95.,
                        TEXT("separate passenger poses"));
                }
                Check(!Enter() && !Party.Last()->Ride && Car->FreeSeat()==INDEX_NONE,TEXT("capacity"));
                auto* Waiting=Party.Pop();
                Waiting->Destroy();
                const uint16 Before=Party[1]->DriveTicket;
                const int DriverTicket=Party[0]->DriveTicket;
                Check(!Car->RadioOn() && !Car->ToggleRadio(*Party[1],Before) &&
                    !Car->ToggleRadio(*Party[0],DriverTicket+1) && !Car->RadioOn(),TEXT("radio requires current driver"));
                Check(Car->ToggleRadio(*Party[0],DriverTicket) && Car->RadioOn(),TEXT("radio on"));
                const float BroadcastAt=Car->RadioTime();
                Check(Car->ToggleRadio(*Party[0],DriverTicket) && !Car->RadioOn() &&
                    Car->ToggleRadio(*Party[0],DriverTicket) && Car->RadioTime()==BroadcastAt,TEXT("station continues"));
                Check(NightRadio::Level(true,2000.)==1.f && NightRadio::Level(false,240.)>.5f &&
                    NightRadio::Level(false,500.)<.26f && NightRadio::Level(false,900.)<.02f &&
                    NightRadio::Level(false,1000.)==0.f && NightRadio::Level(false,1001.)==0.f,TEXT("radio range"));
                // Every starting track must work for a listener entering
                // partway through a later rotation, including at a seam.
                float Lengths[NightRadio::Count]={};
                float Cycle=0.f;
                for(int I=0;I<NightRadio::Count;++I)
                {
                    Lengths[I]=100.f+I*7.f;
                    Cycle+=Lengths[I];
                }
                for(int First=0;First<NightRadio::Count;++First)
                {
                    float At=Cycle;
                    for(int I=0;I<NightRadio::Count;++I)
                    {
                        const int Track=(First+I)%NightRadio::Count;
                        float Edge=At,Late=At+7.5f;
                        Check(NightRadio::Locate(Lengths,First,Edge)==Track && Edge==0.f &&
                              NightRadio::Locate(Lengths,First,Late)==Track && Late==7.5f,TEXT("radio rotation"));
                        At+=Lengths[Track];
                    }
                }
                Check(Car->LeaveRider(*Party[0]) && !Car->HasDriver() && !Car->RadioOn() && Party[1]->DriveTicket==Before &&
                    Car->Riders()==Count-1 && Car->Place(Party[0])==INDEX_NONE && Car->FreeSeat()==0,
                    TEXT("driver leaves an empty wheel"));
                for(int I=1;I<Count;++I)Check(Car->Place(Party[I])==I,TEXT("passenger keeps exact seat"));
                Check(!Car->LeaveRider(*Party[0]) && !Car->HasDriver(),TEXT("stale exit rejected"));
                Party[0]->Travel()->SetMovementMode(MOVE_Walking);
                Check(Car->Board(*Party[0]) && Car->Place(Party[0])==0,TEXT("vacant driver seat"));
                const uint16 Ticket=Party[0]->DriveTicket;
                Check(Car->LeaveRider(*Party[1]) && Car->Driver==Party[0] && Ticket==Party[0]->DriveTicket,
                    TEXT("passenger leaves independently"));
                Party[1]->Travel()->SetMovementMode(MOVE_Walking);
                Check(Car->Board(*Party[1]) && Car->Place(Party[1])==1,TEXT("passenger re-boards"));
                Step(Hz,Motor::Gas);
                Check(Car->Speed()>800.f,TEXT("crew accelerates"));
                Step(Hz,Motor::Brake);
                Car->Dent(Motor::MaxHP);
                Check(!Car->Riders(),TEXT("crew released"));
                for(int I=0;I<Count;++I)
                {
                    auto* F=Party[I];
                    Check(!F->Ride && F->GetCapsuleComponent()->IsCollisionEnabled() && F->Travel()->IsComponentTickEnabled(),
                        TEXT("movement restored"));
                    for(int J=0;J<I;++J)
                        Check(V::Dist(Party[J]->GetActorLocation(),F->GetActorLocation())>=76.,TEXT("clear ejection"));
                }
                for(auto* F:Party)F->Destroy();
                Car->Destroy();
            }
            // The same lane and steering input with each tire surface. This
            // isolates handling from hill gradients and placement variance.
            double LastTop=0.,LastBrake=1.e9,LastLag=1.e9;
            for(float Traction:{0.f,Motor::DirtGrip,1.f})
            {
                const V Begin(-17700,-5100,2);
                Car=World->SpawnActor<Motor>(Origin+Begin,FRotator::ZeroRotator);
                Hero=Spawn(Begin+V(0,-182,88.2));
                Check(Car->Board(*Hero),TEXT("traction entry"));
                Car->SurfaceOverride=Traction;
                Step(4*Hz,Motor::Gas);
                const double Cruise=Car->Pace;
                Check(Cruise>LastTop+200. && !Car->Air && Car->HP==Motor::MaxHP,TEXT("faster on firmer roads"));
                if(Traction==Motor::DirtGrip)Check(Cruise*.036<90.,TEXT("dirt speed limit"));
                if(Traction==1.f)Check((Cruise-LastTop)*.036>22.,TEXT("pavement advantage"));
                Car->Pace=1720.f;
                const auto BeginBrake=Car->Hub;
                Step(2*Hz,Motor::Brake);
                const double StopDist=V::Dist2D(BeginBrake,Car->Hub);
                Check(StopDist<LastBrake-40. && FMath::Abs(Car->Pace)<1.f && !Car->Air,TEXT("shorter stops on road"));
                Car->Pace=1740.f;
                Step(Hz/2,Motor::Gas|Motor::Right);
                const double Lag=FMath::Abs(Car->Slip);
                Check(Lag<LastLag && Lag>.3 && Car->Angle.Yaw>9.,TEXT("cornering grip"));
                UE_LOG(LogTemp,Display,TEXT("Traction %d Hz grip %.2f cruise %.1f km/h stop %.2f m sideslip %.2f degrees"),
                    Hz,Traction,Cruise*.036,StopDist*.01,Lag);
                LastTop=Cruise;LastBrake=StopDist;LastLag=Lag;
                Car->Leave(true);
                Hero->Destroy();
                Car->Destroy();
            }
            for(int Crew:{1,2,4})
            {
                float Prior=0.f;
                for(float Grip:{0.f,Motor::DirtGrip,1.f})
                {
                    const V Begin(-17700,-5100,2);
                    Car=World->SpawnActor<Motor>(Origin+Begin,FRotator::ZeroRotator);
                    Car->Edition=true;
                    Car->SetLayout(Crew);
                    Hero=Spawn(Begin+V(0,-182,88.2));
                    Check(Car->Board(*Hero),TEXT("special entry"));
                    Car->SurfaceOverride=Grip;
                    Step(4*Hz,Motor::Gas);
                    const float Top=Car->Pace;
                    const float Goal=FNightMotorTune::At(Crew,true,Grip).Cruise*FMath::Lerp(Motor::Limit,Motor::Highway,Grip);
                    Check(Top>Prior && FMath::IsNearlyEqual(Top,Goal,1.f) && Car->HP==Motor::MaxHP,TEXT("special cruise by road type"));
                    Prior=Top;
                    Step(Hz/2,Motor::Gas|Motor::Right);
                    UE_LOG(LogTemp,Display,TEXT("Special %s %d Hz grip %.2f top %.1f km/h lag %.2f degrees"),
                        Car->ModelName(),Hz,Grip,Top*.036,Car->Slip);
                    Car->Leave(true);
                    Hero->Destroy();
                    Car->Destroy();
                }
            }
            for(float Traction:{0.f,Motor::DirtGrip,1.f})
            {
                const V Begin(-17700,-5100,2);
                Car=World->SpawnActor<Motor>(Origin+Begin,FRotator::ZeroRotator);
                Hero=Spawn(Begin+V(0,-182,88.2));
                Check(Car->Board(*Hero),TEXT("boost entry"));
                Car->SurfaceOverride=Traction;
                Step(Hz/2,Motor::Boost);
                Step(Hz/2,Motor::Gas|Motor::Boost|Motor::Brake);
                Check(Car->Fuel()==1.f && !Car->Boosting() && Car->Speed()==0.f,TEXT("requires forward throttle"));
                constexpr uint8 Hammer=Motor::Gas|Motor::Boost;
                Step(3*Hz,Hammer);
                const float Top=Car->Pace;
                Check(Car->Boosting() && FMath::Abs(Car->Fuel()-.0625f)<.003f &&
                    FMath::IsNearlyEqual(Top,Motor::BoostGain*FMath::Lerp(Motor::Limit,Motor::Highway,Traction),1.f),TEXT("charged speed"));
                Check(Car->Motor.Firing && Car->Motor.Keys==Hammer && FMath::Abs(Car->Motor.Charge/65535.f-Car->Fuel())<.0001f,
                    TEXT("boost in network frame"));
                Step(Hz/2,Hammer);
                Check(Car->Resting() && !Car->Boosting() && Car->Fuel()==0.f && Car->Speed()>Top-170.f,TEXT("coast on empty"));
                Step(Hz*2,Hammer);
                Check(Car->Resting() && !Car->Boosting() && Car->Fuel()>.22f,TEXT("no pulsing on empty"));
                Step(2*Hz,Motor::Brake);
                Check(!Car->Resting() && !Car->Boosting() && Car->Fuel()>.52f && Car->Fuel()<.58f,TEXT("recover after delay"));
                Hero->SetActorTransform(Car->Seat());
                const float LeftInTank=Car->Fuel();
                Check(Car->Leave(true),TEXT("refill dismount"));
                Hero->Travel()->SetMovementMode(MOVE_Walking);
                Check(Car->Board(*Hero) && FMath::IsNearlyEqual(Car->Fuel(),LeftInTank),TEXT("reboarding preserves energy"));
                Car->Leave(true);
                Step(4*Hz,0);
                Check(Car->Fuel()==1.f && !Car->Boosting(),TEXT("parked refill"));
                UE_LOG(LogTemp,Display,TEXT("Boost %d Hz grip %.2f speed %.1f km/h recharge %.4f"),Hz,Traction,Top*.036,LeftInTank);
                Hero->Destroy();
                Car->Destroy();
            }
            {
                // A long display stall must not drop 105 ms of movement.
                const V Start(-17210.,-5380.,2.);
                Car=World->SpawnActor<Motor>(Origin+Start,FRotator::ZeroRotator);
                Hero=Spawn(Start+V(0,-182,88.2));
                Check(Car->Board(*Hero),TEXT("hitch entry"));
                Car->SurfaceOverride=0.f;
                Step(1,0);
                Car->Pace=Motor::Limit;
                const double X=Car->Hub.X;
                Car->SetPedals(Motor::Gas);
                Car->Tick(.275f);
                Check(FMath::Abs(Car->Hub.X-X-Motor::Limit*.275)<1.,TEXT("hitch integrates all substeps"));
                Car->Leave(true);
                Hero->Destroy();
                Car->Destroy();
            }
            {
                FNightMotorSample Out,In;
                auto RoundTrip=[&](int16 Ramp,bool Launched)
                {
                    Out.Stamp+=Dt;
                    Out.Ramp=Ramp;
                    Out.Launched=Launched;
                    FBitWriter Wire(128);
                    bool Sent=false,Received=false;
                    Out.NetSerialize(Wire,nullptr,Sent);
                    FBitReader Reader(Wire.GetData(),Wire.GetNumBits());
                    In.NetSerialize(Reader,nullptr,Received);
                    Check(Sent && Received && Reader.GetBitsLeft()==0 && Wire.GetNumBits()==(Ramp?50:33) &&
                        In.Stamp==Out.Stamp && In.Ramp==Ramp && In.Launched==Launched,
                        TEXT("motor timestamp carries the current roof decision"));
                };
                RoundTrip(-5,false);
                RoundTrip(14,false);
                RoundTrip(14,true);
                RoundTrip(0,false);
            }
            {
                // A delayed downhill frame leaves enough free flight to
                // replay the controls before the landing probes can settle it.
                const V Start=Origin+V(-17000.,-5300.,1250.);
                Car=World->SpawnActor<Motor>(Start,FRotator::ZeroRotator);
                FRotator Grade(-7.,-4.,-12.);
                FBitWriter Wire(128);
                Grade.SerializeCompressedShort(Wire);
                FBitReader Reader(Wire.GetData(),Wire.GetNumBits());
                Car->Motor.Angle.SerializeCompressedShort(Reader);
                Car->Motor.Hub=Start;
                Car->Motor.Air=true;
                Car->Motor.Speed=3120;
                Car->Motor.Fall=-480;
                Car->OnRep_Motor();
                Check(!Wire.IsError() && !Reader.IsError() && Reader.GetBitsLeft()==0 &&
                    FMath::Abs(Car->Angle.Pitch+7.)<.004 && FMath::Abs(Car->Angle.Roll+12.)<.004,
                    TEXT("signed pitch and roll after motor decode"));
                float Elapsed=0.f;
                while(Elapsed<.35f)
                {
                    const float Span=FMath::Min(Dt,1.f/60.f);
                    Car->Advance(Span);
                    Elapsed+=Span;
                }
                Check(Car->Air && Car->Angle.Pitch<0. &&
                    FMath::Abs(Car->Angle.Roll+12.*FMath::Exp(-1.24*Elapsed))<.004,
                    TEXT("airborne replay preserves downhill bank"));
                Car->Destroy();
            }
            // One-sided touchdown, angled glancing strike and a square
            // frontal strike, using actual swept geometry on all chassis.
            for(int Seats:{1,2,4})for(int Case=0;Case<3;++Case)
            {
                const bool Landing=Case==0,Oblique=Case==1;
                const V Place(-8300.,-3150.,2.);
                Car=World->SpawnActor<Motor>(Origin+Place,FRotator::ZeroRotator);
                Car->SetLayout(Seats);
                Car->SurfaceOverride=0.f;
                Hero=Spawn(Place+V(0,-(Seats==1?182.:243.),88.2));
                Check(Car->Board(*Hero),TEXT("crash entry"));
                // At touchdown just one tire is supported by a stone.
                const V Tire=NightCabin::Axle(Seats,1);
                auto* Obstacle=Landing?
                    Box(Place+V(393.+Tire.X,Tire.Y,31.),V(116.,49.,32.)):
                    Box(Place+V(940.,0.,183.),V(35.,1920.,183.),FRotator(0.,Oblique?46.:0.,0.));
                Car->Pace=Landing?1430.f:2180.f;
                if(Landing)
                {
                    Car->Hub.Z+=385.;
                    Car->Fall=-1020.f;
                    Car->Air=true;
                }
                double Time=0.,Roll=0.,Pitch=0.,FirstSpeed=0.,After=0.,Strafe=0.,BrakeAt=0.;
                bool Knock=false,Return=false,Net=false;
                for(int I=0;I<Hz*3;++I)
                {
                    Step(1,Time>1.45?Motor::Brake:0);
                    Time+=Dt;
                    const auto Body=Car->GetActorRotation();
                    Roll=FMath::Max(Roll,FMath::Abs(Body.Roll));
                    Pitch=FMath::Max(Pitch,FMath::Abs(Body.Pitch));
                    Strafe=FMath::Max(Strafe,FMath::Abs(Car->Hub.Y-Origin.Y-Place.Y));
                    if(!Knock && Car->Rebound.Moving())
                    {
                        Knock=true;
                        FirstSpeed=Car->Pace;
                        BrakeAt=Time;
                        Net=Car->Motor.Drift>0 && (Car->Motor.RollRate || Car->Motor.PitchRate || Car->Motor.YawRate);
                    }
                    if(Knock && Time<BrakeAt+.4)After=FMath::Max(After,double(FMath::Abs(Car->Pace)));
                    Return|=Knock && !Car->Air && Car->Hub.Z<Origin.Z+4.;
                }
                UE_LOG(LogTemp,Display,TEXT("Rebound %d Hz seats %d case %d initial %.1f after %.1f lateral %.1f roll %.1f pitch %.1f impact %.3f net %d hp %d final %.1f %.1f %.1f"),
                    Hz,Seats,Case,FirstSpeed,After,Strafe,Roll,Pitch,BrakeAt,int(Net),Car->HP,
                    Car->Hub.X-Place.X,Car->Hub.Y-Place.Y,Car->Hub.Z-Origin.Z);
                Check(Knock && Net && Car->HP<Motor::MaxHP && Car->HP>0,TEXT("real replicated impact"));
                if(Landing)Check(FirstSpeed>775. && After>805. && Roll>4. && Car->Hub.X-Place.X>1070.,TEXT("rock keeps momentum"));
                else if(Oblique)Check(After>699. && Strafe>312. && Roll+Pitch>3.,TEXT("deflect instead of stop"));
                else Check(FirstSpeed<-284. && Pitch>1. && Car->Hub.X-Place.X<735.,TEXT("recoil from head on strike"));
                Check(Return && !Car->Air && FMath::Abs(Car->Pace)<1.f && !Car->Rebound.Moving(),TEXT("recover steering"));
                Obstacle->DestroyComponent();
                Car->Leave(true);
                Hero->Destroy();
                Car->Destroy();
            }
            // Full throttle from flat ground, including the two axle
            // transitions at the foot and the crest of each grade.
            for(double Degrees:{8.,16.,21.,26.,31.,35.})
            {
                const V Approach(-11500.,3920.,0.);
                const FRotator Tilt(Degrees,0.,0.);
                const double Length=4500.;
                const V Shoulder=Approach+Tilt.RotateVector(V(Length,0,0));
                auto* Ramp=Box(Approach+Tilt.RotateVector(V(Length*.5,0,-56)),V(Length*.5,1600,56),Tilt);
                auto* Landing=Box(Shoulder+V(3700,0,-70),V(3700,1600,70));
                for(int Pass=0;Pass<2;++Pass)
                {
                    const bool Reverse=Pass==1;
                    const V Begin=Approach+V(Reverse?-315.:-3120.,0,2.);
                    Car=World->SpawnActor<Motor>(Origin+Begin,FRotator(0,Reverse?180.:0.,0));
                    Hero=Spawn(Begin+V(0,-182,88.2));
                    Check(Car->Board(*Hero),TEXT("ramp entry"));
                    const uint8 Thrust=Reverse?Motor::Back:Motor::Gas;
                    double Least=100000.;
                    int Samples=0;
                    for(int I=0;I<Hz*10 && Car->Hub.X<Origin.X+Shoulder.X+340.;++I)
                    {
                        Step(1,Thrust);
                        const double X=Car->Hub.X-Origin.X-Approach.X;
                        if(X>0. && X<Shoulder.X-Approach.X)
                        {
                            Least=FMath::Min(Least,FMath::Abs(double(Car->Pace)));
                            ++Samples;
                        }
                        if(I>Hz && FMath::Abs(Car->Pace)<30.f)break;
                    }
                    UE_LOG(LogTemp,Display,TEXT("Uphill %.0f Hz %d back %d samples %d min %.1f travelled %.0f height %.0f target %.0f hp %d"),
                        Degrees,Hz,Reverse?1:0,Samples,Least,Car->Hub.X-Origin.X-Approach.X,Car->Hub.Z-Origin.Z,Shoulder.Z,Car->HP);
                    Check(Samples>0 && Least>(Reverse?286.:780.) && Car->Hub.X>Origin.X+Shoulder.X+270. &&
                        Car->Hub.Z>Origin.Z+Shoulder.Z-6. && Car->HP==Motor::MaxHP,TEXT("seamless uphill"));
                    if(!Reverse)
                    {
                        const double Initial=Car->Pace;
                        double AirTime=0.,Peak=Car->Hub.Z-Origin.Z-Shoulder.Z;
                        double StartX=Car->Hub.X;
                        bool Coast=true;
                        int Hops=Car->Air?1:0;
                        for(int I=0;I<3*Hz && Car->Hub.X<Origin.X+Shoulder.X+6150.;++I)
                        {
                            const bool Free=Car->Air;
                            const float In=Car->Pace;
                            Step(1,Free?Motor::Brake:Motor::Gas);
                            if(Car->Air)
                            {
                                if(!Free)++Hops;
                                else Coast&=FMath::IsNearlyEqual(Car->Pace,In,.05f);
                                AirTime+=Dt;
                                Peak=FMath::Max(Peak,Car->Hub.Z-Origin.Z-Shoulder.Z);
                            }
                            else if(Free)break;
                        }
                        UE_LOG(LogTemp,Display,TEXT("Flight %.0f deg at %d Hz, %.2f s remaining, %.2f m high, %.2f m travel, %d hops, hp %d"),
                            Degrees,Hz,AirTime,Peak*.01,(Car->Hub.X-StartX)*.01,Hops,Car->HP);
                        if(Degrees>=16.)Check(Hops==1 && Peak>42. && AirTime>.14 && Coast,TEXT("ballistic crest"));
                        Check(!Car->Air && FMath::Abs(Car->Hub.Z-Origin.Z-Shoulder.Z-2.)<3.5 &&
                              Car->Pace>Initial*.75 && Car->HP==Motor::MaxHP,TEXT("controlled landing"));
                    }
                    Car->Leave(true);
                    Hero->Destroy();
                    Car->Destroy();
                }
                Landing->DestroyComponent();
                Ramp->DestroyComponent();
            }
        }
        Arena->Destroy();
        UE_LOG(LogTemp,Display,TEXT("Garage checks %d cases, %d failed."),Total,Bad);
        return !Bad;
    }
};
bool NightChecks::Garage(UWorld* World){return FNightMotorCourse::Run(World);}
#endif
