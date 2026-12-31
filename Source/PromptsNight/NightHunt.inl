// Coordinates are local to the island root, like the other landscape meshes.
static void RelayDish(ANightIsland& Island,FVector At,bool West)
{
    using namespace Reef;
    FReefMesh M;
    const FPaint Ivory(0xf4ead0),Iron(0x28334d),Trim(West?0xee663e:0x269caf),Lamp(0x9af7ff,.3f,0,2);
    const V Hub=At+V(330,340,320);
    const V Base=Hub-V(0,0,320);
    M.Box(Base+V(0,0,44),V(138,127,99),Iron);
    M.Box(Base+V(0,0,136),V(142,131,10),Trim);
    M.Drum(Base+V(0,0,217),44,150,Iron,12);
    for(int J:{-1,1})
    {
        M.Rod(Base+V(0,J*100,140),Hub+V(0,J*22,0),13,Trim);
        M.Box(Base+V(-139,J*71,71),V(4,29,32),Ivory);
        for(int K=-2;K<=2;++K)M.Box(Base+V(-145,J*71,70+K*11),V(3,23,3),Iron);
    }
    const V Axis=V(-.75,-.32,.68).GetSafeNormal();
    const auto Rotation=FQuat::FindBetweenNormals(V::UpVector,Axis);
    for(int I=0;I<6;++I)
    {
        const double A=I/6.,B=(I+1)/6.;
        M.Lathe(Hub,75*A*A,75*B*B,199*A,199*B,I==5?Trim:Ivory,48,0,2*PI,Rotation);
        M.Lathe(Hub,75*B*B-2,75*A*A-2,199*B,199*A,I==5?Trim:Ivory,48,0,2*PI,Rotation);
    }
    M.Hoop(Hub+Axis*75,199,6,Trim,48,7,Rotation);
    for(int I=0;I<3;++I)
    {
        const double Angle=2*PI*I/3.;
        M.Rod(Hub+Rotation.RotateVector(V(189*cos(Angle),189*sin(Angle),69)),Hub+Axis*210,4,Iron);
    }
    M.Globe(Hub+Axis*210,V(21),Lamp);
    const V Mast=At+V(380,-395,0);
    M.Box(Mast+V(0,0,70),V(103,130,116),Iron);
    M.Box(Mast+V(0,0,185),V(112,139,11),Trim);
    for(int I=0;I<6;++I)
    {
        M.Rod(Mast+V(0,0,195+I*79),Mast+V(0,0,275+I*79),11,I%2?Trim:Ivory);
        M.Rod(Mast+V(0,-74,230+I*79),Mast+V(0,74,230+I*79),5,Iron);
    }
    M.Globe(Mast+V(0,0,683),V(13),Lamp);
    if(FApp::CanEverRender())M.Render(Island.GetRootComponent());
    for(auto Pad:{Base,Mast})
    {
        auto* Block=Make<UBoxComponent>(Island.GetRootComponent());
        Block->SetBoxExtent(Pad==Base?V(138,127,105):V(103,130,126));
        Block->SetWorldLocation(Pad+V(0,0,Pad==Base?38:60));
        Block->SetCollisionProfileName(TEXT("BlockAll"));
    }
}

// One encounter per temporary standalone sights session.
static void HuntStep(ANightPilot& Pilot,ANightFighter& Player,ANightMode& Mode,int Id,float Dt,
    TFunctionRef<void(const TCHAR*)> Capture)
{
    using namespace NightRules;
    auto* World=Player.GetWorld();
    if(!Player.Hunt)
    {
        struct FPost { const TCHAR *Name,*Charm; int Region,Kind,Life; };
        static const FPost Posts[]={
            {TEXT("Ranger"),TEXT("Owl"),2,Sniper,2300},
            {TEXT("Outrider"),TEXT("Hare"),5,SMG,2300},
            {TEXT("Warden"),TEXT("Tortoise"),1,Shotgun,2700},
            {TEXT("Captain"),TEXT("Stag"),6,Pistol,2400},
            {TEXT("Ascendant"),TEXT("Crane"),0,Rifle,2400},
            {TEXT("Signal Chief"),TEXT("Stealth"),3,SMG,2100},
            {TEXT("Watch Officer"),TEXT("Stealth"),4,Rifle,2100}};
        const int Entry=Id;
        for(int Site=0;Site<(Entry>=6?2:1);++Site)
        {
            Id=Site?13-Entry:Entry;
            const auto& Post=Posts[Id-1];
            FRandomStream Rand(772+Id);
            FVector Start{},End{};
            double Best=-1.e9;
            for(int K=0;K<12000;++K)
            {
                const auto A=ANightIsland::At(Rand.FRandRange(-145000.f,145000.f),Rand.FRandRange(-145000.f,145000.f));
                if(A.Z<220 || A.Size2D()>149000 || NightReach::Climate(FVector2D(A)).Region()!=Post.Region)continue;
                const auto B=ANightIsland::At(A.X+1450,A.Y);
                const auto Mid=ANightIsland::At(A.X+725,A.Y);
                if(B.Z<180 || FMath::Abs(B.Z-A.Z)>125 || FMath::Abs(Mid.Z-(A.Z+B.Z)*.5)>35)continue;
                const double Score=-FMath::Abs(NightReach::Clearance(FVector2D(B))-700.)-FMath::Abs(B.Z-A.Z);
                if(Score<=Best)continue;
                if(World->SweepTestByChannel(A+FVector(0,0,105),B+FVector(0,0,105),FQuat::Identity,
                    ECC_Visibility,FCollisionShape::MakeSphere(60)))continue;
                Start=A;End=B;Best=Score;
            }
            if(Best<-1.e8){UE_LOG(LogTemp,Error,TEXT("Hunt missing site"));FPlatformMisc::RequestExitWithStatus(false,8);return;}
            auto PostState=MakeShared<FNightHunt>();
            if(Site)Player.Hunt->OtherPost=PostState;
            else Player.Hunt=PostState;
            auto& H=*PostState;
            H.Id=Id;H.Name=Post.Name;H.Charm=Post.Charm;H.Region=NightReach::Region(Post.Region);
            H.Manual=FParse::Param(FCommandLine::Get(),TEXT("NightManual"));
            H.Film=FParse::Param(FCommandLine::Get(),TEXT("NightHuntFilm"));
            H.Squad=!Site && FParse::Param(FCommandLine::Get(),TEXT("NightFlank"));
            H.Audit=FParse::Param(FCommandLine::Get(),TEXT("NightRelicAudit"));
            H.Power=H.Manual || FParse::Param(FCommandLine::Get(),TEXT("NightFullBoss"))?Post.Life:Post.Life/3;
            H.Home=End+FVector(0,0,100);
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Enemy=World->SpawnActor<ANightFighter>(H.Home,FRotator(0,180,0),Params);
            if(!Enemy){FPlatformMisc::RequestExitWithStatus(false,8);return;}
            const auto& Stock=UWardrobe::Starters();
            Enemy->Enter(FString::Printf(TEXT("guardian%d"),Id),Post.Name,Stock[Id%Stock.Num()],true,473+Id);
            Enemy->Guardian=Id;
            // Scale the posed mesh and attached weapon from the feet. Keep the movement
            // capsule unchanged so both sizes can traverse the same routes.
            if(!FParse::Param(FCommandLine::Get(),TEXT("NightLifeSize")))
                Enemy->Body->SetRelativeScale3D(FVector(1.25));
            Enemy->Gliding=false;
            Enemy->Mallet=false;
            Enemy->Gun=Post.Kind;
            Enemy->Health=H.Power;
            Enemy->Shield=0;
            auto& S=Enemy->Gear[Post.Kind];
            S.Equipped=true;S.Tier=MaxTier;S.Signature=Id;S.Spare=160;
            S.Loaded=Enemy->WeaponStats().Magazine;
            H.Prize=Enemy->WeaponStats().Name;
            H.Boss=Enemy;
            Mode.Fighters.Add(Enemy);
            if(H.Squad)
            {
                const FVector Back=ANightIsland::At(End.X+850.,End.Y+330.,100.);
                auto* Mate=World->SpawnActor<ANightFighter>(Back,FRotator(0,180,0),Params);
                if(!Mate){FPlatformMisc::RequestExitWithStatus(false,8);return;}
                Mate->Enter(TEXT("partner"),TEXT("Partner"),TEXT("sol"),true,801);
                Mate->Guardian=-1;
                Mate->Gliding=false;Mate->Mallet=false;Mate->Gun=Rifle;
                auto& Arm=Mate->Gear[Rifle];
                Arm.Equipped=true;Arm.Loaded=Gun(Rifle).Magazine;Arm.Spare=300;
                Mode.Fighters.Add(Mate);H.Partner=Mate;
            }
            if(H.Stealth())RelayDish(*Mode.Match->Island,End,Id==6);
            if(Site)continue;
            Mode.Match->Practice=false;
            Player.SetActorLocation(Start+FVector(0,0,100),false,nullptr,ETeleportType::TeleportPhysics);
            Player.GetCharacterMovement()->Velocity=FVector::ZeroVector;
            Player.Mallet=false;Player.Gun=Rifle;Player.Shield=100;
            Player.Gear[Rifle].Spare=300;
            Pilot.SetControlRotation((End-Start).Rotation());
            UE_LOG(LogTemp,Display,TEXT("Hunt %d %s at %s %s hp=%d skin=%s"),Id,*H.Name,*H.Region,*End.ToString(),H.Power,*Enemy->Skin);
        }
    }
    if(auto& Other=Player.Hunt->OtherPost;Other && Other->Boss.IsValid() &&
       FVector::Dist2D(Player.GetActorLocation(),Other->Home)<6000.)
    {
        auto Old=Player.Hunt;
        Player.Hunt=MoveTemp(Other);
        Player.Hunt->OtherPost=Old;
    }
    auto& H=*Player.Hunt;
    Id=H.Id;
    auto* B=H.Boss.Get();
    if(!B || !Player.Alive()){UE_LOG(LogTemp,Error,TEXT("Hunt defeat or missing boss"));FPlatformMisc::RequestExitWithStatus(false,8);return;}
    H.Age+=Dt;
    const float T=H.Age;
    const FVector Here=Player.GetActorLocation(),There=B->GetActorLocation();
    if(H.Film && H.Frame%2==0 && T<32 && (H.Claim<0 || T-H.Claim<(H.Stealth()?2.8f:2.f)))Capture(*FString::Printf(TEXT("fight%04d"),H.Frame/2));
    ++H.Frame;
    if(B->Alive())
    {
        if(H.Frame==45 && B->Body->Rig)
        {
            const auto Origin=B->Body->GetComponentLocation();
            const auto Axis=FVector::ForwardVector;
            int Hits=0,Blocked=0;
            for(int Y=-140;Y<=140;Y+=4)for(int Z=0;Z<=320;Z+=4)
            {
                const auto Ray=Origin+FVector(-500,Y,Z);
                FNightContact Hit;
                Hit.Distance=1000.;
                if(!B->Body->TraceBody(Ray,Axis,Hit))continue;
                ++Hits;
                FNightContact Cover;
                Cover.Distance=Hit.Distance-.5;
                if(B->Body->TraceBody(Ray,Axis,Cover))++Blocked;
            }
            UE_LOG(LogTemp,Display,TEXT("Hunt surface scale=%.2f cells=%d throughCover=%d"),
                B->Body->GetComponentScale().X,Hits,Blocked);
            if(!Hits || Blocked){FPlatformMisc::RequestExitWithStatus(false,10);return;}
        }
        B->BotLook=(Player.AimOrigin()-B->AimOrigin()-FVector(0,0,Id==4?60:24)).Rotation();
        B->SetActorRotation(FRotator(0,B->BotLook.Yaw,0));
        const bool Windup=T>H.Attack-.68f;
        H.Action=Windup?TEXT("TAKE COVER"):Id==3?TEXT("FRONT ARMOUR   /   FLANK"):TEXT("");
        if(T>=H.MoveAt)
        {
            const auto Side=B->GetActorRightVector()*(There.Y>H.Home.Y?1.:-1.);
            if(Id==5)B->LaunchCharacter(Side*220.+FVector(0,0,790),true,true);
            if(Id==1 || Id==2)B->LaunchCharacter(Side*(Id==1?315.:530.)+FVector(0,0,175),true,true);
            if(Id==3 && FVector::Dist2D(Here,There)>600)B->LaunchCharacter(B->GetActorForwardVector()*560.+FVector(0,0,145),true,true);
            H.MoveAt=T+(Id==2?1.65f:2.9f);
        }
        if(T>=H.Attack && (!H.Stealth() || FVector::Dist2D(Here,There)<6500))
        {
            if(!B->Gear[B->Gun].Loaded)B->Reload();
            if(B->ReadyToFire())
            {
                B->Fire();++H.Shots;
                H.Attack=T+(Id==2 && H.Shots%6?.075f:Id==5 && H.Shots%3?.17f:Id==4?3.5f:2.6f);
                if(!B->Gear[B->Gun].Loaded)B->Reload();
            }
        }
        if(auto* Mate=H.Partner.Get();Mate && T>2.2f && B->Body->Rig)
        {
            Mate->BotLook=(B->Body->CenterMass()-Mate->AimOrigin()).Rotation();
            Mate->SetActorRotation(FRotator(0,Mate->BotLook.Yaw,0));
            if(!Mate->Gear[Rifle].Loaded)Mate->Reload();
            else if(Mate->ReadyToFire())Mate->Fire();
        }
        if(!H.Manual)
        {
            const FVector Target=B->Body->Rig?B->Body->CenterMass():There;
            const FVector Eye=Player.CameraPoint(Player.Sight(),Player.LocalZoom);
            Pilot.SetControlRotation((Target-Eye).Rotation());
            Player.SetControls(true,false,false,false);
            if(T>2.2f && B->Body->Rig)
            {
                if(!Player.Gear[Rifle].Loaded)Player.Reload();
                else if(Player.ReadyToFire())Player.Fire();
            }
            if(T>46){UE_LOG(LogTemp,Error,TEXT("Hunt timeout hp=%d shots=%d"),B->Health,H.Shots);FPlatformMisc::RequestExitWithStatus(false,9);}
        }
        return;
    }
    if(H.Defeat<0)
    {
        if(auto* Mate=H.Partner.Get())UE_LOG(LogTemp,Display,TEXT("Hunt flank damage=%d"),int(Mate->Performance.Damage));
        H.Defeat=T;H.Drop=There;H.Action.Empty();
        Player.SetControls(false,false,false,false);
        UE_LOG(LogTemp,Display,TEXT("Hunt kill t=%.2f shots=%d hp=%d shield=%d"),T,H.Shots,Player.Health,Player.Shield);
    }
    if(H.Claim<0)
    {
        if(!H.Manual && T-H.Defeat>12){UE_LOG(LogTemp,Error,TEXT("Hunt reward unreachable"));FPlatformMisc::RequestExitWithStatus(false,11);return;}
        if(!H.Manual)
        {
            Pilot.SetControlRotation((H.Drop-Here-FVector(0,0,80)).Rotation());
            if(T>H.Defeat+.8f)Player.AddMovementInput((H.Drop-Here).GetSafeNormal2D(),1,true);
        }
        if(FVector::Dist(Here,H.Drop)<230 && (!H.Manual || Pilot.IsInputKeyDown(EKeys::E)))
        {
            H.Claim=T;H.Last=Here;H.Reveal=T;
            Player.Relic=Id;
            Player.ReloadAt=Player.SwapAt=-20.f;
            if(H.Audit && Id==3)Player.Shield=25;
            if(!H.Stealth())
            {
                FActorSpawnParameters Spawn;
                Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                const FVector Edge=ANightIsland::At(Here.X-7800,Here.Y,110);
                auto* Scout=World->SpawnActor<ANightFighter>(Edge,FRotator::ZeroRotator,Spawn);
                if(!Scout){FPlatformMisc::RequestExitWithStatus(false,8);return;}
                Scout->Enter(TEXT("scout"),TEXT("Tracker"),TEXT("sol"),true,634);
                Scout->Guardian=-1;Scout->Gliding=false;Scout->EquipRangePistol();
                Mode.Fighters.Add(Scout);H.Seeker=Scout;
            }
            Player.Gun=B->Gun;Player.Mallet=false;
            auto& Prize=Player.Gear[B->Gun];
            Prize=B->Gear[B->Gun];Prize.Loaded=Player.WeaponStats().Magazine;
            if(Id==5)Player.GetCharacterMovement()->JumpZVelocity=JumpLift*1.118f;
            UE_LOG(LogTemp,Display,TEXT("Hunt claim %s %s t=%.2f"),*H.Prize,*H.Charm,T);
        }
        return;
    }
    if(H.Stealth())
    {
        // Stealth never enters the scanner or scout path, even after multiple intervals.
        if(!H.Manual)
        {
            const float Age=T-H.Claim;
            if(Age>.65f)Pilot.InputMap=true;
            if(Age>1.55f && Age<1.59f && !H.Film)Capture(TEXT("Forecast"));
            if(Age>(H.Audit?21.f:2.8f))
            {
                const auto Zone=Mode.Match->Circle();
                const auto Early=Tide(Mode.Match->BattleSeconds()+Zone.UntilClosed+.01f,Mode.Match->Seed);
                if(Early.Stage!=Zone.Stage+1 || H.Seeker.IsValid() || H.Reveal!=H.Claim)
                {FPlatformMisc::RequestExitWithStatus(false,12);return;}
                UE_LOG(LogTemp,Display,TEXT("Hunt complete %d stealth %.1fs stage %d forecast %d radius %.0f"),
                    Id,Age,Zone.Stage,Early.Stage,Early.NextRadius);
                FPlatformMisc::RequestExit(false);
            }
        }
        return;
    }
    if(T>=H.Reveal)
    {
        H.Reveal=T+10;
        H.Broadcast=Here.GridSnap(6000.);
        H.Broadcast.Z=ANightIsland::Height(H.Broadcast.X,H.Broadcast.Y)+90.;
        UE_LOG(LogTemp,Display,TEXT("Hunt broadcast %s"),*H.Broadcast.ToString());
    }
    // A pursuer gets only the coarse, stale broadcast, never the carrier's position.
    if(auto* Scout=H.Seeker.Get();Scout && Scout->Alive())
    {
        const FVector Delta=H.Broadcast-Scout->GetActorLocation();
        const FVector Heading=Delta.GetSafeNormal2D();
        Scout->BotLook=Heading.Rotation();
        Scout->SetActorRotation(Scout->BotLook);
        Scout->AddMovementInput(Heading,1,true);
        int Range=0;
        if(H.Manual && Scout->Body->Rig && Scout->ReadyToFire() && Delta.Size2D()<4200 &&
            Scout->SightTarget(Scout->AimOrigin(),Heading,Range)==&Player)Scout->Fire();
    }
    if(Id==1)
    {
        if(FVector::Dist(Here,H.Last)>5 || Player.GetVelocity().Size()>4){H.Still=0;H.Last=Here;}
        else H.Still+=Dt;
        if(H.Still>=15)
        {
            H.Still=0;H.Pulse=T+3;H.Echoes.Reset();
            for(const auto& Other:Mode.Fighters)
                if(IsValid(Other) && Other->Bot && Other->Standing() && !Other->IsHidden() &&
                    Other->GetVelocity().Size2D()>40 && FVector::Dist(Here,Other->GetActorLocation())<10000)
                    H.Echoes.Add(Other->GetActorLocation());
            UE_LOG(LogTemp,Display,TEXT("Hunt Owl pulse %d"),H.Echoes.Num());
        }
    }
    if(H.Audit)
    {
        const float Age=T-H.Claim;
        if(Id==2 || Id==4)
        {
            Player.SetControls(false,true,false,false);
            Player.AddMovementInput(FVector::ForwardVector,1,true);
            H.Peak=FMath::Max(H.Peak,float(Player.GetVelocity().Size2D()));
        }
        if(Id==5 && Age<.15f)Player.Jump();
        if(Id==5)H.Peak=FMath::Max(H.Peak,float(Player.GetVelocity().Z));
        if(Age<(Id==1?17.f:Id==3?36.f:5.f))return;
        const auto* Scout=H.Seeker.Get();
        UE_LOG(LogTemp,Display,TEXT("Hunt audit peak=%.1f stamina=%d shield=%d pings=%d tracker=%.1fm"),
            H.Peak,Player.Stamina(),Player.Shield,H.Echoes.Num(),Scout?FVector::Dist2D(Scout->GetActorLocation(),Here)*.01:-1.);
    }
    if(!H.Manual && T>H.Claim+2)
    {
        UE_LOG(LogTemp,Display,TEXT("Hunt complete %d"),Id);
        FPlatformMisc::RequestExit(false);
    }
}
